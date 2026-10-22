param(
    [string]$Port = 'COM47',
    [int]$Baud = 921600,
    [int]$RestoreMode = 0
)

$ErrorActionPreference = 'Stop'
$serial = [System.IO.Ports.SerialPort]::new($Port, $Baud, 'None', 8, 'One')
$serial.ReadTimeout = 1000
$serial.WriteTimeout = 1000
$armed = $false

function Send-At([string]$command, [int]$timeoutSeconds = 60) {
    $serial.DiscardInBuffer()
    $serial.Write("$command`r`n")
    $response = ''
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    while ($watch.Elapsed.TotalSeconds -lt $timeoutSeconds) {
        $response += $serial.ReadExisting()
        if ($response -match 'SAT>') { break }
        Start-Sleep -Milliseconds 100
    }
    $summary = (($response -split '[\r\n]+') | Where-Object {
        $_ -match '^(STATE=|MIAOYUE_PARAM |OK result=|ERROR |SAT>)'
    }) -join ' | '
    Write-Host "AT_MODE_COMMAND=$command elapsedMs=$($watch.ElapsedMilliseconds) bytes=$($response.Length) RESPONSE=$summary"
    return $response
}

try {
    $serial.Open()
    if ((Send-At 'AT+STATE') -notmatch 'STATE=CONTROL_READY MODE=255' -or
        (Send-At 'AT+MIAOYUETM') -notmatch 'pending=0 dtActive=0') {
        throw 'Board must be control-ready with an empty data-transfer queue'
    }
    $armed = $true
    $states = @('SWEEP', 'RUNNING', 'RUNNING', 'RUNNING', 'TONE', 'CALIBRATING', 'CAPTURING')
    foreach ($mode in 0..6) {
        $started = Send-At "AT+SETMODE=$mode"
        if ($started -notmatch 'OK result=0') {
            throw "Mode $mode did not start"
        }
        Start-Sleep -Milliseconds 700
        $state = Send-At 'AT+STATE'
        if ($state -notmatch "STATE=$($states[$mode]) MODE=$mode") {
            throw "Mode $mode STATE mismatch"
        }
        $telemetry = Send-At 'AT+MIAOYUETM'
        if ($telemetry -notmatch "MIAOYUE_PARAM mode=$mode\s") {
            throw "Mode $mode TM mismatch"
        }
        $stopped = Send-At 'AT+STOP'
        if ($stopped -notmatch 'OK result=0') {
            throw "Mode $mode did not stop"
        }
        $ready = Send-At 'AT+STATE'
        if ($ready -notmatch 'STATE=CONTROL_READY MODE=255') {
            throw "Mode $mode did not return to CONTROL_READY"
        }
        Write-Output "AT_MODE_PASS mode=$mode"
    }

    Start-Sleep -Seconds 2
    $restarted = Send-At 'AT+SETMODE=0' 40
    if ($restarted -notmatch 'OK result=0') { throw 'Mode 0 restart failed' }
    $duplicate = Send-At 'AT+SETMODE=0'
    Write-Output "AT_MODE_DUPLICATE accepted=$($duplicate -match 'OK result=0')"
    $stopped = Send-At 'AT+STOP'
    if ($stopped -notmatch 'OK result=0') { throw 'Mode 0 restart stop failed' }
    $ready = Send-At 'AT+STATE'
    if ($ready -notmatch 'STATE=CONTROL_READY MODE=255') {
        throw 'Final CONTROL_READY missing'
    }
    $stoppedAgain = Send-At 'AT+STOP'
    if ($stoppedAgain -notmatch 'OK result=0') { throw 'Repeated STOP failed' }
    foreach ($invalid in @('8', '255')) {
        $response = Send-At "AT+SETMODE=$invalid"
        if ($response -notmatch 'ERROR bad mode') { throw "Invalid mode $invalid was accepted" }
    }
    $ready = Send-At 'AT+STATE'
    if ($ready -notmatch 'STATE=CONTROL_READY MODE=255') {
        throw 'Invalid mode changed state'
    }
    Write-Output 'AT_MODES_PASS modes=0..6 restart=0 invalid=8,255 repeatedStop=1'
} finally {
    try {
        if ($armed -and $serial.IsOpen) {
            [void](Send-At 'AT+STOP')
            if ((Send-At "AT+SETMODE=$RestoreMode") -notmatch 'OK result=0') {
                throw "Mode $RestoreMode restore failed"
            }
            if ((Send-At 'AT+STOP') -notmatch 'OK result=0') {
                throw 'Restore STOP failed'
            }
            if ((Send-At 'AT+DTCLEAR') -notmatch 'DTCLEAR OK') {
                throw 'Restore DTCLEAR failed'
            }
        }
    } finally {
        if ($serial.IsOpen) { $serial.Close() }
        $serial.Dispose()
    }
}
