param(
    [string]$CgtRoot,
    [string]$AppImage = 'Debug/tms570ls3137_halcogen_base_570RAM.out',
    [string]$OutputDirectory = 'combined'
)

$ErrorActionPreference = 'Stop'

function Find-FirstPath {
    param([string[]]$Paths)

    foreach ($path in $Paths) {
        if ((-not [string]::IsNullOrWhiteSpace($path)) -and (Test-Path -LiteralPath $path)) {
            return (Resolve-Path -LiteralPath $path).Path
        }
    }
    return $null
}

function Require-File {
    param([string]$Path)

    if (-not (Test-Path -LiteralPath $Path)) {
        throw "Missing file: $Path"
    }
}

function Get-IHexSegments {
    param([string]$Path)

    $base = [uint64]0
    $segments = New-Object System.Collections.Generic.List[object]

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
            $start = $base + [uint64]$addr
            $end = $start + [uint64]$len - 1
            $segments.Add([pscustomobject]@{ Min = $start; Max = $end })
        }
    }

    if ($segments.Count -eq 0) {
        throw "No data records found in $Path"
    }

    $sorted = $segments | Sort-Object Min, Max
    $merged = New-Object System.Collections.Generic.List[object]
    foreach ($seg in $sorted) {
        if ($merged.Count -eq 0) {
            $merged.Add([pscustomobject]@{ Min = $seg.Min; Max = $seg.Max })
            continue
        }

        $last = $merged[$merged.Count - 1]
        if ($seg.Min -le ($last.Max + 1)) {
            if ($seg.Max -gt $last.Max) { $last.Max = $seg.Max }
        } else {
            $merged.Add([pscustomobject]@{ Min = $seg.Min; Max = $seg.Max })
        }
    }

    return $merged
}

function Format-IHexSegments {
    param($Segments)

    (($Segments | ForEach-Object { '0x{0:X8}..0x{1:X8}' -f $_.Min, $_.Max }) -join ', ')
}

function Assert-NoOverlap {
    param(
        [string]$AName,
        $ASegments,
        [string]$BName,
        $BSegments
    )

    foreach ($a in $ASegments) {
        foreach ($b in $BSegments) {
            if ($a.Min -le $b.Max -and $b.Min -le $a.Max) {
                throw ('HEX ranges overlap: {0}=0x{1:X8}..0x{2:X8}, {3}=0x{4:X8}..0x{5:X8}' -f $AName, $a.Min, $a.Max, $BName, $b.Min, $b.Max)
            }
        }
    }
}

function Assert-SegmentsInRange {
    param(
        [string]$Name,
        $Segments,
        [uint64]$Minimum,
        [uint64]$Maximum
    )

    foreach ($segment in $Segments) {
        if ($segment.Min -ge [uint64]4026531840) { continue }
        if (($segment.Min -lt $Minimum) -or ($segment.Max -gt $Maximum)) {
            throw ('{0} segment is outside 0x{1:X8}..0x{2:X8}: 0x{3:X8}..0x{4:X8}' -f $Name, $Minimum, $Maximum, $segment.Min, $segment.Max)
        }
    }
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

    return $bytes
}

function New-IHexRecord {
    param(
        [int]$Address,
        [byte[]]$Data
    )

    $sum = $Data.Length + (($Address -shr 8) -band 0xFF) + ($Address -band 0xFF)
    $payload = ''
    foreach ($b in $Data) {
        $sum += $b
        $payload += '{0:X2}' -f $b
    }
    $checksum = ((-$sum) -band 0xFF)
    return ':{0:X2}{1:X4}00{2}{3:X2}' -f $Data.Length, $Address, $payload, $checksum
}

function New-IHexElaRecord {
    param([int]$Upper16)

    $b0 = ($Upper16 -shr 8) -band 0xFF
    $b1 = $Upper16 -band 0xFF
    $sum = 2 + 4 + $b0 + $b1
    $checksum = ((-$sum) -band 0xFF)
    return ':02000004{0:X4}{1:X2}' -f $Upper16, $checksum
}

function Get-Crc32 {
    param([byte[]]$Data)

    [uint32]$crc = [uint32]::MaxValue
    foreach ($value in $Data) {
        $crc = [uint32]($crc -bxor [uint32]$value)
        for ($bit = 0; $bit -lt 8; $bit++) {
            if (($crc -band 1) -ne 0) {
                $crc = [uint32](($crc -shr 1) -bxor [uint32]3988292384)
            } else {
                $crc = [uint32]($crc -shr 1)
            }
        }
    }
    return [uint32]($crc -bxor [uint32]::MaxValue)
}

function Add-Be16 {
    param([System.Collections.Generic.List[byte]]$Bytes, [uint16]$Value)
    $Bytes.Add([byte](($Value -shr 8) -band 0xFF))
    $Bytes.Add([byte]($Value -band 0xFF))
}

function Add-Be32 {
    param([System.Collections.Generic.List[byte]]$Bytes, [uint32]$Value)
    $Bytes.Add([byte](($Value -shr 24) -band 0xFF))
    $Bytes.Add([byte](($Value -shr 16) -band 0xFF))
    $Bytes.Add([byte](($Value -shr 8) -band 0xFF))
    $Bytes.Add([byte]($Value -band 0xFF))
}

function New-BootMetadata {
    param(
        [uint32]$NormalSize,
        [uint32]$NormalCrc,
        [uint32]$RollbackSize,
        [uint32]$RollbackCrc
    )

    $bytes = New-Object 'System.Collections.Generic.List[byte]'
    Add-Be32 $bytes 0x424C4D44
    Add-Be16 $bytes 1
    Add-Be16 $bytes 32
    Add-Be32 $bytes $NormalSize
    Add-Be32 $bytes $NormalCrc
    Add-Be32 $bytes $RollbackSize
    Add-Be32 $bytes $RollbackCrc
    Add-Be32 $bytes 1
    Add-Be32 $bytes (Get-Crc32 $bytes.ToArray())
    return $bytes.ToArray()
}

function Write-FlashProgrammerHex {
    param(
        [string]$InputHex,
        [string]$OutputHex,
        [hashtable]$AdditionalBytes = @{}
    )

    $inputBytes = Get-IHexDataBytes $InputHex
    $outputBytes = @{}

    foreach ($key in $inputBytes.Keys) {
        $addr = [uint64]$key
        if ($addr -ge [uint64]4030726144) {
            continue
        }

        $outputBytes[$addr.ToString()] = $inputBytes[$key]
    }
    foreach ($key in $AdditionalBytes.Keys) {
        $outputBytes[([uint64]$key).ToString()] = [byte]$AdditionalBytes[$key]
    }

    $records = New-Object System.Collections.Generic.List[string]
    $currentUpper = -1
    $addresses = $outputBytes.Keys | ForEach-Object { [uint64]$_ } | Sort-Object
    $i = 0

    while ($i -lt $addresses.Count) {
        $start = [uint64]$addresses[$i]
        $upper = [int](($start -shr 16) -band 0xFFFF)
        if ($upper -ne $currentUpper) {
            $records.Add((New-IHexElaRecord $upper))
            $currentUpper = $upper
        }

        $chunk = New-Object System.Collections.Generic.List[byte]
        $recordStart = [int]($start -band 0xFFFF)
        $addr = $start
        while (($i -lt $addresses.Count) -and ([uint64]$addresses[$i] -eq $addr) -and ($chunk.Count -lt 16) -and ((([uint64]$addresses[$i] -shr 16) -band 0xFFFF) -eq $currentUpper)) {
            $chunk.Add([byte]$outputBytes[([uint64]$addresses[$i]).ToString()])
            $addr++
            $i++
        }

        $records.Add((New-IHexRecord $recordStart $chunk.ToArray()))
    }

    $records.Add(':00000001FF')
    [System.IO.File]::WriteAllLines($OutputHex, $records, [System.Text.Encoding]::ASCII)
}

if ([string]::IsNullOrWhiteSpace($CgtRoot)) {
    $CgtRoot = Find-FirstPath @(
        'F:\ti\ccs1281\ccs\tools\compiler\ti-cgt-arm_20.2.7.LTS',
        'D:\ti\ccs1281\ccs\tools\compiler\ti-cgt-arm_20.2.7.LTS',
        'C:\ti\ccs1281\ccs\tools\compiler\ti-cgt-arm_20.2.7.LTS',
        'F:\ti\ti-cgt-arm_20.2.7.LTS',
        'D:\ti\ti-cgt-arm_20.2.7.LTS',
        'C:\ti\ti-cgt-arm_20.2.7.LTS'
    )
}

$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$objcopy = if ($CgtRoot) { Join-Path $CgtRoot 'bin\armobjcopy.exe' } else { $null }
$bootOut = Join-Path $projectRoot 'bootloader\Debug\tms570ls3137_bootloader.out'
$appOut = if ([System.IO.Path]::IsPathRooted($AppImage)) { $AppImage } else { Join-Path $projectRoot $AppImage }
$outDir = if ([System.IO.Path]::IsPathRooted($OutputDirectory)) { $OutputDirectory } else { Join-Path $projectRoot $OutputDirectory }
$bootHex = Join-Path $outDir 'boot.hex'
$appHex = Join-Path $outDir 'app.hex'
$mergedHex = Join-Path $outDir 'tms570_boot_app.hex'
$flashHex = Join-Path $outDir 'tms570_boot_app_flash.hex'
$factoryFlashHex = Join-Path $outDir 'tms570_factory_flash.hex'

Require-File $objcopy
Require-File $bootOut
Require-File $appOut
$python = Get-Command python.exe -ErrorAction SilentlyContinue
if (-not $python) { $python = Get-Command python -ErrorAction SilentlyContinue }
if (-not $python) { throw 'Python 3 is required to export the complete APP load image.' }
New-Item -ItemType Directory -Path $outDir -Force | Out-Null

& $objcopy -O ihex $bootOut $bootHex
if ($LASTEXITCODE -ne 0) { throw 'armobjcopy failed for bootloader' }

# Export ELF load segments, including alignment bytes omitted by armobjcopy's
# section export. This keeps APP-only and combined images byte/CRC identical.
& $python.Source -B (Join-Path $PSScriptRoot 'export-app-image.py') $appOut
if ($LASTEXITCODE -ne 0) { throw 'APP load image export failed' }
Copy-Item -LiteralPath ([System.IO.Path]::ChangeExtension($appOut, '.hex')) -Destination $appHex

$bootSegments = Get-IHexSegments $bootHex
$appSegments = Get-IHexSegments $appHex
Assert-SegmentsInRange 'boot' $bootSegments 0x00000000 0x0001FFFF
Assert-SegmentsInRange 'app' $appSegments 0x00180000 0x002FFFFF
Assert-NoOverlap 'boot' $bootSegments 'app' $appSegments

$appBytes = Get-IHexDataBytes $appHex
$appProgramAddresses = @($appBytes.Keys | ForEach-Object { [uint64]$_ } | Where-Object { ($_ -ge 0x00180000) -and ($_ -le 0x002FFFFF) } | Sort-Object)
if (($appProgramAddresses.Count -eq 0) -or ($appProgramAddresses[0] -ne 0x00180000)) {
    throw 'Application image does not start at 0x00180000.'
}
$appImageSize = [uint32]($appProgramAddresses[$appProgramAddresses.Count - 1] - 0x00180000 + 1)
if ($appImageSize -gt 0x00160000) {
    throw ('Application image 0x{0:X} bytes does not fit the 0x160000-byte rollback partition.' -f $appImageSize)
}
$appImageBytes = New-Object byte[] $appImageSize
for ($i = 0; $i -lt $appImageBytes.Length; $i++) {
    $appImageBytes[$i] = 0xFF
}
foreach ($address in $appProgramAddresses) {
    $appImageBytes[[int]($address - 0x00180000)] = [byte]$appBytes[$address.ToString()]
}
$appCrc = Get-Crc32 $appImageBytes

$merged = New-Object System.Collections.Generic.List[string]
foreach ($line in [System.IO.File]::ReadLines($bootHex)) {
    if ($line -ne ':00000001FF') { $merged.Add($line) }
}
foreach ($line in [System.IO.File]::ReadLines($appHex)) {
    if ($line -ne ':00000001FF') { $merged.Add($line) }
}
$merged.Add(':00000001FF')
[System.IO.File]::WriteAllLines($mergedHex, $merged, [System.Text.Encoding]::ASCII)

$mergedSegments = Get-IHexSegments $mergedHex
$normalExtras = @{}
$normalMetadata = New-BootMetadata $appImageSize $appCrc 0 0
for ($i = 0; $i -lt $normalMetadata.Length; $i++) {
    $normalExtras[[uint64](4028628992 + $i)] = $normalMetadata[$i]
}
Write-FlashProgrammerHex $mergedHex $flashHex $normalExtras
$flashSegments = Get-IHexSegments $flashHex

$factoryExtras = @{}
for ($i = 0; $i -lt $appImageBytes.Length; $i++) {
    $factoryExtras[[uint64](0x00020000 + $i)] = $appImageBytes[$i]
}
$factoryMetadata = New-BootMetadata $appImageSize $appCrc $appImageSize $appCrc
for ($i = 0; $i -lt $factoryMetadata.Length; $i++) {
    $factoryExtras[[uint64](4028628992 + $i)] = $factoryMetadata[$i]
}
Write-FlashProgrammerHex $mergedHex $factoryFlashHex $factoryExtras
$factorySegments = Get-IHexSegments $factoryFlashHex

Write-Host ('Boot HEX:   {0}  {1}' -f $bootHex, (Format-IHexSegments $bootSegments))
Write-Host ('App HEX:    {0}  {1}' -f $appHex, (Format-IHexSegments $appSegments))
Write-Host ('Merged HEX: {0}  {1}' -f $mergedHex, (Format-IHexSegments $mergedSegments))
Write-Host ('Flash HEX:  {0}  {1}' -f $flashHex, (Format-IHexSegments $flashSegments))
Write-Host ('Factory HEX:{0}  {1}' -f $factoryFlashHex, (Format-IHexSegments $factorySegments))
Write-Host ('App image:  size=0x{0:X} crc32=0x{1:X8}' -f $appImageSize, $appCrc)
Write-Host 'Build combined image succeeded.'
