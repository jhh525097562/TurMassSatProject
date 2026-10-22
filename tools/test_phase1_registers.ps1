param(
    [string]$Port = 'COM47',
    [int]$Baud = 921600,
    [string]$Tester = '.\tools\gui_tester\gui_tester.exe',
    [ValidateSet('AT', 'CAN-Reserved')]
    [string]$WriteInterface = 'AT'
)

$ErrorActionPreference = 'Stop'
$registers = @(
    @{ Address = '0xC020'; Pattern = '0xA55A5AA5' },
    @{ Address = '0xC024'; Pattern = '0x5AA5A55A' }
)
$originals = @{}
$serial = [System.IO.Ports.SerialPort]::new($Port, $Baud, 'None', 8, 'One')
$serial.ReadTimeout = 1000
$serial.WriteTimeout = 1000

function Read-Register([string]$address) {
    $serial.DiscardInBuffer()
    $serial.Write("AT+RREG=$address`r`n")
    Start-Sleep -Milliseconds 500
    $response = $serial.ReadExisting()
    Write-Host "AT_READ address=$address response=$($response.Trim() -replace '[\r\n]+', ' | ')"
    if ($response -notmatch 'VALUE=(0x[0-9A-Fa-f]{8})\s+OK result=0') {
        throw "AT read failed at $address"
    }
    return $Matches[1].ToUpperInvariant()
}

function Send-Can([string]$command, [string[]]$parameters) {
    & $Tester 'can-command' $command @parameters | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "CAN command $command failed: $($parameters -join ' ')" }
    Start-Sleep -Milliseconds 250
}

function Write-Register([string]$address, [string]$value) {
    if ($WriteInterface -eq 'CAN-Reserved') {
        $serial.DiscardInBuffer()
        Send-Can '0A' @($address, $value)
        $response = ''
        $watch = [System.Diagnostics.Stopwatch]::StartNew()
        while ($watch.Elapsed.TotalSeconds -lt 8) {
            $response += $serial.ReadExisting()
            if ($response -match 'RC ERR') { break }
            Start-Sleep -Milliseconds 100
        }
        Write-Host "CAN_RESERVED address=$address response=$($response.Trim() -replace '[\r\n]+', ' | ')"
        if ($response -notmatch 'RC ERR reason=unsupported command=0x0A') {
            throw "CAN 0x0A was not rejected at $address"
        }
        return
    }
    $serial.DiscardInBuffer()
    $serial.Write("AT+WREG=$address,$value`r`n")
    Start-Sleep -Milliseconds 500
    $response = $serial.ReadExisting()
    Write-Host "AT_WRITE address=$address value=$value response=$($response.Trim() -replace '[\r\n]+', ' | ')"
    if ($response -notmatch 'OK result=0') { throw "AT write failed at $address" }
}

try {
    $serial.Open()
    foreach ($register in $registers) {
        $address = $register.Address
        $originals[$address] = Read-Register $address
    }
    foreach ($register in $registers) {
        $address = $register.Address
        $pattern = $register.Pattern
        Write-Register $address $pattern
        $actual = Read-Register $address
        $expected = if ($WriteInterface -eq 'CAN-Reserved') {
            $originals[$address]
        } else {
            $pattern.ToUpperInvariant()
        }
        if ($actual -ne $expected) {
            throw "Write/read mismatch at $address expected=$expected actual=$actual"
        }
        Send-Can '0B' @($address)
        $telemetry = (& $Tester 'can-tm-read' | Out-String).Trim()
        Write-Host $telemetry
        if ($LASTEXITCODE -ne 0) { throw "CAN telemetry failed at $address" }
        if (($telemetry -notmatch "regAddr=$address(?:\s|$)") -or
            ($telemetry -notmatch "regValue=$actual(?:\s|$)")) {
            throw "CAN telemetry register mismatch at $address expected=$actual"
        }
        Write-Output "REGISTER_CHECK_PASS interface=$WriteInterface address=$address value=$actual"
    }
} finally {
    if ($serial.IsOpen) {
        foreach ($register in $registers) {
            $address = $register.Address
            if (($WriteInterface -ne 'CAN-Reserved') -and $originals.ContainsKey($address)) {
                try {
                    Write-Register $address $originals[$address]
                    $restored = Read-Register $address
                    if ($restored -ne $originals[$address]) {
                        Write-Error "Restore mismatch at $address expected=$($originals[$address]) actual=$restored"
                    } else {
                        Write-Output "REGISTER_RESTORE_PASS address=$address value=$restored"
                    }
                } catch {
                    Write-Error "Restore failed at $address : $_"
                }
            }
        }
        $serial.Close()
    }
    $serial.Dispose()
}
