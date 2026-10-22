param([string]$Port = 'COM47', [int]$Baud = 921600,
      [int]$RestoreMode = 0)

$ErrorActionPreference = 'Stop'
$serial = [System.IO.Ports.SerialPort]::new($Port, $Baud, 'None', 8, 'One')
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
        $_ -match '^(OK result=|ERROR result=|STATE=|ACM |ACM_RESULT |SAT>)'
    }) -join ' | '
    Write-Host "AT_ACM_COMMAND=$command elapsedMs=$($watch.ElapsedMilliseconds) bytes=$($response.Length) RESPONSE=$summary"
    return $response
}

try {
    $serial.Open()
    if ((Send-At 'AT+STATE') -notmatch 'STATE=CONTROL_READY MODE=255' -or
        (Send-At 'AT+MIAOYUETM') -notmatch 'pending=0 dtActive=0') {
        throw 'Board must be control-ready with an empty data-transfer queue'
    }
    $armed = $true
    $started = Send-At 'AT+SETMODE=1'
    if ($started -notmatch 'OK result=0') { throw 'Mode 1 did not start' }
    $state = Send-At 'AT+STATE'
    if ($state -notmatch 'STATE=RUNNING MODE=1') { throw 'Mode 1 not running' }
    $baseline = Send-At 'AT+TM'
    if ($baseline -notmatch 'ACM pending=\d+ running=\d+ completed=(\d+) last=-?\d+') {
        throw 'ACM completion baseline not observable'
    }
    $completedBefore = [int]$Matches[1]
    $accepted = Send-At 'AT+ACM'
    if ($accepted -notmatch 'OK result=1') { throw 'ACM request not accepted while running' }
    $completedNow = $false
    for ($attempt = 0; $attempt -lt 12; $attempt++) {
        Start-Sleep -Seconds 1
        $tm = Send-At 'AT+TM'
        if ($tm -match 'ACM pending=(\d+) running=(\d+) completed=(\d+) last=(-?\d+)') {
            Write-Output "AT_ACM_STATE pending=$($Matches[1]) running=$($Matches[2]) completed=$($Matches[3]) last=$($Matches[4])"
            if ([int]$Matches[3] -gt $completedBefore) {
                $completedNow = $true
                break
            }
        }
    }
    if (-not $completedNow) { throw 'ACM completion count did not increase' }
    Write-Output "AT_ACM_OBSERVATION_PASS request=accepted completedBefore=$completedBefore"
} finally {
    try {
        if ($armed -and $serial.IsOpen) {
            if ((Send-At 'AT+STOP') -notmatch 'OK result=0') { throw 'STOP failed' }
            if ((Send-At "AT+SETMODE=$RestoreMode") -notmatch 'OK result=0') {
                throw "Mode $RestoreMode restore failed"
            }
            if ((Send-At 'AT+STOP') -notmatch 'OK result=0') { throw 'Restore STOP failed' }
            if ((Send-At 'AT+DTCLEAR') -notmatch 'DTCLEAR OK') { throw 'Restore DTCLEAR failed' }
        }
    } finally {
        if ($serial.IsOpen) { $serial.Close() }
        $serial.Dispose()
    }
}
