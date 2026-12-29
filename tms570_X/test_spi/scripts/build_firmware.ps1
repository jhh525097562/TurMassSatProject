[CmdletBinding()]
param(
    [ValidateSet('default', 'bench', 'slave_lin', 'master_legacy')]
    [string]$Variant = 'default',
    [string]$CgtRoot = 'F:\ti\ccs1281\ccs\tools\compiler\ti-cgt-arm_20.2.7.LTS'
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$compiler = Join-Path $CgtRoot 'bin\armcl.exe'
if (!(Test-Path -LiteralPath $compiler)) { throw "TI ARM compiler missing: $compiler" }
if (!(Test-Path -LiteralPath (Join-Path $root 'firmware\hal\source'))) { throw 'Imported HAL sources are missing.' }
$build = Join-Path $root "build\$Variant"
$image = Join-Path $root "images\$Variant"
$null = New-Item -ItemType Directory -Force -Path $build, $image
$slave = if ($Variant -in @('bench', 'slave_lin')) { 1 } else { 0 }
# Keep shipped directory names as role aliases; every variant uses LIN UART.
$common = @('-mv7R4', '--code_state=32', '--float_support=VFPv3D16', '-O2', '-g', '--c99',
    '--diag_warning=225', '--diag_wrap=off', '--display_error_number', '--enum_type=packed', '--abi=eabi',
    "--include_path=$root\firmware\hal\include", "--include_path=$CgtRoot\include",
    "--define=TEST_SPI_SPI2_SLAVE=$slave")
$sources = @('sys_intvecs.asm', 'sys_core.asm', 'sys_mpu.asm', 'sys_pmu.asm', 'dabort.asm',
    'sys_startup.c', 'system.c', 'sys_selftest.c', 'errata_SSWF021_45.c',
    'emif.c', 'pinmux.c', 'sys_vim.c', 'sys_phantom.c', 'esm.c') |
    ForEach-Object { Join-Path $root "firmware\hal\source\$_" }
$sources += Join-Path $root 'firmware\main.c'
$objects = @()
foreach ($source in $sources) {
    $argsForSource = $common + @('--compile_only', "--obj_directory=$build", $source)
    if ($source.EndsWith('\firmware\main.c')) { $argsForSource += '--emit_warnings_as_errors' }
    & $compiler @argsForSource
    if ($LASTEXITCODE -ne 0) { throw "Compile failed: $source" }
    $objects += Join-Path $build ([IO.Path]::GetFileNameWithoutExtension($source) + '.obj')
}
$elf = Join-Path $build 'app.out'
$map = Join-Path $build 'app.map'
$xml = Join-Path $build 'linkInfo.xml'
$link = $common + @('-z', "-m$map", '--heap_size=0x1000', '--stack_size=0x1000',
    "-i$CgtRoot\lib", '--reread_libs', '--warn_sections', "--xml_link_info=$xml",
    '--rom_model', '--be32', '-o', $elf) + $objects + @(
    (Join-Path $root 'firmware\hal\sys_link.cmd'), '-lrtsv7R4_T_be_v3D16_eabi.lib')
& $compiler @link
if ($LASTEXITCODE -ne 0) { throw 'Link failed.' }
$metadata = [ordered]@{
    variant = $Variant; spi2Slave = $slave; uart = 'LIN_UART'
    uartPeripheral = 'scilinREG'; uartBaud = 115200; uartFormat = '8N1'; compiler = $compiler
    compileFlags = $common; linkFlags = $link; created = [DateTime]::UtcNow.ToString('o')
    inputs = @($sources + @((Join-Path $root 'firmware\test_spi_config.h'), (Join-Path $root 'firmware\hal\sys_link.cmd')) |
        ForEach-Object { @{ file = $_.Substring($root.Length + 1); sha256 = (Get-FileHash -LiteralPath $_ -Algorithm SHA256).Hash.ToLowerInvariant() } })
}
$metadata | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $build 'build.json') -Encoding ASCII
& node (Join-Path $PSScriptRoot 'pack_image.js') (Join-Path $root 'boot\TurMass.out') $elf $image (Join-Path $build 'build.json')
if ($LASTEXITCODE -ne 0) { throw 'Image packaging failed.' }
Copy-Item -LiteralPath $map, $xml, (Join-Path $build 'build.json') -Destination $image
Write-Host "Built $Variant (SPI2 slave=$slave, LIN_UART scilinREG 115200 8N1): $image"
