param(
    [string]$Port = 'COM6',
    [int]$Baud = 921600,
    [int]$Count = 243,
    [int]$FrameIndex = 0,
    [int]$FrameDelayMs = 0,
    [ValidateRange(0, 255)]
    [int]$PayloadByte = 0x55
)

$ErrorActionPreference = 'Stop'

function Write-Be32 {
    param([byte[]]$Data, [int]$Offset, [uint32]$Value)
    $Data[$Offset] = [byte](($Value -shr 24) -band 0xFF)
    $Data[$Offset + 1] = [byte](($Value -shr 16) -band 0xFF)
    $Data[$Offset + 2] = [byte](($Value -shr 8) -band 0xFF)
    $Data[$Offset + 3] = [byte]($Value -band 0xFF)
}

function New-Frame {
    param([uint32]$Index, [byte]$Fill)
    $frame = New-Object byte[] 896
    for ($i = 0; $i -lt $frame.Length; $i++) { $frame[$i] = $Fill }
    Write-Be32 $frame 0 0x1ACFFC1D
    $frame[4] = 0x43
    $frame[5] = 0x2A
    $frame[6] = [byte](($Index -shr 16) -band 0xFF)
    $frame[7] = [byte](($Index -shr 8) -band 0xFF)
    $frame[8] = [byte]($Index -band 0xFF)
    $frame[9] = 0x00
    $frame[10] = 0x16
    $sum = 0
    for ($i = 4; $i -le 894; $i++) { $sum = ($sum + $frame[$i]) -band 0xFF }
    $frame[895] = [byte]$sum
    return $frame
}

$serial = New-Object System.IO.Ports.SerialPort $Port, $Baud, ([System.IO.Ports.Parity]::None), 8, ([System.IO.Ports.StopBits]::One)
$serial.Handshake = [System.IO.Ports.Handshake]::None
$serial.RtsEnable = $false
$serial.DtrEnable = $false
$serial.WriteTimeout = 5000
$frame = New-Frame ([uint32]$FrameIndex) ([byte]$PayloadByte)

$serial.Open()
try {
    for ($i = 0; $i -lt $Count; $i++) {
        $serial.Write($frame, 0, $frame.Length)
        while ($serial.BytesToWrite -gt 0) { Start-Sleep -Milliseconds 1 }
        if ($FrameDelayMs -gt 0) { Start-Sleep -Milliseconds $FrameDelayMs }
    }
} finally {
    $serial.Close()
}

"RS422_DIAGNOSTIC_FRAMES_SENT port=$Port baud=$Baud count=$Count index=$FrameIndex delayMs=$FrameDelayMs payload=0x{0:X2}" -f $PayloadByte
