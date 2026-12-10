# =====================================================================
#  konfiguracja_wifi.ps1 - wysyla do panelu (przez USB, port COM) nazwe i haslo sieci Wi-Fi
#  Uruchamia go konfiguracja_wifi.bat.
#  - haslo Wi-Fi wpisujesz tutaj (niewidoczne), nie jest nigdzie zapisywane na komputerze,
#  - panel zapisuje dane w swojej pamieci (NVS) i nigdy ich nie wypisuje,
#  - po zapisaniu skrypt pokazuje komunikaty panelu i zapisuje je w folderze logi (jest w .gitignore).
# =====================================================================

$ErrorActionPreference = 'Stop'

$Root = $env:PROJEKT_DIR
if (-not $Root) { $Root = (Get-Location).Path }
$Port = ([string]$env:PORT).Trim()

Write-Host ''
Write-Host 'Panel laczy sie tylko z siecia 2,4 GHz (wiekszosc routerow nadaje obie: 2,4 i 5 GHz).'
$Ssid = Read-Host 'Nazwa sieci Wi-Fi'
if (-not $Ssid) { Write-Host 'Przerwano - nie podano nazwy sieci.'; exit 1 }
$Sec = Read-Host 'Haslo Wi-Fi (znaki nie beda widoczne; puste = siec otwarta)' -AsSecureString
$Bstr = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($Sec)
try { $Haslo = [Runtime.InteropServices.Marshal]::PtrToStringBSTR($Bstr) } finally { [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($Bstr) }

function Do-Base64([string]$s) { return [Convert]::ToBase64String([System.Text.Encoding]::UTF8.GetBytes($s)) }

$LogDir = Join-Path $Root 'logi'
if (-not (Test-Path -LiteralPath $LogDir)) { [void](New-Item -ItemType Directory -Path $LogDir) }
$LogPlik = Join-Path $LogDir ('log_konfiguracja_' + (Get-Date -Format 'yyyyMMdd_HHmmss') + '.txt')

$Sp = New-Object -TypeName System.IO.Ports.SerialPort -ArgumentList @($Port, 115200, [System.IO.Ports.Parity]::None, 8, [System.IO.Ports.StopBits]::One)
$Sp.DtrEnable = $false
$Sp.RtsEnable = $false
$Sp.Encoding = [System.Text.Encoding]::UTF8
$Sp.NewLine = "`n"
$Sp.ReadTimeout = 300
try { $Sp.Open() } catch {
    Write-Host ('BLAD: nie mozna otworzyc portu ' + $Port + '. Zamknij okno podgladu logow i inne programy uzywajace portu.')
    exit 1
}

function Zapisz-Log([string]$t) { [System.IO.File]::AppendAllText($LogPlik, $t + "`r`n", (New-Object System.Text.UTF8Encoding($false))) }

# Czyta linie z panelu do momentu, gdy ktoras zaczyna sie od $Oczekiwane albo od "ERR"; pozostale pokazuje jako komunikaty panelu.
function Czekaj-Na([string]$Oczekiwane, [int]$Sekundy) {
    $koniec = (Get-Date).AddSeconds($Sekundy)
    while ((Get-Date) -lt $koniec) {
        $l = $null
        try { $l = $Sp.ReadLine() } catch { $l = $null }
        if ($null -eq $l) { continue }
        $l = $l.TrimEnd([char]13, [char]10)
        if ($l.StartsWith($Oczekiwane) -or $l.StartsWith('ERR')) { return $l }
        if ($l.Length -gt 0) { Write-Host ('   panel: ' + $l); Zapisz-Log $l }
    }
    return $null
}

function Wyslij([string]$linia) { $Sp.Write($linia + "`n") }

Write-Host ''
Write-Host ('Lacze sie z panelem na ' + $Port + '...')
$odp = $null
for ($i = 0; $i -lt 15 -and $null -eq $odp; $i++) {
    Wyslij 'PING'
    $odp = Czekaj-Na 'OK PING' 3
}
if ($null -eq $odp) {
    Write-Host 'BLAD: panel nie odpowiada. Czy na panelu jest wgrany program Tablica? Czy to wlasciwy port?'
    $Sp.Close(); exit 1
}
Write-Host ('   ' + $odp)

$pola = @(
    @{ Nazwa = 'SSID';  Wartosc = $Ssid },
    @{ Nazwa = 'PASS';  Wartosc = $Haslo }
)
foreach ($p in $pola) {
    Wyslij ('SET ' + $p.Nazwa + ' ' + (Do-Base64 $p.Wartosc))
    $odp = Czekaj-Na ('OK SET ' + $p.Nazwa) 45
    if ($null -eq $odp -or $odp.StartsWith('ERR')) {
        Write-Host ('BLAD przy wysylaniu ' + $p.Nazwa + ': ' + $odp)
        $Sp.Close(); exit 1
    }
    Write-Host ('   ' + $odp)
}
$Haslo = $null
$pola = $null

Wyslij 'SAVE'
$odp = Czekaj-Na 'OK SAVE' 45
if ($null -eq $odp -or $odp.StartsWith('ERR')) { Write-Host ('BLAD przy zapisie: ' + $odp); $Sp.Close(); exit 1 }
Write-Host ('   ' + $odp)
Write-Host ''
Write-Host 'KONFIGURACJA ZAPISANA. Panel uruchamia sie ponownie i zaczyna pokazywac odjazdy.'
Write-Host ('Ponizej komunikaty panelu (zapis do: ' + $LogPlik + ').')
Write-Host 'Patrz na ekran panelu; gdy pokaze odjazdy, mozesz zamknac to okno.'
Write-Host ''

while ($true) {
    $s = $null
    try { $s = $Sp.ReadExisting() } catch { $s = $null }
    if ($s) {
        Write-Host -NoNewline $s
        [System.IO.File]::AppendAllText($LogPlik, $s, (New-Object System.Text.UTF8Encoding($false)))
    } else {
        Start-Sleep -Milliseconds 50
    }
}
