param([Parameter(Mandatory=$true)][string]$Expected,
      [string]$Port='COM47', [string]$CanSerial='206B358B3543')
$ErrorActionPreference='Stop'
$s=[IO.Ports.SerialPort]::new($Port,921600,'None',8,'One')
try {
    $s.Open(); $s.DiscardInBuffer(); $s.Write("AT+SELFTEST`r`n")
    $response=''; $w=[Diagnostics.Stopwatch]::StartNew()
    while($w.Elapsed.TotalSeconds -lt 10){
        $response+=$s.ReadExisting(); if($response.Contains('SAT>')){break}
        Start-Sleep -Milliseconds 40
    }
    Write-Output $response
    if($response -notmatch ('SELFTEST faults='+[regex]::Escape($Expected))){throw 'SELFTEST bitmap mismatch'}
} finally {if($s.IsOpen){$s.Close()};$s.Dispose()}
$exe=Join-Path $PSScriptRoot '../tmp/parameter_v4/test_can_ports_board.exe'
& $exe $CanSerial A faults $Expected
if($LASTEXITCODE -ne 0){throw 'CAN bitmap mismatch'}
Write-Output "FAULT_REPORT_PASS expected=$Expected"
