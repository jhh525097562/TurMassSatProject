param(
    [ValidateSet('UpgradeAppBFromAppA', 'RollbackAppAFromAppB', 'TrialUnconfirmedAppB', 'ConfirmedAppB')]
    [string]$Scenario = 'UpgradeAppBFromAppA',

    [string]$UniFlashRoot,

    [string]$Config = 'targetConfigs\TMS570LS3137.ccxml',

    [ValidateRange(0, 127)]
    [int]$RecordIndex = 0,

    [uint32]$Sequence = 1,

    [switch]$AppendOnly,

    [string]$AppVersion = '0.0.0',

    [uint32]$ImageSize = 0x00033FE8,

    [uint32]$ImageCrc = 0x4F892E47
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
    $UniFlashRoot = Find-FirstPath @('F:\ti\uniflash_9.6.0', 'D:\ti\uniflash_9.6.0', 'C:\ti\uniflash_9.6.0')
}
if ([string]::IsNullOrWhiteSpace($UniFlashRoot)) { throw 'UniFlash root was not found.' }
$dslite = Join-Path $UniFlashRoot 'dslite.bat'
if (-not (Test-Path -LiteralPath $dslite)) { throw "DSLite was not found: $dslite" }

$configPath = if ([System.IO.Path]::IsPathRooted($Config)) { $Config } else { Join-Path $projectRoot $Config }
if (-not (Test-Path -LiteralPath $configPath)) { throw "Target config was not found: $configPath" }
$stagedConfigDir = Join-Path $env:TEMP 'opencode'
if (-not (Test-Path -LiteralPath $stagedConfigDir)) { New-Item -ItemType Directory -Path $stagedConfigDir | Out-Null }
$stagedConfig = Join-Path $stagedConfigDir 'TMS570LS3137.ccxml'
Copy-Item -LiteralPath $configPath -Destination $stagedConfig -Force

& (Join-Path $PSScriptRoot 'build-app-to-boot-request-hex.ps1') -Scenario $Scenario -RecordIndex $RecordIndex -Sequence $Sequence -AppVersion $AppVersion -ImageSize $ImageSize -ImageCrc $ImageCrc
if (-not $?) { throw 'Request HEX build failed.' }

$hex = Join-Path $projectRoot 'combined\app_to_boot_request.hex'
$settings = @('--setting', 'FlashEraseSelection=2')
foreach ($b in 0) { for ($s = 0; $s -le 14; $s++) { $settings += @('--setting', "FlashBank$($b)Sector$($s)=false") } }
foreach ($b in 1) { for ($s = 0; $s -le 11; $s++) { $settings += @('--setting', "FlashBank$($b)Sector$($s)=false") } }
for ($s = 0; $s -le 3; $s++) { $settings += @('--setting', "FlashBank7Sector$($s)=false") }
if (-not $AppendOnly.IsPresent) { $settings += @('--setting', 'FlashBank7Sector1=true') }

& $dslite --config=$stagedConfig @settings --flash $hex --verify --verbose
if ($LASTEXITCODE -ne 0) {
    $settings = @('--setting', 'FlashEraseSelection=2', '--setting', 'FlashAutoECCSetting=false', '--setting', 'FlashAlignCombineToggle=false')
    foreach ($b in 0) { for ($s = 0; $s -le 14; $s++) { $settings += @('--setting', "FlashBank$($b)Sector$($s)=false") } }
    foreach ($b in 1) { for ($s = 0; $s -le 11; $s++) { $settings += @('--setting', "FlashBank$($b)Sector$($s)=false") } }
    for ($s = 0; $s -le 3; $s++) { $settings += @('--setting', "FlashBank7Sector$($s)=false") }
    if (-not $AppendOnly.IsPresent) { $settings += @('--setting', 'FlashBank7Sector1=true') }
    & $dslite --config=$stagedConfig @settings --flash $hex --verify --verbose
    if ($LASTEXITCODE -ne 0) { throw "APP_TO_BOOT request flash failed with exit code $LASTEXITCODE" }
}
