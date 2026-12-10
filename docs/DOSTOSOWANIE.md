# Dostosowanie do własnych przystanków / Adapting to your own stops

Polski: sekcje 1–8. English: [section below](#english).

## 1. Czego potrzebujesz

- Elecrow CrowPanel ESP32 E-Paper 5,79" (272×792, ESP32-S3, 8 MB flash, 8 MB PSRAM OPI). Program jest napisany pod ten panel (piny i sterownik ekranu są w `Tablica/Tablica.ino`). Inny panel = trzeba zmienić piny i klasę wyświetlacza w kodzie.
- Kabel USB-C **do transmisji danych** (nie tylko ładowania).
- Sieć Wi-Fi 2,4 GHz (panel nie łączy się z 5 GHz).
- Komputer z Windows (skrypty `.bat`/`.ps1`) i Arduino IDE 2. Sam program (`.ino`) jest niezależny od systemu; skrypty pomocnicze są pod Windows.

## 2. Znajdź swoje trzy słupki

Program identyfikuje słupek po **kodzie słupka** (np. `01`, `02` z tabliczki na przystanku) i **współrzędnych**. Nie używa „na sztywno” identyfikatorów z API, bo te mogą zmieniać się po przebudowie rozkładów.

1. Otwórz Mapy Google, kliknij prawym przyciskiem dokładnie w miejscu słupka. Pierwsza linia menu to współrzędne (`szerokość, długość`); kliknięcie kopiuje je do schowka.
2. Uruchom `narzedzia\znajdz_przystanki.bat` (albo `znajdz_przystanki.ps1` z parametrami), podaj miasto i współrzędne.
3. Skrypt wypisze słupki w promieniu (domyślnie 300 m) wraz z gotowymi wpisami do `config.h`. Używaj współrzędnych i kodu **z tej listy** (a nie z Map Google): program akceptuje słupek tylko w promieniu 80 m od wpisanych współrzędnych.

Przykład z linii poleceń:

```powershell
powershell -ExecutionPolicy Bypass -File narzedzia\znajdz_przystanki.ps1 -Miasto warsaw -Lat 52.2297 -Lon 21.0122 -Promien 400
```

Parametr `-Nazwa "fragment"` zawęża listę do słupków, których nazwa zawiera podany tekst.

Uwaga: autor sprawdził działanie tylko dla Warszawy (`warsaw`). Czy i jakie inne miasta obsługuje API zbiorkom.live, sprawdź na stronie serwisu. Dla nieobsługiwanego miasta skrypt zgłosi błąd HTTP.
Skrypt `znajdz_przystanki.ps1` został napisany pod Windows PowerShell 5.1 / PowerShell 7, ale nie był uruchamiany przez autora na prawdziwym API w momencie publikacji. Jeśli coś nie działa, zgłoś Issue z treścią komunikatu błędu.

## 3. Utwórz `config.h`

1. W folderze `Tablica` skopiuj `config.example.h` jako `config.h`.
2. Ustaw:
   - `ZB_MIASTO` – miasto w API (np. `"warsaw"`),
   - `STREFA_CZASOWA` – strefa w formacie POSIX TZ. Polska/Europa Środkowa: `"CET-1CEST,M3.5.0,M10.5.0/3"`,
   - `SLUPKI_DEF[3]` – trzy wpisy `{"nazwa na ekranie", "kod", szerokość, długość, ""}`. Kolejność = kolejność kolumn od lewej. Ostatnie pole (id awaryjne) może zostać puste.
3. `config.h` jest w `.gitignore`: Twoje współrzędne nie trafią do repozytorium, jeśli zrobisz własnego forka. Sprawdź to przed pierwszym `git push` (`git status` nie powinien pokazywać `config.h`).

Nazwa na ekranie: ok. 20 znaków mieści się w pasku kolumny; dłuższe są skracane z „..”.

## 4. Kompilacja i wgranie (Arduino IDE 2)

Menedżer płytek: **esp32 by Espressif Systems 3.3.12**. Biblioteki (Menedżer bibliotek), wersje, z którymi program był zbudowany i uruchomiony:

| Biblioteka | Wersja |
|---|---|
| GxEPD2 | 1.6.9 |
| Adafruit GFX Library | 1.13.0 |
| Adafruit BusIO | 1.17.4 |
| U8g2_for_Adafruit_GFX | 1.8.0 |
| ArduinoJson | 7.4.3 |

Ustawienia płytki (Narzędzia):

- Board: **ESP32S3 Dev Module**
- Flash Size: **8MB (64Mb)**
- PSRAM: **OPI PSRAM**
- Partition Scheme: **8M with spiffs (3MB APP/1.5MB SPIFFS)**
- USB CDC On Boot: **Disabled** (gniazdo USB-C panelu jest połączone przez układ CH340 z UART0, `Serial` to UART0)
- Port: port „USB-SERIAL CH340 (COMx)”

Otwórz `Tablica/Tablica.ino` (razem z `config.h`, `tablica_dane.h`, `tablica_ekran.h` w tym samym folderze), kliknij „Wgraj”. Jeśli wgrywanie się nie zaczyna: przytrzymaj BOOT, naciśnij i puść RESET, puść BOOT.

Zalecane przed pierwszym wgraniem: kopia fabrycznego oprogramowania (8 MB), np. `esptool --port COM5 read-flash 0 0x800000 kopia_fabryczna.bin` (esptool 5.x; w 4.x `read_flash`). Plik `*.bin` jest w `.gitignore`.

Test samego ekranu, bez Wi-Fi i API: `TestEkranu/TestEkranu.ino` (te same ustawienia płytki, bez ArduinoJson).

## 5. Wi-Fi

Hasło Wi-Fi **nie jest wpisywane w kodzie**. Po wgraniu programu uruchom `narzedzia\konfiguracja_wifi.bat`, wpisz port panelu (np. COM5), nazwę sieci i hasło. Dane zapisują się w pamięci panelu (NVS) i przetrwają zwykłe ponowne wgranie programu (nie przetrwają wymazania całej pamięci flash ani `CLEAR`). Po poprawnej konfiguracji panel restartuje się i rysuje odjazdy.

Podgląd komunikatów diagnostycznych: `narzedzia\podglad_logow.bat` (115200 baud). Logi zapisują się w `logi\` (folder w `.gitignore`; logi zawierają m.in. nazwy Twoich słupków).

Polecenia na porcie szeregowym (115200): `PING`, `STATUS`, `ODSWIEZ`, `SET SSID|PASS <base64>`, `SAVE`, `CLEAR`.

## 6. Jak czytać ekran

- Trzy kolumny (jedna na słupek), w każdej 4 najbliższe odjazdy; zegar w pasku pierwszej kolumny.
- Każdy wiersz: linia, prognozowana godzina odjazdu, kierunek.
- Godzina **pogrubiona** = prognoza na żywo (rozkład + opóźnienie z GPS). Zwykła = sam rozkład (brak danych na żywo dla tego kursu).
- „! N min” w pasku kolumny = dane tej kolumny są sprzed N minut. Po 20 minutach kolumna pokazuje komunikat błędu.
- Przyciski: MENU – pobierz dane teraz, EXIT – pełne odświeżenie ekranu.
- Odświeżanie: częściowe przy zmianie treści, pełne co 10. rysowanie (usuwa poświatę).

## 7. Zachowanie przy awariach i obciążenie API

- 3 zapytania na cykl (po jednym na słupek), co 60 s (w nocy 00:00–04:29 co 120 s), ok. 7–9 KB każde.
- Błędy: rosnąca przerwa do 10 min, respektowany nagłówek `Retry-After` (HTTP 429/5xx).
- Zmiana identyfikatora słupka (HTTP 404): ponowne wyszukanie po współrzędnych, nie częściej niż co 5 min; i tak raz na dobę.
- Zły kod lub współrzędne w `config.h`: program zgłasza w logu, że nie znalazł słupka (i jak daleko jest najbliższy o tym kodzie), nie odpytuje API „na ślepo”.
- 30 min bez udanego pobrania przy działającym Wi-Fi: restart.

## 8. Rozwiązywanie problemów

| Objaw | Co sprawdzić |
|---|---|
| Kompilator: „Brak pliku config.h” | Skopiuj `config.example.h` jako `config.h` w folderze `Tablica` |
| Ekran: „Brak konfiguracji Wi-Fi” | Uruchom `narzedzia\konfiguracja_wifi.bat` |
| Ekran pusty po wgraniu | Naciśnij RESET; sprawdź ustawienia płytki (PSRAM: OPI, CDC On Boot: Disabled) |
| W logu: „nie znaleziono słupka …” | Kod słupka lub współrzędne w `config.h` są błędne (promień dopasowania: 80 m). Użyj `znajdz_przystanki` |
| HTTP 404 w kolumnie | Identyfikator się zmienił; program sam wyszuka go ponownie (do 5 min) |
| HTTP 429 | Za dużo zapytań; program zwiększa przerwę. Nie skracaj interwałów |
| Brak portu na liście | Kabel tylko do ładowania albo inne gniazdo USB |

---

<a id="english"></a>
# English

## Requirements

- Elecrow CrowPanel ESP32 E-Paper 5.79" (272×792, ESP32-S3, 8 MB flash, 8 MB OPI PSRAM). Pins and the display driver are specific to this panel (see `Tablica/Tablica.ino`).
- A USB-C **data** cable, a 2.4 GHz Wi-Fi network (5 GHz is not supported by the ESP32-S3), Arduino IDE 2.

## Steps

1. **Find your stops.** In Google Maps right-click a stop → first menu line = coordinates. Run `narzedzia\znajdz_przystanki.bat` (or `znajdz_przystanki.ps1 -Miasto <city> -Lat <lat> -Lon <lon>`). It lists nearby stops and prints ready-to-paste lines for `config.h`. Tested by the author only for Warsaw (`warsaw`); whether other cities work depends on the zbiorkom.live API. The finder script was not run against the live API by the author at publication time; please open an Issue if it fails.
2. **Create `config.h`.** Copy `Tablica/config.example.h` to `Tablica/config.h`; set `ZB_MIASTO` (city slug in the API), `STREFA_CZASOWA` (POSIX TZ string, e.g. `"CET-1CEST,M3.5.0,M10.5.0/3"` for Central Europe), and the three entries in `SLUPKI_DEF` (`{"name on screen", "stop code", lat, lon, ""}`; order = columns left to right). `config.h` is git-ignored.
3. **Build and upload** with Arduino IDE 2: esp32 core 3.3.12; libraries GxEPD2 1.6.9, Adafruit GFX 1.13.0, Adafruit BusIO 1.17.4, U8g2_for_Adafruit_GFX 1.8.0, ArduinoJson 7.4.3. Board: ESP32S3 Dev Module; Flash 8MB (64Mb); PSRAM: OPI PSRAM; Partition scheme: 8M with spiffs (3MB APP/1.5MB SPIFFS); USB CDC On Boot: Disabled. The USB-C port goes through a CH340 bridge to UART0.
4. **Wi-Fi.** The password is never in the code. Run `narzedzia\konfiguracja_wifi.bat`, enter the COM port, SSID and password; they are stored in the panel's flash (NVS) and survive a normal re-upload (not a full flash erase or `CLEAR`).
5. **Read the screen.** Bold time = live prediction (schedule + GPS delay), regular = schedule only; "! N min" = data is N minutes old.

The on-screen messages are in Polish. Polish diacritics were verified on the panel; other alphabets were not tested.

## Notes on the data source

The firmware uses the unofficial public Open Data API of zbiorkom.live. Its terms of use are not published. See the README for the disclaimer and keep your request rate low (the defaults are 1 request per stop per minute).
