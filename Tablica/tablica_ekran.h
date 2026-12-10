// tablica_ekran.h - uklad ekranu tablicy (272x792): trzy kolumny po 264 px, po 4 odjazdy.
// Szablony przyjmuja wyswietlacz (GxEPD2 albo atrapa na komputerze) i czcionki (U8g2_for_Adafruit_GFX),
// dzieki czemu ten sam kod rysuje na panelu i w podgladzie na komputerze.
#pragma once
#include <string>
#include <vector>

struct Wiersz {
  std::string linia, czas, kierunek;
  bool zywo = false;          // true = odliczanie z prognozy na zywo, false = czas z rozkladu
};
struct Kolumna {
  std::string marker, komunikat1, komunikat2;
  std::vector<Wiersz> wiersze;
};
struct Widok {
  Kolumna k[3];
  std::string zegar;
};

namespace ekran {

constexpr int16_t KOL_SZER = 264;
constexpr int16_t PASEK_WYS = 24;
constexpr int16_t WIERSZ_WYS = 60;
constexpr int16_t WIERSZE_Y0 = 27;
constexpr int16_t NAZWA_Y = 17;

template <class F> int16_t szerokosc(F& fonts, const std::string& s) { return fonts.getUTF8Width(s.c_str()); }
template <class F> void tekstPrawo(F& fonts, int16_t xPrawo, int16_t y, const std::string& s) { fonts.drawUTF8(xPrawo - szerokosc(fonts, s), y, s.c_str()); }
template <class F> void tekstSrodek(F& fonts, int16_t xLewo, int16_t szer, int16_t y, const std::string& s) {
  fonts.drawUTF8(xLewo + (szer - szerokosc(fonts, s)) / 2, y, s.c_str());
}

// Przycina tekst UTF-8 tak, by miescil sie w maxPx (dodaje ".."); nie rozcina znakow wielobajtowych.
template <class F> std::string przytnij(F& fonts, const std::string& tekst, int16_t maxPx) {
  if (szerokosc(fonts, tekst) <= maxPx) return tekst;
  std::string t = tekst;
  while (!t.empty()) {
    while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80) t.pop_back();   // ogon znaku wielobajtowego
    if (!t.empty()) t.pop_back();                                                 // sam znak
    std::string kand = t + "..";
    if (szerokosc(fonts, kand) <= maxPx) return kand;
  }
  return "";
}

template <class D, class F> void rysujWidok(D& display, F& fonts, const Widok& w, const char* const nazwy[3]) {
  const int16_t BIALY = 0xFFFF, CZARNY = 0x0000;
  display.fillScreen(BIALY);
  for (int i = 0; i < 3; i++) {
    const int16_t x0 = i * KOL_SZER;
    const Kolumna& k = w.k[i];
    // pasek z nazwa slupka (biale litery na czarnym)
    display.fillRect(x0, 0, KOL_SZER - 1, PASEK_WYS, CZARNY);
    fonts.setForegroundColor(BIALY);
    fonts.setBackgroundColor(CZARNY);
    fonts.setFont(u8g2_font_helvB12_te);
    fonts.drawUTF8(x0 + 6, NAZWA_Y, nazwy[i]);
    int16_t prawy = x0 + KOL_SZER - 8;
    if (i == 0) {                                                  // zegar w pierwszej kolumnie
      tekstPrawo(fonts, prawy, NAZWA_Y, w.zegar);                  // (czcionka pogrubiona, jak nazwa)
      prawy -= szerokosc(fonts, w.zegar) + 12;
    }
    fonts.setFont(u8g2_font_helvR12_te);
    if (!k.marker.empty()) tekstPrawo(fonts, prawy, NAZWA_Y, k.marker);
    // tresc kolumny
    fonts.setForegroundColor(CZARNY);
    fonts.setBackgroundColor(BIALY);
    if (k.wiersze.empty()) {
      fonts.setFont(u8g2_font_helvB14_te);
      tekstSrodek(fonts, x0, KOL_SZER - 1, 120, k.komunikat1);
      fonts.setFont(u8g2_font_helvR12_te);
      tekstSrodek(fonts, x0, KOL_SZER - 1, 144, przytnij(fonts, k.komunikat2, KOL_SZER - 20));
    } else {
      for (size_t r = 0; r < k.wiersze.size(); r++) {
        const Wiersz& wr = k.wiersze[r];
        const int16_t y = WIERSZE_Y0 + (int16_t)r * WIERSZ_WYS;
        fonts.setFont(u8g2_font_helvB24_te);
        fonts.drawUTF8(x0 + 6, y + 26, wr.linia.c_str());
        // na zywo: pogrubione odliczanie; rozklad: zwykly czas zegarowy
        fonts.setFont(wr.zywo ? u8g2_font_helvB24_te : u8g2_font_helvR24_te);
        tekstPrawo(fonts, x0 + KOL_SZER - 10, y + 26, wr.czas);
        fonts.setFont(u8g2_font_helvR12_te);
        fonts.drawUTF8(x0 + 6, y + 47, przytnij(fonts, wr.kierunek, KOL_SZER - 18).c_str());
        if (r + 1 < k.wiersze.size())
          for (int16_t xx = x0 + 6; xx < x0 + KOL_SZER - 8; xx += 4) display.drawPixel(xx, y + 56, CZARNY);
      }
    }
    if (i < 2) display.drawFastVLine(x0 + KOL_SZER - 1, 0, display.height(), CZARNY);
  }
}

template <class D, class F> void rysujKomunikat(D& display, F& fonts, const char* naglowek, const char* linia1, const char* linia2, const char* wersja) {
  const int16_t BIALY = 0xFFFF, CZARNY = 0x0000;
  const int16_t W = display.width();
  display.fillScreen(BIALY);
  fonts.setForegroundColor(CZARNY);
  fonts.setBackgroundColor(BIALY);
  fonts.setFont(u8g2_font_helvB24_te);
  tekstSrodek(fonts, 0, W, 90, naglowek);
  fonts.setFont(u8g2_font_helvR14_te);
  if (linia1 && *linia1) tekstSrodek(fonts, 0, W, 140, linia1);
  if (linia2 && *linia2) tekstSrodek(fonts, 0, W, 170, linia2);
  fonts.setFont(u8g2_font_helvR12_te);
  tekstSrodek(fonts, 0, W, 255, wersja);
}

}  // namespace ekran
