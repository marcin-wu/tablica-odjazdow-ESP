/*
  TestEkranu - pierwszy test CrowPanel ESP32 E-Paper 5,79" (Elecrow DIS08792E)
  Projekt: tablica odjazdow autobusow na zywo (test sprzetu przed wgraniem wlasciwego programu Tablica)

  Co sprawdza:
    - czy ekran dziala i ile trwa pelne oraz czesciowe odswiezenie,
    - czy polskie znaki wyswietlaja sie poprawnie,
    - czy dzialaja przyciski (MENU, EXIT, pokretlo: gora / dol / wcisniecie),
    - ile pamieci PSRAM i flash wykryl procesor.

  Obsluga:
    MENU               - odswiez fragment ekranu teraz
    EXIT               - pelne odswiezenie teraz
    wcisniecie pokretla - obroc obraz o 180 stopni
    pokretlo gora/dol  - tylko test przycisku (pokazuje sie na ekranie)
  Bez dotykania: co 60 s odswiezenie fragmentu, co 5. raz pelne odswiezenie.

  Srodowisko: Arduino IDE 2, pakiet "esp32 by Espressif Systems" 3.3.12,
  plytka "ESP32S3 Dev Module" (ustawienia: docs/DOSTOSOWANIE.md).
  Gniazdo USB-C panelu prowadzi do ukladu CH340 (USB <-> UART0), dlatego
  "USB CDC On Boot: Disabled" - wtedy Serial = UART0 i komunikaty widac na porcie COM.
  Biblioteki: GxEPD2 1.6.9, Adafruit GFX Library 1.13.0, Adafruit BusIO 1.17.4,
  U8g2_for_Adafruit_GFX 1.8.0.
*/

#include <SPI.h>
#include <GxEPD2_BW.h>
#include <U8g2_for_Adafruit_GFX.h>

// ---------- Piny CrowPanel 5,79" (zrodla: espboards.dev, przyklady Elecrow) ----------
constexpr int8_t PIN_EPD_POWER = 7;   // zasilanie ekranu - musi byc HIGH przed rysowaniem
constexpr int8_t PIN_EPD_SCK   = 12;
constexpr int8_t PIN_EPD_MOSI  = 11;
constexpr int8_t PIN_EPD_CS    = 45;
constexpr int8_t PIN_EPD_DC    = 46;
constexpr int8_t PIN_EPD_RST   = 47;
constexpr int8_t PIN_EPD_BUSY  = 48;

// Panel 792x272, 2x SSD1683 - zgodny ze sterownikiem GDEY0579T93 z biblioteki GxEPD2
GxEPD2_BW<GxEPD2_579_GDEY0579T93, GxEPD2_579_GDEY0579T93::HEIGHT>
    display(GxEPD2_579_GDEY0579T93(PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST, PIN_EPD_BUSY));
U8G2_FOR_ADAFRUIT_GFX fonts;

// ---------- Przyciski (aktywne stanem niskim) ----------
enum Action { ACT_NONE, ACT_PARTIAL, ACT_FULL, ACT_ROTATE, ACT_SHOW };

struct Button {
  int8_t pin;
  const char* label;
  Action action;
  bool pressed;
  uint32_t changedAt;
};

Button buttons[] = {
  {2, "MENU (IO2)",                ACT_PARTIAL, false, 0},
  {1, "EXIT (IO1)",                ACT_FULL,    false, 0},
  {6, "pokrętło w górę (IO6)",     ACT_SHOW,    false, 0},
  {4, "pokrętło w dół (IO4)",      ACT_SHOW,    false, 0},
  {5, "pokrętło wciśnięte (IO5)",  ACT_ROTATE,  false, 0},
};
constexpr uint32_t DEBOUNCE_MS = 30;

// ---------- Ustawienia testu ----------
constexpr uint32_t UPDATE_INTERVAL_MS = 60000;  // co ile odswiezac fragment
constexpr uint8_t  FULL_EVERY = 5;              // co ktora aktualizacja ma byc pelna

// Obszar odswiezany czesciowo (wspolrzedne dla obrazu 792x272)
constexpr int16_t DYN_Y = 88;
constexpr int16_t DYN_H = 152;

// ---------- Stan ----------
uint32_t updateCount = 0;
uint32_t lastFullMs = 0;
uint32_t lastPartialMs = 0;
uint8_t  partialsSinceFull = 0;
uint32_t nextUpdateAt = 0;
uint8_t  rotation = 0;
const char* lastButton = "-";

// ---------- Rysowanie ----------
void drawTextRight(int16_t xRight, int16_t y, const char* s) {
  fonts.drawUTF8(xRight - fonts.getUTF8Width(s), y, s);
}

void drawStatic() {
  const int16_t W = display.width();

  // Pasek tytulu
  display.fillRect(0, 0, W, 36, GxEPD_BLACK);
  fonts.setForegroundColor(GxEPD_WHITE);
  fonts.setBackgroundColor(GxEPD_BLACK);
  fonts.setFont(u8g2_font_helvB18_te);
  fonts.drawUTF8(10, 27, "TEST EKRANU · tablica odjazdów");
  fonts.setFont(u8g2_font_helvR14_te);
  drawTextRight(W - 10, 25, "CrowPanel 5,79\"");

  // Polskie znaki
  fonts.setForegroundColor(GxEPD_BLACK);
  fonts.setBackgroundColor(GxEPD_WHITE);
  fonts.setFont(u8g2_font_helvB24_te);
  fonts.drawUTF8(10, 74, "Zażółć gęślą jaźń  ĄĆĘŁŃÓŚŹŻ");

  // Linie oddzielajace i podpowiedz
  display.drawFastHLine(0, DYN_Y - 2, W, GxEPD_BLACK);
  display.drawFastHLine(0, DYN_Y + DYN_H + 1, W, GxEPD_BLACK);
  fonts.setFont(u8g2_font_helvR12_te);
  fonts.drawUTF8(10, 264, "MENU: odśwież fragment  |  EXIT: pełne odświeżenie  |  wciśnij pokrętło: obróć o 180°");
}

void drawDynamic() {
  char line[120];
  const uint32_t up = millis() / 1000;

  display.fillRect(0, DYN_Y, display.width(), DYN_H, GxEPD_WHITE);
  fonts.setForegroundColor(GxEPD_BLACK);
  fonts.setBackgroundColor(GxEPD_WHITE);
  fonts.setFont(u8g2_font_helvR18_te);

  int16_t y = DYN_Y + 26;
  const int16_t step = 29;

  snprintf(line, sizeof(line), "Aktualizacja nr %lu   (co 60 s, co %u. pełna)",
           (unsigned long)updateCount, (unsigned)FULL_EVERY);
  fonts.drawUTF8(10, y, line); y += step;

  snprintf(line, sizeof(line), "Czas od startu: %02lu:%02lu:%02lu",
           (unsigned long)(up / 3600), (unsigned long)((up / 60) % 60), (unsigned long)(up % 60));
  fonts.drawUTF8(10, y, line); y += step;

  if (lastFullMs == 0) {
    snprintf(line, sizeof(line), "Pełne odświeżenie: pomiar w toku");
  } else if (lastPartialMs == 0) {
    snprintf(line, sizeof(line), "Pełne odświeżenie: %lu ms   Częściowe: jeszcze nie mierzone",
             (unsigned long)lastFullMs);
  } else {
    snprintf(line, sizeof(line), "Pełne odświeżenie: %lu ms   Częściowe: %lu ms",
             (unsigned long)lastFullMs, (unsigned long)lastPartialMs);
  }
  fonts.drawUTF8(10, y, line); y += step;

  snprintf(line, sizeof(line), "Ostatni przycisk: %s", lastButton);
  fonts.drawUTF8(10, y, line); y += step;

  snprintf(line, sizeof(line), "PSRAM: %.1f MB   Flash: %lu MB   %s rev %u, %lu MHz",
           ESP.getPsramSize() / 1048576.0, (unsigned long)(ESP.getFlashChipSize() / 1048576),
           ESP.getChipModel(), (unsigned)ESP.getChipRevision(), (unsigned long)getCpuFrequencyMhz());
  fonts.drawUTF8(10, y, line);
}

// ---------- Odswiezanie ----------
void fullRefresh() {
  display.setFullWindow();
  const uint32_t t0 = millis();
  display.firstPage();
  do {
    drawStatic();
    drawDynamic();
  } while (display.nextPage());
  lastFullMs = millis() - t0;
  display.powerOff();
  partialsSinceFull = 0;
  Serial.printf("[ekran] pelne odswiezenie: %lu ms\n", (unsigned long)lastFullMs);
}

void partialRefresh() {
  display.setPartialWindow(0, DYN_Y, display.width(), DYN_H);
  const uint32_t t0 = millis();
  display.firstPage();
  do {
    drawDynamic();
  } while (display.nextPage());
  lastPartialMs = millis() - t0;
  display.powerOff();
  partialsSinceFull++;
  Serial.printf("[ekran] czesciowe odswiezenie: %lu ms\n", (unsigned long)lastPartialMs);
}

void scheduleNextUpdate() {
  nextUpdateAt = millis() + UPDATE_INTERVAL_MS;
}

// ---------- Przyciski ----------
Action pollButtons() {
  const uint32_t now = millis();
  for (Button& b : buttons) {
    const bool isDown = (digitalRead(b.pin) == LOW);
    if (isDown != b.pressed && (now - b.changedAt) > DEBOUNCE_MS) {
      b.pressed = isDown;
      b.changedAt = now;
      if (isDown) {
        lastButton = b.label;
        Serial.printf("[przycisk] %s\n", b.label);
        return b.action;
      }
    }
  }
  return ACT_NONE;
}

// ---------- Start ----------
void setup() {
  Serial.begin(115200);  // UART0 -> CH340 -> port COM w komputerze (115200 bit/s)
  delay(200);

  for (Button& b : buttons) {
    pinMode(b.pin, INPUT_PULLUP);
  }

  // Bez tego ekran zostaje pusty (najczestszy problem na tej plytce)
  pinMode(PIN_EPD_POWER, OUTPUT);
  digitalWrite(PIN_EPD_POWER, HIGH);
  delay(50);

  // Wlasne piny SPI ekranu (bez MISO - pin 13 jest zajety przez czytnik kart)
  SPI.begin(PIN_EPD_SCK, -1, PIN_EPD_MOSI, -1);
  display.init(115200, true, 10, false);
  display.setRotation(rotation);

  fonts.begin(display);
  fonts.setFontMode(1);
  fonts.setFontDirection(0);

  Serial.printf("[start] %s rev %u, PSRAM %u B, flash %u B, CPU %lu MHz\n",
                ESP.getChipModel(), (unsigned)ESP.getChipRevision(),
                (unsigned)ESP.getPsramSize(), (unsigned)ESP.getFlashChipSize(),
                (unsigned long)getCpuFrequencyMhz());

  updateCount = 1;
  fullRefresh();     // pierwszy obraz + pomiar pelnego odswiezenia
  partialRefresh();  // od razu pokazuje zmierzony czas
  scheduleNextUpdate();
}

void loop() {
  switch (pollButtons()) {
    case ACT_ROTATE:
      rotation = (rotation == 0) ? 2 : 0;
      display.setRotation(rotation);
      fullRefresh();
      partialRefresh();
      scheduleNextUpdate();
      return;
    case ACT_FULL:
      fullRefresh();
      partialRefresh();
      scheduleNextUpdate();
      return;
    case ACT_PARTIAL:
    case ACT_SHOW:
      partialRefresh();
      return;
    case ACT_NONE:
      break;
  }

  if ((int32_t)(millis() - nextUpdateAt) >= 0) {
    updateCount++;
    if (partialsSinceFull >= FULL_EVERY - 1) {
      fullRefresh();
    } else {
      partialRefresh();
    }
    scheduleNextUpdate();
  }
  delay(10);
}
