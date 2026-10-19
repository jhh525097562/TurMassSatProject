[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',

    [ValidateSet('LegacyFpga', 'MiaoyueAppA', 'MiaoyueAppB', 'MiaoyueDefault')]
    [string]$Product = 'LegacyFpga',

    [switch]$Clean,

    [string]$CcsRoot,

    [string]$CgtRoot,

    [string]$F021Root,

    [switch]$FpgaSelfTest,

    [switch]$DataTransferSpi2SlaveTest,

    [string]$AppVersion = '0.0.0'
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

function Find-InPath {
    param([string]$Name)

    $command = Get-Command $Name -ErrorAction SilentlyContinue
    if ($null -ne $command) {
        return $command.Source
    }
    return $null
}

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

$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$buildLeaf = if ($Product -eq 'LegacyFpga') { $Configuration } else { Join-Path $Configuration $Product }
$buildDir = Join-Path $projectRoot $buildLeaf
$makefile = Join-Path $buildDir 'makefile'

if ([string]::IsNullOrWhiteSpace($CcsRoot)) {
    $CcsRoot = Find-FirstPath @(
        'F:\ti\ccs1281\ccs',
        'D:\ti\ccs1281\ccs',
        'C:\ti\ccs1281\ccs',
        'D:\ti\ccs1260\ccs',
        'C:\ti\ccs1260\ccs',
        'D:\ti\ccs\ccs',
        'C:\ti\ccs\ccs'
    )
}

if ([string]::IsNullOrWhiteSpace($CgtRoot)) {
    $cgtCandidates = @(
        'F:\ti\ccs1281\ccs\tools\compiler\ti-cgt-arm_20.2.7.LTS',
        'D:\ti\ccs1281\ccs\tools\compiler\ti-cgt-arm_20.2.7.LTS',
        'C:\ti\ccs1281\ccs\tools\compiler\ti-cgt-arm_20.2.7.LTS',
        'F:\ti\ti-cgt-arm_20.2.7.LTS',
        'D:\ti\ti-cgt-arm_20.2.7.LTS',
        'C:\ti\ti-cgt-arm_20.2.7.LTS'
    )
    if (-not [string]::IsNullOrWhiteSpace($CcsRoot)) {
        $cgtCandidates = @((Join-Path $CcsRoot 'tools\compiler\ti-cgt-arm_20.2.7.LTS')) + $cgtCandidates
    }
    $CgtRoot = Find-FirstPath $cgtCandidates
}

$armcl = if ($CgtRoot) { Join-Path $CgtRoot 'bin\armcl.exe' } else { Find-InPath 'armcl.exe' }
if (([string]::IsNullOrWhiteSpace($armcl)) -or (-not (Test-Path -LiteralPath $armcl))) {
    throw "TI ARM CGT armcl.exe was not found. Install TI ARM Compiler 20.2.7.LTS with CCS, or pass -CgtRoot <path-to-ti-cgt-arm_20.2.7.LTS>."
}
if ([string]::IsNullOrWhiteSpace($CgtRoot)) {
    $armclBin = Split-Path -Parent $armcl
    if ((Split-Path -Leaf $armclBin) -ieq 'bin') {
        $CgtRoot = Split-Path -Parent (Split-Path -Parent $armcl)
    } else {
        throw "TI ARM CGT root could not be inferred from armcl.exe path: $armcl. Pass -CgtRoot <path-to-ti-cgt-arm_20.2.7.LTS>."
    }
}
$armhex = Join-Path $CgtRoot 'bin\armhex.exe'
if (-not (Test-Path -LiteralPath $armhex)) {
    throw "TI ARM CGT armhex.exe was not found: $armhex"
}
$armobjcopy = Join-Path $CgtRoot 'bin\armobjcopy.exe'
if (-not (Test-Path -LiteralPath $armobjcopy)) {
    throw "TI ARM CGT armobjcopy.exe was not found: $armobjcopy"
}

if ([string]::IsNullOrWhiteSpace($F021Root)) {
    $F021Root = Find-FirstPath @(
        'F:\ti\Hercules\F021 Flash API\02.01.01',
        'D:\ti\Hercules\F021 Flash API\02.01.01',
        'C:\ti\Hercules\F021 Flash API\02.01.01'
    )
}
$f021Lib = if ($F021Root) { Join-Path $F021Root 'F021_API_CortexR4_BE_V3D16.lib' } else { $null }
$f021Include = if ($F021Root) { Join-Path $F021Root 'include' } else { $null }
if (([string]::IsNullOrWhiteSpace($f021Lib)) -or (-not (Test-Path -LiteralPath $f021Lib))) {
    throw 'F021_API_CortexR4_BE_V3D16.lib was not found. Install Hercules F021 Flash API 02.01.01 or pass -F021Root <path>.'
}
if (([string]::IsNullOrWhiteSpace($f021Include)) -or (-not (Test-Path -LiteralPath $f021Include))) {
    throw "F021 include directory was not found: $f021Include"
}

$gmake = $null
if ($CcsRoot) {
    $candidate = Join-Path $CcsRoot 'utils\bin\gmake.exe'
    if (Test-Path -LiteralPath $candidate) {
        $gmake = $candidate
    }
}
if (-not $gmake) {
    $gmake = Find-InPath 'gmake.exe'
}
if (-not $gmake) {
    $gmake = Find-InPath 'make.exe'
}
if (([string]::IsNullOrWhiteSpace($gmake)) -or (-not (Test-Path -LiteralPath $gmake))) {
    throw "GNU make was not found. Install Code Composer Studio for gmake.exe, or install make.exe and ensure it is on PATH."
}

$env:PATH = (Join-Path $CgtRoot 'bin') + ';' + (Split-Path -Parent $gmake) + ';' + $env:PATH

$normalizedCgtRoot = $CgtRoot.Replace('\', '/')
$normalizedProjectRoot = $projectRoot.Replace('\', '/')
$generatedMakefiles = @()
if (Test-Path -LiteralPath $buildDir) {
    $generatedMakefiles = Get-ChildItem -LiteralPath $buildDir -Recurse -File -Include '*.mk', 'makefile'
}

foreach ($file in $generatedMakefiles) {
    $content = Get-Content -LiteralPath $file.FullName -Raw
    $updated = $content `
        -replace 'D:/ti/ccs1281/ccs/tools/compiler/ti-cgt-arm_20\.2\.7\.LTS', $normalizedCgtRoot `
        -replace 'C:/ti/ccs1281/ccs/tools/compiler/ti-cgt-arm_20\.2\.7\.LTS', $normalizedCgtRoot `
        -replace 'D:/ti_workspace/tms570ls3137_halcogen_base_570RAM', $normalizedProjectRoot `
        -replace 'C:/ti_workspace/tms570ls3137_halcogen_base_570RAM', $normalizedProjectRoot
    if ($updated -ne $content) {
        Set-Content -LiteralPath $file.FullName -Value $updated -NoNewline
    }
}

Write-Host "Project: $projectRoot"
Write-Host "Configuration: $Configuration"
Write-Host "Product: $Product"
Write-Host "TI CGT: $CgtRoot"
Write-Host "F021 API: $F021Root"
Write-Host "armcl: $armcl"
Write-Host "make: $gmake"
$appVersionValue = Convert-AppVersionToUint32 $AppVersion
$appVersionHex = ('0x00{0:X2}{1:X2}{2:X2}U' -f (($appVersionValue -shr 16) -band 0xFF), (($appVersionValue -shr 8) -band 0xFF), ($appVersionValue -band 0xFF))
Write-Host "AppVersion: $AppVersion ($appVersionHex)"

& $armcl --compiler_revision
if ($LASTEXITCODE -ne 0) {
    throw "armcl revision check failed with exit code $LASTEXITCODE."
}

if ((Test-Path -LiteralPath $makefile) -and ($Product -eq 'LegacyFpga')) {
    if ($FpgaSelfTest) {
        throw "-FpgaSelfTest is supported by the direct armcl build fallback only. Remove generated makefiles or rebuild from CCS with matching defines."
    }
    $target = if ($Clean) { 'clean' } else { 'all' }
    & $gmake -C $buildDir $target
    if ($LASTEXITCODE -ne 0) {
        throw "Build failed with exit code $LASTEXITCODE. If errors mention D:/ti_workspace or a missing compiler path, regenerate the managed makefiles in CCS after importing this project into the current workspace."
    }
    return
}

if ($Clean) {
    if (Test-Path -LiteralPath $buildDir) {
        Remove-Item -LiteralPath $buildDir -Recurse -Force
    }
    Write-Host "Cleaned direct build directory: $buildDir"
    return
}

Write-Host "Generated CCS makefile not found. Using direct armcl build fallback."

New-Item -ItemType Directory -Path $buildDir -Force | Out-Null

$projectName = Split-Path -Leaf $projectRoot
$projectFile = Join-Path $projectRoot '.project'
if (Test-Path -LiteralPath $projectFile) {
    try {
        [xml]$projectXml = Get-Content -LiteralPath $projectFile -Raw
        if (-not [string]::IsNullOrWhiteSpace($projectXml.projectDescription.name)) {
            $projectName = $projectXml.projectDescription.name
        }
    } catch {
        Write-Host "Warning: failed to read .project name, using directory name."
    }
}

$sourceFiles = @(
    'rk3506_8710/port/tk8710_tms570.c',
    'rk3506_8710/src/driver/tk8710_config.c',
    'rk3506_8710/src/driver/tk8710_core.c',
    'rk3506_8710/src/driver/tk8710_irq.c',
    'rk3506_8710/src/driver/tk8710_log.c',
    'rk3506_8710/src/driver/tk8710_reg_pack.c',
    'rk3506_8710/src/hal/hal_api.c',
    'rk3506_8710/src/hal/hal_cb.c',
    'rk3506_8710/src/hal/hal_status.c',
    'rk3506_8710/src/phy/phy_api.c',
    'rk3506_8710/src/phy/phy_irq.c',
    'rk3506_8710/src/phy/phy_log.c',
    'rk3506_8710/src/phy/phy_regs.c',
    'rk3506_8710/src/phy/phy_test.c',
    'rk3506_8710/src/trm/phy_cfg.c',
    'rk3506_8710/src/trm/phy_data.c',
    'rk3506_8710/src/trm/phy_stat.c',
    'rk3506_8710/src/trm/trm_beam.c',
    'rk3506_8710/src/trm/trm_core.c',
    'rk3506_8710/src/trm/trm_data.c',
    'rk3506_8710/src/trm/trm_freq.c',
    'rk3506_8710/src/trm/trm_log.c',
    'rk3506_8710/src/trm/trm_mac_parser.c',
    'rk3506_8710/src/trm/trm_power.c',
    'rk3506_8710/src/trm/trm_queue.c',
    'rk3506_8710/src/trm/trm_satellite.c',
    'rk3506_8710/src/trm/trm_slot.c',
    'source/adc.c',
    'source/adc_telemetry.c',
    'source/app_faults.c',
    'source/app_selftest.c',
    'source/app_status.c',
    'source/can.c',
    'source/crc.c',
    'source/dabort.asm',
    'source/dcc.c',
    'source/dmm.c',
    'source/emac.c',
    'source/emif.c',
    'source/errata_SSWF021_45.c',
    'source/esm.c',
    'source/data_transfer.c',
    'source/external_watchdog.c',
    'source/fpga_param_store.c',
    'source/fpga_protocol.c',
    'source/gio.c',
    'source/het.c',
    'source/i2c.c',
    'source/lin.c',
    'source/mdio.c',
    'source/mibspi.c',
    'source/notification.c',
    'source/phy_dp83640.c',
    'source/pinmux.c',
    'source/pom.c',
    'source/rti.c',
    'source/rtp.c',
    'source/sci.c',
    'source/spi.c',
    'source/sys_core.asm',
    'source/sys_dma.c',
    'source/sys_intvecs.asm',
    'source/sys_main.c',
    'source/sys_mpu.asm',
    'source/sys_pcr.c',
    'source/sys_phantom.c',
    'source/sys_pmm.c',
    'source/sys_pmu.asm',
    'source/sys_selftest.c',
    'source/sys_startup.c',
    'source/sys_vim.c',
    'source/system.c',
    'source/spi_flash.c',
    'source/tk8710_sat_payload_app.c',
    'source/tk8710_sat_payload_mode_sim.c'
)

$miaoyueExcludedSources = @(
    'source/fpga_protocol.c',
    'source/app_selftest.c'
)

if ($Product -ne 'LegacyFpga') {
    $sourceFiles = @($sourceFiles | Where-Object { $miaoyueExcludedSources -notcontains $_ })
    $sourceFiles += @(
        'source/miaoyue_image_validation.c',
        'source/miaoyue_image_writer.c',
        'source/miaoyue_upgrade_session.c',
        'source/miaoyue_boot_state.c',
        'source/miaoyue_boot_report_flash.c',
        'source/miaoyue_boot_request_store.c',
        'source/miaoyue_boot_request_flash.c',
        'source/miaoyue_app_boot_confirm.c',
        'source/miaoyue_protocol.c',
        'source/miaoyue_tts.c',
        'source/miaoyue_adp.c',
        'source/miaoyue_runtime.c',
        'source/miaoyue_payload_ops.c',
        'source/miaoyue_can_link.c',
        'source/miaoyue_telemetry.c',
        'source/miaoyue_rs422_link.c',
        'source/miaoyue_rs422_upgrade.c',
        'source/miaoyue_rs422_updater.c',
        'source/miaoyue_rs422_rx_ring.c',
        'source/miaoyue_rs422_app_rx.c',
        'source/miaoyue_rs422_app_upgrade.c'
    )
}

$includePaths = @(
    $projectRoot,
    (Join-Path $projectRoot 'include'),
    (Join-Path $projectRoot 'rk3506_8710/inc'),
    (Join-Path $projectRoot 'rk3506_8710/inc/driver'),
    (Join-Path $projectRoot 'rk3506_8710/inc/phy'),
    (Join-Path $projectRoot 'rk3506_8710/inc/trm'),
    (Join-Path $projectRoot 'rk3506_8710/port'),
    $f021Include,
    (Join-Path $CgtRoot 'include')
)

$commonArgs = @(
    '-mv7R4',
    '--code_state=32',
    '--float_support=VFPv3D16',
    '-O2'
)
foreach ($includePath in $includePaths) {
    $commonArgs += "--include_path=$includePath"
}
$commonArgs += @(
    '--define=PLATFORM_TMS570',
    '--define=TK8710_TMS570_PAYLOAD_ONLY',
    "--define=MIAOYUE_APP_VERSION=$appVersionHex",
    '-g',
    '--c99',
    '--diag_warning=225',
    '--diag_wrap=off',
    '--display_error_number',
    '--enum_type=packed',
    '--abi=eabi'
)
if ($FpgaSelfTest) {
    $commonArgs += '--define=FPGA_PROTOCOL_SELF_TEST'
}
if ($DataTransferSpi2SlaveTest) {
    $commonArgs += '--define=DATA_TRANSFER_SPI2_SLAVE_TEST'
}
if ($Product -ne 'LegacyFpga') {
    $commonArgs += '--define=MIAOYUE_PRODUCT'
}
$commonArgs += '--define=MIAOYUE_LINK_CAN'
$objects = @()
foreach ($relativeSource in $sourceFiles) {
    $sourcePath = Join-Path $projectRoot $relativeSource
    if (-not (Test-Path -LiteralPath $sourcePath)) {
        throw "Source file not found: $sourcePath"
    }

    $relativeDir = Split-Path $relativeSource -Parent
    $objectDir = Join-Path $buildDir $relativeDir
    New-Item -ItemType Directory -Path $objectDir -Force | Out-Null

    Write-Host "Building file: $relativeSource"
    $compileArgs = $commonArgs + @(
        '--preproc_with_compile',
        "--obj_directory=$objectDir",
        $sourcePath
    )
    & $armcl @compileArgs
    if ($LASTEXITCODE -ne 0) {
        throw "Compile failed for $relativeSource with exit code $LASTEXITCODE."
    }

    $objectName = [System.IO.Path]::GetFileNameWithoutExtension($relativeSource) + '.obj'
    $objects += (Join-Path $objectDir $objectName)
}

$outFile = Join-Path $buildDir ($projectName + '.out')
$mapFile = Join-Path $buildDir ($projectName + '.map')
$xmlFile = Join-Path $buildDir ($projectName + '_linkInfo.xml')
switch ($Product) {
    'LegacyFpga' { $linkerRelative = 'source/sys_link.cmd' }
    'MiaoyueAppA' { $linkerRelative = 'source/sys_link_miaoyue_app_a.cmd' }
    'MiaoyueAppB' { $linkerRelative = 'source/sys_link_miaoyue_app_b.cmd' }
    'MiaoyueDefault' { $linkerRelative = 'source/sys_link_miaoyue_default.cmd' }
}
$linkerCmd = Join-Path $projectRoot $linkerRelative

function Get-Crc32 {
    param(
        [byte[]]$Data,
        [int]$Offset,
        [int]$Length
    )

    $mask = [Convert]::ToUInt64('FFFFFFFF', 16)
    $poly = [Convert]::ToUInt64('EDB88320', 16)
    $crc = $mask
    for ($i = 0; $i -lt $Length; $i++) {
        $crc = ($crc -bxor [uint64]$Data[$Offset + $i]) -band $mask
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

    if ($bytes.Count -eq 0) {
        throw "No data records found in $Path"
    }
    return $bytes
}

function Get-SparseImageMetadata {
    param([string]$OutFile)

    $hexFile = Join-Path $buildDir ($projectName + '.hex')
    if (Test-Path -LiteralPath $hexFile) {
        Remove-Item -LiteralPath $hexFile -Force
    }

    & $armobjcopy -O ihex $OutFile $hexFile
    if ($LASTEXITCODE -ne 0) {
        throw "armobjcopy failed with exit code $LASTEXITCODE."
    }

    $bytesByAddress = Get-IHexDataBytes $hexFile
    $addresses = $bytesByAddress.Keys | ForEach-Object { [uint64]$_ } | Sort-Object
    $imageBase = [uint64]$addresses[0]
    $imageStart = $imageBase + [uint64]0x20
    $imageEnd = [uint64]$addresses[$addresses.Count - 1]

    if ($imageEnd -lt $imageStart) {
        throw "Miaoyue image address range is too small for APP status metadata: $hexFile"
    }

    $imageSize = [int]($imageEnd - $imageStart + [uint64]1)
    $image = New-Object byte[] $imageSize
    for ($i = 0; $i -lt $image.Length; $i++) {
        $image[$i] = [byte]0xFF
    }

    foreach ($key in $bytesByAddress.Keys) {
        $address = [uint64]$key
        if ($address -ge $imageStart -and $address -le $imageEnd) {
            $image[[int]($address - $imageStart)] = [byte]$bytesByAddress[$key]
        }
    }

    return [pscustomobject]@{
        Size = [uint32]$imageSize
        Crc = Get-Crc32 -Data $image -Offset 0 -Length $image.Length
    }
}

function Invoke-Tms570Link {
    param([string]$Message)

    Write-Host $Message
    $linkArgs = $commonArgs + @(
        '-z',
        "-m$mapFile",
        '--heap_size=0x1000',
        '--stack_size=0x1000',
        "-i$(Join-Path $CgtRoot 'lib')",
        "-i$(Join-Path $CgtRoot 'include')",
        "-i$F021Root",
        '--reread_libs',
        '--diag_wrap=off',
        '--display_error_number',
        '--warn_sections',
        "--xml_link_info=$xmlFile",
        '--rom_model',
        '--be32',
        '-o',
        $outFile
    ) + $objects + @($linkerCmd, '-lF021_API_CortexR4_BE_V3D16.lib', '-lrtsv7R4_T_be_v3D16_eabi.lib')

    & $armcl @linkArgs
    if ($LASTEXITCODE -ne 0) {
        throw "Link failed with exit code $LASTEXITCODE."
    }
}

function Update-MiaoyueAppStatusMetadata {
    $metadata = Get-SparseImageMetadata $outFile
    $imageSize = $metadata.Size
    $imageCrc = $metadata.Crc
    $imageSizeHex = ('0x{0:X8}U' -f $imageSize)
    $imageCrcHex = ('0x{0:X8}U' -f $imageCrc)

    Write-Host "Miaoyue APP metadata: size=$imageSizeHex crc=$imageCrcHex"

    $appStatusSource = Join-Path $projectRoot 'source/app_status.c'
    $appStatusObjectDir = Join-Path $buildDir 'source'
    $compileArgs = $commonArgs + @(
        "--define=MIAOYUE_APP_IMAGE_SIZE=$imageSizeHex",
        "--define=MIAOYUE_APP_IMAGE_CRC=$imageCrcHex",
        '--preproc_with_compile',
        "--obj_directory=$appStatusObjectDir",
        $appStatusSource
    )
    & $armcl @compileArgs
    if ($LASTEXITCODE -ne 0) {
        throw "Compile failed for source/app_status.c metadata pass with exit code $LASTEXITCODE."
    }
}

Invoke-Tms570Link -Message "Building target: $outFile"
if ($Product -ne 'LegacyFpga') {
    Update-MiaoyueAppStatusMetadata
    Invoke-Tms570Link -Message "Rebuilding target with Miaoyue APP metadata: $outFile"

    $finalHexFile = Join-Path $buildDir ($projectName + '.hex')
    & $armobjcopy -O ihex $outFile $finalHexFile
    if ($LASTEXITCODE -ne 0) {
        throw "armobjcopy failed for final linked image with exit code $LASTEXITCODE."
    }
    Write-Host "Final linked HEX: $finalHexFile"
}

Write-Host "Finished building target: $outFile"
