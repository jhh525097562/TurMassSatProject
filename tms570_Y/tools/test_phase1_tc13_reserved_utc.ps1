param(
    [string]$Tester = '.\tools\gui_tester\gui_tester.exe',
    [string]$Port = 'COM47',
    [string]$Rs422Port = 'COM41',
    [int]$Baud = 921600
)

$ErrorActionPreference = 'Stop'
$baseline = [uint32]0x12349000
$alternate = [Convert]::ToUInt32('87654321', 16)
$utc = @(
    '170', '17',
    [string]($baseline -band 0xFF),
    [string](($baseline -shr 8) -band 0xFF),
    [string](($baseline -shr 16) -band 0xFF),
    [string](($baseline -shr 24) -band 0xFF),
    '0', '0'
)

$sent = (& $Tester 'can-raw' '0x500' '8' @utc | Out-String).Trim()
if (($LASTEXITCODE -ne 0) -or ($sent -notmatch 'CAN_RAW_SENT')) {
    throw "UTC baseline broadcast failed: $sent"
}
Write-Output "TC13_UTC_BASELINE seconds=0x$($baseline.ToString('X8'))"

$serial = [System.IO.Ports.SerialPort]::new($Port, $Baud, 'None', 8, 'One')
$serial.ReadTimeout = 1000
$serial.WriteTimeout = 1000
try {
    $serial.Open()
    $serial.DiscardInBuffer()
    $sent = (& $Tester 'can-command' '0D' '0x87654321' | Out-String).Trim()
    if (($LASTEXITCODE -ne 0) -or ($sent -notmatch 'CAN_COMMAND_SENT')) {
        throw "Reserved UTC command send failed: $sent"
    }
    $response = ''
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    while ($watch.Elapsed.TotalSeconds -lt 8) {
        $response += $serial.ReadExisting()
        if ($response -match 'RC ERR') { break }
        Start-Sleep -Milliseconds 100
    }
    Write-Output "TC13_RESPONSE=$($response.Trim() -replace '[\r\n]+', ' | ')"
    if ($response -notmatch 'RC ERR reason=unsupported command=0x0D') {
        throw 'Reserved UTC command was not rejected'
    }
} finally {
    if ($serial.IsOpen) { $serial.Close() }
    $serial.Dispose()
}

$record = (& $Tester 'dt-smoke' $Port $Rs422Port ([string]$Baud) 'tc13_reserved_utc' | Out-String)
if (($LASTEXITCODE -ne 0) -or ($record -notmatch 'DT_SMOKE_PASS')) {
    throw "Record capture failed: $record"
}
$match = [regex]::Match($record, 'hex=(?:[0-9A-F]{2} ){12}([0-9A-F]{2}) ([0-9A-F]{2}) ([0-9A-F]{2}) ([0-9A-F]{2})')
if (-not $match.Success) { throw 'Record timestamp not found' }
$actual = [Convert]::ToUInt32(($match.Groups[1..4] | ForEach-Object Value) -join '', 16)
$delta = ([uint64]$actual + [uint64]4294967296 - [uint64]$baseline) % [uint64]4294967296
Write-Output "TC13_RECORD timestamp=0x$($actual.ToString('X8')) baseline=0x$($baseline.ToString('X8')) alternate=0x$($alternate.ToString('X8')) delta=$delta"
if ($delta -gt 20) { throw "Reserved UTC command changed time base: delta=$delta" }
Write-Output 'TC13_RESERVED_UTC_PASS'
