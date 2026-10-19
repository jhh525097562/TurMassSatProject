$ErrorActionPreference = 'Stop'

$toolDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$source = Join-Path $toolDir 'gui_tester.c'
$exe = Join-Path $toolDir 'gui_tester.exe'

if (-not (Test-Path -LiteralPath $source)) {
    throw "Source not found: $source"
}

$gcc = Get-Command gcc -ErrorAction SilentlyContinue
if ($null -eq $gcc) {
    throw 'gcc was not found in PATH. Install MinGW-w64 or add gcc.exe to PATH.'
}

& $gcc.Source -Wall -Wextra -std=c99 -O2 -I$toolDir $source -o $exe -mwindows -lcomctl32 -lcomdlg32 -lwinmm
if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE."
}

Write-Host "Built: $exe"
