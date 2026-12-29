param([switch]$Test)
$ErrorActionPreference = 'Stop'
$testRoot = Split-Path -Parent $PSScriptRoot
$gui = Join-Path $testRoot 'gui'
$bin = Join-Path $gui 'bin'
$gcc = 'C:\MinGW\bin\gcc.exe'
if (-not (Test-Path -LiteralPath $gui -PathType Container)) { throw "Missing GUI source directory: $gui" }
if (-not (Test-Path -LiteralPath $gcc -PathType Leaf)) { throw "Missing compiler: $gcc" }
$sdkDll = Join-Path $testRoot 'vendor\jtool\jtool.dll'
if (-not (Test-Path -LiteralPath $sdkDll -PathType Leaf)) {
    throw 'Missing test_spi/vendor/jtool/jtool.dll; restore the supplied local SDK file.'
}
New-Item -ItemType Directory -Force -Path $bin | Out-Null
$exe = Join-Path $bin 'spi_bench.exe'
& $gcc -m32 -std=c99 -O2 -Wall -Wextra -Werror -mwindows (Join-Path $gui 'spi_bench.c') -o $exe -lcomctl32 -lcomdlg32
if ($LASTEXITCODE -ne 0) { throw "Build failed: $LASTEXITCODE" }
# Copy only. This script never loads the DLL, scans adapters, or opens serial ports.
Copy-Item -LiteralPath $sdkDll -Destination (Join-Path $bin 'jtool.dll') -Force
Write-Output "SDK DLL copied from: $sdkDll"
Write-Output "Built: $exe"
if ($Test) {
    & (Join-Path $gui 'verify_mock.ps1') -Exe $exe
}
