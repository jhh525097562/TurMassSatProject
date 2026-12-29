param(
    [string]$Port = 'COM47',
    [int]$Baud = 921600
)

$ErrorActionPreference = 'Stop'
$gui = Join-Path $PSScriptRoot 'gui_tester\gui_tester.exe'
$serial = [System.IO.Ports.SerialPort]::new($Port, $Baud, 'None', 8, 'One')
$serial.ReadTimeout = 250
$serial.WriteTimeout = 1000
$prepared = $false

function Invoke-Control([string]$Command, [string]$Argument, [string]$Expected) {
    $serial.DiscardInBuffer()
    $arguments = @('can-command', $Command)
    if ($Argument) { $arguments += $Argument }
    $process = Start-Process -FilePath $gui -ArgumentList $arguments `
        -Wait -PassThru -WindowStyle Hidden
    if ($process.ExitCode -ne 0) { throw "CAN command $Command failed: $($process.ExitCode)" }
    $response = ''
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    while ($watch.Elapsed.TotalSeconds -lt 8) {
        $response += $serial.ReadExisting()
        if (($response -match [regex]::Escape($Expected)) -or ($response -match 'RC ERR')) { break }
        Start-Sleep -Milliseconds 100
    }
    Write-Output "CAN_$Command RESPONSE=$($response.Trim() -replace '[\r\n]+', ' | ')"
    if ($response -notmatch [regex]::Escape($Expected)) { throw "Expected $Expected after CAN $Command" }
}

try {
    $serial.Open()
    Invoke-Control '08' 'prepare' 'RC OK CMD_08'
    $prepared = $true
    Start-Sleep -Seconds 12
    Invoke-Control '08' 'prepare' 'RC OK CMD_08'
    Invoke-Control '10' '' 'RC OK CMD_10'
    $prepared = $false
    Write-Output 'UPGRADE_PRE_METADATA_BOARD_RETRY_PASS'
} finally {
    if ($prepared -and $serial.IsOpen) {
        try { Invoke-Control '10' '' 'RC OK CMD_10' } catch { Write-Warning "Upgrade exit failed: $_" }
    }
    if ($serial.IsOpen) { $serial.Close() }
    $serial.Dispose()
}
