param([string]$Port='COM47',[int]$Baud=921600)
# Uses and clears the entire pending-data queue on the connected test board.
$ErrorActionPreference='Stop'
$s=[IO.Ports.SerialPort]::new($Port,$Baud,'None',8,'One')
$s.WriteTimeout=5000
function At([string]$cmd,[bool]$allowError=$false) {
 $s.DiscardInBuffer(); $s.Write("$cmd`r`n"); $r=''; $w=[Diagnostics.Stopwatch]::StartNew()
 while($w.Elapsed.TotalSeconds -lt 60) {
  $r+=$s.ReadExisting(); if($r.Contains('SAT>')){break}; Start-Sleep -Milliseconds 20
 }
 if(!$r.Contains('SAT>') -or (!$allowError -and $r -match '(?m)^\s*ERROR\b')){throw "$cmd => $r"}
 return $r
}
function Pending {
 $r=At 'AT+MIAOYUETM'
 if($r -notmatch 'pending=(\d+) dtActive=0'){throw $r}
 return [int]$Matches[1]
}
function Sample([int]$offset) {
 $r=At "AT+DTPRINT=$offset,512"
 if($r -notmatch 'count=512\r?\n([0-9A-F ]+)\r?\n'){throw $r}
 $b=@($Matches[1].Trim().Split(' ') | ForEach-Object {[Convert]::ToInt32($_,16)})
 if($b.Count -ne 512){throw 'Sample length'}
 for($j=0;$j -lt $b.Count;$j++) {
  $pos=$offset+$j; $inRecord=$pos%520
  if($inRecord -lt 4){continue} # UTC varies between append operations.
  if($inRecord -lt 8){$want=@(2,126,2,0)[$inRecord-4]}
  else {$record=[int][Math]::Floor($pos/520); $want=65+(($record%128)*512+$inRecord-8)%26}
  if($b[$j] -ne $want){throw "Data mismatch at $pos actual=$($b[$j]) expected=$want"}
 }
 Write-Output "CAPACITY_SAMPLE_PASS offset=$offset bytes=512"
}
try {
 $s.Open(); Write-Output (At 'AT+VER').Trim()
 if((At 'AT+STATE') -notmatch 'CONTROL_READY MODE=255'){throw 'Need control ready'}
 if((At 'AT+DTFLASHID') -notmatch 'init=OK JEDEC=010220'){throw 'Flash unavailable'}
 [void](At 'AT+DTCLEAR'); $w=[Diagnostics.Stopwatch]::StartNew(); $full=$false
 for($i=1;$i -le 1030;$i++) {
  $r=At 'AT+DTFILL64K' $true
  if($r -match 'ERROR') {
   if($r -notmatch 'append flashErr=7 '){throw "Unexpected fill failure $r"}
   $full=$true; Write-Output "CAPACITY_FULL attempt=$i response=$($r.Trim())"; break
  }
  if($r -notmatch 'DTFILL64K OK'){throw $r}
  if(($i%10) -eq 0){Write-Output "CAPACITY_PROGRESS fills=$i pending=$(Pending) elapsedSec=$([int]$w.Elapsed.TotalSeconds)"}
 }
 if(!$full){throw 'Capacity guard was not reached'}
 $pending=Pending
 if($pending -lt (63*1024*1024) -or $pending -ge (64*1024*1024-262144)){throw "Unexpected capacity $pending"}
 $r=At 'AT+DTFILL64K' $true
 if($r -notmatch 'append flashErr=7 ' -or (Pending) -ne $pending){throw 'Full queue was modified'}
 $persisted=[int]([Math]::Floor($pending/65536)*65536)
 foreach($offset in @(0,65280,261888,16776960,33554176,50331392,($persisted-512))){Sample $offset}
 if((At 'AT+RST') -notmatch 'APP_VERSION='){throw 'Reset not observed'}
 if((Pending) -ne $persisted){throw 'Persisted size after reset'}
 foreach($offset in @(0,16776960,33554176,50331392,($persisted-512))){Sample $offset}
 Write-Output "CAPACITY_RESET_PASS before=$pending persisted=$persisted ramTailLost=$($pending-$persisted)"
 [void](At 'AT+DTCLEAR'); if((Pending) -ne 0){throw 'Clear failed'}
 [void](At 'AT+DTFILL64K'); if((Pending) -ne 66560){throw 'Reuse failed'}
 Sample 0
 Write-Output 'EXTERNAL_CAPACITY_BOARD_PASS full_guard,reject_without_overwrite,samples,reset,reuse'
} finally {
 if($s.IsOpen){try{[void](At 'AT+DTCLEAR')}finally{$s.Close();$s.Dispose()}}
}
