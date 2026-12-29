param(
    [ValidateSet('UpgradeAppBFromAppA', 'RollbackAppAFromAppB', 'TrialUnconfirmedAppB', 'ConfirmedAppB')]
    [string]$Scenario = 'UpgradeAppBFromAppA',

    [string]$Output = 'combined\app_to_boot_request.hex',

    [ValidateRange(0, 127)]
    [int]$RecordIndex = 0,

    [uint32]$Sequence = 1,

    [string]$AppVersion = '0.0.0',

    [uint32]$ImageSize = 0x00033FE8,

    [uint32]$ImageCrc = 0x4F892E47
)

$ErrorActionPreference = 'Stop'

function Write-Be16 { param([byte[]]$Data, [int]$Offset, [uint16]$Value) $Data[$Offset] = [byte](($Value -shr 8) -band 0xFF); $Data[$Offset + 1] = [byte]($Value -band 0xFF) }
function Write-Be32 { param([byte[]]$Data, [int]$Offset, [uint32]$Value) $Data[$Offset] = [byte](($Value -shr 24) -band 0xFF); $Data[$Offset + 1] = [byte](($Value -shr 16) -band 0xFF); $Data[$Offset + 2] = [byte](($Value -shr 8) -band 0xFF); $Data[$Offset + 3] = [byte]($Value -band 0xFF) }

function Convert-AppVersionToUint32 {
    param([string]$Version)

    if ($Version -notmatch '^(\d+)\.(\d+)\.(\d+)$') {
        throw "AppVersion must use Major.Minor.Patch format, for example 1.2.3. Actual: $Version"
    }

    $major = [int]$Matches[1]
    $minor = [int]$Matches[2]
    $patch = [int]$Matches[3]
    foreach ($part in @($major, $minor, $patch)) {
        if (($part -lt 0) -or ($part -gt 255)) {
            throw "AppVersion components must be in range 0..255. Actual: $Version"
        }
    }

    return [uint32](($major -shl 16) -bor ($minor -shl 8) -bor $patch)
}

function Get-Crc32 {
    param([byte[]]$Data, [int]$Length)
    $mask = [Convert]::ToUInt64('FFFFFFFF', 16)
    $poly = [Convert]::ToUInt64('EDB88320', 16)
    $crc = $mask
    for ($i = 0; $i -lt $Length; $i++) {
        $crc = ($crc -bxor [uint64]$Data[$i]) -band $mask
        for ($bit = 0; $bit -lt 8; $bit++) {
            if (($crc -band 1) -ne 0) { $crc = (($crc -shr 1) -bxor $poly) -band $mask } else { $crc = ($crc -shr 1) -band $mask }
        }
    }
    return [uint32](($crc -bxor $mask) -band $mask)
}

function New-IHexRecord {
    param([int]$Address, [int]$Type, [byte[]]$Data)
    $len = if ($Data -eq $null) { 0 } else { $Data.Length }
    $sum = $len + (($Address -shr 8) -band 0xFF) + ($Address -band 0xFF) + $Type
    $text = ':{0:X2}{1:X4}{2:X2}' -f $len, $Address, $Type
    for ($i = 0; $i -lt $len; $i++) { $sum += $Data[$i]; $text += ('{0:X2}' -f $Data[$i]) }
    $checksum = ((- $sum) -band 0xFF)
    return $text + ('{0:X2}' -f $checksum)
}

$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if (-not [System.IO.Path]::IsPathRooted($Output)) { $Output = Join-Path $projectRoot $Output }
$parent = Split-Path -Parent $Output
if (-not (Test-Path -LiteralPath $parent)) { New-Item -ItemType Directory -Path $parent | Out-Null }

$record = New-Object byte[] 48
$appVersionValue = Convert-AppVersionToUint32 $AppVersion
for ($i = 0; $i -lt $record.Length; $i++) { $record[$i] = 0xFF }
Write-Be32 $record 0 0x4D595245
Write-Be16 $record 4 1
Write-Be16 $record 6 32
$recordAddress = 0x4000 + ($RecordIndex * 0x80)
Write-Be32 $record 8 $sequence
$payload = 12
if ($Scenario -eq 'UpgradeAppBFromAppA') {
    $record[$payload + 0] = 2  # MIAOYUE_UPGRADE_READY
    $record[$payload + 1] = 1  # current AppA
    $record[$payload + 2] = 1  # confirmed AppA
    $record[$payload + 3] = 2  # pending AppB
    $record[$payload + 4] = 1  # previous AppA
    $record[$payload + 5] = 0
    $record[$payload + 6] = 0
    $record[$payload + 7] = 1  # MIAOYUE_APP_REQUEST_UPGRADE
} elseif ($Scenario -eq 'RollbackAppAFromAppB') {
    $record[$payload + 0] = 4  # MIAOYUE_UPGRADE_CONFIRMED
    $record[$payload + 1] = 2  # current AppB
    $record[$payload + 2] = 2  # confirmed AppB
    $record[$payload + 3] = 0  # no pending slot
    $record[$payload + 4] = 1  # previous AppA
    $record[$payload + 5] = 1
    $record[$payload + 6] = 1
    $record[$payload + 7] = 2  # MIAOYUE_APP_REQUEST_ROLLBACK
} elseif ($Scenario -eq 'TrialUnconfirmedAppB') {
    $record[$payload + 0] = 3  # MIAOYUE_UPGRADE_TRIAL
    $record[$payload + 1] = 2  # current AppB trial
    $record[$payload + 2] = 1  # confirmed AppA
    $record[$payload + 3] = 2  # pending AppB
    $record[$payload + 4] = 1  # previous AppA
    $record[$payload + 5] = 0  # trial not confirmed
    $record[$payload + 6] = 0
    $record[$payload + 7] = 1  # original upgrade request
} else {
    $record[$payload + 0] = 4  # MIAOYUE_UPGRADE_CONFIRMED
    $record[$payload + 1] = 2  # current AppB
    $record[$payload + 2] = 2  # confirmed AppB
    $record[$payload + 3] = 0  # no pending slot
    $record[$payload + 4] = 1  # previous AppA
    $record[$payload + 5] = 1
    $record[$payload + 6] = 1
    $record[$payload + 7] = 0  # no pending request
}
Write-Be32 $record ($payload + 8) $appVersionValue
Write-Be32 $record ($payload + 12) $ImageSize
Write-Be32 $record ($payload + 16) $ImageCrc
Write-Be32 $record ($payload + 20) $ImageCrc
Write-Be32 $record ($payload + 24) 0
Write-Be32 $record ($payload + 28) 0
$crc = Get-Crc32 $record 44
Write-Be32 $record 44 $crc

$lines = New-Object System.Collections.Generic.List[string]
$lines.Add((New-IHexRecord 0 4 ([byte[]](0xF0, 0x20))))
for ($offset = 0; $offset -lt $record.Length; $offset += 16) {
    $chunkLen = [Math]::Min(16, $record.Length - $offset)
    $chunk = New-Object byte[] $chunkLen
    [Array]::Copy($record, $offset, $chunk, 0, $chunkLen)
    $lines.Add((New-IHexRecord ($recordAddress + $offset) 0 $chunk))
}
$lines.Add(':00000001FF')
[System.IO.File]::WriteAllLines($Output, $lines)
Write-Host "APP_TO_BOOT request HEX: $Output recordIndex=$RecordIndex sequence=$Sequence crc=0x$($crc.ToString('X8'))"
