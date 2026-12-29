$ErrorActionPreference = 'Stop'

$toolDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$source = Join-Path $toolDir 'combined_spi_gui_tester.c'
$exe = Join-Path $toolDir 'combined_spi_gui_tester.exe'
$jtoolDll = Join-Path $toolDir 'jtool.dll'

if (-not (Test-Path -LiteralPath $source)) {
    throw "Source not found: $source"
}
if (-not (Test-Path -LiteralPath (Join-Path $toolDir 'jtool.h'))) {
    throw "jtool.h not found: $toolDir"
}
if (-not (Test-Path -LiteralPath $jtoolDll)) {
    throw "jtool.dll not found: $jtoolDll"
}

$gcc = Get-Command gcc -ErrorAction SilentlyContinue
if ($null -eq $gcc) {
    throw 'gcc was not found in PATH. Install MinGW-w64 or add gcc.exe to PATH.'
}

function Assert-X86Pe([string]$Path) {
    $bytes = [System.IO.File]::ReadAllBytes($Path)
    $pe = [BitConverter]::ToInt32($bytes, 0x3c)
    if ([BitConverter]::ToUInt32($bytes, $pe) -ne 0x4550 -or
        [BitConverter]::ToUInt16($bytes, $pe + 4) -ne 0x14c) {
        throw "Expected x86 PE matching the bundled SDK: $Path"
    }
}

Assert-X86Pe $jtoolDll
# MinGW exposes Windows CRT handle/FILE APIs such as _fdopen outside strict ISO C.
& $gcc.Source -m32 -Wall -Wextra -std=gnu99 -O2 -I$toolDir $source -o $exe -mwindows -lcomctl32 -lwinmm
if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE."
}

Assert-X86Pe $exe

Write-Host "Built: $exe"
