param([Parameter(Mandatory=$true)][string]$Exe, [switch]$BannerOnly)
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path -LiteralPath $Exe).ProviderPath
$testRoot = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path -LiteralPath $testRoot -PathType Container)) { throw 'Missing test_spi directory' }
$logParent = Join-Path $testRoot 'logs\gui_selftest'
New-Item -ItemType Directory -Force -Path $logParent | Out-Null
$evidence = Join-Path $logParent ('verify_' + (Get-Date -Format 'yyyyMMdd_HHmmss_fff') + '_' + [Guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $evidence | Out-Null
$script:checks = 0
$script:moduleSamples = 0
$script:results = @()
function Assert-Check([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
    $script:checks++
}
function Invoke-Mock([string]$Name, [string[]]$Options, [int]$Expected = 0) {
    $parent = Join-Path $evidence $Name
    New-Item -ItemType Directory -Path $parent | Out-Null
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $Exe
    $argv = @($Options)
    if ($Options -notcontains '--self-test' -and $Options -notcontains '--self-test-banner') { $argv += @('--out-dir', $parent) }
    # Arguments here never contain embedded quotes or a trailing backslash.
    $psi.Arguments = ($argv | ForEach-Object { '"' + $_ + '"' }) -join ' '
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.WorkingDirectory = $testRoot
    $process = New-Object System.Diagnostics.Process
    $process.StartInfo = $psi
    $clock = [Diagnostics.Stopwatch]::StartNew()
    [void]$process.Start()
    $outputTask = $process.StandardOutput.ReadToEndAsync()
    $errorTask = $process.StandardError.ReadToEndAsync()
    $sawDll = $false
    while (-not $process.WaitForExit(20)) {
        try {
            $process.Refresh()
            foreach ($module in $process.Modules) {
                if ($module.ModuleName -match '(?i)jtool.*\.dll$') { $sawDll = $true }
            }
            $script:moduleSamples++
        } catch [System.ComponentModel.Win32Exception] {
            # The process can exit between WaitForExit and module enumeration.
            if (-not $process.HasExited) { throw }
        }
        if ($clock.Elapsed.TotalSeconds -gt 55) {
            # Never terminate a worker; request the normal GUI close path if available.
            [void]$process.CloseMainWindow()
            throw "${Name}: exceeded 55 seconds; cooperative close requested"
        }
    }
    $stdout = $outputTask.Result
    $stderr = $errorTask.Result
    $exitCode = $process.ExitCode
    $process.Dispose()
    [IO.File]::WriteAllText((Join-Path $parent 'stdout.txt'), $stdout)
    [IO.File]::WriteAllText((Join-Path $parent 'stderr.txt'), $stderr)
    Assert-Check (-not $sawDll) "${Name}: JTOOL DLL was loaded in mock mode"
    Assert-Check ($exitCode -eq $Expected) "${Name}: exit $exitCode, expected $Expected`n$stdout`n$stderr"
    Assert-Check ($stderr.Length -eq 0) "${Name}: unexpected stderr: $stderr"
    $script:results += [pscustomobject]@{name=$Name; exit_code=$exitCode; elapsed_ms=$clock.ElapsedMilliseconds; jtool_loaded=$sawDll}
    Write-Host "${Name}: exit=$exitCode, $($clock.ElapsedMilliseconds) ms, no JTOOL module"
    $runs = @(Get-ChildItem -LiteralPath $parent -Directory -Filter 'run_*')
    return [pscustomobject]@{parent=$parent; stdout=$stdout; runs=$runs}
}
function Run-Data($Invocation) {
    Assert-Check ($Invocation.runs.Count -eq 1) 'Expected one unique run directory'
    $dir = $Invocation.runs[0].FullName
    $summary = Get-Content -LiteralPath (Join-Path $dir 'summary.json') -Raw | ConvertFrom-Json
    $metadata = Get-Content -LiteralPath (Join-Path $dir 'metadata.json') -Raw | ConvertFrom-Json
    $cases = @(Get-Content -LiteralPath (Join-Path $dir 'status.jsonl') | ForEach-Object { $_ | ConvertFrom-Json })
    return [pscustomobject]@{dir=$dir; summary=$summary; metadata=$metadata; cases=$cases}
}

# Every process is a memory self-test, --gui-smoke, or explicitly --mock.
$bannerMemory = Invoke-Mock 'banner_memory' @('--self-test-banner')
Assert-Check ($bannerMemory.stdout -match 'BANNER_SELF_TEST PASS') 'Real-format banner and default-output regressions'
if (-not $BannerOnly) {
$memory = Invoke-Mock 'memory' @('--self-test')
Assert-Check ($memory.stdout -match 'SELF_TEST PASS') 'Memory self-test did not report PASS through redirected stdout'
$base = @('--test','--mock','--slave-confirmed')
$all = Run-Data (Invoke-Mock 'all_boundaries' ($base + @('--seed','123456')))
Assert-Check ($all.cases.Count -eq 30) 'Default boundary list count'
Assert-Check ($all.summary.scan_calls -eq 1) 'One worker discovery before opening both adapters'
Assert-Check ($all.metadata.guard_ms -eq 100 -and $all.metadata.read_chunk -eq 0) 'Default timing metadata'
foreach ($case in $all.cases) {
    $name = 'case_{0:D6}' -f [int]$case.case
    $tx = [IO.File]::ReadAllBytes((Join-Path $all.dir ($name + '_tx.bin')))
    $rx = [IO.File]::ReadAllBytes((Join-Path $all.dir ($name + '_rx.bin')))
    Assert-Check ($case.pass -and $tx.Length -eq $case.length -and $rx.Length -eq $case.length) 'Exact N-byte files'
    Assert-Check ([Convert]::ToBase64String($tx) -ceq [Convert]::ToBase64String($rx)) 'TX/RX byte equality'
    Assert-Check ($case.elapsed_ms -ge ([Math]::Ceiling($case.length * 8000.0 / 11520) + 190)) 'Guard and UART drain apply without COM'
}
$chunk = Run-Data (Invoke-Mock 'chunk_one_uart' @('--test','--mock','--lengths','1,17,4096','--read-chunk','1','--delay-ms','0','--com','COM47'))
Assert-Check ($chunk.summary.read_calls -eq 4114 -and $chunk.summary.write_calls -eq 3) 'Chunk=1 consumes exactly N clocks'
Assert-Check ((Get-Content -LiteralPath (Join-Path $chunk.dir 'uart.raw.log') -Raw) -match 'TEST_SPI READY') 'Raw UART banner persisted'
Assert-Check ((Get-Content -LiteralPath (Join-Path $chunk.dir 'uart.raw.log') -Raw) -match 'TX2 00000FE0:') 'Raw UART trace reached final 32-byte line'
Assert-Check ($chunk.metadata.com -eq 'COM47' -and $chunk.metadata.baud -eq 115200 -and $chunk.metadata.framing -eq '8N1' -and -not $chunk.metadata.dtr -and -not $chunk.metadata.rts) 'LIN UART metadata'
$repeat = Run-Data (Invoke-Mock 'repeat_seed' ($base + @('--lengths','19','--repeat','2','--seed','99','--delay-ms','0','--read-chunk','7')))
$first = [IO.File]::ReadAllBytes((Join-Path $repeat.dir 'case_000001_tx.bin'))
$second = [IO.File]::ReadAllBytes((Join-Path $repeat.dir 'case_000002_tx.bin'))
Assert-Check ([Convert]::ToBase64String($first) -cne [Convert]::ToBase64String($second)) 'Repeat patterns must differ'
$replay = Run-Data (Invoke-Mock 'seed_replay' ($base + @('--lengths','19','--repeat','2','--seed','99','--delay-ms','0','--read-chunk','7')))
Assert-Check ([Convert]::ToBase64String($first) -ceq [Convert]::ToBase64String([IO.File]::ReadAllBytes((Join-Path $replay.dir 'case_000001_tx.bin')))) 'Seed replay must be deterministic'
foreach ($fault in @('mismatch','write','read','read-late','stale','mutate')) {
    $expected = if ($fault -eq 'mutate') { 0 } else { 1 }
    $run = Run-Data (Invoke-Mock ('fault_' + $fault) ($base + @('--lengths','33','--repeat','3','--delay-ms','0','--read-chunk','7','--mock-fault',$fault)) $expected)
    Assert-Check ($run.cases.Count -eq $(if ($expected -eq 0) { 3 } else { 1 })) 'Stop on first failed case'
    if ($fault -eq 'mismatch') { Assert-Check ($run.cases[0].mismatch_offset -eq 0 -and $run.cases[0].mismatch_count -eq 1) 'Exact mismatch details' }
    if ($fault -eq 'write') { Assert-Check ($run.summary.read_calls -eq 0 -and $run.summary.write_calls -eq 1) 'Failed write must not read or retry' }
    if ($fault -eq 'read') { Assert-Check ($run.summary.read_calls -eq 1 -and $run.cases[0].received -eq 0) 'Failed read must not retry' }
    if ($fault -eq 'read-late') { Assert-Check ($run.summary.read_calls -eq 2 -and $run.cases[0].received -eq 7) 'Preserve successful partial read; no retry' }
    if ($expected -eq 1) { Assert-Check (Test-Path -LiteralPath (Join-Path $run.dir 'case_000001_rx.bin')) 'Failed case RX file missing' }
}
}
$slave = Run-Data (Invoke-Mock 'real_slave_banner' @('--test','--mock','--com','COM47','--lengths','17','--delay-ms','0'))
$slaveRaw = Get-Content -LiteralPath (Join-Path $slave.dir 'uart.raw.log') -Raw
$slaveSession = Get-Content -LiteralPath (Join-Path $slave.dir 'session.log') -Raw
Assert-Check ($slaveRaw -match '(?m)^TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=115200 max=4096\r?$') 'Mock fixture must match the current LIN_UART bench banner'
Assert-Check ($slaveRaw -match '(?m)^STAT rx=17 tx=17 queued=0 overflow=0 logdrop=0 spi1err=0 spi2err=0 underrun=0 spi2=SLAVE uart=LIN_UART\r?$' -and $slaveRaw -notmatch 'LEGACY_SCILIN') 'Current mock STATUS must use LIN_UART'
Assert-Check ($slaveSession -match 'UART preflight: banner=1 spi2=SLAVE') 'Real SLAVE banner must be accepted before SPI'
Assert-Check ($slave.cases.Count -eq 1 -and $slave.cases[0].pass -and $slave.summary.write_calls -eq 1) 'Real banner must allow a complete raw transfer'
$master = Run-Data (Invoke-Mock 'reject_master' @('--test','--mock','--com','COM47','--lengths','17','--mock-fault','master') 1)
Assert-Check ($master.summary.scan_calls -eq 0 -and $master.summary.write_calls -eq 0 -and $master.summary.read_calls -eq 0) 'MASTER firmware must be rejected before SPI discovery or transfers'
Assert-Check ((Get-Content -LiteralPath (Join-Path $master.dir 'uart.raw.log') -Raw) -match 'spi2=MASTER uart=LIN_UART baud=115200 max=4096') 'MASTER fixture must match current default firmware'
Assert-Check ((Get-Content -LiteralPath (Join-Path $master.dir 'session.log') -Raw) -match 'ABORT before SPI: Incompatible firmware role/banner') 'MASTER rejection must name the incompatible role/banner'
$bannerMaster = Run-Data (Invoke-Mock 'banner_master_only' @('--test','--mock','--com','COM47','--lengths','17','--mock-fault','banner-master') 1)
Assert-Check ($bannerMaster.summary.scan_calls -eq 0 -and $bannerMaster.summary.write_calls -eq 0 -and $bannerMaster.summary.read_calls -eq 0) 'MASTER banner must block SPI even when STATUS reports SLAVE'
$status = Run-Data (Invoke-Mock 'reject_status_error' @('--test','--mock','--com','COM47','--lengths','17','--repeat','2','--mock-fault','status') 1)
Assert-Check ($status.cases.Count -eq 1 -and -not $status.cases[0].uart_ok) 'Postcase overflow must stop run'
Assert-Check ((Get-Content -LiteralPath (Join-Path $status.dir 'session.log') -Raw) -match 'UART postcase failed: Firmware error/drop counters.*overflow=1') 'Postcase reason must identify the reported counter'
$noBanner = Run-Data (Invoke-Mock 'status_without_banner' @('--test','--mock','--com','COM47','--lengths','17','--mock-fault','no-banner'))
Assert-Check ($noBanner.cases[0].pass -and $noBanner.summary.write_calls -eq 1) 'Complete TEST_SPI STATUS must identify running firmware without a new boot banner'
foreach ($diagnostic in @(
    @{fault='spi1-history'; reason='Firmware error/drop counters (zero required): spi1err=4'},
    @{fault='foreign'; reason='No fresh valid STATUS within 2500 ms.'},
    @{fault='uart-io'; reason='UART I/O failure'},
    @{fault='queued'; reason='Pending payload: queued=1 byte(s); FIFO must be empty.'}
)) {
    $invocation = Invoke-Mock ('diag_' + $diagnostic.fault) @('--test','--mock','--com','COM47','--lengths','32','--mock-fault',$diagnostic.fault) 1
    $run = Run-Data $invocation
    $reason = [Regex]::Escape($diagnostic.reason)
    $session = Get-Content -LiteralPath (Join-Path $run.dir 'session.log') -Raw
    Assert-Check ($run.summary.scan_calls -eq 0 -and $run.summary.write_calls -eq 0 -and $run.summary.read_calls -eq 0 -and $run.cases.Count -eq 0) 'Preflight failure must reject before any SPI operation'
    Assert-Check ($session -match ('ABORT before SPI: ' + $reason)) 'Session must state the actual preflight reason'
    Assert-Check ($invocation.stdout -match ('FAILED: ' + $reason)) 'CLI final result must retain the specific reason'
    Assert-Check ($session -notmatch 'Conflicting banner rejected|TEST_SPI banner not captured; SPI blocked') 'Generic banner diagnosis must not mask other causes'
    if ($diagnostic.fault -eq 'spi1-history') {
        $raw = Get-Content -LiteralPath (Join-Path $run.dir 'uart.raw.log') -Raw
        Assert-Check ($raw -match 'spi1err=4.*spi2=SLAVE' -and $raw -notmatch 'TEST_SPI READY') 'Reproduce historical SPI1 errors on a running SLAVE without startup banner'
        Assert-Check ($session -notmatch 'No fresh valid STATUS|Incompatible firmware role/banner') 'Historical counters must not be misreported as timeout or role failure'
    }
}
if (-not $BannerOnly) {
$null = Invoke-Mock 'reject_missing_confirmation' @('--test','--mock','--lengths','1') 1
$null = Invoke-Mock 'reject_same_serial' ($base + @('--spi2','9a85a46b0453')) 1
$null = Invoke-Mock 'reject_invalid_serial' ($base + @('--spi1','9A85A46B045Z')) 64
$null = Invoke-Mock 'reject_length' ($base + @('--lengths','4097')) 64
$null = Invoke-Mock 'reject_chunk' ($base + @('--read-chunk','4097')) 64
$null = Invoke-Mock 'reject_negative' ($base + @('--delay-ms','-1')) 64
$null = Invoke-Mock 'reject_com' ($base + @('--com','COM47oops')) 1
}
$gui = Invoke-Mock 'gui_controls' @('--gui-smoke')
Assert-Check ($gui.stdout -match 'GUI_SMOKE PASS') 'Real-controls GUI harness did not pass'
Assert-Check ($gui.runs.Count -eq 7) 'GUI compare, scan, autotest, two diagnostic failures, Stop and Close must all persist'
Assert-Check ($gui.stdout -match 'GUI_HISTORY_STATUS: Failed: Firmware error/drop counters.*spi1err=4') 'Final GUI status must preserve the historical counter diagnosis'
Assert-Check ($gui.stdout -match 'GUI_TIMEOUT_STATUS: Failed: No fresh valid STATUS within 2500 ms') 'Final GUI status must distinguish timeout and clear the previous counter diagnosis'
$savedLogs = @($gui.runs | Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'visible_session.txt') })
Assert-Check ($savedLogs.Count -eq 1) 'Save Log must produce one new file in its unique run directory'
$cancelled = @($gui.runs | ForEach-Object { Get-Content -LiteralPath (Join-Path $_.FullName 'summary.json') -Raw | ConvertFrom-Json } | Where-Object { $_.exit_code -eq 2 })
Assert-Check ($cancelled.Count -eq 2) 'Stop and Close must both cancel cooperatively'
Assert-Check ($script:moduleSamples -gt 10) 'Need runtime module observations'
$exeHash = (Get-FileHash -LiteralPath $Exe -Algorithm SHA256).Hash.ToLowerInvariant()
[pscustomobject]@{passed=$true; banner_only=[bool]$BannerOnly; executable_sha256=$exeHash; assertions=$script:checks; module_samples=$script:moduleSamples; hardware_access=$false; runs=$script:results} |
    ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $evidence 'verification.json') -Encoding ASCII
Write-Output "MOCK VERIFICATION PASS: $($script:checks) assertions; evidence: $evidence"
Write-Output "Executable SHA256: $exeHash"
