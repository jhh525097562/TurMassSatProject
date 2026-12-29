param(
    [string]$Tester = '.\tools\gui_tester\gui_tester.exe',
    [string]$ControlPort = 'COM47',
    [string]$Rs422Port = 'COM41',
    [int]$Baud = 921600
)

$ErrorActionPreference = 'Stop'
$script:recordIndex = 0

function Send-Utc([uint32]$seconds, [int]$length = 8, [int]$type = 0xAA, [int]$state = 0x11) {
    $bytes = @(
        [string]$type, [string]$state,
        [string]($seconds -band 0xFF),
        [string](($seconds -shr 8) -band 0xFF),
        [string](($seconds -shr 16) -band 0xFF),
        [string](($seconds -shr 24) -band 0xFF),
        '0', '0'
    )[0..($length - 1)]
    $result = (& $Tester 'can-raw' '0x500' ([string]$length) @bytes | Out-String).Trim()
    if (($LASTEXITCODE -ne 0) -or ($result -notmatch 'CAN_RAW_SENT')) {
        throw "UTC send failed: $result"
    }
    Write-Output "UTC_SENT type=0x$($type.ToString('X2')) state=0x$($state.ToString('X2')) dlc=$length seconds=0x$($seconds.ToString('X8'))"
}

function Capture-Utc([string]$label, [uint32]$expected, [uint32]$maxDelta = 15) {
    $script:recordIndex++
    $result = (& $Tester 'dt-smoke' $ControlPort $Rs422Port ([string]$Baud) "utc_edge_$script:recordIndex" | Out-String)
    if (($LASTEXITCODE -ne 0) -or ($result -notmatch 'DT_SMOKE_PASS')) {
        throw "UTC record capture failed: $label $result"
    }
    $match = [regex]::Match($result, 'hex=(?:[0-9A-F]{2} ){12}([0-9A-F]{2}) ([0-9A-F]{2}) ([0-9A-F]{2}) ([0-9A-F]{2})')
    if (-not $match.Success) { throw "UTC timestamp missing: $label" }
    $actual = [Convert]::ToUInt32(($match.Groups[1..4] | ForEach-Object Value) -join '', 16)
    $delta = ([uint64]$actual + [uint64]4294967296 - [uint64]$expected) % [uint64]4294967296
    Write-Output "UTC_EDGE label=$label timestamp=0x$($actual.ToString('X8')) base=0x$($expected.ToString('X8')) delta=$delta"
    if ($delta -gt $maxDelta) { throw "UTC timestamp mismatch: $label delta=$delta" }
}

$baseline = [uint32]0x12347000
Send-Utc $baseline
Send-Utc ([Convert]::ToUInt32('98765000', 16)) 7
Send-Utc ([Convert]::ToUInt32('98765000', 16)) 8 0xBB
Capture-Utc 'bad_length_and_type_ignored' $baseline

Send-Utc ([uint32]0) 8 0xAA 0x22
Capture-Utc 'zero_seconds' ([uint32]0)

Send-Utc ([Convert]::ToUInt32('FFFFFFFF', 16))
Capture-Utc 'uint32_wrap' ([Convert]::ToUInt32('FFFFFFFF', 16))

$lateBase = [uint32]0x12348000
Send-Utc $lateBase
Send-Utc $lateBase
Send-Utc ([uint32]($lateBase - 10))
Capture-Utc 'duplicate_then_late_applied' ([uint32]($lateBase - 10))
Write-Output 'UTC_EDGES_PASS invalid_rejected=2 boundary=2 duplicate=accepted late=accepted'
