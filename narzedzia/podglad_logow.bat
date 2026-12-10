@echo off
setlocal
cd /d "%~dp0"
echo ============================================================
echo  PODGLAD KOMUNIKATOW Z PANELU (diagnostyka) - CrowPanel 5,79
echo ============================================================
echo Porty szeregowe wykryte w tym komputerze:
powershell -NoProfile -Command "$p = Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match '\(COM\d+\)' }; if ($p) { $p | ForEach-Object { '   ' + $_.Name } } else { '   (brak - sprawdz kabel i gniazdo USB)' }"
echo.
set "PORT="
set /p PORT=Wpisz port panelu, np. COM5, i nacisnij Enter: 
if "%PORT%"=="" goto :koniec
if not exist "%~dp0..\logi" mkdir "%~dp0..\logi"
set "LOGDIR=%~dp0..\logi"
echo.
echo Nacisnij teraz RESET na panelu - zobaczysz komunikaty od startu.
echo Koniec podgladu: zamknij to okno. Przed wgrywaniem zamknij podglad.
echo.
powershell -NoProfile -Command "$ErrorActionPreference='Stop'; $p = $env:PORT.Trim(); $sp = New-Object -TypeName System.IO.Ports.SerialPort -ArgumentList @($p, 115200, [System.IO.Ports.Parity]::None, 8, [System.IO.Ports.StopBits]::One); $sp.DtrEnable = $false; $sp.RtsEnable = $false; $sp.Encoding = [System.Text.Encoding]::UTF8; $sp.Open(); $log = Join-Path $env:LOGDIR ('log_' + (Get-Date -Format 'yyyyMMdd_HHmmss') + '.txt'); Write-Host ('Polaczono z ' + $p + '. Zapis do pliku: ' + $log); Write-Host ''; while ($true) { $s = $sp.ReadExisting(); if ($s.Length -gt 0) { Write-Host -NoNewline $s; [System.IO.File]::AppendAllText($log, $s) } else { Start-Sleep -Milliseconds 50 } }"
if errorlevel 1 echo BLAD: nie mozna otworzyc portu %PORT%. Zamknij inne programy, ktore go uzywaja, i sprobuj ponownie.

:koniec
echo.
pause
exit /b 0
