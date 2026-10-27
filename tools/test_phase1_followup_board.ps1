param([string]$Port='COM47',[int]$Baud=921600)
$ErrorActionPreference='Stop'
$env:MIAOYUE_CAN_SERIAL=if($env:MIAOYUE_CAN_SERIAL){$env:MIAOYUE_CAN_SERIAL}else{'206B358B3543'}
$tester=Join-Path $PSScriptRoot 'gui_tester/gui_tester.exe'
$s=[IO.Ports.SerialPort]::new($Port,$Baud,'None',8,'One')
$s.WriteTimeout=5000
$original=@{}
$prepared=$false
function At([string]$cmd,[bool]$allowError=$false) {
 $s.DiscardInBuffer(); $s.Write("$cmd`r`n"); $r=''; $w=[Diagnostics.Stopwatch]::StartNew()
 while($w.Elapsed.TotalSeconds -lt 30) { $r+=$s.ReadExisting(); if($r.Contains('SAT>')){break}; Start-Sleep -Milliseconds 40 }
 if(!$r.Contains('SAT>') -or (!$allowError -and $r -match '(?m)^\s*ERROR\b')) { throw "$cmd => $r" }
 return $r
}
function Can([string]$cmd,[string[]]$values) {
 $s.DiscardInBuffer(); & $tester can-command $cmd @values | Write-Host
 if($LASTEXITCODE -ne 0){throw 'CAN send failed'}
 $r=''; $w=[Diagnostics.Stopwatch]::StartNew()
 while($w.Elapsed.TotalSeconds -lt 10) { $r+=$s.ReadExisting(); if($r -match 'RC OK|RC ERR'){break}; Start-Sleep -Milliseconds 60 }
 Write-Output ($r.Trim() -replace '[\r\n]+',' | ')
 if($r -notmatch ('RC OK CMD_'+$cmd)){throw "CAN rejected: $r"}
}
function Reg([int]$ant) {
 $r=At ('AT+RREG=0x{0:X4}' -f (0x08C8+4096*$ant))
 if($r -notmatch 'VALUE=0x([0-9A-Fa-f]{8})'){throw $r}
 return [Convert]::ToUInt32($Matches[1],16)
}
try {
 $s.Open(); Write-Output (At 'AT+VER').Trim()
 if((At 'AT+STATE') -notmatch 'CONTROL_READY MODE=255'){throw 'Need control ready'}
 # STOP can leave TK8710 registers reset; reload saved DC before taking a baseline.
 if((At 'AT+RST') -notmatch 'APP_VERSION='){throw 'No baseline reset banner'}
 Write-Output 'DC_BASELINE_RELOADED_FROM_STORE'
 for($i=0;$i -lt 8;$i++) {
  $original[$i]=Reg $i; $v=[uint32]($original[$i] -bxor 65536)
  Can '0E' @([string]($i+1),[string]($v -shr 16),[string]($v -band 65535))
 }
 if((At 'AT+RST') -notmatch 'APP_VERSION='){throw 'No reset banner'}
 for($i=0;$i -lt 8;$i++) { if((Reg $i) -ne [uint32]($original[$i] -bxor 65536)){throw "CAN DC mismatch $i"} }
 Write-Output 'TC14_CAN_DC8_RESET_PASS'
 for($i=0;$i -lt 8;$i++){[void](At ('AT+SETTXDC={0},{1},{2}' -f $i,($original[$i] -shr 16),($original[$i] -band 65535)))}
 [void](At 'AT+RST')
 Can '08' @('prepare'); $prepared=$true
 foreach($cmd in @('AT+SETPARAM=6,0,0,0,0,52,19728,52,36524,504308000,126,46,255,255','AT+SETTXDC=0,1024,848','AT+WREG=0xC020,0xF6097E0F','AT+SETMODE=0','AT+DTCLEAR','AT+RST')) {
  $r=At $cmd $true; if($r -notmatch 'ERROR upgrade busy'){throw "Guard failed: $cmd $r"}
 }
 foreach($cmd in @('AT+VER','AT+STATE','AT+PARAMSTORE')){[void](At $cmd)}
 Can '10' @(); $prepared=$false
 Write-Output 'OTA_GUARD_PASS mutation6 query3 exit0x10'
 $s.DiscardInBuffer(); $s.Write("AT+HELP`r`n"+('X'*20000)+"`r`n")
 Start-Sleep -Seconds 2; $r=$s.ReadExisting(); Write-Output ('OVERFLOW_RESPONSE '+$r.Substring([Math]::Max(0,$r.Length-500)))
 if($r -notmatch 'ERROR command too long|ERROR console RX overflow'){throw 'No overflow error'}
 [void](At 'AT+VER'); Write-Output 'AT_LONG20000_RECOVERY_PASS'
 $r=At 'AT+RREG=0xC020'; if($r -notmatch 'VALUE=(0x[0-9A-Fa-f]+)'){throw $r}; $regBefore=$Matches[1]
 $s.Write('AT+WREG=0xC020,'); & $tester can-command 07 | Write-Host
 Start-Sleep -Seconds 3; $s.DiscardInBuffer(); $s.Write("123`r`n"); Start-Sleep -Milliseconds 200
 $r=$s.ReadExisting(); if($r -notmatch 'ERROR unknown command'){throw "Residual parsing failed: $r"}
 $r=At 'AT+RREG=0xC020'; if(!$r.Contains("VALUE=$regBefore")){throw 'Residual input changed register'}
 Write-Output 'AT_RESET_RESIDUAL_PASS register=C020 unchanged'
 Write-Output 'FOLLOWUP_BOARD_PASS'
} finally {
 if($s.IsOpen){
  try {
   if($prepared){Can '10' @()}
   foreach($i in $original.Keys){[void](At ('AT+SETTXDC={0},{1},{2}' -f $i,($original[$i] -shr 16),($original[$i] -band 65535)))}
   [void](At 'AT+RST')
   foreach($i in $original.Keys){if((Reg $i) -ne $original[$i]){throw "DC restore mismatch $i"}}
   Write-Output 'FOLLOWUP_DC_RESTORE_PASS'
  } finally {$s.Close();$s.Dispose()}
 }
}
