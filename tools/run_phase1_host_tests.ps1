param([string]$Compiler = 'gcc.exe')

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$outputDir = Join-Path $repo 'tmp\phase1-host-tests'
[void][System.IO.Directory]::CreateDirectory($outputDir)

$cases = @(
    @{
        Name = 'miaoyue_adp_params'
        Sources = @('tools/test_miaoyue_adp_params.c', 'source/miaoyue_adp.c')
        Defines = @()
        Pass = 'MIAOYUE_ADP_PARAMS_PASS'
    },
    @{
        Name = 'phase1_boot_faults'
        Sources = @('tools/test_phase1_boot_faults.c', 'source/miaoyue_boot_decision.c',
                    'source/miaoyue_boot_state.c', 'source/miaoyue_boot_request_store.c',
                    'source/miaoyue_boot_request_flash.c', 'source/miaoyue_boot_report_flash.c')
        Defines = @()
        Pass = 'PHASE1_BOOT_FAULTS_PASS'
    },
    @{
        Name = 'phase1_dt05_wrap'
        Sources = @('tools/test_phase1_dt05_wrap.c', 'source/data_transfer.c',
                    'source/spi_flash.c', 'source/fpga_param_store.c')
        Defines = @('-DFPGA_PROTOCOL_HOST_TEST')
        Pass = 'DT05_WRAP_PASS'
    },
    @{
        Name = 'phase1_upgrade_pre_metadata_timeout'
        Sources = @('tools/test_phase1_upgrade_pre_metadata_timeout.c',
                    'source/miaoyue_rs422_updater.c')
        Defines = @()
        Pass = 'UPGRADE_METADATA_PROGRESS_TIMEOUT_PASS'
    }
)

Push-Location $repo
try {
    foreach ($case in $cases) {
        $exe = Join-Path $outputDir "$($case.Name).exe"
        $arguments = @('-std=c99', '-Wall', '-Wextra', '-Werror', '-Iinclude', '-Isource') +
            $case.Defines + $case.Sources + @('-o', $exe)
        & $Compiler @arguments
        if ($LASTEXITCODE -ne 0) { throw "Build failed: $($case.Name)" }
        $output = (& $exe 2>&1 | Out-String)
        if (($LASTEXITCODE -ne 0) -or ($output -notmatch [regex]::Escape($case.Pass))) {
            throw "Test failed: $($case.Name) $output"
        }
        Write-Output "HOST_TEST_PASS name=$($case.Name)"
    }
} finally {
    Pop-Location
}
