param([string]$Port='COM47', [int]$Baud=921600,
      [ValidateSet('Parser','States','Transfer','Acm','Rf','Reproduce')][string]$Suite='Parser')
$ErrorActionPreference='Stop'
$s=[IO.Ports.SerialPort]::new($Port,$Baud,'None',8,'One')
$s.WriteTimeout=5000
$failures=0
$armed=$false
function At([string]$cmd) {
    $s.DiscardInBuffer(); $s.Write("$cmd`r`n")
    $r=''; $w=[Diagnostics.Stopwatch]::StartNew()
    while($w.Elapsed.TotalSeconds -lt 60) {
        $r+=$s.ReadExisting(); if($r.Contains('SAT>')){break}
        Start-Sleep -Milliseconds 30
    }
    Write-Host "COMMAND=$cmd`n$r"
    if(!$r.Contains('SAT>')){throw "Timeout: $cmd"}
    return $r
}
function Check([bool]$ok,[string]$name) {
    if($ok){Write-Host "CHECK_PASS $name"}
    else {$script:failures++; Write-Host "CHECK_FAIL $name"}
}
function Must([string]$cmd,[string]$pattern) {
    $r=At $cmd; if($r -notmatch $pattern){throw "Precondition failed: $cmd"}; return $r
}
try {
    $s.Open()
    [void](Must 'AT+STATE' 'CONTROL_READY MODE=255')
    [void](Must 'AT+MIAOYUETM' 'pending=0 dtActive=0')
    [void](Must 'AT+MIAOYUETM' 'rate=6 freqHz=504308000 rxGain=126 txGain=46 antMask=255 rfMask=255')
    [void](Must 'AT+MIAOYUETM' 's0len=0 s0gap=0 s1len=0 s1gap=0 s2len=52 s2gap=19728 s3len=52 s3gap=36524')
    [void](Must 'AT+RREG=0xC020' 'VALUE=0xF6097E0F')
    [void](Must 'AT+RREG=0x08C8' 'VALUE=0x04000350')
    $armed=$true
    if($Suite -eq 'Reproduce') {
        Check ((At 'AT+PRINTMODE=garbage') -match 'ERROR') 'invalid_printmode_rejected'
        [void](Must 'AT+SETMODE=1' 'OK result=0')
        [void](Must 'AT+DTWRITE=S,126,AT19_SENTINEL' '(?m)^OK')
        Check ((At 'AT+DTFLASHTEST') -match 'ERROR.*busy') 'flash_diagnostic_rejected_while_mode_active'
        Check ((At 'AT+DTPRINT=0,64') -match '41 54 31 39') 'pending_sentinel_preserved'
    }
    if($Suite -eq 'Parser') {
        $noArgs=@('AT','AT+HELP','AT+STOP','AT+RST','AT+STATE','AT+RS422TEST',
          'AT+VER','AT+MIAOYUETM','AT+SELFTEST','AT+DTFILL64K','AT+DTCLEAR',
          'AT+DTFLASHTEST','AT+DTFLASH2TEST','AT+DTFLASHID','AT+DTFLASHSTAT',
          'AT+DTFLASHDUMP','AT+TM','AT+ACM','AT+PARAMSTORE')
        foreach($cmd in $noArgs){Check ((At ($cmd+'=0')) -match 'ERROR') "$cmd rejects_extra_argument"}
        $invalid=@('AT+SETPARAM=1,2','AT+SETSWEEP=0,1,0','AT+SWEEPRESULT=0',
          'AT+SETMODE=8','AT+PRINTMODE=garbage','AT+DTWRITE=H,1,0G',
          'AT+DTPRINT=0','AT+RREG=0x10000','AT+WREG=0xC020,4294967296',
          'AT+RRF=8,12','AT+WRF=256,0x8C,126','AT+SETTXDC=8,0,0')
        foreach($cmd in $invalid){Check ((At $cmd) -match 'ERROR') "$cmd rejected"}
        foreach($cmd in @('AT+RRF=0,0x10000','AT+WRF=1,0x10000,126',
          'AT+WRF=1,0x8C,4294967296','AT+PRINTMODE=0,0')) {
          Check ((At $cmd) -match 'ERROR') "$cmd rejected_or_unsupported"
        }
        foreach($cmd in @('AT','AT+HELP','AT+VER','AT+STATE','AT+SELFTEST',
          'AT+PARAMSTORE','AT+TM','AT+MIAOYUETM','AT+SWEEPRESULT=0,1',
          'AT+DTFLASHID','AT+DTFLASHSTAT','AT+DTFLASHDUMP','AT+DTPRINT',
          'AT+DTPRINT=0,0','AT+RRF=0,12')) {
          Check ((At $cmd) -notmatch '(?m)^ERROR') "$cmd valid"
        }
        $a=At 'AT+RREG=0xC020'; $b=At 'AT+RREG=49184'
        $va=[regex]::Match($a,'VALUE=0x[0-9A-F]+').Value
        Check ($va -ne '' -and $b.Contains($va)) 'decimal_hex_equivalent'
        Check ((At 'AT+WREG=0xC020,0xF6097E0F') -match 'OK result=0') 'allowed_register_write'
        Check ((At 'AT+RREG=0xC020') -match 'VALUE=0xF6097E0F') 'register_readback'
        Check ((At 'AT+SETTXDC=0,1024,848') -match 'OK result=0') 'same_dc_value'
        Check ((At 'AT+SETPARAM=6,0,0,0,0,52,19728,52,36524,504308000,126,46,255,255') -match 'OK result=0') 'same_work_params'
        # Common line input layer: each terminator, split input, editing and two queued commands.
        foreach($ending in @("`r","`n","`r`n")) {
            $s.DiscardInBuffer(); $s.Write('AT'+$ending); Start-Sleep -Milliseconds 150
            Check ($s.ReadExisting() -match '(?m)^OK') ('terminator_'+[BitConverter]::ToString([Text.Encoding]::ASCII.GetBytes($ending)))
        }
        $s.DiscardInBuffer(); $s.Write('AT+V'); Start-Sleep -Milliseconds 100; $s.Write("EX`bR`r`nAT`r`n")
        Start-Sleep -Milliseconds 400; $r=$s.ReadExisting(); Write-Host $r
        Check ($r -match 'VER=' -and ([regex]::Matches($r,'(?m)^OK').Count -eq 2)) 'split_backspace_continuous'
        [void](Must 'AT+VER' 'VER=')
    }
    if($Suite -eq 'States') {
        Check ((At 'AT+ACM') -match 'ERROR result=-2') 'idle_acm_rejected'
        foreach($mode in 0..7) {
            [void](Must "AT+SETMODE=$mode" 'OK result=0')
            [void](At 'AT+STATE')
            Check ((At 'AT+SELFTEST') -match 'SELFTEST faults=0x[0-9A-F]{8}') "mode${mode}_selftest_readonly"
            Check ((At 'AT+DTFLASHID') -match 'JEDEC=010220') "mode${mode}_flash_readonly"
            Check ((At 'AT+DTFLASHTEST') -match 'ERROR.*busy') "mode${mode}_flash_test_busy"
            Check ((At 'AT+DTFLASH2TEST') -match 'ERROR.*busy') "mode${mode}_flash2_test_busy"
            if($mode -eq 7){Check ((At 'AT+ACM') -match 'ERROR result=-2') 'sensitivity_acm_rejected'}
            [void](Must 'AT+STOP' 'OK result=0')
            [void](Must 'AT+DTCLEAR' 'DTCLEAR OK')
        }
        [void](Must 'AT+DTWRITE=S,126,AT19_SENTINEL' '(?m)^OK')
        $before=At 'AT+DTPRINT=0,64'
        Check ((At 'AT+DTFLASHTEST') -match 'ERROR.*pending') 'flash_test_pending_rejected'
        Check ((At 'AT+DTFLASH2TEST') -match 'ERROR.*pending') 'flash2_test_pending_rejected'
        $after=At 'AT+DTPRINT=0,64'
        Check ($before.Trim() -eq $after.Trim()) 'pending_data_unchanged'
        [void](Must 'AT+DTCLEAR' 'DTCLEAR OK')
        Check ((At 'AT+DTFLASHTEST') -match 'DTFLASHTEST OK') 'empty_idle_flash_test'
        Check ((At 'AT+DTFLASH2TEST') -match 'DTFLASH2TEST OK') 'empty_idle_flash2_test'
    }
    if($Suite -eq 'Acm') {
        Check ((At 'AT+ACM') -match 'ERROR result=-2') 'idle_acm_rejected'
        [void](Must 'AT+SETMODE=1' 'OK result=0')
        Start-Sleep -Seconds 2
        $base=At 'AT+TM'
        $before=[int][regex]::Match($base,'ACM pending=\d+ running=\d+ completed=(\d+)').Groups[1].Value
        $genBefore=[int][regex]::Match($base,'ACM_RESULT valid=\d+ gen=(\d+)').Groups[1].Value
        Check ((At 'AT+ACM') -match 'OK result=1') 'acm_accepted'
        Check ((At 'AT+ACM') -match 'ERROR result=-2') 'pending_acm_duplicate_rejected'
        $done=$false
        for($i=0;$i -lt 25;$i++) {
            $tm=At 'AT+TM'; $m=[regex]::Match($tm,'ACM pending=(\d+) running=(\d+) completed=(\d+) last=(-?\d+)')
            if($m.Success -and [int]$m.Groups[3].Value -gt $before -and $m.Groups[1].Value -eq '0' -and $m.Groups[2].Value -eq '0') {$done=$true;break}
            Start-Sleep -Milliseconds 200
        }
        Check $done 'acm_completed_pending0_running0'
        # Driver returns the number of valid calibration runs, not a zero status.
        Check ([int]$m.Groups[4].Value -gt 0) 'acm_last_positive_valid_count'
        $result=[regex]::Match($tm,'ACM_RESULT valid=(\d+) gen=(\d+) timestampMs=(\d+) validCount=(\d+) antMask=0x([0-9A-F]+) last=(-?\d+)')
        Check ($result.Success -and $result.Groups[1].Value -eq '1' -and [int]$result.Groups[2].Value -gt $genBefore -and [int]$result.Groups[4].Value -ge 1 -and $result.Groups[6].Value -eq $result.Groups[4].Value -and $m.Groups[4].Value -eq $result.Groups[4].Value) 'acm_new_published_result'
        $factors=[regex]::Matches($tm,'ACM_FACTOR ant=(\d+) I=0x([0-9A-F]+) Q=0x([0-9A-F]+)')
        Check ($factors.Count -eq 8 -and [Convert]::ToUInt32($result.Groups[5].Value,16) -eq 255) 'acm_eight_entries_and_mask'
        foreach($f in $factors){Check ([Convert]::ToUInt32($f.Groups[2].Value,16) -le 0x3FFFF -and [Convert]::ToUInt32($f.Groups[3].Value,16) -le 0x3FFFF) ('acm_factor_18bit_ant'+$f.Groups[1].Value)}
        # The values are observations of the published result, not RF calibration accuracy acceptance.
    }
    if($Suite -eq 'Transfer') {
        $env:MIAOYUE_CAN_SERIAL='206B358B3543'
        $tester=Join-Path $PSScriptRoot 'gui_tester/gui_tester.exe'
        foreach($i in 1..5){[void](Must 'AT+DTFILL64K' 'DTFILL64K OK')}
        & $tester can-command 09 1 | Write-Host
        if($LASTEXITCODE -ne 0){throw 'CAN start failed'}
        [void](Must 'AT+MIAOYUETM' 'dtActive=1')
        Check ((At 'AT+DTFLASHTEST') -match 'ERROR.*busy') 'active_transfer_flash_test_rejected'
        Check ((At 'AT+DTFLASH2TEST') -match 'ERROR.*busy') 'active_transfer_flash2_test_rejected'
        & $tester can-command 09 0 | Write-Host
        if($LASTEXITCODE -ne 0){throw 'CAN stop failed'}
        [void](Must 'AT+DTCLEAR' 'DTCLEAR OK')
    }
    if($Suite -eq 'Rf') {
        # User-authorized register: RX gain write 0x8C / read 0x0C.
        # Never write a different RF value; use the configured baseline 126 only.
        [void](Must 'AT+MIAOYUETM' 'rxGain=126')
        foreach($ant in 0..7){[void](At "AT+RRF=$ant,0x0C")}
        foreach($mask in @(1,2,4,8,16,32,64,128,0,0x55,0xAA,0xFF)) {
            Check ((At "AT+WRF=$mask,0x8C,126") -match 'OK result=0') "rf_write_mask_$mask"
            foreach($ant in 0..7){
                if($mask -band (1 -shl $ant)) {
                    Check ((At "AT+RRF=$ant,0x0C") -match 'VALUE=0x0000007E') "rf_readback_mask_${mask}_ant_$ant"
                }
            }
        }
        foreach($cmd in @('AT+RRF=8,12','AT+RRF=0,65536',
          'AT+WRF=256,140,126','AT+WRF=1,65536,126','AT+WRF=1,140,4294967296')) {
            Check ((At $cmd) -match 'ERROR') "rf_invalid_$cmd"
        }
    }
} finally {
    if($s.IsOpen){
        try {
            if($armed){
            [void](Must 'AT+STOP' 'OK result=0')
            [void](Must 'AT+DTCLEAR' 'DTCLEAR OK')
            [void](Must 'AT+SETMODE=0' 'OK result=0')
            [void](Must 'AT+STOP' 'OK result=0')
            [void](Must 'AT+DTCLEAR' 'DTCLEAR OK')
            [void](Must 'AT+RST' 'APP_VERSION=')
            [void](Must 'AT+RREG=0x08C8' 'VALUE=0x04000350')
            }
        } finally {$s.Close();$s.Dispose()}
    }
}
if($failures){throw "AT_MATRIX_FAIL suite=$Suite count=$failures"}
Write-Host "AT_MATRIX_PASS suite=$Suite"
