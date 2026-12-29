param([switch]$BuildOnly)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    New-Item -ItemType Directory -Force 'tmp/v08' | Out-Null
    $flags = @('-std=c99','-O2','-Wall','-Wextra','-Werror','-DFPGA_PROTOCOL_HOST_TEST','-DPLATFORM_TMS570','-Iinclude','-Irk3506_8710/inc')
    $store = @('source/fpga_param_store.c','source/param_record.c','source/flash_txn.c')
    $deps = @('source/data_transfer.c','source/tx_frame_log.c','source/spi_flash.c','source/app_faults.c','source/app_selftest.c') + $store
    $cases = @(
        @{Name='emif_sram'; Source=@('tests/emif_sram_test.c'); Extra=@()},
        @{Name='external_sram'; Source=@('tests/external_sram_test.c'); Extra=@()},
        @{Name='sram_sweep'; Source=@('tests/sram_sweep_test.c'); Extra=@('-flto','-Irk3506_8710/inc/driver','-Irk3506_8710/port')},
        @{Name='spi_flash_geometry'; Source=@('tests/spi_flash_geometry_test.c','source/data_transfer.c','source/tx_frame_log.c'); Extra=@('-DDATA_TRANSFER_FLASH_TOTAL_SIZE=67108864UL','-Irk3506_8710/port')},
        @{Name='resource_usage'; Source=@('tests/resource_usage_test.c','source/data_transfer.c','source/tx_frame_log.c','source/spi_flash.c'); Extra=@()},
        @{Name='adc_telemetry'; Source=@('tests/adc_telemetry_test.c'); Extra=@('-lm')},
        @{Name='param_store'; Source=@('tests/fpga_param_store_test.c')+$store; Extra=@()},
        @{Name='param_entry'; Source=@('tests/param_entry_regression_test.c')+$deps; Extra=@()},
        @{Name='protocol'; Source=@('tests/protocol_v08_test.c')+$deps; Extra=@()},
        @{Name='protocol_selftest'; Source=@('tests/protocol_v08_test.c')+$deps; Extra=@('-DFPGA_PROTOCOL_SELF_TEST')},
        @{Name='tx_log_master'; Source=@('tests/tx_frame_log_test.c')+$deps; Extra=@()},
        @{Name='tx_log_slave'; Source=@('tests/tx_frame_log_test.c')+$deps; Extra=@('-DDATA_TRANSFER_SPI2_SLAVE_TEST')},
        @{Name='data_pattern'; Source=@('tests/data_transfer_pattern_test.c','tests/data_transfer_pattern/pattern.c','source/data_transfer.c','source/tx_frame_log.c','source/spi_flash.c'); Extra=@()},
        # Retain the original fine-grained fault matrix at an 8 KiB threshold.
        @{Name='data_master_8k'; Source=@('tests/data_transfer_v08_test.c','source/data_transfer.c','source/tx_frame_log.c','source/spi_flash.c'); Extra=@('-DDATA_TRANSFER_FLASH_COMMIT_SIZE=8192UL')},
        @{Name='data_slave_8k'; Source=@('tests/data_transfer_v08_test.c','source/data_transfer.c','source/tx_frame_log.c','source/spi_flash.c'); Extra=@('-DDATA_TRANSFER_FLASH_COMMIT_SIZE=8192UL','-DDATA_TRANSFER_SPI2_SLAVE_TEST')},
        @{Name='data_batch_master'; Source=@('tests/data_transfer_batch_test.c','source/data_transfer.c','source/tx_frame_log.c','source/spi_flash.c'); Extra=@()},
        @{Name='data_batch_slave'; Source=@('tests/data_transfer_batch_test.c','source/data_transfer.c','source/tx_frame_log.c','source/spi_flash.c'); Extra=@('-DDATA_TRANSFER_SPI2_SLAVE_TEST')},
        @{Name='spi3_cs'; Source=@('tests/spi3_cs_test.c'); Extra=@('-flto','-DTK8710_TMS570_PAYLOAD_ONLY','-Irk3506_8710/inc/driver','-Irk3506_8710/port')},
        @{Name='spi3_diagnostic'; Source=@('tests/spi3_cs_test.c'); Extra=@('-flto','-DTK8710_TMS570_PAYLOAD_ONLY','-DTK8710_REGISTER_RW_TEST','-Irk3506_8710/inc/driver','-Irk3506_8710/port')},
        @{Name='core_init'; Source=@('tests/core_init_test.c'); Extra=@('-flto','-Irk3506_8710/inc/driver','-Irk3506_8710/port')},
        @{Name='register_rw'; Source=@('tests/register_rw_test.c'); Extra=@('-flto','-DTK8710_REGISTER_RW_TEST','-Irk3506_8710/inc/driver','-Irk3506_8710/port')},
        @{Name='acm_watchdog'; Source=@('tests/acm_watchdog_test.c'); Extra=@('-D__USE_MINGW_ANSI_STDIO=1','-flto','-Irk3506_8710/inc/driver','-Irk3506_8710/port')}
    )
    foreach ($case in $cases) {
        $exe = 'tmp/v08/' + $case.Name + '.exe'
        if ($case.Name -notin @('adc_telemetry', 'param_store', 'emif_sram', 'external_sram')) {
            $case.Source += 'source/resource_usage.c'
        }
        if ($case.Name -in @('core_init', 'register_rw', 'acm_watchdog')) {
            $case.Source += 'rk3506_8710/src/driver/tk8710_wakeup.c'
        }
        & gcc @flags @($case.Extra) @($case.Source) -o $exe
        if ($LASTEXITCODE -ne 0) { throw "Compile failed: $($case.Name)" }
        if (!$BuildOnly) {
            & $exe
            if ($LASTEXITCODE -ne 0) { throw "Test failed: $($case.Name)" }
        }
    }
} finally { Pop-Location }
