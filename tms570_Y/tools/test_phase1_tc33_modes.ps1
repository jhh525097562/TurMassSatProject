param(
    [string]$Port = 'COM47',
    [int]$Baud = 921600,
    [string]$ExpectedVersion = '',
    [int]$RestoreMode = 0
)

$ErrorActionPreference = 'Stop'
$gui = Join-Path $PSScriptRoot 'gui_tester\gui_tester.exe'
$at = Join-Path $PSScriptRoot 'phase1_at_commands.ps1'
$failures = 0

function Invoke-Checked([string]$Name, [string[]]$Arguments) {
    $output = (& $gui @Arguments 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0) { throw "$Name failed with exit code $LASTEXITCODE : $output" }
    return "$Name $output"
}

function Invoke-At([string]$Commands) {
    $output = (& $at -Port $Port -Baud $Baud -CommandList $Commands) -join "`n"
    Write-Output $output
}

$before = Invoke-At 'AT+VER|AT+STATE|AT+MIAOYUETM'
Write-Output $before
$version = [regex]::Match($before, 'VER=([0-9]+(?:\.[0-9]+)+)').Groups[1].Value
if (-not $version -or ($ExpectedVersion -and $version -ne $ExpectedVersion) -or
    ($before -notmatch 'STATE=CONTROL_READY MODE=255') -or
    ($before -notmatch 'pending=0 dtActive=0')) {
    throw "Board version/state mismatch: version=$version expected=$ExpectedVersion"
}

try {
foreach ($mode in 0..7) {
    try {
        $serial = [System.IO.Ports.SerialPort]::new($Port, $Baud, 'None', 8, 'One')
        $serial.ReadTimeout = 250
        $serial.WriteTimeout = 1000
        $response = ''
        try {
            $serial.Open()
            $serial.DiscardInBuffer()
            $sent = Invoke-Checked "MODE_SEND mode=$mode" @('can-command', '01', [string]$mode)
            Write-Output $sent
            $watch = [System.Diagnostics.Stopwatch]::StartNew()
            while ($watch.Elapsed.TotalSeconds -lt 20) {
                $response += $serial.ReadExisting()
                if (($response -match 'RC OK CMD_01') -or ($response -match 'RC ERR')) { break }
                Start-Sleep -Milliseconds 100
            }
        } finally {
            if ($serial.IsOpen) { $serial.Close() }
            $serial.Dispose()
        }

        $ack = $response -match 'RC OK CMD_01'
        $telemetry = Invoke-Checked "MODE_TM mode=$mode" @('can-tm-read')
        Write-Output $telemetry
        $tmMatch = [regex]::Match($telemetry, 'CAN_TM_PASS mode=(\d+).*bytes=200')
        $tmOk = $tmMatch.Success -and ([int]$tmMatch.Groups[1].Value -eq $mode)
        $state = Invoke-At 'AT+STATE|AT+MIAOYUETM'
        Write-Output $state
        $stateOk = $state -match "MODE=$mode" -or $state -match "mode=$mode"
        Write-Output "MODE_RESULT mode=$mode ack=$ack tm=$tmOk state=$stateOk"
        if (-not ($ack -and $tmOk -and $stateOk)) { $failures++ }
    } finally {
        $stopped = Invoke-At 'AT+STOP|AT+DTCLEAR|AT+STATE'
        Write-Output $stopped
    }
    if ($stopped -notmatch 'STATE=CONTROL_READY MODE=255') {
        Write-Output "MODE_STOP_FAIL mode=$mode"
        $failures++
        break
    }
    Write-Output "MODE_STOP_PASS mode=$mode"
}

Write-Output "TC33_MODES_COMPLETE failures=$failures total=8"
} finally {
    $restored = Invoke-At "AT+SETMODE=$RestoreMode|AT+STOP|AT+DTCLEAR|AT+STATE|AT+MIAOYUETM"
    if (($restored -notmatch 'STATE=CONTROL_READY MODE=255') -or
        ($restored -notmatch 'pending=0 dtActive=0')) {
        throw 'Mode restore did not return to an empty CONTROL_READY state'
    }
    Write-Output "TC33_MODE_RESTORED mode=$RestoreMode"
}
if ($failures -ne 0) { exit 1 }
