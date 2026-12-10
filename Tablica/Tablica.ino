/*
  Tablica - tablica odjazdow autobusow/tramwajow na zywo dla trzech dowolnych slupkow (konfiguracja w config.h)
  Sprzet: Elecrow CrowPanel ESP32 E-Paper 5,79" (272x792, ESP32-S3, 8 MB flash, 8 MB PSRAM OPI)

  Zrodlo danych: zbiorkom.live Open Data API (bez klucza), prognozy = rozklad + opoznienie z pozycji GPS.
    - slupki odnajdowane po wspolrzednych i kodzie (ID zmieniaja sie po przebudowie rozkladow),
    - jedno zapytanie na slupek co 60 s (w nocy co 120 s); przy bledach rosnaca przerwa (do 10 min),
      z uwzglednieniem naglowka Retry-After przy HTTP 429.
  Ekran: trzy kolumny (po jednej na slupek), po 4 najblizsze odjazdy:
    pogrubiona godzina - prognoza na zywo (rozklad + opoznienie z GPS), zwykla - sam rozklad (brak danych na zywo).
  Przy braku danych ekran pokazuje ostatnie odjazdy ze znacznikiem "! N min" (wiek danych); po 20 min - komunikat bledu.
  Slupki, miasto i strefa czasu: plik config.h (wzor: config.example.h; narzedzie narzedzia/znajdz_przystanki wypisze gotowe wpisy).
  Konfiguracja Wi-Fi: narzedzia/konfiguracja_wifi.bat (USB), zapis w pamieci panelu; haslo nigdy nie trafia do kodu ani do repozytorium.

  Przyciski: MENU - odswiez dane teraz, EXIT - pelne odswiezenie ekranu (kasuje poswiate).
  Polecenia na porcie szeregowym (115200): PING, STATUS, ODSWIEZ, SET SSID|PASS <base64>, SAVE, CLEAR.

  Srodowisko: esp32 by Espressif Systems 3.3.12, ESP32S3 Dev Module, Flash 8MB, PSRAM OPI, USB CDC On Boot: Disabled.
  Biblioteki: GxEPD2 1.6.9, Adafruit GFX 1.13.0, Adafruit BusIO 1.17.4, U8g2_for_Adafruit_GFX 1.8.0, ArduinoJson 7.4.3.
*/

#include <Arduino.h>
#include <SPI.h>
#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <GxEPD2_BW.h>
#include <U8g2_for_Adafruit_GFX.h>
#include <esp_heap_caps.h>
#include <mbedtls/base64.h>
#include <sys/time.h>
#include <stdarg.h>
#include <time.h>
#include <vector>
#include <string>
#include "tablica_dane.h"
#include "tablica_ekran.h"

// Konfiguracja uzytkownika (slupki, miasto, strefa czasu). Skopiuj config.example.h jako config.h i uzupelnij.
#if __has_include("config.h")
#include "config.h"
#else
#error "Brak pliku config.h w folderze szkicu: skopiuj config.example.h jako config.h i wpisz swoje slupki (patrz docs/DOSTOSOWANIE.md)."
#endif

static const char* WERSJA = "Tablica 1.3";

// ---------- Piny CrowPanel 5,79" ----------
constexpr int8_t PIN_EPD_POWER = 7;
constexpr int8_t PIN_EPD_SCK   = 12;
constexpr int8_t PIN_EPD_MOSI  = 11;
constexpr int8_t PIN_EPD_CS    = 45;
constexpr int8_t PIN_EPD_DC    = 46;
constexpr int8_t PIN_EPD_RST   = 47;
constexpr int8_t PIN_EPD_BUSY  = 48;
constexpr int8_t PIN_MENU      = 2;
constexpr int8_t PIN_EXIT      = 1;

GxEPD2_BW<GxEPD2_579_GDEY0579T93, GxEPD2_579_GDEY0579T93::HEIGHT>
    display(GxEPD2_579_GDEY0579T93(PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST, PIN_EPD_BUSY));
U8G2_FOR_ADAFRUIT_GFX fonts;

// ---------- Parametry ----------
#define API_BAZA "https://api.zbiorkom.live/api6-open/" ZB_MIASTO     // ZB_MIASTO z config.h
static const char* STREFA     = STREFA_CZASOWA;                         // z config.h
static const char* USER_AGENT = "tablica-odjazdow/1.3 (open-source e-paper departure board; 3 stops; 1 request per stop per 60 s)";
static const double MARGINES_BBOX_STOPNIE = 0.003;    // obszar szukania slupka wokol jego wspolrzednych (ok. 200-330 m)
static const double PROMIEN_SLUPKA_M = 80.0;          // slupek z API musi lezec tak blisko wspolrzednych z config.h
static const int LIMIT_ODJAZDOW = 16;                 // tyle odjazdow na slupek pobieramy
static const int WIERSZE_NA_KOLUMNE = 4;
static const uint32_t INTERWAL_MS = 60000;            // normalny odstep miedzy pobraniami
static const uint32_t INTERWAL_NOC_MS = 120000;       // 00:00-04:29
static const uint32_t INTERWAL_MAX_MS = 600000;       // sufit przerwy po bledach
static const uint32_t ODSWIEZ_ID_MS = 24UL * 3600UL * 1000UL;
static const uint32_t ID_PONOWIENIE_MS = 5UL * 60UL * 1000UL;   // minimalna przerwa miedzy kolejnymi probami szukania ID
static const uint32_t ZNACZNIK_PO_S = 300;            // po tylu s bez nowych danych: znacznik "! N min"
static const uint32_t PORZUC_PO_S = 1200;             // po tylu s: komunikat zamiast starych odjazdow
static const uint32_t RESTART_PO_MS = 30UL * 60UL * 1000UL;   // zadne udane pobranie przez 30 min -> restart
static const int64_t TOLERANCJA_MS = 30000;           // odjazd sprzed < 30 s jeszcze pokazujemy
static const uint8_t PELNE_CO = 10;                   // co ktore odswiezenie ekranu jest pelne
static const uint32_t MIN_ODSTEP_EKRANU_MS = 20000;

// ---------- Pamiec JSON w PSRAM ----------
struct PsramAllocator : ArduinoJson::Allocator {
  void* allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
  void deallocate(void* p) override { heap_caps_free(p); }
  void* reallocate(void* p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
};
static PsramAllocator psramAlloc;
static JsonDocument doc(&psramAlloc);

// ---------- Konfiguracja ----------
Preferences prefs;
String cfgSsid, cfgPass;
size_t cfgTokenDl = 0;                                // token API miasta - zapisany, ale nieuzywany
bool konfiguracjaOk = false;
String noweSsid, nowePass, nowyToken;
bool maSsid = false, maPass = false, maToken = false;

// ---------- Slupki ----------
struct Slupek {
  const char* nazwa;
  const char* kod;
  double lat, lon;
  const char* idAwaryjne;                             // opcjonalne ID z config.h - uzywane, gdy wyszukiwanie po wspolrzednych sie nie uda
  String id;
  std::vector<tbl::Odjazd> dep;
  bool maDane = false;
  uint32_t okMs = 0;                                  // millis() ostatniego udanego pobrania
  int ostatniKod = 0;                                 // ostatni kod HTTP (<=0: blad polaczenia)
  String blad;
};
static Slupek S[3] = {
  {SLUPKI_DEF[0].nazwa, SLUPKI_DEF[0].kod, SLUPKI_DEF[0].lat, SLUPKI_DEF[0].lon, SLUPKI_DEF[0].idAwaryjne},
  {SLUPKI_DEF[1].nazwa, SLUPKI_DEF[1].kod, SLUPKI_DEF[1].lat, SLUPKI_DEF[1].lon, SLUPKI_DEF[1].idAwaryjne},
  {SLUPKI_DEF[2].nazwa, SLUPKI_DEF[2].kod, SLUPKI_DEF[2].lat, SLUPKI_DEF[2].lon, SLUPKI_DEF[2].idAwaryjne},
};

// ---------- Stan ----------
volatile int powodRozlaczenia = 0;
bool czasOk = false, wymusCykl = false, pierwszyCykl = true, idRozwiazane = false, nalezyRozwiazacId = true;
bool bladSieciWCyklu = false, byloUdane = false;
int nrCyklu = 0;
uint32_t ostatniCykl = 0, ostatniSukces = 0, ostatnieRozwiazanieId = 0, interwalBiezacyMs = INTERWAL_MS, czekajDoMs = 0;
int odswiezenEkranu = 0;                              // 0 = nastepne pelne; -1 = zadano pelne
uint32_t ostatniaZmianaEkranu = 0, ostatniPodpis = 0;
bool narysowano = false;
bool tablicaNarysowana = false;                       // czy od startu narysowano juz tablice (a nie tylko ekran startowy)
String komunikatStartowy;

// ---------- Pomocnicze ----------
uint32_t ramWolny() { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL); }
uint32_t ramMin()   { return heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL); }

void logPamiec(const char* gdzie) {
  Serial.printf("[pamiec] %s: RAM wolne %u KB (min %u KB), PSRAM wolne %u KB\n", gdzie, (unsigned)(ramWolny() / 1024),
                (unsigned)(ramMin() / 1024), (unsigned)(ESP.getFreePsram() / 1024));
}

int64_t terazMs() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return (int64_t)tv.tv_sec * 1000LL + tv.tv_usec / 1000;
}

bool zBase64(const char* in, String& out) {
  size_t inLen = strlen(in), olen = 0;
  size_t cap = (inLen / 4) * 3 + 4;
  std::vector<uint8_t> buf(cap + 1, 0);
  int r = mbedtls_base64_decode(buf.data(), cap, &olen, (const uint8_t*)in, inLen);
  bool ok = (r == 0) && (strlen((const char*)buf.data()) == olen);
  if (ok) out = String((const char*)buf.data());
  std::fill(buf.begin(), buf.end(), 0);
  return ok;
}

// ---------- Konfiguracja w NVS ----------
bool wczytajKonfiguracje() {
  prefs.begin("tablica", true);
  cfgSsid = prefs.getString("ssid", "");
  cfgPass = prefs.getString("pass", "");
  cfgTokenDl = prefs.getString("token", "").length();
  prefs.end();
  return cfgSsid.length() > 0;
}

void wypiszStatus() {
  Serial.printf("OK STATUS %s konfiguracja=%d siec=\"%s\" haslo=%s wifi=%d czas=%d cykl=%d interwal=%us\n", WERSJA,
                konfiguracjaOk ? 1 : 0, cfgSsid.c_str(), cfgPass.length() ? "ustawione" : "puste", (int)WiFi.status(),
                czasOk ? 1 : 0, nrCyklu, (unsigned)(interwalBiezacyMs / 1000));
  for (int i = 0; i < 3; i++) {
    uint32_t wiek = S[i].maDane ? (millis() - S[i].okMs) / 1000 : 0;
    Serial.printf("   [%s] id=%s dane=%d odjazdow=%u wiek=%us ostatni_kod=%d %s\n", S[i].nazwa, S[i].id.c_str(), S[i].maDane ? 1 : 0,
                  (unsigned)S[i].dep.size(), (unsigned)wiek, S[i].ostatniKod, S[i].blad.c_str());
  }
}

void wykonajPolecenie(const char* l) {
  if (l[0] == 0) return;
  if (strcmp(l, "PING") == 0) {
    Serial.printf("OK PING %s cfg=%d\n", WERSJA, konfiguracjaOk ? 1 : 0);
    return;
  }
  if (strncmp(l, "SET ", 4) == 0) {
    const char* p = l + 4;
    const char* sp = strchr(p, ' ');
    if (!sp) { Serial.println("ERR SET format"); return; }
    String nazwa;
    for (const char* q = p; q < sp; q++) nazwa += *q;
    String val;
    if (!zBase64(sp + 1, val)) { Serial.printf("ERR SET %s base64\n", nazwa.c_str()); return; }
    if (nazwa == "SSID")       { noweSsid = val;  maSsid = true; }
    else if (nazwa == "PASS")  { nowePass = val;  maPass = true; }
    else if (nazwa == "TOKEN") { nowyToken = val; maToken = true; }
    else { Serial.println("ERR SET nieznane pole"); return; }
    if (nazwa == "PASS") Serial.printf("OK SET PASS %s\n", val.length() ? "ustawione" : "puste");
    else Serial.printf("OK SET %s dlugosc=%u\n", nazwa.c_str(), (unsigned)val.length());
    return;
  }
  if (strcmp(l, "SAVE") == 0) {
    if (!maSsid) { Serial.println("ERR SAVE brak SSID"); return; }
    prefs.begin("tablica", false);
    prefs.putString("ssid", noweSsid);
    prefs.putString("pass", maPass ? nowePass : String(""));
    if (maToken) prefs.putString("token", nowyToken);
    prefs.end();
    Serial.println("OK SAVE - zapisano, restart panelu");
    Serial.flush();
    delay(300);
    ESP.restart();
    return;
  }
  if (strcmp(l, "STATUS") == 0) { wypiszStatus(); return; }
  if (strcmp(l, "ODSWIEZ") == 0 || strcmp(l, "TEST") == 0) { wymusCykl = true; Serial.println("OK ODSWIEZ"); return; }
  if (strcmp(l, "CLEAR") == 0) {
    prefs.begin("tablica", false);
    prefs.clear();
    prefs.end();
    Serial.println("OK CLEAR - konfiguracja usunieta, restart");
    Serial.flush();
    delay(300);
    ESP.restart();
    return;
  }
  Serial.println("ERR nieznane polecenie");
}

void obsluzSerial() {
  static char buf[800];
  static size_t n = 0;
  static bool odrzucaj = false;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      if (!odrzucaj) { buf[n] = 0; wykonajPolecenie(buf); }
      n = 0;
      odrzucaj = false;
      continue;
    }
    if (odrzucaj) continue;
    if (n < sizeof(buf) - 1) buf[n++] = c;
    else { odrzucaj = true; n = 0; Serial.println("ERR linia za dluga"); }
  }
}

void obsluzPrzyciski() {
  static bool menuByl = false, exitByl = false;
  static uint32_t t = 0;
  if (millis() - t < 40) return;
  t = millis();
  bool menu = digitalRead(PIN_MENU) == LOW, ex = digitalRead(PIN_EXIT) == LOW;
  if (menu && !menuByl) { Serial.println("[przycisk] MENU - odswiezenie danych"); wymusCykl = true; }
  if (ex && !exitByl) { Serial.println("[przycisk] EXIT - pelne odswiezenie ekranu"); odswiezenEkranu = -1; }
  menuByl = menu;
  exitByl = ex;
}

// ---------- Wi-Fi i czas ----------
void zdarzenieWiFi(WiFiEvent_t e, WiFiEventInfo_t info) {
  if (e == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) powodRozlaczenia = info.wifi_sta_disconnected.reason;
}

const char* opisPowodu(int r) {
  switch (r) {
    case 201: case 210: case 211: return "nie widac sieci - sprawdz nazwe; panel dziala tylko w 2,4 GHz";
    case 2: case 15: case 202: case 204: return "odrzucone haslo lub uwierzytelnienie";
    case 212: return "zbyt slaby sygnal";
    default: return "";
  }
}

bool polaczWiFi(uint32_t limitMs) {
  powodRozlaczenia = 0;
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("tablica-odjazdow");
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  if (cfgPass.length()) WiFi.begin(cfgSsid.c_str(), cfgPass.c_str());
  else WiFi.begin(cfgSsid.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < limitMs) { obsluzSerial(); delay(100); }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("[wifi] polaczono z \"%s\" w %u ms, sygnal %d dBm, kanal %d, IP %s\n", cfgSsid.c_str(),
                  (unsigned)(millis() - t0), (int)WiFi.RSSI(), (int)WiFi.channel(), WiFi.localIP().toString().c_str());
    return true;
  }
  Serial.printf("[wifi] BLAD: brak polaczenia po %u ms, status %d, powod %d %s\n", (unsigned)(millis() - t0), (int)WiFi.status(),
                powodRozlaczenia, opisPowodu(powodRozlaczenia));
  WiFi.disconnect(true);
  return false;
}

bool synchronizujCzas(uint32_t limitMs) {
  configTzTime(STREFA, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
  uint32_t t0 = millis();
  while (time(nullptr) < 1700000000 && millis() - t0 < limitMs) { obsluzSerial(); delay(100); }
  bool ok = time(nullptr) >= 1700000000;
  if (ok) {
    time_t t = time(nullptr);
    struct tm lt;
    localtime_r(&t, &lt);
    Serial.printf("[ntp] czas zsynchronizowany w %u ms: %04d-%02d-%02d %02d:%02d:%02d\n", (unsigned)(millis() - t0),
                  lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec);
  } else {
    Serial.println("[ntp] BLAD: brak synchronizacji czasu");
  }
  return ok;
}

// ---------- HTTPS GET ----------
struct Odpowiedz {
  int kod = 0;                 // HTTP lub <=0 (blad polaczenia)
  int retryAfterS = 0;
  size_t dlugosc = 0;
  uint32_t ms = 0;
  char* tresc = nullptr;
  String bladTls;
};

void zwolnij(Odpowiedz& o) {
  if (o.tresc) { heap_caps_free(o.tresc); o.tresc = nullptr; }
}

// Odbiornik odpowiedzi HTTP: zapisuje do bufora w PSRAM (HTTPClient sam dekoduje Content-Length i kodowanie "chunked").
class BuforPsram : public Stream {
 public:
  explicit BuforPsram(size_t limit) : limit_(limit) {}
  ~BuforPsram() { if (buf_) heap_caps_free(buf_); }
  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* d, size_t n) override {
    if (n == 0) return 0;
    if (len_ + n + 1 > poj_) {
      size_t nowa = poj_ ? poj_ : 16 * 1024;
      while (len_ + n + 1 > nowa) nowa *= 2;
      if (nowa > limit_ + 1) { przepelnienie_ = true; return 0; }
      char* nb = (char*)heap_caps_realloc(buf_, nowa, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      if (!nb) { brakPamieci_ = true; return 0; }
      buf_ = nb;
      poj_ = nowa;
    }
    memcpy(buf_ + len_, d, n);
    len_ += n;
    buf_[len_] = 0;
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  // Oddaje wlasnosc bufora (nullptr, gdy nic nie zapisano).
  char* oddaj(size_t& dlugosc) {
    dlugosc = len_;
    char* r = buf_;
    buf_ = nullptr;
    len_ = poj_ = 0;
    return r;
  }
  bool przepelnienie() const { return przepelnienie_; }
  bool brakPamieci() const { return brakPamieci_; }
 private:
  char* buf_ = nullptr;
  size_t len_ = 0, poj_ = 0, limit_;
  bool przepelnienie_ = false, brakPamieci_ = false;
};

Odpowiedz pobierz(const String& url, size_t maxBajtow) {
  Odpowiedz o;
  uint32_t t0 = millis();
  NetworkClientSecure klient;
  klient.useBuiltinCACertBundle();
  klient.setHandshakeTimeout(15);
  HTTPClient http;
  http.setReuse(false);
  http.setConnectTimeout(10000);
  http.setTimeout(15000);
  static const char* naglowki[] = {"Retry-After"};
  http.collectHeaders(naglowki, 1);
  if (!http.begin(klient, url)) {
    o.kod = -100;
    o.ms = millis() - t0;
    return o;
  }
  http.setUserAgent(USER_AGENT);
  http.addHeader("Accept", "application/json");
  o.kod = http.GET();
  if (o.kod > 0) {
    if (http.hasHeader("Retry-After")) o.retryAfterS = http.header("Retry-After").toInt();
    BuforPsram bufor(maxBajtow);
    int r = http.writeToStream(&bufor);
    o.tresc = bufor.oddaj(o.dlugosc);
    if (r < 0 || bufor.przepelnienie() || bufor.brakPamieci()) {
      if (o.kod == 200) o.kod = bufor.przepelnienie() ? -101 : (bufor.brakPamieci() ? -103 : -102);
    }
  } else {
    char e[120] = {0};
    klient.lastError(e, sizeof(e) - 1);
    o.bladTls = e;
  }
  http.end();
  o.ms = millis() - t0;
  Serial.printf("[api] GET %s -> %d, %u B, %u ms", url.c_str() + strlen(API_BAZA), o.kod, (unsigned)o.dlugosc, (unsigned)o.ms);
  if (o.retryAfterS > 0) Serial.printf(", Retry-After %d s", o.retryAfterS);
  if (o.kod <= 0) Serial.printf(", blad: %s; TLS: %s", HTTPClient::errorToString(o.kod).c_str(), o.bladTls.c_str());
  Serial.println();
  return o;
}

String opisBledu(int kod) {
  switch (kod) {
    case -101: return "odpowiedź za duża";
    case -102: return "przerwany transfer";
    case -103: return "brak pamięci";
    default: break;
  }
  if (kod > 0) return String("HTTP ") + kod;
  return "błąd połączenia";
}

// ---------- Dane ----------
bool rozwiazIdSlupkow() {
  bool wszystkie = true;
  for (int i = 0; i < 3; i++) {
    char url[220];
    snprintf(url, sizeof(url), "%s/stops?bbox=%.5f,%.5f,%.5f,%.5f", API_BAZA, S[i].lon - MARGINES_BBOX_STOPNIE, S[i].lat - MARGINES_BBOX_STOPNIE,
             S[i].lon + MARGINES_BBOX_STOPNIE, S[i].lat + MARGINES_BBOX_STOPNIE);
    Odpowiedz o = pobierz(url, 256 * 1024);
    bool znaleziono = false;
    if (o.kod == 200 && o.tresc) {
      tbl::WynikSlupka w;
      if (tbl::znajdzSlupek(doc, o.tresc, o.dlugosc, S[i].kod, S[i].lat, S[i].lon, PROMIEN_SLUPKA_M, w)) {
        if (S[i].id != w.id.c_str()) Serial.printf("[dane] %s: id %s (zmiana: bylo \"%s\")\n", S[i].nazwa, w.id.c_str(), S[i].id.c_str());
        S[i].id = w.id.c_str();
        znaleziono = true;
      } else {
        Serial.printf("[dane] BLAD: nie znaleziono slupka %s (kod %s) w promieniu %.0f m; najblizszy o tym kodzie: %.0f m. Sprawdz wspolrzedne i kod w config.h\n",
                      S[i].nazwa, S[i].kod, PROMIEN_SLUPKA_M, w.odlM);
      }
    }
    zwolnij(o);
    if (!znaleziono) wszystkie = false;
    if (i < 2) delay(300);
  }
  // awaryjnie: ID wpisane w config.h (jesli jest), gdy wyszukiwanie sie nie udalo
  for (int i = 0; i < 3; i++)
    if (S[i].id.length() == 0 && S[i].idAwaryjne && *S[i].idAwaryjne) S[i].id = S[i].idAwaryjne;
  return wszystkie;
}

// Zwraca: 1 = udane, 0 = blad tego slupka, -1 = limit/awaria (przerwij cykl)
int pobierzSlupek(int i) {
  Slupek& s = S[i];
  if (s.id.length() == 0) {                                           // slupka nie znaleziono: nie odpytujemy API na slepo
    s.blad = "nie znaleziono słupka";
    s.ostatniKod = 0;
    return 0;
  }
  String url = String(API_BAZA) + "/stops/" + s.id + "?limit=" + LIMIT_ODJAZDOW;
  Odpowiedz o = pobierz(url, 256 * 1024);
  s.ostatniKod = o.kod;
  int wynik = 0;
  if (o.kod == 200 && o.tresc) {
    std::vector<tbl::Odjazd> v;
    int n = tbl::parsujTablice(doc, o.tresc, o.dlugosc, terazMs(), TOLERANCJA_MS, v);
    if (n >= 0) {
      s.dep.swap(v);
      s.maDane = true;
      s.okMs = millis();
      s.blad = "";
      wynik = 1;
      int zywych = 0;
      for (auto& d : s.dep) if (d.naZywo) zywych++;
      Serial.printf("[dane] %s: %d odjazdow (%d na zywo)\n", s.nazwa, n, zywych);
    } else {
      s.blad = (n == -1) ? "błąd JSON" : "zła odpowiedź";
      Serial.printf("[dane] BLAD %s: %s\n", s.nazwa, n == -1 ? "nieczytelny JSON" : "brak pola departures");
    }
  } else {
    s.blad = opisBledu(o.kod);
    if (o.kod == 404) nalezyRozwiazacId = true;                       // ID zniklo po przebudowie rozkladow
    if (o.kod == 429 || o.kod == 503 || o.kod == 502 || o.kod == 504) {
      uint32_t zadane = o.retryAfterS > 0 ? (uint32_t)min(o.retryAfterS, 900) * 1000UL : 0;
      czekajDoMs = max(czekajDoMs, zadane);
      wynik = -1;
    }
  }
  zwolnij(o);
  return wynik;
}

uint32_t interwalZGodziny() {
  time_t t = time(nullptr);
  struct tm lt;
  localtime_r(&t, &lt);
  bool noc = (lt.tm_hour < 4) || (lt.tm_hour == 4 && lt.tm_min < 30);
  return noc ? INTERWAL_NOC_MS : INTERWAL_MS;
}

void cykl() {
  nrCyklu++;
  Serial.printf("[cykl] nr %d, od startu %lu s\n", nrCyklu, (unsigned long)(millis() / 1000));
  czekajDoMs = 0;
  bool siec = true;
  if (WiFi.status() != WL_CONNECTED) siec = polaczWiFi(20000);
  if (siec && !czasOk) czasOk = synchronizujCzas(15000);
  int udane = 0, bledy = 0;
  if (!siec || !czasOk) {
    for (int i = 0; i < 3; i++) { S[i].blad = !siec ? "brak Wi-Fi" : "brak zegara"; S[i].ostatniKod = 0; }
    bledy = 3;
  } else {
    uint32_t odOstatniejProby = millis() - ostatnieRozwiazanieId;
    bool pierwszaProba = (ostatnieRozwiazanieId == 0);
    // ponowne szukanie po niepowodzeniu (np. zle wspolrzedne w config.h) najwyzej co 5 min, zeby nie obciazac API
    if (pierwszaProba || (nalezyRozwiazacId && odOstatniejProby > ID_PONOWIENIE_MS) || odOstatniejProby > ODSWIEZ_ID_MS) {
      idRozwiazane = rozwiazIdSlupkow();
      ostatnieRozwiazanieId = millis() ? millis() : 1;
      nalezyRozwiazacId = !idRozwiazane;
    }
    for (int i = 0; i < 3; i++) {
      int w = pobierzSlupek(i);
      if (w == 1) udane++;
      else bledy++;
      if (w < 0) { bledy += 2 - i; break; }
      if (i < 2) delay(300);
    }
  }
  if (udane > 0) { ostatniSukces = millis(); byloUdane = true; }
  // przerwa do nastepnego cyklu: normalna po udanym, rosnaca po bledach
  uint32_t bazowy = interwalZGodziny();
  if (udane == 3) interwalBiezacyMs = bazowy;
  else if (udane == 0) interwalBiezacyMs = min(max(interwalBiezacyMs, bazowy) * 2, INTERWAL_MAX_MS);
  else interwalBiezacyMs = bazowy;
  if (!siec || !czasOk) interwalBiezacyMs = 30000;     // brak Wi-Fi / zegara: probuj co 30 s
  if (czekajDoMs > interwalBiezacyMs) interwalBiezacyMs = czekajDoMs;
  Serial.printf("[cykl] udane %d, bledy %d, nastepny za %u s\n", udane, bledy, (unsigned)(interwalBiezacyMs / 1000));
  logPamiec("po cyklu");
}

// ---------- Widok ----------
std::string napis(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
std::string napis(const char* fmt, ...) {
  char b[96];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof(b), fmt, ap);
  va_end(ap);
  return b;
}

Widok zbudujWidok() {
  Widok w;
  int64_t teraz = terazMs();
  bool zegarOk = czasOk && time(nullptr) > 1700000000;
  if (zegarOk) {
    time_t t = time(nullptr);
    struct tm lt;
    localtime_r(&t, &lt);
    w.zegar = napis("%02d:%02d", lt.tm_hour, lt.tm_min);
  } else {
    w.zegar = "--:--";
  }
  for (int i = 0; i < 3; i++) {
    Slupek& s = S[i];
    Kolumna& k = w.k[i];
    uint32_t wiek = s.maDane ? (millis() - s.okMs) / 1000 : 0;
    if (!s.maDane || wiek > PORZUC_PO_S || !zegarOk) {
      k.komunikat1 = zegarOk ? "Brak danych" : "Brak zegara";
      k.komunikat2 = s.blad.length() ? s.blad.c_str() : (WiFi.status() == WL_CONNECTED ? "łączenie..." : "brak Wi-Fi");
      if (s.maDane && wiek > PORZUC_PO_S) k.komunikat2 = napis("ostatnie dane sprzed %u min", (unsigned)(wiek / 60));
      continue;
    }
    if (wiek > ZNACZNIK_PO_S) k.marker = napis("! %u min", (unsigned)(wiek / 60));
    for (const tbl::Odjazd& d : s.dep) {
      if (d.progMs < teraz - TOLERANCJA_MS) continue;
      if ((int)k.wiersze.size() >= WIERSZE_NA_KOLUMNE) break;
      time_t t = (time_t)(d.progMs / 1000);
      struct tm lt;
      localtime_r(&t, &lt);
      char b[16];
      Wiersz r;
      r.zywo = tbl::tekstCzasu(d, teraz, lt, b, sizeof(b));
      r.linia = d.linia;
      r.czas = b;
      r.kierunek = d.kierunek;
      k.wiersze.push_back(r);
    }
    if (k.wiersze.empty()) { k.komunikat1 = "Brak odjazdów"; k.komunikat2 = "w najbliższym czasie"; }
  }
  return w;
}

uint32_t fnv(uint32_t h, const std::string& s) {
  for (unsigned char c : s) { h ^= c; h *= 16777619u; }
  h ^= 0xFF; h *= 16777619u;
  return h;
}

uint32_t podpisWidoku(const Widok& w) {
  uint32_t h = 2166136261u;
  h = fnv(h, w.zegar);
  for (int i = 0; i < 3; i++) {
    h = fnv(h, w.k[i].marker);
    h = fnv(h, w.k[i].komunikat1);
    h = fnv(h, w.k[i].komunikat2);
    for (const Wiersz& r : w.k[i].wiersze) { h = fnv(h, r.linia); h = fnv(h, r.czas); h = fnv(h, r.kierunek); h = fnv(h, r.zywo ? "1" : "0"); }
  }
  return h;
}

// ---------- Ekran ----------
void rysujWidok(const Widok& w) {
  const char* nazwy[3] = {S[0].nazwa, S[1].nazwa, S[2].nazwa};
  ekran::rysujWidok(display, fonts, w, nazwy);
}

void rysujKomunikat(const char* naglowek, const char* linia1, const char* linia2) {
  ekran::rysujKomunikat(display, fonts, naglowek, linia1, linia2, WERSJA);
}

template <typename F>
void odswiezEkran(F rysuj) {
  bool pelne = (odswiezenEkranu <= 0) || (odswiezenEkranu % PELNE_CO == 0);
  uint32_t t0 = millis();
  if (pelne) display.setFullWindow();
  else display.setPartialWindow(0, 0, display.width(), display.height());
  display.firstPage();
  do { rysuj(); } while (display.nextPage());
  display.powerOff();
  Serial.printf("[ekran] %s odswiezenie: %u ms\n", pelne ? "pelne" : "czesciowe", (unsigned)(millis() - t0));
  odswiezenEkranu = (odswiezenEkranu < 0 ? 0 : odswiezenEkranu) + 1;
  ostatniaZmianaEkranu = millis();
  narysowano = true;
}

// Rysuje tablice, gdy zmienila sie tresc (albo wymuszono pelne odswiezenie).
void aktualizujEkran(bool wymus) {
  Widok w = zbudujWidok();
  uint32_t p = podpisWidoku(w);
  // pierwsze narysowanie tablicy po ekranie startowym: pelne odswiezenie, zeby napisy startowe nie zostaly jako poswiata
  if (!tablicaNarysowana) odswiezenEkranu = -1;
  bool pelneZadane = (odswiezenEkranu == -1);
  if (!wymus && !pelneZadane && narysowano && p == ostatniPodpis) return;
  if (!wymus && !pelneZadane && narysowano && millis() - ostatniaZmianaEkranu < MIN_ODSTEP_EKRANU_MS) return;
  odswiezEkran([&]() { rysujWidok(w); });
  tablicaNarysowana = true;
  ostatniPodpis = p;
}

// ---------- Start i petla ----------
void setup() {
  Serial.setRxBufferSize(2048);
  Serial.begin(115200);
  delay(200);
  Serial.printf("\n[start] %s, %s rev %u, PSRAM %u B, flash %u B\n", WERSJA, ESP.getChipModel(), (unsigned)ESP.getChipRevision(),
                (unsigned)ESP.getPsramSize(), (unsigned)ESP.getFlashChipSize());
  pinMode(PIN_MENU, INPUT_PULLUP);
  pinMode(PIN_EXIT, INPUT_PULLUP);

  pinMode(PIN_EPD_POWER, OUTPUT);
  digitalWrite(PIN_EPD_POWER, HIGH);
  delay(50);
  SPI.begin(PIN_EPD_SCK, -1, PIN_EPD_MOSI, -1);
  display.init(0, true, 10, false);
  display.setRotation(0);
  fonts.begin(display);
  fonts.setFontMode(1);
  fonts.setFontDirection(0);

  WiFi.onEvent(zdarzenieWiFi);
  for (int i = 0; i < 3; i++) S[i].id = "";
  konfiguracjaOk = wczytajKonfiguracje();
  Serial.printf("[cfg] konfiguracja: %s (siec \"%s\", haslo %s)\n", konfiguracjaOk ? "jest" : "BRAK", cfgSsid.c_str(),
                cfgPass.length() ? "ustawione" : "puste");
  logPamiec("start");
  if (!konfiguracjaOk) {
    odswiezEkran([&]() { rysujKomunikat("Brak konfiguracji Wi-Fi", "Podłącz panel kablem USB do komputera", "i uruchom narzedzia\\konfiguracja_wifi.bat"); });
  } else {
    String l2 = String("sieć \"") + cfgSsid + "\"";
    odswiezEkran([&]() { rysujKomunikat("Tablica odjazdów", "Łączenie z Wi-Fi...", l2.c_str()); });
  }
}

void loop() {
  static uint32_t ostatniaKontrola = 0;
  obsluzSerial();
  obsluzPrzyciski();
  if (konfiguracjaOk) {
    bool czas = pierwszyCykl || wymusCykl || (millis() - ostatniCykl >= interwalBiezacyMs);
    if (czas) {
      pierwszyCykl = false;
      wymusCykl = false;
      cykl();
      ostatniCykl = millis();
      aktualizujEkran(false);
      ostatniaKontrola = millis();
    } else if (millis() - ostatniaKontrola >= 1000) {
      ostatniaKontrola = millis();
      aktualizujEkran(false);   // odliczanie minut idzie dalej takze wtedy, gdy dane sie nie odswiezaja
    }
    // zabezpieczenie: Wi-Fi jest, a od 30 min nie ma ani jednego udanego pobrania -> restart (naprawia zawieszone TLS/gniazda)
    if (WiFi.status() == WL_CONNECTED && millis() > RESTART_PO_MS && millis() - (byloUdane ? ostatniSukces : 0) > RESTART_PO_MS) {
      Serial.println("[cykl] 30 min bez udanego pobrania przy dzialajacym Wi-Fi - restart");
      Serial.flush();
      delay(200);
      ESP.restart();
    }
  } else if (odswiezenEkranu == -1) {
    odswiezEkran([&]() { rysujKomunikat("Brak konfiguracji Wi-Fi", "Podłącz panel kablem USB do komputera", "i uruchom narzedzia\\konfiguracja_wifi.bat"); });
  }
  delay(100);
}
