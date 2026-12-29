param(
    [int]$Count = 100,
    [string]$Tester = '.\tools\gui_tester\gui_tester.exe',
    [string]$ControlPort = 'COM47',
    [string]$Rs422Port = 'COM41',
    [int]$Baud = 921600
)

$ErrorActionPreference = 'Stop'
$baseSeconds = [uint32]0x12346000
$broadcasts = 0
$polls = 0

for ($index = 0; $index -lt $Count; $index++) {
    $start = Get-Date
    $seconds = [uint32]($baseSeconds + $index)
    $bytes = @(
        '0xAA', '0x11',
        [string]($seconds -band 0xFF),
        [string](($seconds -shr 8) -band 0xFF),
        [string](($seconds -shr 16) -band 0xFF),
        [string](($seconds -shr 24) -band 0xFF),
        '0', '0'
    )
    $result = (& $Tester 'can-raw' '0x500' '8' @bytes | Out-String).Trim()
    if (($LASTEXITCODE -ne 0) -or ($result -notmatch 'CAN_RAW_SENT')) {
        throw "UTC broadcast failed at index=$index : $result"
    }
    $broadcasts++
    if ((($index + 1) % 10) -eq 0) {
        $result = (& $Tester 'can-tm-read' | Out-String).Trim()
        if (($LASTEXITCODE -ne 0) -or ($result -notmatch 'CAN_TM_PASS')) {
            throw "Telemetry poll failed at index=$index : $result"
        }
        $polls++
        Write-Output "UTC_PROGRESS broadcasts=$broadcasts polls=$polls seconds=0x$($seconds.ToString('X8')) $result"
    }
    $remaining = 1000 - [int]((Get-Date) - $start).TotalMilliseconds
    if ($remaining -gt 0) { Start-Sleep -Milliseconds $remaining }
}

$result = (& $Tester 'dt-smoke' $ControlPort $Rs422Port ([string]$Baud) "utc_burst_$Count" | Out-String)
if (($LASTEXITCODE -ne 0) -or ($result -notmatch 'DT_SMOKE_PASS')) {
    throw "UTC record capture failed: $result"
}
$match = [regex]::Match($result, 'hex=(?:[0-9A-F]{2} ){12}([0-9A-F]{2}) ([0-9A-F]{2}) ([0-9A-F]{2}) ([0-9A-F]{2})')
if (-not $match.Success) { throw 'UTC record timestamp not found' }
$actual = [Convert]::ToUInt32(($match.Groups[1..4] | ForEach-Object Value) -join '', 16)
$minimum = [uint32]($baseSeconds + $Count - 1)
$maximum = [uint32]($minimum + 15)
Write-Output "UTC_RECORD timestamp=0x$($actual.ToString('X8')) expected=0x$($minimum.ToString('X8'))..0x$($maximum.ToString('X8'))"
if (($actual -lt $minimum) -or ($actual -gt $maximum)) {
    throw 'UTC record timestamp outside expected range'
}
Write-Output "UTC_BURST_PASS broadcasts=$broadcasts polls=$polls record_timestamp=0x$($actual.ToString('X8'))"
