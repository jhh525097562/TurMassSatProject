param(
    [string]$ControlPort = 'COM47',
    [string]$Rs422Port = 'COM41',
    [int]$Baud = 921600,
    [string]$Tester = '.\tools\gui_tester\gui_tester.exe'
)

$ErrorActionPreference = 'Stop'
$control = [System.IO.Ports.SerialPort]::new($ControlPort, $Baud, 'None', 8, 'One')
$receiver = [System.IO.Ports.SerialPort]::new($Rs422Port, $Baud, 'None', 8, 'One')
$control.ReadTimeout = 1000
$receiver.ReadTimeout = 1000
$started = $false
$allowClear = $false

function Send-At([string]$command) {
    $control.DiscardInBuffer()
    $control.Write("$command`r`n")
    Start-Sleep -Milliseconds 550
    $response = $control.ReadExisting()
    Write-Host "AT_COMMAND=$command RESPONSE=$($response.Trim() -replace '[\r\n]+', ' | ')"
    if ($response -notmatch '\bOK(?: result=0)?\b') {
        throw "AT command failed: $command"
    }
    return $response
}

function Send-Can([string]$value) {
    $result = (& $Tester 'can-command' '09' $value | Out-String).Trim()
    Write-Host $result
    if (($LASTEXITCODE -ne 0) -or ($result -notmatch 'CAN_COMMAND_SENT')) {
        throw "CAN data transfer command failed: $value"
    }
}

try {
    $control.Open()
    $receiver.Open()
    $preflight = Send-At 'AT+MIAOYUETM'
    if ($preflight -notmatch 'pending=0 dtActive=0') {
        throw 'Data-transfer queue is not empty; refusing to clear it'
    }
    $allowClear = $true
    [void](Send-At 'AT+DTCLEAR')
    $receiver.DiscardInBuffer()
    $receiver.Close()
    Write-Output "DT08_RECEIVER_PAUSED port_closed=$Rs422Port"
    Send-Can '1'
    $started = $true
    [void](Send-At 'AT+DTWRITE=S,113,dt08_during_pause')
    Start-Sleep -Milliseconds 1000
    $receiver.Open()
    $receiver.DiscardInBuffer()
    Write-Output "DT08_RECEIVER_RESUMED port_open=$Rs422Port"
    [void](Send-At 'AT+DTWRITE=S,114,dt08_after_resume')
    $bytes = [System.Collections.Generic.List[byte]]::new()
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    while (($bytes.Count -lt 896) -and ($watch.ElapsedMilliseconds -lt 5000)) {
        $available = $receiver.BytesToRead
        if ($available -gt 0) {
            $chunk = New-Object byte[] $available
            $read = $receiver.Read($chunk, 0, $chunk.Length)
            for ($i = 0; $i -lt $read; $i++) { $bytes.Add($chunk[$i]) }
        } else {
            Start-Sleep -Milliseconds 10
        }
    }
    if ($bytes.Count -lt 896) { throw "RS422 recovery timeout, bytes=$($bytes.Count)" }
    $raw = $bytes.ToArray()
    $sync = [byte[]]@(0x1A, 0xCF, 0xFC, 0x1D)
    for ($i = 0; $i -lt 4; $i++) {
        if ($raw[$i] -ne $sync[$i]) { throw "RS422 frame sync mismatch at byte=$i" }
    }
    $length = ([int]$raw[10] -shl 8) -bor $raw[11]
    $payloadText = [System.Text.Encoding]::ASCII.GetString($raw, 20, 17)
    if (($length -lt 25) -or ($payloadText -ne 'dt08_after_resume')) {
        throw "Recovered frame content mismatch length=$length payload=$payloadText"
    }
    $sequence = ([int]$raw[6] -shl 16) -bor ([int]$raw[7] -shl 8) -bor $raw[8]
    Write-Output "DT08_PAUSE_PASS sequence=$sequence frame_bytes=896 payload=$payloadText"
} finally {
    if ($started) { try { Send-Can '0' } catch { Write-Error $_ } }
    if ($allowClear -and $control.IsOpen) {
        try { [void](Send-At 'AT+DTCLEAR') } catch { Write-Error $_ }
    }
    if ($receiver.IsOpen) { $receiver.Close() }
    if ($control.IsOpen) { $control.Close() }
    $receiver.Dispose()
    $control.Dispose()
}
