# =====================================================================
#  znajdz_przystanki.ps1 - szuka slupkow (przystankow) w API zbiorkom.live wokol podanych wspolrzednych
#  i wypisuje gotowe wpisy do pliku config.h.
#  Finds stops around given coordinates and prints ready-to-paste entries for config.h.
#
#  Uzycie / usage (PowerShell):
#    .\znajdz_przystanki.ps1 -Miasto warsaw -Lat 52.2297 -Lon 21.0122
#    .\znajdz_przystanki.ps1 -Miasto warsaw -Lat 52.2297 -Lon 21.0122 -Promien 400 -Nazwa "Centrum"
#  Wspolrzedne: Mapy Google -> prawy przycisk na slupku -> pierwsza linia menu (kliknij, aby skopiowac).
#  Dozwolony przecinek lub kropka jako separator dziesietny.
#
#  Wysyla JEDNO zapytanie GET (lista slupkow w kwadracie wokol punktu). Nie wymaga klucza API.
# =====================================================================
param(
    [Parameter(Mandatory = $true)][string]$Lat,
    [Parameter(Mandatory = $true)][string]$Lon,
    [string]$Miasto = 'warsaw',
    [int]$Promien = 300,
    [string]$Nazwa = ''
)

$ErrorActionPreference = 'Stop'
$inv = [System.Globalization.CultureInfo]::InvariantCulture

function Parsuj-Liczbe([string]$tekst, [string]$etykieta) {
    $t = $tekst.Trim().Replace(',', '.')
    $v = 0.0
    if (-not [double]::TryParse($t, [System.Globalization.NumberStyles]::Float, $inv, [ref]$v)) {
        Write-Host ('BLAD: nie moge odczytac liczby "' + $tekst + '" (' + $etykieta + ').')
        exit 1
    }
    return $v
}

$lat0 = Parsuj-Liczbe $Lat 'Lat'
$lon0 = Parsuj-Liczbe $Lon 'Lon'
if ($lat0 -lt -90 -or $lat0 -gt 90 -or $lon0 -lt -180 -or $lon0 -gt 180) {
    Write-Host 'BLAD: wspolrzedne poza zakresem. Lat to pierwsza liczba (np. 52.23), Lon druga (np. 21.01).'
    exit 1
}
if ($Promien -lt 30 -or $Promien -gt 2000) { Write-Host 'BLAD: -Promien musi byc w zakresie 30-2000 (metry).'; exit 1 }
$miastoSlug = $Miasto.Trim().ToLowerInvariant()
if ($miastoSlug -notmatch '^[a-z0-9_-]+$') { Write-Host 'BLAD: -Miasto moze zawierac tylko litery a-z, cyfry, - i _.'; exit 1 }

# kwadrat wokol punktu (1 stopien szerokosci = ok. 111320 m)
$dLat = $Promien / 111320.0
$dLon = $Promien / (111320.0 * [Math]::Cos($lat0 * [Math]::PI / 180.0))
$bbox = [string]::Format($inv, '{0:F6},{1:F6},{2:F6},{3:F6}', ($lon0 - $dLon), ($lat0 - $dLat), ($lon0 + $dLon), ($lat0 + $dLat))
$url = 'https://api.zbiorkom.live/api6-open/' + $miastoSlug + '/stops?bbox=' + $bbox

function Odleglosc-M([double]$la1, [double]$lo1, [double]$la2, [double]$lo2) {
    $r = 6371000.0
    $p1 = $la1 * [Math]::PI / 180.0; $p2 = $la2 * [Math]::PI / 180.0
    $dp = ($la2 - $la1) * [Math]::PI / 180.0; $dl = ($lo2 - $lo1) * [Math]::PI / 180.0
    $a = [Math]::Sin($dp / 2) * [Math]::Sin($dp / 2) + [Math]::Cos($p1) * [Math]::Cos($p2) * [Math]::Sin($dl / 2) * [Math]::Sin($dl / 2)
    return 2 * $r * [Math]::Asin([Math]::Min(1.0, [Math]::Sqrt($a)))
}

try { [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12 } catch { }

Write-Host ('Pytam API: ' + $url)
try {
    $wc = New-Object System.Net.WebClient
    $wc.Headers.Add('User-Agent', 'tablica-odjazdow-finder/1.0 (open-source; single request)')
    $bajty = $wc.DownloadData($url)
    $tekst = [System.Text.Encoding]::UTF8.GetString($bajty)
} catch {
    Write-Host ('BLAD pobierania: ' + $_.Exception.Message)
    Write-Host 'Sprawdz polaczenie z internetem oraz nazwe miasta (-Miasto). Przy HTTP 404 miasto jest najpewniej nieobslugiwane.'
    exit 1
}

try { $dane = $tekst | ConvertFrom-Json } catch { Write-Host 'BLAD: odpowiedz API nie jest poprawnym JSON.'; exit 1 }
if ($null -eq $dane.stops) { Write-Host 'BLAD: odpowiedz API nie zawiera pola "stops".'; exit 1 }

# Wpis API: [id, miasto, nazwa, kod, [lon, lat], typy, azymut, kierunek, linie, wejscia]
$lista = @()
foreach ($s in @($dane.stops)) {
    if ($null -eq $s -or $s.Count -lt 5) { continue }
    $pos = $s[4]
    if ($null -eq $pos -or $pos.Count -lt 2) { continue }
    $lo = [double]$pos[0]; $la = [double]$pos[1]
    $odl = Odleglosc-M $lat0 $lon0 $la $lo
    if ($odl -gt $Promien) { continue }
    if ($Nazwa -and ([string]$s[2]).IndexOf($Nazwa, [StringComparison]::OrdinalIgnoreCase) -lt 0) { continue }
    $lista += [pscustomobject]@{ Id = [string]$s[0]; Nazwa = [string]$s[2]; Kod = [string]$s[3]; Lat = $la; Lon = $lo; Odl = $odl }
}

if ($lista.Count -eq 0) {
    Write-Host ''
    Write-Host ('Nie znaleziono slupkow w promieniu ' + $Promien + ' m. Zwieksz -Promien, usun -Nazwa albo sprawdz wspolrzedne i miasto.')
    exit 2
}

$lista = @($lista | Sort-Object Odl)
Write-Host ''
Write-Host ('Znaleziono slupkow: ' + $lista.Count + ' (od najblizszego)')
Write-Host ''
$lista | ForEach-Object {
    Write-Host ([string]::Format($inv, '{0,5:F0} m   {1}  (kod {2})   id: {3}', $_.Odl, $_.Nazwa, $_.Kod, $_.Id))
}
Write-Host ''
Write-Host 'Wpisy do config.h (wybierz trzy, wklej do tablicy SLUPKI_DEF; kolejnosc = kolejnosc kolumn):'
Write-Host ''
$lista | ForEach-Object {
    $nazwaC = $_.Nazwa.Replace('\', '\\').Replace('"', '\"')
    Write-Host ([string]::Format($inv, '  {{"{0}", "{1}", {2:F6}, {3:F6}, ""}},', $nazwaC, $_.Kod, $_.Lat, $_.Lon))
}
Write-Host ''
Write-Host 'Wspolrzedne i kod z tej listy sa tym, po czym panel odnajduje slupek (id moze sie zmieniac po zmianie rozkladu).'
