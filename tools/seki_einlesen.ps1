# =====================================================================
#  seki_einlesen.ps1 - Tasten der Seki-Fernbedienung einlesen (Raumluft Stube)
#  Liest in Home Assistant den Sensor "IR letzte Taste" vom CO-Ossi-Stube,
#  fragt Taste fuer Taste ab und erzeugt die Zeilen fuer ir_tasten.h.
#  Ergebnis: seki_tasten.txt (neben dem Skript) + Zwischenablage.
#
#  Start (PowerShell 7):  pwsh -ExecutionPolicy Bypass -File .\seki_einlesen.ps1
#  Beim ersten Start: HA-Adresse und Langzeit-Token (HA > Profil > Sicherheit)
#  eingeben, beides wird in seki_einlesen.json neben dem Skript gespeichert.
# =====================================================================

$ErrorActionPreference = 'Stop'
$ordner   = Split-Path -Parent $MyInvocation.MyCommand.Path
$cfgDatei = Join-Path $ordner 'seki_einlesen.json'
$ausgabe  = Join-Path $ordner 'seki_tasten.txt'

# Vorschlaege in dieser Reihenfolge (Enter = Vorschlag uebernehmen)
$vorschlaege = @(
  'POWER', 'KANAL +', 'KANAL -', 'LAUTER', 'LEISER', 'STUMM',
  '1', '2', '3', '4', '5', '6', '7', '8', '9', '0',
  'HOCH', 'RUNTER', 'LINKS', 'RECHTS', 'OK', 'ZURUECK', 'MENU', 'INFO', 'EXIT',
  'ROT', 'GRUEN', 'GELB', 'BLAU', 'PLAY', 'PAUSE', 'STOP', 'VOR', 'ZURUECKSP'
)

# ---------- Einstellungen laden oder abfragen ----------
if (Test-Path $cfgDatei) {
  $cfg = Get-Content $cfgDatei -Raw | ConvertFrom-Json
} else {
  $url = Read-Host 'HA-Adresse (Enter = http://homeassistant.local:8123)'
  if ([string]::IsNullOrWhiteSpace($url)) { $url = 'http://homeassistant.local:8123' }
  $token = Read-Host 'HA-Langzeit-Token'
  $cfg = [pscustomobject]@{ url = $url.TrimEnd('/'); token = $token.Trim() }
  $cfg | ConvertTo-Json | Set-Content $cfgDatei -Encoding utf8
  Write-Host "Gespeichert in $cfgDatei" -ForegroundColor DarkGray
}
$kopf = @{ Authorization = "Bearer $($cfg.token)" }

# ---------- Sensor "IR letzte Taste" finden ----------
try {
  $alle = Invoke-RestMethod -Uri "$($cfg.url)/api/states" -Headers $kopf -TimeoutSec 10
} catch {
  Write-Host "Keine Verbindung zu HA ($($cfg.url)): $($_.Exception.Message)" -ForegroundColor Red
  Write-Host "Falsche Adresse/Token? seki_einlesen.json loeschen und neu starten." -ForegroundColor Yellow
  exit 1
}
$sensor = ($alle | Where-Object { $_.entity_id -like 'sensor.*ir_letzte_taste*' } | Select-Object -First 1).entity_id
if (-not $sensor) { Write-Host 'Sensor "IR letzte Taste" nicht gefunden (Firmware drauf?)' -ForegroundColor Red; exit 1 }
Write-Host "Sensor: $sensor" -ForegroundColor DarkGray

function Zustand { (Invoke-RestMethod -Uri "$($cfg.url)/api/states/$sensor" -Headers $kopf -TimeoutSec 5).state }

# Text vom ESP zerlegen: "NEC  Adr 0xFB04  Code 0x1A" oder "SAMSUNG  Code 0xE0E040BF"
function Zerlegen($t) {
  if ($t -match '^(\w+)\s+Adr 0x([0-9A-Fa-f]+)\s+Code 0x([0-9A-Fa-f]+)$') { return @($Matches[1], "0x$($Matches[2])", "0x$($Matches[3])") }
  if ($t -match '^(\w+)\s+Code 0x([0-9A-Fa-f]+)$') { return @($Matches[1], '0', "0x$($Matches[2])") }
  return $null
}

$ergebnis = [ordered]@{}   # "PROTO|ADR|CODE" -> Name
$letzter  = Zustand
$i = 0
Write-Host ''
Write-Host 'Mit der Seki auf den Melder zielen. Je Taste: druecken, dann Namen bestaetigen.' -ForegroundColor Cyan
Write-Host 'Name: Enter = Vorschlag, eigener Text = eigener Name, "-" = Taste auslassen, "fertig" = Ende.' -ForegroundColor Cyan

while ($true) {
  $vorschlag = if ($i -lt $vorschlaege.Count) { $vorschlaege[$i] } else { '' }
  Write-Host ''
  Write-Host ("Taste druecken" + $(if ($vorschlag) { " (Vorschlag: $vorschlag)" } else { '' }) + ' ...  [Strg+C = Abbruch]') -ForegroundColor White

  # warten, bis ein neuer Code kommt (gleicher Code wie vorher -> kein Wechsel)
  $neu = $null; $t0 = Get-Date
  while (-not $neu) {
    Start-Sleep -Milliseconds 300
    $z = Zustand
    if ($z -ne $letzter -and $z -notin @('unknown', 'unavailable', '')) { $neu = $z }
    if (((Get-Date) - $t0).TotalSeconds -gt 20) {
      $a = Read-Host 'Nichts Neues angekommen (gleiche Taste wie vorher?). Enter = weiter warten, "fertig" = Ende'
      if ($a -eq 'fertig') { break }
      $t0 = Get-Date
    }
  }
  if (-not $neu) { break }
  $letzter = $neu

  $teile = Zerlegen $neu
  if (-not $teile) { Write-Host "Unbekanntes Format oder schon benannt: '$neu' - uebersprungen" -ForegroundColor Yellow; continue }
  $schluessel = $teile -join '|'
  Write-Host ("Empfangen: {0}  Adr {1}  Code {2}" -f $teile[0], $teile[1], $teile[2]) -ForegroundColor Green
  if ($ergebnis.Contains($schluessel)) { Write-Host "Diese Taste hast du schon als '$($ergebnis[$schluessel])'." -ForegroundColor Yellow }

  $name = Read-Host "Name"
  if ($name -eq 'fertig') { break }
  if ($name -eq '-') { $i++; continue }
  if ([string]::IsNullOrWhiteSpace($name)) { $name = $vorschlag }
  if ([string]::IsNullOrWhiteSpace($name)) { Write-Host 'Kein Name - ausgelassen' -ForegroundColor Yellow; continue }
  # Display kann keine Umlaute, nur Grossbuchstaben/Ziffern/ +-.:/
  $name = $name.ToUpper().Replace('Ä','AE').Replace('Ö','OE').Replace('Ü','UE').Replace('ß','SS')
  $name = ($name -replace '[^A-Z0-9 +\-.:/]', '')
  $ergebnis[$schluessel] = $name
  Write-Host "  -> $name" -ForegroundColor Green
  $i++
}

# ---------- Ausgabe ----------
if ($ergebnis.Count -eq 0) { Write-Host 'Keine Tasten eingelesen.'; exit 0 }
$zeilen = foreach ($k in $ergebnis.Keys) {
  $p = $k.Split('|')
  '    {{"{0}", {1}, {2}, "{3}"}},' -f $p[0], $p[1], $p[2], $ergebnis[$k]
}
$zeilen | Set-Content $ausgabe -Encoding utf8
$zeilen -join "`r`n" | Set-Clipboard
Write-Host ''
Write-Host "$($ergebnis.Count) Tasten -> $ausgabe (auch in der Zwischenablage):" -ForegroundColor Cyan
$zeilen | ForEach-Object { Write-Host $_ }
