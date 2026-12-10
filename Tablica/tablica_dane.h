// tablica_dane.h - przetwarzanie odpowiedzi API zbiorkom.live (Open Data, bez klucza)
// Czysty C++17 + ArduinoJson 7: ten sam kod dziala na panelu i w testach na komputerze.
// Formaty sprawdzone na prawdziwych odpowiedziach z 12.11.2026:
//   GET /warsaw/stops?bbox=minLon,minLat,maxLon,maxLat
//        {"stops":[ [id, miasto, nazwa, kod, [lon,lat], typy, azymut, kierunek, trasy, wejscia], ... ]}
//   GET /warsaw/stops/{id}?limit=N
//        {"departures":[ {"trip":{"route":{"id","name",...},"headsign","brigade"},
//                         "scheduledDeparture":<ms>,"delay":<ms>,"isRealtime":bool,"isCancelled":bool}, ... ]}
//   Odjazdy przychodza posortowane wg prognozy (rozklad + opoznienie).
#pragma once
#include <ArduinoJson.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

namespace tbl {

struct Odjazd {
  std::string linia;       // nazwa wyswietlana, np. "114", "N14"
  std::string kierunek;    // opis kierunku, oczyszczony do wyswietlenia
  int64_t rozkladMs = 0;   // czas z rozkladu (epoch ms)
  int64_t progMs = 0;      // czas prognozowany = rozklad + opoznienie (dla na_zywo), inaczej rozklad
  bool naZywo = false;
};

inline double odlegloscM(double lat1, double lon1, double lat2, double lon2) {
  const double R = 6371000.0, p = 3.14159265358979323846 / 180.0;
  double dlat = (lat2 - lat1) * p, dlon = (lon2 - lon1) * p;
  double a = std::sin(dlat / 2) * std::sin(dlat / 2) + std::cos(lat1 * p) * std::cos(lat2 * p) * std::sin(dlon / 2) * std::sin(dlon / 2);
  return 2 * R * std::asin(std::sqrt(a));
}

// Cudzyslowy typograficzne -> ", wielokrotne spacje -> jedna, znaki spoza zestawu czcionki -> pomijane.
// Czcionka (u8g2 *_te) ma Latin-1 + podstawowe rozszerzenia; polskie litery (U+0104..U+017C) sa w zestawie.
inline std::string oczyscTekst(const std::string& s) {
  std::string o;
  o.reserve(s.size());
  for (size_t i = 0; i < s.size(); i++) {
    unsigned char c = (unsigned char)s[i];
    if (c == 0xE2 && i + 2 < s.size() && (unsigned char)s[i + 1] == 0x80) {
      unsigned char d = (unsigned char)s[i + 2];
      if (d == 0x9E || d == 0x9D || d == 0x9C) { o += '"'; i += 2; continue; }   // „ ” “
      if (d == 0x93 || d == 0x94) { o += '-'; i += 2; continue; }                // – —
      if (d == 0x98 || d == 0x99) { o += '\''; i += 2; continue; }               // ‘ ’
      if (d == 0xA6) { o += "..."; i += 2; continue; }                           // …
    }
    if (c == 0xC2 && i + 1 < s.size() && (unsigned char)s[i + 1] == 0xA0) { if (!o.empty() && o.back() != ' ') o += ' '; i += 1; continue; }  // twarda spacja
    if (c == ' ' && (o.empty() || o.back() == ' ')) continue;
    o += (char)c;
  }
  while (!o.empty() && o.back() == ' ') o.pop_back();
  return o;
}

// Wynik wyszukiwania slupka w odpowiedzi /stops?bbox=...
struct WynikSlupka {
  std::string id;
  double odlM = 1e9;
};

// Szuka slupka o danym kodzie ("01", "02") najblizej wspolrzednych; zwraca true, gdy w promieniu maxM.
inline bool znajdzSlupek(JsonDocument& doc, const char* json, size_t len, const char* kod, double lat, double lon, double maxM, WynikSlupka& w) {
  w = WynikSlupka();
  if (deserializeJson(doc, json, len)) return false;
  JsonArrayConst st = doc["stops"].as<JsonArrayConst>();
  for (JsonVariantConst s : st) {
    const char* id = s[0].as<const char*>();
    const char* k = s[3].as<const char*>();
    JsonArrayConst xy = s[4].as<JsonArrayConst>();
    if (!id || !k || xy.size() < 2) continue;
    if (std::strcmp(k, kod) != 0) continue;
    double d = odlegloscM(lat, lon, xy[1].as<double>(), xy[0].as<double>());
    if (d < w.odlM) { w.odlM = d; w.id = id; }
  }
  doc.clear();
  return !w.id.empty() && w.odlM <= maxM;
}

// Parsuje tablice slupka. Zwraca liczbe odjazdow (>=0), -1 przy bledzie JSON, -2 gdy brak pola "departures".
// Pomija odwolane i takie, ktorych czas (prognoza) minal wiecej niz tolerancjaMs temu.
inline int parsujTablice(JsonDocument& doc, const char* json, size_t len, int64_t terazMs, int64_t tolerancjaMs, std::vector<Odjazd>& out) {
  out.clear();
  if (deserializeJson(doc, json, len)) return -1;
  if (!doc["departures"].is<JsonArrayConst>()) { doc.clear(); return -2; }
  for (JsonVariantConst d : doc["departures"].as<JsonArrayConst>()) {
    if (d["isCancelled"].as<bool>()) continue;
    JsonVariantConst r = d["trip"]["route"];
    const char* nazwa = r["name"].as<const char*>();
    if (!nazwa || !*nazwa) nazwa = r["id"].as<const char*>();
    if (!nazwa) continue;
    int64_t sched = d["scheduledDeparture"].as<int64_t>();
    if (sched <= 0) continue;
    bool zywo = d["isRealtime"].as<bool>();
    int64_t op = zywo ? d["delay"].as<int64_t>() : 0;
    Odjazd o;
    o.linia = nazwa;
    const char* h = d["trip"]["headsign"].as<const char*>();
    o.kierunek = oczyscTekst(h ? h : "");
    o.rozkladMs = sched;
    o.progMs = sched + op;
    o.naZywo = zywo;
    if (o.progMs < terazMs - tolerancjaMs) continue;
    out.push_back(o);
  }
  std::stable_sort(out.begin(), out.end(), [](const Odjazd& a, const Odjazd& b) { return a.progMs < b.progMs; });
  doc.clear();
  return (int)out.size();
}

// Tekst odjazdu: zawsze prognozowana godzina "HH:MM" (czas lokalny z tm). Dzieki temu obraz zastygly po zaniku
// zasilania nie udaje aktualnego odliczania. Zwraca true, gdy czas pochodzi z prognozy na zywo (ekran: pogrubienie).
inline bool tekstCzasu(const Odjazd& o, int64_t /*terazMs*/, const struct tm& lokalnyOdjazdu, char* buf, size_t n) {
  std::snprintf(buf, n, "%02d:%02d", lokalnyOdjazdu.tm_hour, lokalnyOdjazdu.tm_min);
  return o.naZywo;
}

}  // namespace tbl
