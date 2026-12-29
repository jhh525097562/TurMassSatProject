param(
    [string]$Port = 'COM47',
    [int]$Baud = 921600,
    [string]$ExpectedVersion = '',
    [int]$RestoreMode = 0
)

$ErrorActionPreference = 'Stop'
$gui = Join-Path $PSScriptRoot 'gui_tester\gui_tester.exe'
$at = Join-Path $PSScriptRoot 'phase1_at_commands.ps1'
$baseline = 'AT+SETPARAM=6,0,0,0,0,52,19728,52,36524,504308000,126,46,255,255'

function Invoke-Gui([string[]]$Arguments) {
    $output = (& $gui @Arguments 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0) { throw "GUI $($Arguments -join ' ') failed: $output" }
    return $output
}

function Invoke-At([string]$Commands) {
    return ((& $at -Port $Port -Baud $Baud -CommandList $Commands) -join "`n")
}

function Send-And-Listen([string]$Name, [string[]]$Arguments, [int]$TimeoutSeconds = 2) {
    $serial = [System.IO.Ports.SerialPort]::new($Port, $Baud, 'None', 8, 'One')
    $serial.ReadTimeout = 250
    $serial.WriteTimeout = 1000
    try {
        $serial.Open()
        $serial.DiscardInBuffer()
        $sent = Invoke-Gui $Arguments
        $response = ''
        $watch = [System.Diagnostics.Stopwatch]::StartNew()
        while ($watch.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
            $response += $serial.ReadExisting()
            if ($response -match 'RC (OK|ERR)') { break }
            Start-Sleep -Milliseconds 100
        }
        $rc = ([regex]::Matches($response, 'RC (OK|ERR)[^\r\n]*') |
            ForEach-Object { $_.Value }) -join '; '
        if (-not $rc) { $rc = 'none' }
        Write-Output "CASE=$Name SENT=$sent RC=$rc"
    } finally {
        if ($serial.IsOpen) { $serial.Close() }
        $serial.Dispose()
    }
}

$before = Invoke-At 'AT+VER|AT+STATE|AT+MIAOYUETM'
Write-Output $before
$version = [regex]::Match($before, 'VER=([0-9]+(?:\.[0-9]+)+)').Groups[1].Value
$versionPattern = 'VER=' + [regex]::Escape($version)
if (-not $version -or ($ExpectedVersion -and $version -ne $ExpectedVersion) -or
    ($before -notmatch 'STATE=CONTROL_READY MODE=255') -or
    ($before -notmatch 'pending=0 dtActive=0') -or
    ($before -notmatch 'rate=6 freqHz=504308000 rxGain=126 txGain=46 antMask=255 rfMask=255') -or
    ($before -notmatch 's2len=52 s2gap=19728 s3len=52 s3gap=36524')) {
    throw 'Board is not at the expected baseline.'
}
$initialTm = Invoke-Gui @('can-tm-read')
$initialRateMatch = [regex]::Match($initialTm, 'CAN_TM_PASS mode=255 rate=(\d+)')
if (-not $initialRateMatch.Success) { throw "Cannot establish CAN telemetry baseline: $initialTm" }
$initialRate = [int]$initialRateMatch.Groups[1].Value
$nextRate = ($initialRate + 1) % 3
Write-Output "CC-03_INITIAL $initialTm nextRate=$nextRate"

try {
    $badReset = Send-And-Listen 'TC-07-invalid-dlc' @(
        'can-raw','0x4A8','7','0x76','0x07','0','0xAA','0xAA','0xAA','0xAA')
    Write-Output $badReset
    if ($badReset -match 'RC OK CMD_07') { throw 'Invalid reset frame was accepted.' }
    $state = Invoke-At 'AT+VER|AT+STATE'
    Write-Output $state
    if (($state -notmatch $versionPattern) -or
        ($state -notmatch 'STATE=CONTROL_READY MODE=255')) {
        throw 'Invalid reset frame changed the running state.'
    }
    Write-Output 'TC-07_INVALID_PASS'

    $badUpgrade = Send-And-Listen 'TC-08-invalid-param' @(
        'can-raw','0x4A8','8','0x76','0x08','3','0xAA','0xAA','0xAA','0xAA','0xAA')
    Write-Output $badUpgrade
    if ($badUpgrade -notmatch 'RC ERR reason=') { throw 'Invalid upgrade parameter was not rejected.' }
    $state = Invoke-At 'AT+STATE'
    Write-Output $state
    if ($state -notmatch 'STATE=CONTROL_READY MODE=255') { throw 'Invalid upgrade parameter changed state.' }
    Write-Output 'TC-08_INVALID_PASS'

    $badData = Send-And-Listen 'TC-09-param-2' @(
        'can-raw','0x4A8','8','0x76','0x09','2','0xAA','0xAA','0xAA','0xAA','0xAA')
    Write-Output $badData
    if ($badData -notmatch 'RC ERR reason=') { throw 'Data transfer parameter 2 was not rejected.' }
    $state = Invoke-At 'AT+MIAOYUETM'
    Write-Output $state
    if ($state -notmatch 'pending=0 dtActive=0') { throw 'Invalid data transfer changed state.' }
    Write-Output 'TC-09_PARAM2_PASS'

    $rollback = Send-And-Listen 'TC-12-reserved' @(
        'can-raw','0x4A8','8','0x76','0x0C','0','0xAA','0xAA','0xAA','0xAA','0xAA')
    Write-Output $rollback
    if ($rollback -notmatch 'RC ERR reason=unsupported') { throw 'Reserved rollback command was not rejected.' }
    $state = Invoke-At 'AT+VER|AT+STATE'
    Write-Output $state
    if (($state -notmatch $versionPattern) -or
        ($state -notmatch 'STATE=CONTROL_READY MODE=255')) { throw 'Reserved rollback changed state.' }
    Write-Output 'TC-12_RESERVED_PASS'

    $wrongId = Send-And-Listen 'CC-03-wrong-id' @(
        'can-raw','0x4B0','8','0x76','0x02','1','0xAA','0xAA','0xAA','0xAA','0xAA')
    $badDlc = Send-And-Listen 'CC-03-bad-dlc' @(
        'can-raw','0x4A8','7','0x76','0x02','1','0xAA','0xAA','0xAA','0xAA')
    $badMarker = Send-And-Listen 'CC-03-bad-marker' @(
        'can-raw','0x4A8','8','0x75','0x02','1','0xAA','0xAA','0xAA','0xAA','0xAA')
    $badParam = Send-And-Listen 'CC-03-bad-param' @(
        'can-raw','0x4A8','8','0x76','0x02','3','0xAA','0xAA','0xAA','0xAA','0xAA')
    Write-Output $wrongId
    Write-Output $badDlc
    Write-Output $badMarker
    Write-Output $badParam
    if (($wrongId -match 'RC OK CMD_02') -or ($badDlc -match 'RC OK CMD_02') -or
        ($badMarker -match 'RC OK CMD_02') -or ($badParam -notmatch 'RC ERR reason=')) {
        throw 'An invalid CC-03 frame was accepted or not rejected.'
    }
    $tm = Invoke-Gui @('can-tm-read')
    Write-Output "CC-03_BEFORE $tm"
    if ($tm -notmatch "CAN_TM_PASS mode=255 rate=$initialRate") {
        throw 'CC-03 invalid frames changed rate.'
    }

    $valid = Send-And-Listen 'CC-03-valid-after-errors' @('can-command','02',[string]$nextRate)
    Write-Output $valid
    if ($valid -notmatch 'RC OK CMD_02') { throw 'Valid rate command was not accepted.' }
    $start = Send-And-Listen 'CC-03-apply' @('can-command','01','1') 15
    Write-Output $start
    if ($start -notmatch 'RC OK CMD_01') { throw 'Valid mode command was not accepted.' }
    $tm = Invoke-Gui @('can-tm-read')
    Write-Output "CC-03_AFTER $tm"
    if ($tm -notmatch "CAN_TM_PASS mode=1 rate=$nextRate") {
        throw 'CC-03 legal frame did not take effect.'
    }
    Write-Output 'CC-03_PASS'
} finally {
    $restored = Invoke-At "AT+STOP|$baseline|AT+SETMODE=$RestoreMode|AT+STOP|AT+DTCLEAR|AT+VER|AT+STATE|AT+MIAOYUETM"
    Write-Output $restored
    if (($restored -notmatch $versionPattern) -or
        ($restored -notmatch 'STATE=CONTROL_READY MODE=255') -or
        ($restored -notmatch 'pending=0 dtActive=0')) {
        throw 'Board baseline was not restored.'
    }
    Write-Output 'TC33_NEGATIVE_BASELINE_RESTORED'
}
