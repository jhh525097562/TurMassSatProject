param(
    [ValidateSet('MiaoyueAppA', 'MiaoyueAppB', 'MiaoyueDefault')]
    [string]$Product = 'MiaoyueAppA',

    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',

    [string]$ExpectedVersion,

    [string]$Port = 'COM47',

    [ValidateRange(1200, 4000000)]
    [int]$Baud = 921600,

    [switch]$PrepareViaCan,

    [string]$ControlPort = 'COM47',

    [ValidateRange(0, 600000)]
    [int]$PortOpenDelayMs = 100,

    [ValidateRange(0, 600000)]
    [int]$FrameDelayMs = 500,

    [ValidateRange(0, 600000)]
    [int]$MetadataDelayMs = 5000,

    [ValidateRange(1, 100)]
    [int]$FrameRepeat = 1,

    [ValidateRange(0, 600000)]
    [int]$RepeatDelayMs = 5,

    [ValidateRange(1, 896)]
    [int]$WriteChunkSize = 896,

    [ValidateRange(0, 600000)]
    [int]$WriteChunkDelayMs = 0,

    [switch]$PulseRtsForWrite,

    [switch]$PulseRtsForDataWrite,

    [switch]$MetadataOnly,

    [ValidateRange(0, 255)]
    [int]$PaddingFillByte = 0,

    [ValidateRange(-1, 16777215)]
    [int]$DuplicateDataFrameIndex = -1,

    [ValidateRange(0, 16777214)]
    [int]$DataFrameIndexOffset = 0,

    [switch]$CorruptMetadataImageCrc,

    [ValidateRange(-1, 16777215)]
    [int]$CorruptChecksumFrameIndex = -1,

    [ValidateRange(0, 1000000)]
    [int]$MaxDataFrames = 0,

    [string]$CgtRoot
)

$ErrorActionPreference = 'Stop'

$Rs422FrameSize = 896
$Rs422PayloadSize = 884
$Rs422PayloadOffset = 11
$Rs422ChecksumStartOffset = 4
$Rs422PayloadEndOffset = 894
$Rs422ChecksumOffset = 895

function Find-FirstPath {
    param([string[]]$Paths)
    foreach ($path in $Paths) {
        if ((-not [string]::IsNullOrWhiteSpace($path)) -and (Test-Path -LiteralPath $path)) {
            return (Resolve-Path -LiteralPath $path).Path
        }
    }
    return $null
}

function Write-Be32 {
    param([byte[]]$Data, [int]$Offset, [uint32]$Value)
    $Data[$Offset] = [byte](($Value -shr 24) -band 0xFF)
    $Data[$Offset + 1] = [byte](($Value -shr 16) -band 0xFF)
    $Data[$Offset + 2] = [byte](($Value -shr 8) -band 0xFF)
    $Data[$Offset + 3] = [byte]($Value -band 0xFF)
}

function Read-Be32 {
    param([byte[]]$Data, [int]$Offset)
    return [uint32]((([uint32]$Data[$Offset]) -shl 24) -bor
                    (([uint32]$Data[$Offset + 1]) -shl 16) -bor
                    (([uint32]$Data[$Offset + 2]) -shl 8) -bor
                    ([uint32]$Data[$Offset + 3]))
}

function Get-Crc32 {
    param([byte[]]$Data)
    $mask = [Convert]::ToUInt64('FFFFFFFF', 16)
    $poly = [Convert]::ToUInt64('EDB88320', 16)
    $crc = $mask
    for ($i = 0; $i -lt $Data.Length; $i++) {
        $crc = ($crc -bxor [uint64]$Data[$i]) -band $mask
        for ($bit = 0; $bit -lt 8; $bit++) {
            if (($crc -band 1) -ne 0) {
                $crc = (($crc -shr 1) -bxor $poly) -band $mask
            } else {
                $crc = ($crc -shr 1) -band $mask
            }
        }
    }
    return [uint32](($crc -bxor $mask) -band $mask)
}

function Get-IHexDataBytes {
    param([string]$Path)
    $base = [uint64]0
    $bytes = @{}
    foreach ($line in [System.IO.File]::ReadLines($Path)) {
        if ($line.Length -lt 11 -or $line[0] -ne ':') { continue }
        $len = [Convert]::ToInt32($line.Substring(1, 2), 16)
        $addr = [Convert]::ToInt32($line.Substring(3, 4), 16)
        $type = [Convert]::ToInt32($line.Substring(7, 2), 16)
        if ($type -eq 2) {
            $base = [uint64]([Convert]::ToInt32($line.Substring(9, 4), 16)) * 16
            continue
        }
        if ($type -eq 4) {
            $base = [uint64]([Convert]::ToInt32($line.Substring(9, 4), 16)) * 65536
            continue
        }
        if ($type -eq 0 -and $len -gt 0) {
            for ($i = 0; $i -lt $len; $i++) {
                $absolute = $base + [uint64]$addr + [uint64]$i
                $bytes[$absolute.ToString()] = [Convert]::ToByte($line.Substring(9 + ($i * 2), 2), 16)
            }
        }
    }
    if ($bytes.Count -eq 0) { throw "No HEX data found: $Path" }
    return $bytes
}

function New-UploadFrame {
    param([uint32]$FrameIndex, [byte[]]$Payload, [int]$PayloadLength, [int]$FillByte)
    $frame = New-Object byte[] $Rs422FrameSize
    for ($i = 0; $i -lt $frame.Length; $i++) { $frame[$i] = [byte]$FillByte }
    Write-Be32 $frame 0 0x1ACFFC1D
    $frame[4] = 0x43
    $frame[5] = 0x2A
    $frame[6] = [byte](($FrameIndex -shr 16) -band 0xFF)
    $frame[7] = [byte](($FrameIndex -shr 8) -band 0xFF)
    $frame[8] = [byte]($FrameIndex -band 0xFF)
    $frame[9] = 0x00
    $frame[10] = 0x16
    if ($PayloadLength -gt 0) {
        [Array]::Copy($Payload, 0, $frame, $Rs422PayloadOffset, $PayloadLength)
    }
    $sum = 0
    for ($i = $Rs422ChecksumStartOffset; $i -le $Rs422PayloadEndOffset; $i++) {
        $sum = ($sum + $frame[$i]) -band 0xFF
    }
    $frame[$Rs422ChecksumOffset] = [byte]$sum
    return $frame
}

function Wait-SerialWriteDrain {
    param([System.IO.Ports.SerialPort]$SerialPort, [int]$ByteCount)

    $timeoutMs = if ($SerialPort.WriteTimeout -gt 0) { $SerialPort.WriteTimeout } else { 5000 }
    $deadline = (Get-Date).AddMilliseconds($timeoutMs)
    while ($SerialPort.BytesToWrite -gt 0) {
        if ((Get-Date) -ge $deadline) {
            throw "RS422 serial output did not drain within $timeoutMs ms"
        }
        Start-Sleep -Milliseconds 1
    }
}

function Send-FrameRepeated {
    param(
        [System.IO.Ports.SerialPort]$SerialPort,
        [byte[]]$Frame,
        [int]$RepeatCount,
        [int]$DelayMs,
        [int]$ChunkSize,
        [int]$ChunkDelayMs,
        [bool]$PulseRts
    )

    for ($repeat = 0; $repeat -lt $RepeatCount; $repeat++) {
        if ($PulseRts) { $SerialPort.RtsEnable = $true }
        try {
            for ($offset = 0; $offset -lt $Frame.Length; $offset += $ChunkSize) {
                $count = [Math]::Min($ChunkSize, $Frame.Length - $offset)
                $SerialPort.Write($Frame, $offset, $count)
                Wait-SerialWriteDrain $SerialPort $count
                if (($ChunkDelayMs -gt 0) -and (($offset + $count) -lt $Frame.Length)) {
                    Start-Sleep -Milliseconds $ChunkDelayMs
                }
            }
        } finally {
            if ($PulseRts) { $SerialPort.RtsEnable = $false }
        }
        if ($DelayMs -gt 0) {
            Start-Sleep -Milliseconds $DelayMs
        }
    }
}

if ([string]::IsNullOrWhiteSpace($CgtRoot)) {
    $CgtRoot = Find-FirstPath @(
        'F:\ti\ccs1281\ccs\tools\compiler\ti-cgt-arm_20.2.7.LTS',
        'D:\ti\ccs1281\ccs\tools\compiler\ti-cgt-arm_20.2.7.LTS',
        'C:\ti\ccs1281\ccs\tools\compiler\ti-cgt-arm_20.2.7.LTS'
    )
}
if ([string]::IsNullOrWhiteSpace($CgtRoot)) { throw 'TI CGT root was not found.' }
$objcopy = Join-Path $CgtRoot 'bin\armobjcopy.exe'
if (-not (Test-Path -LiteralPath $objcopy)) { throw "Missing armobjcopy: $objcopy" }

$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$outFile = Join-Path $projectRoot (Join-Path (Join-Path $Configuration $Product) 'tms570ls3137_halcogen_base_570RAM.out')
if (-not (Test-Path -LiteralPath $outFile)) { throw "Missing app output: $outFile" }
$hexFile = Join-Path $env:TEMP ("opencode\{0}_rs422_upload.hex" -f $Product)
New-Item -ItemType Directory -Path (Split-Path -Parent $hexFile) -Force | Out-Null

Write-Host ("RS422 preparing product={0} port={1} baud={2}" -f $Product, $Port, $Baud)
& $objcopy -O ihex $outFile $hexFile
if ($LASTEXITCODE -ne 0) { throw "armobjcopy failed with exit code $LASTEXITCODE" }

$bytesByAddress = Get-IHexDataBytes $hexFile
$addresses = $bytesByAddress.Keys | ForEach-Object { [uint64]$_ } | Sort-Object
$base = [uint64]$addresses[0]
$imageStart = $base + [uint64]0x20
$imageEnd = [uint64]$addresses[$addresses.Count - 1]
$imageSize = [int]($imageEnd - $imageStart + [uint64]1)
$image = New-Object byte[] $imageSize
for ($i = 0; $i -lt $image.Length; $i++) { $image[$i] = [byte]0xFF }
$status = New-Object byte[] 32
for ($i = 0; $i -lt $status.Length; $i++) {
    $status[$i] = [byte]$bytesByAddress[($base + [uint64]$i).ToString()]
}
foreach ($key in $bytesByAddress.Keys) {
    $address = [uint64]$key
    if ($address -ge $imageStart -and $address -le $imageEnd) {
        $image[[int]($address - $imageStart)] = [byte]$bytesByAddress[$key]
    }
}

$entry = Read-Be32 $status 4
$version = Read-Be32 $status 12
if (-not [string]::IsNullOrWhiteSpace($ExpectedVersion)) {
    if ($ExpectedVersion -notmatch '^(\d+)\.(\d+)\.(\d+)$') {
        throw "ExpectedVersion must use Major.Minor.Patch format: $ExpectedVersion"
    }
    $expectedParts = @([int]$Matches[1], [int]$Matches[2], [int]$Matches[3])
    if (@($expectedParts | Where-Object { $_ -gt 255 }).Count -ne 0) {
        throw "ExpectedVersion components must be in range 0..255: $ExpectedVersion"
    }
    $expectedWord = [uint32](($expectedParts[0] -shl 16) -bor ($expectedParts[1] -shl 8) -bor $expectedParts[2])
    if ($version -ne $expectedWord) {
        throw ('Image version mismatch: expected 0x{0:X8}, actual 0x{1:X8}, file={2}' -f $expectedWord, $version, $outFile)
    }
}
$crc = Get-Crc32 $image
$metadataCrc = if ($CorruptMetadataImageCrc.IsPresent) { [uint32]($crc -bxor 1) } else { $crc }
$metadata = New-Object byte[] 20
Write-Be32 $metadata 0 0x4D595550
Write-Be32 $metadata 4 ([uint32]$image.Length)
Write-Be32 $metadata 8 $metadataCrc
Write-Be32 $metadata 12 $entry
Write-Be32 $metadata 16 $version
Write-Host ("RS422 image ready size=0x{0:X} crc=0x{1:X8} metadataCrc=0x{2:X8} entry=0x{3:X8} version=0x{4:X8}" -f $image.Length, $crc, $metadataCrc, $entry, $version)

$portObject = New-Object System.IO.Ports.SerialPort $Port, $Baud, ([System.IO.Ports.Parity]::None), 8, ([System.IO.Ports.StopBits]::One)
$portObject.WriteTimeout = 5000
$portObject.Handshake = [System.IO.Ports.Handshake]::None
$portObject.RtsEnable = $false
$portObject.DtrEnable = $false
$portObject.Open()
try {
    if ($PortOpenDelayMs -gt 0) {
        Start-Sleep -Milliseconds $PortOpenDelayMs
    }
    Write-Host ("RS422 port opened settleMs={0}" -f $PortOpenDelayMs)
    if ($PrepareViaCan.IsPresent) {
        $tester = Join-Path $projectRoot 'tools\gui_tester\gui_tester.exe'
        if (-not (Test-Path -LiteralPath $tester)) { throw "Missing CAN tester: $tester" }
        $control = New-Object System.IO.Ports.SerialPort $ControlPort, $Baud, ([System.IO.Ports.Parity]::None), 8, ([System.IO.Ports.StopBits]::One)
        try {
            $control.Open()
            $control.DiscardInBuffer()
            & $tester can-command 08 prepare
            if ($LASTEXITCODE -ne 0) { throw 'CAN upgrade prepare send failed.' }
            $response = ''
            $watch = [System.Diagnostics.Stopwatch]::StartNew()
            while (($watch.ElapsedMilliseconds -lt 5000) -and ($response -notmatch 'RC OK CMD_08') -and ($response -notmatch 'RC ERR')) {
                Start-Sleep -Milliseconds 50
                $response += $control.ReadExisting()
            }
            if ($response -notmatch 'RC OK CMD_08') { throw "CAN upgrade prepare was not accepted: $response" }
            Write-Host 'CAN upgrade prepare accepted by target.'
        } finally {
            if ($control.IsOpen) { $control.Close() }
            $control.Dispose()
        }
    }
    $frameIndex = [uint32]0
    $frame = New-UploadFrame $frameIndex $metadata $metadata.Length $PaddingFillByte
    if ($CorruptChecksumFrameIndex -eq 0) { $frame[$Rs422ChecksumOffset] = $frame[$Rs422ChecksumOffset] -bxor 1 }
    Write-Host "RS422 sending metadata"
    Send-FrameRepeated $portObject $frame $FrameRepeat $RepeatDelayMs $WriteChunkSize $WriteChunkDelayMs $PulseRtsForWrite.IsPresent
    if ($MetadataOnly.IsPresent) {
        Write-Host ("RS422 metadata-only frame sent product={0} port={1} baud={2} size=0x{3:X} crc=0x{4:X8} entry=0x{5:X8} version=0x{6:X8} frameRepeat={7} repeatDelayMs={8} writeChunkSize={9} writeChunkDelayMs={10} paddingFillByte=0x{11:X2}" -f $Product, $Port, $Baud, $image.Length, $crc, $entry, $version, $FrameRepeat, $RepeatDelayMs, $WriteChunkSize, $WriteChunkDelayMs, $PaddingFillByte)
        return
    }
    Start-Sleep -Milliseconds $MetadataDelayMs
    $frameIndex++
    $offset = 0
    $dataFramesSent = 0
    while ($offset -lt $image.Length) {
        if (($MaxDataFrames -gt 0) -and ($dataFramesSent -ge $MaxDataFrames)) {
            break
        }
        $remaining = $image.Length - $offset
        $chunk = if ($remaining -gt $Rs422PayloadSize) { $Rs422PayloadSize } else { $remaining }
        $payload = New-Object byte[] $chunk
        [Array]::Copy($image, $offset, $payload, 0, $chunk)
        $wireFrameIndex = [uint32]($frameIndex + $DataFrameIndexOffset)
        $frame = New-UploadFrame $wireFrameIndex $payload $chunk $PaddingFillByte
        if ($CorruptChecksumFrameIndex -eq $wireFrameIndex) { $frame[$Rs422ChecksumOffset] = $frame[$Rs422ChecksumOffset] -bxor 1 }
        $repeatCount = if ($wireFrameIndex -eq $DuplicateDataFrameIndex) { 2 } else { $FrameRepeat }
        Send-FrameRepeated $portObject $frame $repeatCount $RepeatDelayMs $WriteChunkSize $WriteChunkDelayMs ($PulseRtsForWrite.IsPresent -or $PulseRtsForDataWrite.IsPresent)
        if (($frameIndex % 32) -eq 0) {
            Write-Host ("RS422 frame sent frame={0} wireFrame={1} offset=0x{2:X}" -f $frameIndex, $wireFrameIndex, $offset)
        }
        Start-Sleep -Milliseconds $FrameDelayMs
        $offset += $chunk
        $frameIndex++
        $dataFramesSent++
    }
} finally {
    $portObject.Close()
}

$streamKind = if (($MaxDataFrames -gt 0) -and ($dataFramesSent -ge $MaxDataFrames) -and ($offset -lt $image.Length)) { 'probe' } else { 'upgrade' }
Write-Host ("RS422 {0} stream sent product={1} port={2} baud={3} size=0x{4:X} crc=0x{5:X8} entry=0x{6:X8} version=0x{7:X8} frames={8} dataFramesSent={9} metadataDelayMs={10} frameDelayMs={11} frameRepeat={12} repeatDelayMs={13} writeChunkSize={14} writeChunkDelayMs={15} duplicateDataFrameIndex={16} dataFrameIndexOffset={17}" -f $streamKind, $Product, $Port, $Baud, $image.Length, $crc, $entry, $version, $frameIndex, $dataFramesSent, $MetadataDelayMs, $FrameDelayMs, $FrameRepeat, $RepeatDelayMs, $WriteChunkSize, $WriteChunkDelayMs, $DuplicateDataFrameIndex, $DataFrameIndexOffset)
