param(
    [ValidateSet('Combined', 'Boot', 'App')]
    [string]$Image = 'Combined',

    [ValidateSet('Entire', 'Necessary', 'Selected')]
    [string]$Erase = 'Necessary',

    [switch]$VerifyOnly,

    [ValidateSet('Debug','Release')]
    [string]$Configuration = 'Release',

    [ValidateSet('MiaoyueAppA','MiaoyueAppB','MiaoyueDefault')]
    [string]$Product = 'MiaoyueAppB',

    [string]$UniFlashRoot,

    [string]$Config
)

$ErrorActionPreference = 'Stop'

function Find-FirstPath {
    param([string[]]$Paths)

    foreach ($path in $Paths) {
        if ((-not [string]::IsNullOrWhiteSpace($path)) -and (Test-Path -LiteralPath $path)) {
            return (Resolve-Path -LiteralPath $path).Path
        }
    }
    return $null
}

$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path

if ([string]::IsNullOrWhiteSpace($UniFlashRoot)) {
    $UniFlashRoot = Find-FirstPath @(
        'F:\ti\uniflash_9.6.0',
        'D:\ti\uniflash_9.6.0',
        'C:\ti\uniflash_9.6.0'
    )
}

if ([string]::IsNullOrWhiteSpace($UniFlashRoot)) {
    throw 'UniFlash was not found. Pass -UniFlashRoot <path-to-uniflash>.'
}

$dslite = Join-Path $UniFlashRoot 'dslite.bat'
if (-not (Test-Path -LiteralPath $dslite)) {
    throw "DSLite was not found: $dslite"
}

if ([string]::IsNullOrWhiteSpace($Config)) {
    $Config = Join-Path $projectRoot 'targetConfigs\TMS570LS3137.ccxml'
} elseif (-not [System.IO.Path]::IsPathRooted($Config)) {
    $Config = Join-Path $projectRoot $Config
}

if (-not (Test-Path -LiteralPath $Config)) {
    throw "Target config was not found: $Config"
}

$dsliteConfig = $Config
if ($Config -match '[()]') {
    $stagedConfigDir = Join-Path $env:TEMP 'opencode'
    if (-not (Test-Path -LiteralPath $stagedConfigDir)) {
        New-Item -ItemType Directory -Path $stagedConfigDir | Out-Null
    }
    $dsliteConfig = Join-Path $stagedConfigDir 'TMS570LS3137.ccxml'
    Copy-Item -LiteralPath $Config -Destination $dsliteConfig -Force
}

$imagePath = switch ($Image) {
    'Combined' { Join-Path $projectRoot 'combined\tms570_boot_app_flash.hex' }
    'Boot' { Join-Path $projectRoot 'bootloader\Debug\tms570ls3137_bootloader.out' }
    'App' { Join-Path $projectRoot "$Configuration\$Product\tms570ls3137_halcogen_base_570RAM.hex" }
}

Write-Host "Project: $projectRoot"
Write-Host "UniFlash: $UniFlashRoot"
Write-Host "Config: $Config"
if ($dsliteConfig -ne $Config) {
    Write-Host "DSLite Config: $dsliteConfig"
}

if ($VerifyOnly) {
    Write-Host 'Checking target connection only.'
    & $dslite --config=$dsliteConfig --list-cores
    if ($LASTEXITCODE -ne 0) {
        throw "Target connection check failed with exit code $LASTEXITCODE."
    }
    return
}

if (-not (Test-Path -LiteralPath $imagePath)) {
    throw "Image was not found: $imagePath"
}

if ($Image -eq 'App') {
    if ($Erase -ne 'Necessary') { throw 'App updates require -Erase Necessary to preserve other slots and Bank7 parameters.' }
}

Write-Host "Image: $imagePath"
$eraseSelection = switch ($Erase) {
    'Entire' { 0 }
    'Necessary' { 1 }
    'Selected' { 2 }
}
Write-Host "Erase: $Erase"
& $dslite --config=$dsliteConfig --setting FlashEraseSelection=$eraseSelection --flash $imagePath --verify --verbose
if ($LASTEXITCODE -ne 0) {
    throw "Flash failed with exit code $LASTEXITCODE."
}
