param(
    [string]$Port = 'COM47',
    [int]$Baud = 921600,
    [Parameter(Mandatory = $true)][string]$CommandList,
    [int]$TimeoutSeconds = 45
)

$ErrorActionPreference = 'Stop'
$serial = [System.IO.Ports.SerialPort]::new($Port, $Baud, 'None', 8, 'One')
$serial.ReadTimeout = 1000
$serial.WriteTimeout = 1000

try {
    $serial.Open()
    foreach ($command in $CommandList.Split('|')) {
        if ([string]::IsNullOrWhiteSpace($command)) { throw 'Empty AT command' }
        $serial.DiscardInBuffer()
        $serial.Write("$command`r`n")
        $response = ''
        $watch = [System.Diagnostics.Stopwatch]::StartNew()
        while ($watch.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
            $response += $serial.ReadExisting()
            if ($response -match 'SAT>') { break }
            Start-Sleep -Milliseconds 100
        }
        Write-Output "COMMAND=$command"
        $meaningfulLines = ($response -split '[\r\n]+') | Where-Object {
            $_ -and $_ -notmatch '^\s*(?:\[\d+\]|\d+\s+\[)'
        }
        Write-Output ($meaningfulLines -join "`n")
        if ($response -notmatch 'SAT>') { throw "AT response timeout: $command" }
        if ($response -match '(?m)^ERROR\b') { throw "AT command rejected: $command" }
    }
} finally {
    if ($serial.IsOpen) { $serial.Close() }
    $serial.Dispose()
}
