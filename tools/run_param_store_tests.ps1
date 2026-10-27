param([string]$Compiler='gcc.exe')
$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$out=Join-Path $repo 'tmp/parameter-v4-tests'
[void][IO.Directory]::CreateDirectory($out)
Push-Location $repo
try {
    foreach($name in @('param_record','param_store_v4')) {
        $sources=@("tools/test_$name.c",'source/param_record.c')
        if($name -eq 'param_store_v4') { $sources+=@('source/fpga_param_store.c','source/flash_txn.c') }
        $exe=Join-Path $out "$name.exe"
        & $Compiler -std=c99 -O2 -Wall -Wextra -Werror -DFPGA_PROTOCOL_HOST_TEST -Iinclude @sources -o $exe
        if($LASTEXITCODE -ne 0) { throw "Build failed: $name" }
        & $exe
        if($LASTEXITCODE -ne 0) { throw "Test failed: $name" }
    }
} finally { Pop-Location }
