# Tablica odjazdów (e-paper) / E-paper departure board

[PL](#pl) · [EN](#en)

<a id="pl"></a>
## PL

Tablica odjazdów komunikacji miejskiej na żywo dla **dowolnych trzech przystanków (słupków)**, na ekranie e-papierowym Elecrow CrowPanel ESP32 E-Paper 5,79" (272×792, ESP32-S3). Trzy kolumny, po cztery najbliższe odjazdy, prognozowana godzina odjazdu zamiast odliczania („nie wiem, czy ekran się odświeżył” przestaje być problemem). Ekran e-paper nie pobiera prądu, żeby utrzymać obraz.

- Dane: nieoficjalne, publiczne API Open Data serwisu [zbiorkom.live](https://zbiorkom.live) (bez klucza). Prognoza = rozkład + opóźnienie z GPS.
- Pogrubiona godzina = prognoza na żywo; zwykła = sam rozkład.
- Słupki, miasto i strefa czasu są w jednym pliku `Tablica/config.h` (wzór: `Tablica/config.example.h`). Hasła Wi-Fi nie ma w kodzie: wpisujesz je przez USB, zapisuje się w pamięci panelu.
- Narzędzie `narzedzia/znajdz_przystanki` wypisze słupki w okolicy podanych współrzędnych razem z gotowymi wpisami do `config.h`.

### Szybki start

1. Sprzęt: panel CrowPanel 5,79", kabel USB-C z transmisją danych, sieć Wi-Fi 2,4 GHz.
2. Zainstaluj Arduino IDE 2, pakiet `esp32` 3.3.12 i biblioteki (lista i ustawienia płytki: [docs/DOSTOSOWANIE.md](docs/DOSTOSOWANIE.md)).
3. `narzedzia\znajdz_przystanki.bat`, wpisz miasto i współrzędne swoich słupków.
4. Skopiuj `Tablica/config.example.h` jako `Tablica/config.h`, wklej trzy wpisy.
5. Otwórz `Tablica/Tablica.ino`, wgraj.
6. `narzedzia\konfiguracja_wifi.bat`: podaj port, nazwę sieci i hasło.

Pełna instrukcja (PL + EN), ekran, rozwiązywanie problemów: **[docs/DOSTOSOWANIE.md](docs/DOSTOSOWANIE.md)**.

### Zastrzeżenia

- **Warunki korzystania z API zbiorkom.live nie są publicznie opublikowane.** Ten projekt nie jest związany z zbiorkom.live ani nie jest przez nie zatwierdzony. Korzystasz z API na własną odpowiedzialność: to Ty odpowiadasz za wysyłane zapytania i za zgodność z warunkami operatora.
- Domyślnie program wysyła 1 zapytanie na słupek na minutę (w nocy co 2 min), przy błędach zwiększa przerwy i respektuje `Retry-After`. Nie skracaj interwałów, nie uruchamiaj wielu paneli z tej samej sieci bez potrzeby.
- Operator API może zmienić lub wyłączyć je w dowolnym momencie; wtedy program przestanie działać.
- Prognozy pochodzą z zewnętrznego API i mogą być błędne lub spóźnione. Nie opieraj na nich decyzji, w których spóźnienie ma poważne skutki.
- Autor sprawdził program wyłącznie dla Warszawy. Inne miasta: patrz [docs/DOSTOSOWANIE.md](docs/DOSTOSOWANIE.md).
- Skrypt `znajdz_przystanki.ps1` nie był uruchomiony przez autora na prawdziwym API w chwili publikacji; kompilacja firmware z przykładową konfiguracją również nie została wykonana w środowisku, w którym przygotowano to repozytorium (testy jednostkowe logiki: `testy/`). Zgłoś Issue, jeśli napotkasz błąd.
- Oprogramowanie na licencji MIT, bez gwarancji.

### Zawartość

| Ścieżka | Opis |
|---|---|
| `Tablica/` | Program właściwy (`Tablica.ino`, `tablica_dane.h`, `tablica_ekran.h`, `config.example.h`) |
| `TestEkranu/` | Test samego sprzętu (ekran, przyciski), bez sieci |
| `narzedzia/` | `znajdz_przystanki`, `konfiguracja_wifi`, `podglad_logow` (Windows) |
| `testy/` | Test jednostkowy logiki (`g++`, ArduinoJson), na wymyślonych danych |
| `docs/` | Instrukcja dostosowania (PL + EN) |

### Testy logiki (opcjonalnie)

```bash
g++ -std=c++17 -I<ścieżka-do-ArduinoJson>/src testy/test_tablica.cpp -o test_tablica && ./test_tablica
```

---

<a id="en"></a>
## EN

A live public-transport departure board for **any three stops** on an Elecrow CrowPanel ESP32 E-Paper 5.79" (272×792, ESP32-S3). Three columns, four upcoming departures each, showing the predicted **departure clock time** rather than a countdown. Data comes from the unofficial public Open Data API of [zbiorkom.live](https://zbiorkom.live) (no key; prediction = schedule + GPS delay).

- Stops, city and time zone live in one git-ignored file, `Tablica/config.h` (template: `Tablica/config.example.h`). The Wi-Fi password is never in the code; it is sent over USB and stored in the panel's flash.
- `narzedzia/znajdz_przystanki` lists stops near given coordinates and prints ready-to-paste `config.h` entries.

### Quick start

1. Hardware: CrowPanel 5.79", USB-C data cable, 2.4 GHz Wi-Fi.
2. Arduino IDE 2 + esp32 core 3.3.12 + libraries (versions and board settings in [docs/DOSTOSOWANIE.md](docs/DOSTOSOWANIE.md#english)).
3. Run `narzedzia\znajdz_przystanki.bat` with your city and stop coordinates.
4. Copy `Tablica/config.example.h` to `Tablica/config.h` and paste your three entries.
5. Open `Tablica/Tablica.ino` and upload.
6. Run `narzedzia\konfiguracja_wifi.bat` (COM port, SSID, password).

### Disclaimer

- **The zbiorkom.live API terms of use are not publicly published.** This project is not affiliated with or endorsed by zbiorkom.live. You use the API at your own risk and are responsible for the requests your device sends and for complying with the operator's terms.
- Defaults: 1 request per stop per minute (every 2 min at night), exponential back-off on errors, `Retry-After` honored. Do not shorten the intervals.
- The API may change or disappear at any time. Predictions may be wrong or late.
- The author verified the project only for Warsaw. The finder script was not run against the live API and the firmware was not compiled with the example configuration in the environment where this repository was prepared (unit tests of the logic are in `testy/`); please open an Issue if something fails.
- MIT licensed, no warranty.
