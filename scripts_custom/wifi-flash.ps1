<#
.SYNOPSIS
  Flash a Seeed reTerminal Sticky firmware image over Wi-Fi using Developer Mode.

.DESCRIPTION
  On your Sticky, turn on: Settings -> System -> Developer Mode.
  Note the IP address and 6-digit pairing code shown on screen.

  Examples:
    .\scripts_custom\wifi-flash.cmd -Ip 192.168.1.42 -Pair 123456 -Firmware .\firmware-sticky.bin
    .\scripts_custom\wifi-flash.cmd -Ip 192.168.1.42 -Firmware .\firmware-sticky.bin
    .\scripts_custom\wifi-flash.cmd -Ip 192.168.1.42 -Env sticky -Build
    .\scripts_custom\wifi-flash.cmd -Ip 192.168.1.42 -Disable
#>
[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)]
  [string]$Ip,

  [string]$Pair,

  [string]$Firmware,

  [ValidateSet("sticky", "gh_release_sticky")]
  [string]$Env = "sticky",

  [switch]$Build,

  [switch]$Disable
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$tokenFile = Join-Path $env:USERPROFILE ".crossplay-devtoken"
$codeFile  = Join-Path $env:USERPROFILE ".crossplay-devcode"

function Invoke-Pair([string]$DeviceIp, [string]$Code) {
  $body = "code=$([System.Uri]::EscapeDataString($Code))"
  $resp = Invoke-RestMethod -Method Post -Uri "http://$DeviceIp/api/dev/pair" `
    -ContentType "application/x-www-form-urlencoded" -Body $body -TimeoutSec 10
  if (-not $resp.token) {
    throw "Pairing did not return a token."
  }
  Set-Content -Path $tokenFile -Value $resp.token -NoNewline
  Set-Content -Path $codeFile -Value $Code -NoNewline
  return $resp.token
}

function Get-DevToken([string]$DeviceIp, [string]$ExplicitCode) {
  if ($ExplicitCode) {
    Write-Host "Pairing with $DeviceIp ..."
    return Invoke-Pair $DeviceIp $ExplicitCode
  }

  $token = if (Test-Path $tokenFile) { (Get-Content -Raw $tokenFile).Trim() } else { "" }
  if ($token) {
    try {
      Invoke-WebRequest -Method Get -Uri "http://$DeviceIp/api/dev/log" `
        -Headers @{ "X-Dev-Token" = $token } -TimeoutSec 8 -UseBasicParsing | Out-Null
      return $token
    } catch {
      $statusCode = $null
      if ($_.Exception.Response) {
        $statusCode = [int]$_.Exception.Response.StatusCode
      }
      if ($statusCode -ne 401) {
        throw "Could not reach Developer Mode on $DeviceIp ($($_.Exception.Message))."
      }
    }
  }

  $cachedCode = if (Test-Path $codeFile) { (Get-Content -Raw $codeFile).Trim() } else { "" }
  if ($cachedCode) {
    Write-Host "Session expired after reboot; re-pairing with cached code ..."
    return Invoke-Pair $DeviceIp $cachedCode
  }

  throw "Not paired. Re-run with -Pair <6-digit code shown on Settings -> System -> Developer Mode>."
}

$token = Get-DevToken $Ip $Pair

if ($Disable) {
  Invoke-RestMethod -Method Post -Uri "http://$Ip/api/dev/disable" `
    -Headers @{ "X-Dev-Token" = $token } -TimeoutSec 15 | Out-Null
  Write-Host "Developer Mode disabled on $Ip."
  return
}

if ($Build) {
  Push-Location $repoRoot
  try {
    Write-Host "Building $Env ..."
    pio run -e $Env
    if ($LASTEXITCODE -ne 0) { throw "PlatformIO build failed." }
  } finally {
    Pop-Location
  }
}

if (-not $Firmware) {
  $Firmware = Join-Path $repoRoot ".pio\build\$Env\firmware.bin"
}
$Firmware = (Resolve-Path $Firmware).Path

$bytes = [System.IO.File]::ReadAllBytes($Firmware)
if ($bytes.Length -lt 64 -or $bytes[0] -ne 0xE9) {
  throw "Invalid ESP32 firmware image (expected 0xE9 header): $Firmware"
}
$ascii = [System.Text.Encoding]::ASCII.GetString($bytes)
if (-not $ascii.Contains("CROSSPOINT-BOARD-V1:sticky;")) {
  throw "Refusing to flash: image does not contain CROSSPOINT-BOARD-V1:sticky; tag."
}

$sizeMb = [Math]::Round($bytes.Length / 1MB, 2)
Write-Host "Uploading $Firmware ($sizeMb MB) to http://$Ip/api/dev/upload ..."
$curlExe = (Get-Command curl.exe -ErrorAction Stop).Source
& $curlExe -fsS --max-time 600 --speed-limit 8000 --speed-time 20 `
  -X PUT "http://$Ip/api/dev/upload" `
  -H "X-Dev-Token: $token" `
  -H "Content-Type: application/octet-stream" `
  --data-binary "@$Firmware" | Out-Null
if ($LASTEXITCODE -ne 0) {
  throw "Firmware upload failed."
}

Write-Host "Flashing OTA slot on $Ip (takes ~30-60s) ..."
$flashOut = & $curlExe -sS --max-time 600 -w "`n%{http_code}" `
  -X POST "http://$Ip/api/dev/flash" `
  -H "X-Dev-Token: $token"
$lines = $flashOut -split "`r?`n"
$httpCode = $lines[-1].Trim()
$bodyText = ($lines[0..([Math]::Max(0, $lines.Length - 2))] -join "`n").Trim()
if ($httpCode -ne "200") {
  throw "Device refused flash (HTTP $httpCode): $bodyText"
}

Write-Host "Flash accepted! Device is rebooting into the new firmware."
