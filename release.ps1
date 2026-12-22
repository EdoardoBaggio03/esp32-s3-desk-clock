[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)]
  [ValidatePattern('^\d+\.\d+\.\d+$')]
  [string]$Version,

  [string]$Notes = "",
  [string]$Repo = "EdoardoBaggio03/sveglia-mimo-ota",
  [string]$WorkerDir = "C:\Users\baggi\Desktop\deskclock-calendar",
  [switch]$SkipConfirm
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$ScriptDir  = Split-Path -Parent $MyInvocation.MyCommand.Path
$SketchDir  = Join-Path $ScriptDir "Codice_Sveglia"
$ConfigPath = Join-Path $SketchDir "config_manager.h"
$BuildDir   = Join-Path $ScriptDir ".build"
$BinPath    = Join-Path $BuildDir "Codice_Sveglia.ino.bin"
$Fqbn       = "esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=default_8MB"
$Utf8NoBom  = New-Object System.Text.UTF8Encoding($false)

$OriginalConfig = $null
$ConfigModified = $false

function Restore-ConfigFile {
  if (($ConfigModified) -and ($null -ne $OriginalConfig)) {
    [System.IO.File]::WriteAllText($ConfigPath, $OriginalConfig, $Utf8NoBom)
    $script:ConfigModified = $false
    Write-Output "[ROLLBACK] config_manager.h ripristinato allo stato originale."
  }
}

try {
  # 1. Verifica prerequisiti (arduino-cli, gh, npx, cartella Worker, config_manager.h)
  Write-Output "[1/8] Verifica strumenti e percorsi..."

  $ArduinoCliCmd = Get-Command "arduino-cli" -ErrorAction SilentlyContinue
  if ($null -ne $ArduinoCliCmd) {
    $ArduinoCli = $ArduinoCliCmd.Source
  } else {
    $BundledCli = Join-Path $env:LOCALAPPDATA "Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
    if (Test-Path $BundledCli) {
      $ArduinoCli = $BundledCli
      Write-Output "[INFO] arduino-cli non nel PATH, uso quello di Arduino IDE: $ArduinoCli"
    } else {
      throw "Strumento 'arduino-cli' non trovato nel PATH."
    }
  }

  if ($null -eq (Get-Command "gh" -ErrorAction SilentlyContinue)) {
    throw "Strumento 'gh' (GitHub CLI) non trovato nel PATH."
  }
  if ($null -eq (Get-Command "npx" -ErrorAction SilentlyContinue)) {
    throw "Strumento 'npx' non trovato nel PATH."
  }
  if (-not (Test-Path $WorkerDir)) {
    throw "Cartella Cloudflare Worker non trovata: $WorkerDir"
  }
  if (-not (Test-Path $ConfigPath)) {
    throw "File config_manager.h non trovato: $ConfigPath"
  }

  # 2. Lettura e aggiornamento FW_VERSION in config_manager.h (UTF-8 senza BOM)
  Write-Output "[2/8] Aggiornamento FW_VERSION in config_manager.h..."
  $OriginalConfig = [System.IO.File]::ReadAllText($ConfigPath, [System.Text.Encoding]::UTF8)

  $verMatch = [regex]::Match($OriginalConfig, '#define\s+FW_VERSION\s+"([^"]+)"')
  if (-not $verMatch.Success) {
    throw "Macro FW_VERSION non trovata in $ConfigPath"
  }
  $OldVersion = $verMatch.Groups[1].Value
  Write-Output "[INFO] Versione precedente: v$OldVersion -> Nuova versione: v$Version"

  $UpdatedConfig = [regex]::Replace(
    $OriginalConfig,
    '#define\s+FW_VERSION\s+"[^"]+"',
    "#define FW_VERSION `"$Version`"",
    1
  )
  [System.IO.File]::WriteAllText($ConfigPath, $UpdatedConfig, $Utf8NoBom)
  $ConfigModified = $true

  # 3. Compilazione incrementale (senza --clean)
  Write-Output "[3/8] Compilazione firmware in .build/..."
  & $ArduinoCli compile --fqbn $Fqbn --build-path $BuildDir --jobs 0 --warnings all $SketchDir
  if ($LASTEXITCODE -ne 0) {
    throw "Compilazione fallita (exit code $LASTEXITCODE)."
  }

  # 4. Verifica binario prodotto
  Write-Output "[4/8] Verifica binario compilato..."
  if (-not (Test-Path $BinPath)) {
    throw "Binario compilato non trovato: $BinPath"
  }
  $BinItem   = Get-Item $BinPath
  $BinSizeKb = [math]::Round($BinItem.Length / 1024.0, 1)
  Write-Output "[OK] Binario pronto: $BinPath ($BinSizeKb KB)"

  # 5. Conferma esplicita prima della pubblicazione
  if (-not $SkipConfirm) {
    Write-Output ""
    Write-Output "Riepilogo pre-pubblicazione:"
    Write-Output "  Versione : v$Version (precedente: v$OldVersion)"
    Write-Output "  Binario  : $BinSizeKb KB"
    Write-Output "  Repo     : $Repo"
    Write-Output "  Note     : $(if ($Notes) { $Notes } else { '(vuote)' })"
    $Answer = Read-Host "Procedere con release GitHub e aggiornamento Cloudflare KV? (S/N)"
    if (($Answer -ne "S") -and ($Answer -ne "s")) {
      Restore-ConfigFile
      Write-Output "[INFO] Operazione annullata dall'utente."
      exit 0
    }
  }

  # 6. Creazione release privata su GitHub con binario allegato
  $Tag = "v$Version"
  Write-Output "[5/8] Pubblicazione release GitHub $Tag su $Repo..."
  & gh release create $Tag $BinPath --repo $Repo --title "Sveglia Mimo $Tag" --notes $Notes
  if ($LASTEXITCODE -ne 0) {
    throw "Creazione release GitHub fallita (exit code $LASTEXITCODE)."
  }

  # 7. Recupero URL API dell'asset (per download privato via Accept: application/octet-stream)
  Write-Output "[6/8] Recupero asset API URL da GitHub..."
  $RawAssetUrl = & gh api "repos/$Repo/releases/tags/$Tag" --jq ".assets[0].url"
  if ($LASTEXITCODE -ne 0) {
    throw "Errore lettura metadata release da GitHub API (exit code $LASTEXITCODE)."
  }
  $AssetUrl = ($RawAssetUrl | Out-String).Trim()
  if (-not ($AssetUrl -match '^https://api\.github\.com/')) {
    throw "Asset URL non valido ricevuto da GitHub API: '$AssetUrl'"
  }
  Write-Output "[OK] Asset API URL: $AssetUrl"

  # 8. Aggiornamento chiave KV "ota_latest" su Cloudflare Worker (file JSON temp UTF-8 senza BOM)
  Write-Output "[7/8] Aggiornamento Cloudflare KV (CLOCK_KV / ota_latest)..."
  $PayloadObj = [ordered]@{
    version  = $Version
    assetUrl = $AssetUrl
    notes    = $Notes
  }
  $PayloadJson = $PayloadObj | ConvertTo-Json -Depth 10
  $TmpName     = "svegliamimo_ota_" + ([System.Guid]::NewGuid().ToString("N")) + ".json"
  $TmpJsonPath = Join-Path ([System.IO.Path]::GetTempPath()) $TmpName

  $Pushed = $false
  try {
    [System.IO.File]::WriteAllText($TmpJsonPath, $PayloadJson, $Utf8NoBom)
    Push-Location $WorkerDir
    $Pushed = $true
    & npx wrangler kv key put --remote --binding=CLOCK_KV "ota_latest" --path $TmpJsonPath
    if ($LASTEXITCODE -ne 0) {
      throw "Aggiornamento Cloudflare KV fallito (exit code $LASTEXITCODE)."
    }
  }
  finally {
    if ($Pushed) {
      Pop-Location
    }
    if (Test-Path $TmpJsonPath) {
      Remove-Item -Force $TmpJsonPath -ErrorAction SilentlyContinue
    }
  }

  # Pubblicazione completata: mantieni la nuova FW_VERSION in config_manager.h
  $ConfigModified = $false

  # 9. Riepilogo finale
  $ReleaseUrl = "https://github.com/$Repo/releases/tag/$Tag"
  Write-Output ""
  Write-Output "[8/8] RILASCIO OTA COMPLETATO CON SUCCESSO!"
  Write-Output "--------------------------------------------------"
  Write-Output "  Versione : $Tag"
  Write-Output "  Binario  : $BinSizeKb KB"
  Write-Output "  Release  : $ReleaseUrl"
  Write-Output "  Asset API: $AssetUrl"
  Write-Output "  KV Key   : CLOCK_KV -> ota_latest [AGGIORNATO]"
  Write-Output "--------------------------------------------------"
  exit 0
}
catch {
  Restore-ConfigFile
  Write-Error "[!] Rilascio fallito: $_"
  exit 1
}
