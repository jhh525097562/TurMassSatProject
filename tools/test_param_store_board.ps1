param([string]$Port='COM47',[int]$Baud=921600,[string]$ExpectedVersion='')
$ErrorActionPreference='Stop'
$serial=[System.IO.Ports.SerialPort]::new($Port,$Baud,'None',8,'One')
$serial.WriteTimeout=3000
$baseline=$null
$dc=@{}
function At([string]$command) {
    $serial.DiscardInBuffer(); $serial.Write("$command`r`n")
    $result=''; $watch=[Diagnostics.Stopwatch]::StartNew()
    while($watch.Elapsed.TotalSeconds -lt 30) {
        $result+=$serial.ReadExisting()
        if($result.Contains('SAT>')) { break }
        Start-Sleep -Milliseconds 30
    }
    if(!$result.Contains('SAT>') -or $result -match '(?m)^ERROR') { throw "$command => $result" }
    return $result
}
function Params {
    $r=At 'AT+MIAOYUETM'
    $values=@{}
    foreach($m in [regex]::Matches($r,'(\w+)=(\d+)')) { $values[$m.Groups[1].Value]=[uint32]$m.Groups[2].Value }
    return @($values.rate,$values.s0len,$values.s0gap,$values.s1len,$values.s1gap,$values.s2len,$values.s2gap,$values.s3len,$values.s3gap,$values.freqHz,$values.rxGain,$values.txGain,$values.antMask,$values.rfMask)
}
function SetParams($p) { $r=At ('AT+SETPARAM='+($p -join ',')); if($r -notmatch 'OK result=0') { throw $r } }
function Get-StoreSequence {
    $r=At 'AT+PARAMSTORE'
    if($r -notmatch 'state=0 version=4 seqHi=0x([0-9A-Fa-f]+) seqLo=0x([0-9A-Fa-f]+) copies=3 readErrors=0 isolated=0') { throw $r }
    return ([uint64][Convert]::ToUInt32($Matches[1],16)*4294967296+[Convert]::ToUInt32($Matches[2],16))
}
function Reboot {
    $r=At 'AT+RST'
    if($r -notmatch 'APP_VERSION=') { throw "Reset startup not observed: $r" }
    [void](At 'AT+VER')
}
function Reg([int]$ant) {
    $address=0x08C8+4096*$ant
    $r=At ('AT+RREG=0x{0:X4}' -f $address)
    if($r -notmatch 'VALUE=0x([0-9A-Fa-f]{8})') { throw $r }
    return [Convert]::ToUInt32($Matches[1],16)
}
function Dc([int]$ant,[uint32]$value) {
    $r=At ('AT+SETTXDC={0},{1},{2}' -f $ant,($value -shr 16),($value -band 65535))
    if($r -notmatch 'OK result=0') { throw $r }
}
try {
    $serial.Open()
    $ver=At 'AT+VER'; Write-Output $ver.Trim()
    if($ExpectedVersion -and !$ver.Contains("VER=$ExpectedVersion")) { throw 'Version mismatch' }
    if((At 'AT+STATE') -notmatch 'STATE=CONTROL_READY MODE=255') { throw 'Requires control-ready state' }
    # Mode STOP can clear hardware DC registers; use the saved startup values.
    Reboot
    $baseline=Params
    Write-Output ('BASELINE '+($baseline -join ','))
    SetParams $baseline
    $start=Get-StoreSequence
    Write-Output "HEALTHY_REPAIR_PASS sequence=$start copies=3"
    for($i=0;$i -lt 100;$i++) { SetParams $baseline }
    if((Get-StoreSequence) -ne $start) { throw 'Repeated settings wrote a new record' }
    Write-Output "DEDUPE100_PASS sequence=$start"
    foreach($rate in @(5,6,7,8,9,10,11,18)) {
        $p=$baseline.Clone(); $p[0]=$rate; SetParams $p
        if((Params)[0] -ne $rate) { throw "Rate readback $rate" }
    }
    Write-Output 'LEGAL_RATE8_PASS'
    $p=@(7,1,2,26,3,78,100,78,200,473200000,125,45,85,170)
    SetParams $p; Reboot
    if(((Params) -join ',') -ne ($p -join ',')) { throw '14 fields did not survive reset' }
    Write-Output ('FIELDS14_RESET_PASS '+($p -join ','))
    SetParams $baseline
    for($a=0;$a -lt 8;$a++) { $dc[$a]=Reg $a; Dc $a ([uint32]($dc[$a] -bxor 65536)) }
    $seq=Get-StoreSequence; Reboot
    for($a=0;$a -lt 8;$a++) {
        if((Reg $a) -ne [uint32]($dc[$a] -bxor 65536)) { throw "DC reset mismatch $a" }
        Dc $a ([uint32]($dc[$a] -bxor 65536))
    }
    if((Get-StoreSequence) -ne $seq) { throw 'Same DC values wrote new records' }
    Write-Output "DC8_RESET_AND_DEDUPE_PASS sequence=$seq"
    for($a=0;$a -lt 8;$a++) { Dc $a $dc[$a] }
    $collision=@{3=0x4650;4=0x4750;5=0xFFFF}
    foreach($a in $collision.Keys) {
        Dc $a ([uint32](($dc[$a] -band 4294901760L) -bor $collision[$a]))
    }
    [void](Get-StoreSequence); Reboot
    foreach($a in $collision.Keys) {
        $expected=[uint32](($dc[$a] -band 4294901760L) -bor $collision[$a])
        if((Reg $a) -ne $expected) { throw "Payload collision reset mismatch $a" }
        Dc $a $dc[$a]
    }
    Write-Output 'DC_PAYLOAD_MAGIC_COLLISION_RESET_PASS Q3=4650 Q4=4750 Q5=FFFF restored'
    $start=Get-StoreSequence
    for($i=1;$i -le 130;$i++) {
        $p=$baseline.Clone(); $p[9]=473200000+$i; SetParams $p
        if(($i%10) -eq 0) { Write-Output "RECLAIM_PROGRESS $i/130" }
    }
    if((Get-StoreSequence) -ne $start+130) { throw 'Reclaim sequence mismatch' }
    Reboot
    if((Params)[9] -ne 473200130) { throw 'Reclaim reset lost newest snapshot' }
    Write-Output "RECLAIM130_RESET_PASS sequence=$(Get-StoreSequence)"
    Write-Output 'PARAM_STORE_BOARD_PASS'
} finally {
    if($serial.IsOpen) {
        try {
            if($baseline) { SetParams $baseline }
            foreach($a in $dc.Keys) { Dc $a $dc[$a] }
            if($baseline) { Reboot; Write-Output ('RESTORED '+((Params) -join ',')); Write-Output (At 'AT+PARAMSTORE').Trim() }
        } finally { $serial.Close(); $serial.Dispose() }
    }
}
