@echo off
setlocal
cd /d "%~dp0"
echo ============================================================
echo  KONFIGURACJA PANELU: siec Wi-Fi (przez USB)
echo  Wi-Fi setup over USB
echo ============================================================
if not exist "%~dp0konfiguracja_wifi.ps1" goto :brak_skryptu
echo Haslo Wi-Fi wpisujesz tylko tutaj - trafia wylacznie do pamieci panelu.
echo Zamknij okno podgladu logow, jesli jest otwarte.
echo Porty szeregowe wykryte w tym komputerze:
powershell -NoProfile -Command "$p = Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match '\(COM\d+\)' }; if ($p) { $p | ForEach-Object { '   ' + $_.Name } } else { '   (brak - sprawdz kabel i gniazdo USB)' }"
echo.
set "PORT="
set /p PORT=Wpisz port panelu, np. COM5, i nacisnij Enter: 
if "%PORT%"=="" goto :koniec
set "PROJEKT_DIR=%~dp0..\"
set "SKRYPT=%~dp0konfiguracja_wifi.ps1"
powershell -NoProfile -Command "$s = [System.IO.File]::ReadAllText($env:SKRYPT, [System.Text.Encoding]::UTF8); Invoke-Expression $s"
if errorlevel 1 goto :blad
goto :koniec

:blad
echo.
echo Konfiguracja nie powiodla sie - sprawdz komunikaty powyzej.
goto :koniec

:brak_skryptu
echo Brak pliku konfiguracja_wifi.ps1 obok tego pliku.

:koniec
echo.
pause
exit /b 0
