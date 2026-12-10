// Test jednostkowy tablica_dane.h na wymyslonych danych (g++ -std=c++17 -I<ArduinoJson>/src). Bez sprzetu.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../Tablica/tablica_dane.h"

static const char* STOPS =
  "{\"stops\":[[\"a-1\",\"c\",\"Przystanek A 01\",\"01\",[19.0000,50.0000],[3],0,\"\",[],[]],"
  "[\"a-2\",\"c\",\"Przystanek A 02\",\"02\",[19.0001,50.0001],[3],0,\"\",[],[]],"
  "[\"far-1\",\"c\",\"Daleki 01\",\"01\",[19.0100,50.0100],[3],0,\"\",[],[]]]}";

static const char* DEP =
  "{\"departures\":["
  "{\"trip\":{\"route\":{\"id\":\"r1\",\"name\":\"175\"},\"headsign\":\"Centrum \xE2\x80\x93 \xE2\x80\x9ETest\xE2\x80\x9D\"},\"scheduledDeparture\":1000000,\"delay\":120000,\"isRealtime\":true,\"isCancelled\":false},"
  "{\"trip\":{\"route\":{\"id\":\"r2\",\"name\":\"N1\"},\"headsign\":\"Dworzec\"},\"scheduledDeparture\":1060000,\"delay\":999000,\"isRealtime\":false,\"isCancelled\":false},"
  "{\"trip\":{\"route\":{\"id\":\"r3\",\"name\":\"9\"},\"headsign\":\"Anulowany\"},\"scheduledDeparture\":1030000,\"delay\":0,\"isRealtime\":true,\"isCancelled\":true},"
  "{\"trip\":{\"route\":{\"id\":\"r4\",\"name\":\"4\"},\"headsign\":\"Stary\"},\"scheduledDeparture\":100000,\"delay\":0,\"isRealtime\":true,\"isCancelled\":false}"
  "]}";

int main() {
  JsonDocument doc;
  tbl::WynikSlupka w;
  assert(tbl::znajdzSlupek(doc, STOPS, strlen(STOPS), "02", 50.0001, 19.0001, 80.0, w));
  assert(w.id == "a-2" && w.odlM < 1.0);
  assert(tbl::znajdzSlupek(doc, STOPS, strlen(STOPS), "01", 50.0000, 19.0000, 80.0, w) && w.id == "a-1");
  // kod istnieje, ale za daleko od podanych wspolrzednych (np. zle wspolrzedne w config.h)
  assert(!tbl::znajdzSlupek(doc, STOPS, strlen(STOPS), "01", 50.0500, 19.0500, 80.0, w));
  // nieistniejacy kod
  assert(!tbl::znajdzSlupek(doc, STOPS, strlen(STOPS), "99", 50.0, 19.0, 80.0, w));
  // uszkodzony JSON nie wywraca programu
  assert(!tbl::znajdzSlupek(doc, "{bad", 4, "01", 50.0, 19.0, 80.0, w));

  std::vector<tbl::Odjazd> v;
  int n = tbl::parsujTablice(doc, DEP, strlen(DEP), 990000, 60000, v);
  assert(n == 2);                                   // anulowany i stary odfiltrowani
  // sortowanie po czasie prognozowanym: N1 (rozklad 1060000) przed 175 (1000000 + 120000 = 1120000)
  assert(v[0].linia == "N1" && !v[0].naZywo && v[0].progMs == 1060000);   // opoznienie ignorowane bez isRealtime
  assert(v[1].linia == "175" && v[1].naZywo && v[1].progMs == 1120000);
  assert(v[1].kierunek == "Centrum - \"Test\"");    // oczyszczenie znakow typograficznych
  assert(tbl::parsujTablice(doc, "{}", 2, 0, 0, v) == -2);
  assert(tbl::parsujTablice(doc, "nie json", 8, 0, 0, v) == -1);
  printf("OK: wszystkie testy przeszly\n");
  return 0;
}
