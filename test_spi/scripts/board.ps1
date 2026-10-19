[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][ValidateSet('baseline','inspect','reset','verify','flash','uart')][string]$Action,
    [Parameter(Mandatory=$true)][ValidatePattern('^[a-z0-9_]+$')][string]$Label,
    [string]$Port = 'COM47',
    [string]$Command = 'STATUS',
    [string]$Uniflash = 'F:\ti\uniflash_9.6.0'
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if ($Action -in @('flash', 'inspect', 'reset', 'verify')) {
    $manifest = Get-Content -LiteralPath (Join-Path $root 'images\bench\manifest.json') -Raw | ConvertFrom-Json
    $build = $manifest.appBuild
    if ($build.variant -ne 'bench' -or $build.spi2Slave -ne 1 -or
        $build.uart -ne 'LIN_UART' -or $build.uartPeripheral -ne 'scilinREG' -or
        $build.uartBaud -ne 115200 -or $build.uartFormat -ne '8N1' -or
        $build.PSObject.Properties.Name -contains 'uartLegacy' -or
        $build.compileFlags -notcontains '--define=TEST_SPI_SPI2_SLAVE=1' -or
        $build.linkFlags -notcontains '--define=TEST_SPI_SPI2_SLAVE=1' -or
        @($build.compileFlags + $build.linkFlags) -match 'TEST_SPI_UART_LEGACY') {
        throw 'Rebuild bench: dual SLAVE with LIN_UART/scilinREG/115200/8N1 metadata is required; historical uartLegacy metadata is not current.'
    }
    $hex = Join-Path $root 'images\bench\turmass_boot_app_flash.hex'
    if ((Get-FileHash -LiteralPath $hex -Algorithm SHA256).Hash.ToLowerInvariant() -ne $manifest.imageSha256) { throw 'Image hash mismatch' }
}
$dir = Join-Path $root "logs\board\$Label"
if (Test-Path -LiteralPath $dir) { throw "Refusing evidence overwrite: $dir" }
$null = New-Item -ItemType Directory -Path $dir
$ccs = Join-Path $Uniflash 'deskdb\content\TICloudAgent\win\ccs_base'
$env:PATH = (Join-Path $Uniflash 'jre\bin') + ';' + (Join-Path $ccs 'common\bin') + ';' + $env:PATH
$serial = $null
try {
    if ($Action -eq 'uart' -or $Action -eq 'reset') {
        $serial = [IO.Ports.SerialPort]::new($Port,115200,'None',8,'One')
        $serial.Handshake = 'None'
        $serial.DtrEnable = $false
        $serial.RtsEnable = $false
        $serial.ReadBufferSize = 131072
        $serial.WriteTimeout = 1000
        $serial.Open()
    }
    if ($Action -eq 'uart') {
        $serial.DiscardInBuffer()
        $serial.Write($Command + "`n")
        $reply = ''
        $timer = [Diagnostics.Stopwatch]::StartNew()
        while ($timer.ElapsedMilliseconds -lt 2500) {
            Start-Sleep -Milliseconds 20
            $reply += $serial.ReadExisting()
        }
        [IO.File]::WriteAllText((Join-Path $dir 'uart.log'), $reply)
        $reply
        if ($reply -notmatch '(STAT |CLEARED |HELP |BUSY CLEAR|SAT> )') { throw 'No recognized UART response' }
    } elseif ($Action -eq 'flash') {
        if (!(Test-Path -LiteralPath (Join-Path $root 'logs\board\baseline\bank7.bin'))) { throw 'Run baseline backup first' }
        $flashArgs = @('flash', ('"--config=' + $root + '\target\TMS570LS3137.ccxml"'), '--setting', 'FlashEraseSelection=1',
            '--flash', ('"' + $hex + '"'), '--verify', '--verbose')
        $process = Start-Process -FilePath (Join-Path $ccs 'DebugServer\bin\DSLite.exe') -ArgumentList $flashArgs -NoNewWindow -PassThru `
            -RedirectStandardOutput (Join-Path $dir 'flash.log') -RedirectStandardError (Join-Path $dir 'flash.err')
        $null = $process.Handle
        if (!$process.WaitForExit(55000)) { throw 'Programmer is still running; inspect before any further operation' }
        $process.Refresh()
        $result = @{ exitCode=$process.ExitCode; imageSha256=$manifest.imageSha256; appCrc32=$manifest.app.crc32; completed=[DateTime]::UtcNow.ToString('o') }
        $result | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $dir 'result.json') -Encoding ASCII
        $result
        if ($null -eq $process.ExitCode -or $process.ExitCode -ne 0) { throw 'Programming failed' }
    } else {
        try {
            $ErrorActionPreference = 'Continue'
            $output = (& (Join-Path $ccs 'scripting\bin\dss.bat') (Join-Path $PSScriptRoot 'target.js') $root $Action $dir 2>&1 | Out-String)
            $code = $LASTEXITCODE
        } finally { $ErrorActionPreference = 'Stop' }
        [IO.File]::WriteAllText((Join-Path $dir 'tool.log'), $output)
        $output
        if ($Action -eq 'reset') {
            $text = $serial.ReadExisting()
            [IO.File]::WriteAllText((Join-Path $dir 'uart.log'), $text)
            $text
            if ($text -notmatch '(?m)^TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=115200 max=4096\r?$') { throw 'LIN_UART bench startup banner missing' }
        }
        if ($code -ne 0 -or $output -match 'FAILURE=') { throw "DSS failed: $Label" }
    }
} finally {
    if ($null -ne $serial) {
        if ($serial.IsOpen) { $serial.Close() }
        $serial.Dispose()
    }
}
