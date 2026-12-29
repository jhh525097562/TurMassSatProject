param(
    [string]$Port = 'COM47',
    [int]$Baud = 921600,
    [string]$ExpectedVersion = ''
)

$ErrorActionPreference = 'Stop'
$serial = [System.IO.Ports.SerialPort]::new($Port, $Baud, 'None', 8, 'One')
$serial.ReadTimeout = 1000
$serial.WriteTimeout = 1000
$original = @{}
$changed = $false
$modeStarted = $false

function Send-At([string]$command, [int]$timeoutSeconds = 20) {
    $serial.DiscardInBuffer()
    $serial.Write("$command`r`n")
    $response = ''
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    while ($watch.Elapsed.TotalSeconds -lt $timeoutSeconds) {
        $response += $serial.ReadExisting()
        if ($response -match 'SAT>') { break }
        Start-Sleep -Milliseconds 100
    }
    Write-Host "COMMAND=$command"
    $summary = ($response -split '[\r\n]+') | Where-Object {
        $_ -match '^(VER=|STATE=|VALUE=|RF_TX_DC |APP_VERSION=|OK result=|ERROR |SAT>)' -or
        $_ -match 'SAT APP RF TX DC set:'
    }
    Write-Host ($summary -join ' | ')
    if ($response -notmatch 'SAT>') { throw "Timed out waiting for $command" }
    return $response
}

function Read-Register([string]$address) {
    $response = Send-At "AT+RREG=$address"
    if ($response -notmatch 'VALUE=0x([0-9A-Fa-f]{8})') {
        throw "No register value for $address"
    }
    return [Convert]::ToUInt32($Matches[1], 16)
}

function Set-Dc([int]$antenna, [uint32]$value, [bool]$useHex) {
    $i = ($value -shr 16) -band 0xFFFF
    $q = $value -band 0xFFFF
    $iText = if ($useHex) { '0x{0:X4}' -f $i } else { [string]$i }
    $qText = if ($useHex) { '0x{0:X4}' -f $q } else { [string]$q }
    $response = Send-At "AT+SETTXDC=$antenna,$iText,$qText"
    if ($response -notmatch 'OK result=0') {
        throw "SETTXDC failed for antenna $antenna"
    }
}

function Assert-Register([string]$address, [uint32]$expected) {
    $actual = Read-Register $address
    if ($actual -ne $expected) {
        throw ('Register {0}: expected 0x{1:X8}, got 0x{2:X8}' -f $address, $expected, $actual)
    }
    Write-Output ('REGISTER_PASS address={0} value=0x{1:X8}' -f $address, $actual)
}

try {
    $serial.Open()
    $version = [regex]::Match((Send-At 'AT+VER'), 'VER=([0-9]+(?:\.[0-9]+)+)').Groups[1].Value
    if (-not $version -or ($ExpectedVersion -and $version -ne $ExpectedVersion)) {
        throw "Unexpected firmware version: $version"
    }
    $startupPattern = 'APP_VERSION=' + [regex]::Escape($version)
    if ((Send-At 'AT+STATE') -notmatch 'STATE=CONTROL_READY MODE=255') {
        throw 'Board is not control-ready'
    }
    if ((Send-At 'AT+MIAOYUETM') -notmatch 'pending=0 dtActive=0') {
        throw 'Data-transfer queue must be empty before the test'
    }
    $standby0 = Read-Register '0x08C8'
    $standby7 = Read-Register '0x78C8'

    foreach ($command in @('AT+SETTXDC=8,1,1', 'AT+SETTXDC=0,65536,1',
                           'AT+SETTXDC=0,1,65536', 'AT+SETTXDC=0,-1,1')) {
        if ((Send-At $command) -notmatch 'ERROR expected antenna=0\.\.7') {
            throw "Invalid value accepted: $command"
        }
    }
    Assert-Register '0x08C8' $standby0
    Assert-Register '0x78C8' $standby7

    if ((Send-At 'AT+SETMODE=0' 45) -notmatch 'OK result=0') {
        throw 'Could not enter running mode'
    }
    $modeStarted = $true
    $original[0] = Read-Register '0x08C8'
    $original[7] = Read-Register '0x78C8'
    Write-Output ('ACTIVE_BASELINE antenna=0 value=0x{0:X8} antenna=7 value=0x{1:X8}' -f $original[0], $original[7])

    $test0 = [uint32]($original[0] -bxor 0x00010000)
    $test7 = [uint32]($original[7] -bxor 1)
    $changed = $true
    Set-Dc 0 $test0 $false
    Assert-Register '0x08C8' $test0
    Set-Dc 0 $test0 $true
    Assert-Register '0x08C8' $test0
    Set-Dc 7 $test7 $true
    Assert-Register '0x78C8' $test7
    if ((Send-At 'AT+STOP') -notmatch 'OK result=0') { throw 'STOP failed' }
    $modeStarted = $false
    if ((Send-At 'AT+DTCLEAR') -notmatch 'DTCLEAR OK') { throw 'DTCLEAR failed' }

    if ((Send-At 'AT+RST' 30) -notmatch $startupPattern) {
        throw "Reset did not start App $version"
    }
    Assert-Register '0x08C8' $test0
    Assert-Register '0x78C8' $test7
    Write-Output 'TXDC_PASS invalid=4 antenna=0,7 liveReadback=1 decimalHexEquivalent=1 resetRestore=1'
} finally {
    if ($serial.IsOpen) {
        try {
            if ($modeStarted) {
                [void](Send-At 'AT+STOP')
                [void](Send-At 'AT+DTCLEAR')
            }
            if ($changed) {
                Set-Dc 0 $original[0] $true
                Set-Dc 7 $original[7] $true
                if ((Send-At 'AT+RST' 30) -notmatch $startupPattern) {
                    throw 'Restore reset failed'
                }
                Assert-Register '0x08C8' $original[0]
                Assert-Register '0x78C8' $original[7]
                Write-Output 'TXDC_BASELINE_RESTORED'
            }
        } catch {
            Write-Output "RESTORE_FAILURE=$($_.Exception.Message)"
            throw
        } finally {
            $serial.Close()
        }
    }
    $serial.Dispose()
}
