param([string]$Port='COM47',[string]$CanSerial='206B358B3543',[int]$Rounds=20,
      [string]$CanTool='tmp/parameter_v4/test_can_ports_board.exe')
$ErrorActionPreference='Stop'
$s=[IO.Ports.SerialPort]::new($Port,921600,'None',8,'One')
$s.WriteTimeout=5000
function Read-Prompt {
 $r='';$w=[Diagnostics.Stopwatch]::StartNew()
 while($w.Elapsed.TotalSeconds -lt 45){$r+=$s.ReadExisting();if($r.Contains('SAT>')){break};Start-Sleep -Milliseconds 20}
 if(!$r.Contains('SAT>') -or $r -match '(?m)^\s*ERROR\b'){throw $r};return $r
}
function At([string]$cmd){$s.DiscardInBuffer();$s.Write("$cmd`r`n");return Read-Prompt}
try {
 $s.Open(); Write-Output (At 'AT+VER').Trim()
 if((At 'AT+STATE') -notmatch 'CONTROL_READY MODE=255'){throw 'Need control ready'}
 $r=At 'AT+MIAOYUETM';if($r -notmatch 'rate=6 '){throw 'Requires baseline rate 6'}
 [void](At 'AT+DTCLEAR')
 for($i=0;$i -lt $Rounds;$i++) {
  $s.DiscardInBuffer();$s.Write("AT+DTFILL64K`r`n");Start-Sleep -Milliseconds 100
  $rate=($i+1)%2
  & $CanTool $CanSerial A rate $rate | Write-Host
  if($LASTEXITCODE -ne 0){throw 'CAN confirmation count or latency failed'}
  $r=Read-Prompt
  if($r -notmatch 'DTFILL64K OK' -or ([regex]::Matches($r,'RC OK CMD_02')).Count -ne 1){throw "Deferred execution mismatch: $r"}
  $r=At 'AT+MIAOYUETM'
  if($r -notmatch ('rate='+($rate+6)+' ') -or $r -notmatch ('pending='+(($i+1)*66560)+' ')){throw $r}
  if((At 'AT+PARAMSTORE') -notmatch 'state=0 .*copies=3 readErrors=0 isolated=0'){throw 'Parameter store unhealthy'}
  Write-Output "SPI_SERVICE_ROUND_PASS round=$($i+1) acknowledgments=1 executions=1 pending=$(($i+1)*66560)"
 }
 Write-Output 'EXTERNAL_SERVICE_BOARD_PASS'
} finally {
 if($s.IsOpen){try{
  [void](At 'AT+SETPARAM=6,0,0,0,0,52,19728,52,36524,504308000,126,46,255,255')
  [void](At 'AT+DTCLEAR')
 }finally{$s.Close();$s.Dispose()}}
}
