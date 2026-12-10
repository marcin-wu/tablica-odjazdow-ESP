/*
  config.example.h - WZOR konfiguracji. Skopiuj ten plik jako config.h (w tym samym folderze co Tablica.ino)
  i wpisz swoje trzy slupki. Plik config.h jest w .gitignore i nie trafia do repozytorium.
  Template configuration. Copy this file to config.h (next to Tablica.ino) and enter your three stops.
  config.h is git-ignored.

  Wartosci ponizej to WYMYSLONE PRZYKLADY (nie istniejace slupki) - zamien je na swoje.
  Gotowe wpisy wygeneruje narzedzie narzedzia/znajdz_przystanki.ps1 (opis: docs/DOSTOSOWANIE.md).
  The values below are an EXAMPLE only - replace them with yours.
*/
#pragma once

// Miasto w API zbiorkom.live (czesc adresu), np. "warsaw", "krakow", "wroclaw", "gdansk".
// Lista dostepnych miast: patrz docs/DOSTOSOWANIE.md.
#define ZB_MIASTO "krakow"

// Strefa czasowa w formacie POSIX TZ. Polska: "CET-1CEST,M3.5.0,M10.5.0/3".
#define STREFA_CZASOWA "CET-1CEST,M3.5.0,M10.5.0/3"

struct SlupekDef {
  const char* nazwa;        // tekst w pasku nad kolumna (ok. 20 znakow zmiesci sie w kolumnie)
  const char* kod;          // kod slupka z API / z tabliczki na slupku, np. "01", "02"
  double lat, lon;          // wspolrzedne slupka (stopnie dziesietne, kropka jako separator)
  const char* idAwaryjne;   // opcjonalne: id slupka z API; "" = tylko wyszukiwanie po wspolrzednych
};

// Dokladnie trzy slupki: kolumny od lewej do prawej.
static const SlupekDef SLUPKI_DEF[3] = {
  {"Przystanek A 01", "01", 50.000000, 19.000000, ""},
  {"Przystanek A 02", "02", 50.000100, 19.000100, ""},
  {"Przystanek B 01", "01", 50.001000, 19.001000, ""},
};
