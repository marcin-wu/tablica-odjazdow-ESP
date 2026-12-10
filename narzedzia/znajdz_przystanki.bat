@echo off
setlocal
cd /d "%~dp0"
echo ============================================================
echo  SZUKANIE PRZYSTANKOW (dla config.h) / STOP FINDER
echo ============================================================
echo Wspolrzedne: Mapy Google - prawy przycisk na slupku - pierwsza linia menu.
echo Coordinates: Google Maps - right click on the stop - first menu line.
echo.
set "MIASTO=warsaw"
set /p MIASTO=Miasto, np. warsaw [Enter = warsaw]: 
set "LAT="
set /p LAT=Szerokosc geograficzna (lat), np. 52.2297: 
set "LON="
set /p LON=Dlugosc geograficzna (lon), np. 21.0122: 
if "%LAT%"=="" goto :koniec
if "%LON%"=="" goto :koniec
set "PROMIEN=300"
set /p PROMIEN=Promien szukania w metrach [Enter = 300]: 
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0znajdz_przystanki.ps1" -Miasto "%MIASTO%" -Lat "%LAT%" -Lon "%LON%" -Promien %PROMIEN%

:koniec
echo.
pause
exit /b 0
