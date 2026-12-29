param(
    [ValidateSet('Probe','Stress','Burst','Commands','Extended','Framing','Concurrent','Transfer','Soak','Same','Reset','Restore')][string]$Phase='Commands',
    [string]$Port='COM6',
    [string]$EvidenceDirectory=(Join-Path $PSScriptRoot '../tmp/v08'),
    [ValidateRange(10,3600)][int]$DurationSeconds=300
)
$ErrorActionPreference = 'Stop'
# Board regression harness. Before Commands, save a fresh Bank7 dump and decode
# its original DC values to tmp/v08/original_params.json; Restore uses that file.
# Keep one evidence directory per run; original_tm.bin is intentionally retained.
$toolDir = (Resolve-Path (Join-Path $PSScriptRoot '..\tools\combined_spi_gui_tester')).Path
$exe = Join-Path $toolDir 'combined_spi_gui_tester.exe'

Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;

public static class GuiControl {
    [DllImport("user32.dll", CharSet = CharSet.Ansi)]
    public static extern IntPtr FindWindow(string className, string windowName);
    [DllImport("user32.dll")]
    public static extern IntPtr GetDlgItem(IntPtr parent, int id);
    [DllImport("user32.dll", EntryPoint = "SendMessageA")]
    public static extern IntPtr SendMessagePtr(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll", EntryPoint = "SendMessageA", CharSet = CharSet.Ansi)]
    public static extern IntPtr SendMessageText(IntPtr window, uint message, IntPtr wParam, StringBuilder text);
    [DllImport("user32.dll", EntryPoint = "SendMessageW", CharSet = CharSet.Unicode)]
    public static extern IntPtr SendMessageTextW(IntPtr window, uint message, IntPtr wParam, StringBuilder text);
    [DllImport("user32.dll", EntryPoint = "SendMessageA", CharSet = CharSet.Ansi)]
    public static extern IntPtr SendMessageString(IntPtr window, uint message, IntPtr wParam, string text);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int GetWindowText(IntPtr window, StringBuilder text, int capacity);
    [DllImport("user32.dll", CharSet = CharSet.Ansi)]
    public static extern bool SetWindowText(IntPtr window, string text);
}
'@

function Get-Text([IntPtr]$handle) {
    $buffer = New-Object System.Text.StringBuilder 65536
    [void][GuiControl]::SendMessageTextW($handle, 0xD, [IntPtr]$buffer.Capacity, $buffer)
    return $buffer.ToString()
}

function Get-Items([IntPtr]$handle) {
    $count = [GuiControl]::SendMessagePtr($handle, 0x146, [IntPtr]::Zero, [IntPtr]::Zero).ToInt32()
    $items = @()
    for ($i = 0; $i -lt $count; $i++) {
        $buffer = New-Object System.Text.StringBuilder 256
        [void][GuiControl]::SendMessageText($handle, 0x148, [IntPtr]$i, $buffer)
        $items += $buffer.ToString()
    }
    return $items
}

if (Get-Process combined_spi_gui_tester -ErrorAction SilentlyContinue) { throw 'Close the existing tester first' }
$serial = $null
$evidence = $EvidenceDirectory
New-Item -ItemType Directory -Force $evidence | Out-Null
$log = [IO.StreamWriter]::new((Join-Path $evidence ('gui_'+$Phase+'.log')),$false,[Text.UTF8Encoding]::new($false))
$log.AutoFlush = $true
$process = Start-Process -FilePath $exe -WorkingDirectory $toolDir -WindowStyle Hidden -PassThru
try {
    $window = [IntPtr]::Zero
    for ($attempt = 0; $attempt -lt 40; $attempt++) {
        $window = [GuiControl]::FindWindow('CombinedSpiGuiTesterWindow', 'TMS570 SPI1/SPI2 Combined Tester')
        if ($window -ne [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 250
    }
    if ($window -eq [IntPtr]::Zero) { throw 'GUI window not found' }
    # The top-level window can exist while its child controls are still being built.
    for($attempt=0;$attempt -lt 40;$attempt++){
        $readyProfile=[GuiControl]::GetDlgItem($window,1026)
        if($readyProfile -ne [IntPtr]::Zero -and @(Get-Items $readyProfile).Count -ge 2){break}
        Start-Sleep -Milliseconds 100
    }

    $spi1 = [GuiControl]::GetDlgItem($window, 1002)
    $spi2 = [GuiControl]::GetDlgItem($window, 1003)
    $profile = [GuiControl]::GetDlgItem($window, 1026)
    $uart = [GuiControl]::GetDlgItem($window, 1020)
    $baud = [GuiControl]::GetDlgItem($window, 1021)
    $report = [GuiControl]::GetDlgItem($window, 1022)
    $status = [GuiControl]::GetDlgItem($window, 1019)
    $items = @(Get-Items $spi1)
    Write-Output ('JTOOL entries: ' + ($items -join ' | '))
    $first = -1
    $second = -1
    for ($i = 0; $i -lt $items.Count; $i++) {
        if ($items[$i] -match '9A85A46B0453') { $first = $i }
        if ($items[$i] -match '9A85B9A50453') { $second = $i }
    }
    if ($first -lt 0 -or $second -lt 0 -or $first -eq $second) {
        throw 'Both expected JTOOL serial numbers must be present and distinct'
    }
    [void][GuiControl]::SendMessagePtr($spi1, 0x14E, [IntPtr]$first, [IntPtr]::Zero)
    [void][GuiControl]::SendMessagePtr($spi2, 0x14E, [IntPtr]$second, [IntPtr]::Zero)
    [void][GuiControl]::SendMessagePtr($profile, 0x14E, [IntPtr]1, [IntPtr]::Zero)
    [void][GuiControl]::SendMessagePtr($window, 0x111, [IntPtr]66562, $profile)
    if ([GuiControl]::SendMessagePtr($profile, 0x147, [IntPtr]::Zero, [IntPtr]::Zero).ToInt32() -ne 1) {
        throw 'ROOT test profile was not selected'
    }
    [void][GuiControl]::SendMessageString($uart, 0xC, [IntPtr]::Zero, $Port)
    [void][GuiControl]::SendMessageString($baud, 0xC, [IntPtr]::Zero, '115200')
    if ((Get-Text $uart) -ne $Port -or (Get-Text $baud) -ne '115200') {
        throw 'Cannot set UART port and baud'
    }
    Write-Output ('Selected SPI1=' + $items[$first] + ' SPI2=' + $items[$second] +
                  ' profile=ROOT test UART=' + (Get-Text $uart) +
                  ' baud=' + (Get-Text $baud))

    $serial = [IO.Ports.SerialPort]::new($Port,115200,'None',8,'One')
    $serial.ReadBufferSize=65536
    $serial.Open()
    function At([string]$line,[string]$expectedError='') {
        $log.Write($serial.ReadExisting())
        $log.WriteLine('HOST> '+$line)
        $serial.Write($line+"`r`n")
        $watch=[Diagnostics.Stopwatch]::StartNew(); $reply=''
        while ($watch.Elapsed.TotalSeconds -lt 15) {
            $reply+=$serial.ReadExisting()
            if ($reply.Contains('SAT> ')) { break }
            Start-Sleep -Milliseconds 20
        }
        $log.Write($reply)
        if (!$reply.Contains('SAT> ') -or (!$expectedError -and $reply -match '(?m)^ERROR') -or ($expectedError -and $reply -notmatch $expectedError)) { throw ('AT failed: '+$line+' '+$reply) }
        return $reply
    }
    $rootIo=At 'AT+FPGATM'
    if ($rootIo -notmatch 'ROOT_IO spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=115200') { throw 'Unexpected firmware roles' }
    function Raw([byte[]]$frame,[string]$expected) {
        if($serial.IsOpen){$serial.DiscardInBuffer()}
        $cmd=[GuiControl]::GetDlgItem($window,1011)
        [void][GuiControl]::SendMessagePtr($cmd,0x14E,[IntPtr]14,[IntPtr]::Zero)
        [void][GuiControl]::SendMessagePtr($window,0x111,[IntPtr]66547,$cmd)
        $txt=($frame | ForEach-Object {$_.ToString('X2')}) -join ' '
        [void][GuiControl]::SendMessageString([GuiControl]::GetDlgItem($window,1012),0xC,[IntPtr]::Zero,$txt)
        [void][GuiControl]::SendMessagePtr([GuiControl]::GetDlgItem($window,1013),0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        if(!$serial.IsOpen){$log.WriteLine('GUI SPI1 queued during capture> '+$txt);return}
        $reply=''; $watch=[Diagnostics.Stopwatch]::StartNew()
        while ($watch.Elapsed.TotalSeconds -lt 4) {
            Start-Sleep -Milliseconds 40
            $reply+=$serial.ReadExisting()
            if ($reply -match $expected) { break }
        }
        $log.WriteLine('GUI SPI1> '+$txt+' responseMs='+$watch.ElapsedMilliseconds); $log.Write($reply)
        if ($reply -notmatch $expected) { throw ('SPI1 response mismatch: '+$txt+' '+$reply) }
    }
    function Send([int]$cmd,[byte[]]$p,[string]$expected='RC OK') {
        [byte[]]$f=0x76,0x25,$cmd,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0
        if($cmd -in @(1,2,3,4,6,7,9,12)){$f[4]=0}
        for($j=0;$j -lt $p.Length;$j++){ $f[$j+3]=$p[$j] }
        $sum=0; for($j=2;$j -le 8;$j++){$sum+=$f[$j]};$f[9]=$sum -band 255
        Raw $f $expected
    }
    function Tm {
        $control=[GuiControl]::GetDlgItem($window,1007)
        [void][GuiControl]::SendMessageString([GuiControl]::GetDlgItem($window,1015),0xC,[IntPtr]::Zero,'')
        [void][GuiControl]::SendMessagePtr($control,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        Start-Sleep -Milliseconds 4500
        [void][GuiControl]::SendMessagePtr($control,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        for($attempt=0;$attempt -lt 50;$attempt++){
            if((Get-Text ([GuiControl]::GetDlgItem($window,1015))) -match 'SPI1 telemetry monitor stopped'){break}
            Start-Sleep -Milliseconds 100
        }
        $text=Get-Text ([GuiControl]::GetDlgItem($window,1015));$log.WriteLine($text)
        $matches=[regex]::Matches($text,'TM: ([0-9A-Fa-f ]+)')
        if(!$matches.Count){throw 'No GUI telemetry'}
        [byte[]]$tm=($matches[$matches.Count-1].Groups[1].Value.Trim() -split ' +') | ForEach-Object {[Convert]::ToByte($_,16)}
        $sum=0; for($j=2;$j -lt 121;$j++){$sum+=$tm[$j]}
        if($tm.Length -ne 122 -or $tm[0] -ne 235 -or $tm[1] -ne 144 -or $tm[121] -ne ($sum -band 255)){throw 'Telemetry length/header/checksum'}
        return ,$tm
    }
    function Check([bool]$condition,[string]$message) {if(!$condition){throw $message};$log.WriteLine('PASS '+$message)}
    function Capture([string]$name,[int]$stopAfter=0){
        $serial.Close()
        $monitor=[GuiControl]::GetDlgItem($window,1009)
        $display=[GuiControl]::GetDlgItem($window,1016)
        [void][GuiControl]::SendMessageString($display,0xC,[IntPtr]::Zero,'')
        [void][GuiControl]::SendMessagePtr([GuiControl]::GetDlgItem($window,1028),0xF1,[IntPtr]::Zero,[IntPtr]::Zero)
        [void][GuiControl]::SendMessagePtr($monitor,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        $watch=[Diagnostics.Stopwatch]::StartNew()
        while($watch.Elapsed.TotalSeconds -lt 10){
            $text=Get-Text $display
            if($text -match 'waiting for explicit CMD_09 start'){break}
            if($text -match 'ERROR '){throw $text}
            Start-Sleep -Milliseconds 50
        }
        if($text -notmatch 'waiting for explicit CMD_09 start'){throw 'Capture preflight timeout'}
        Send 9 @(1)
        $stopped=$false;$watch.Restart()
        while($watch.Elapsed.TotalSeconds -lt 60){
            $text=Get-Text $display
            if($stopAfter -gt 0 -and !$stopped -and ([regex]::Matches($text,'SPI2 WIRE frame=')).Count -ge $stopAfter){Send 9 @(0);$stopped=$true}
            if($text -match 'SPI2 WIRE capture complete'){break}
            if($text -match 'ERROR '){throw $text}
            Start-Sleep -Milliseconds 30
        }
        $log.WriteLine($text)
        if($text -notmatch 'SPI2 WIRE capture complete'){throw 'Capture did not complete'}
        $m=[regex]::Match($text,'SPI2 wire/role raw log: ([^\r\n]+)')
        if(!$m.Success){throw 'Missing wire evidence path'}
        $path=$m.Groups[1].Value.Trim()
        if(![IO.Path]::IsPathRooted($path)){$path=Join-Path $toolDir $path}
        Copy-Item -LiteralPath $path -Destination (Join-Path $evidence ($name+'-wire.log'))
        Start-Sleep -Milliseconds 250
        $serial.Open()
        return (At 'AT+FPGATM')
    }
    function QueueBytes([string]$name,[int[]]$lengths){
        [void](At 'AT+DTCLEAR')
        foreach($length in $lengths){
            $hex=-join (0..($length-1) | ForEach-Object {((17+$_*37) -band 255).ToString('X2')})
            [void](At ('AT+DTWRITE=H,37,'+$hex))
        }
        $size=($lengths|Measure-Object -Sum).Sum+8*$lengths.Count
        $bytes=[Collections.Generic.List[byte]]::new()
        for($offset=0;$offset -lt $size;$offset+=512){
            $count=[Math]::Min(512,$size-$offset);$reply=At "AT+DTPRINT=$offset,$count"
            $m=[regex]::Match($reply,'DT len=(\d+) offset=(\d+) count=(\d+)\r?\n([0-9A-Fa-f ]+)\r?\nOK')
            if(!$m.Success -or [int]$m.Groups[1].Value -ne $size -or [int]$m.Groups[3].Value -ne $count){throw 'AT queue readback header'}
            foreach($v in ($m.Groups[4].Value.Trim() -split ' +')){$bytes.Add([Convert]::ToByte($v,16))}
        }
        if($bytes.Count -ne $size){throw 'AT queue readback size'}
        [IO.File]::WriteAllBytes((Join-Path $evidence ($name+'-expected.bin')),$bytes.ToArray())
    }
    if($Phase -eq 'Probe') {
        $mode=[regex]::Match($rootIo,'FPGA_PARAM mode=(\d+)')
        if(!$mode.Success){throw 'Cannot read current mode'}
        Send 1 @([int]$mode.Groups[1].Value) 'RC OK CMD_01'
        [void](At 'AT+FPGATM')
        [void](Tm)
        Write-Output 'PROBE PASS: SPI1 command and telemetry'
        return
    }
    $before=Tm
    if($Phase -eq 'Commands') {
        if (!(Test-Path (Join-Path $evidence 'original_tm.bin'))) {
            [IO.File]::WriteAllBytes((Join-Path $evidence 'original_tm.bin'),$before)
        }
        foreach($cmd in @(8,12)){Send $cmd @(0xC0,0x20,0x12,0x34,0x56,0x78) 'RC ERR unsupported'}
        Write-Output 'SKIP CMD_0A register write/readback: requires TK8710 and production firmware'
        $after=Tm
        Check (($before[20..28] -join ',') -eq ($after[20..28] -join ',') -and $before[112] -eq $after[112]) 'retired APP 08/0C preserve config and reset count'
        for($n=0;$n -le 7;$n++){Send 1 @($n);$tm=Tm;Check ($tm[20] -eq $n) ('mode '+$n)}
        foreach($n in @(8,255)){Send 1 @($n) 'RC ERR range'}
        $tm=Tm;Check ($tm[20] -eq 7) 'invalid modes preserve value'
        for($n=0;$n -le 2;$n++){Send 2 @($n);$tm=Tm;Check ($tm[21] -eq $n) ('rate '+$n)}
        foreach($n in @(3,255)){Send 2 @($n) 'RC ERR range'}
        Send 3 @(255);Send 3 @(0) 'RC ERR range';Send 9 @(2) 'RC ERR range'
        $tm=Tm;Check ($tm[21] -eq 2 -and $tm[22] -eq 255) 'rate/slot invalid values preserve current config'
        Raw @(0x76,0x25,1,2,0,0,0,0,0,0) 'RC ERR checksum'
        Raw @(0x75,0x25,1,2,0,0,0,0,0,3) 'RC ERR header'
        $tm=Tm;Check ($tm[20] -eq 7) 'bad checksum and header preserve mode'
        foreach($dc in @(@(0,0,0,0),@(0,123,0xFF,0x85),@(0x80,0,0x7F,0xFF))) {
            Send 13 (@(1)+$dc+@(0xAA))
        }
        Send 13 @(0,0,0,0,0,0) 'RC ERR range'
        Send 13 @(0x81,0,0,0,0,0)
        Send 13 @(0xFF,0,0,0,0,0)
        Send 204 @(1,2,3,4,0,0)
        $utc=At 'AT+FPGATM';Check ($utc -match 'utcTime=2025-06-12 16:57:4') 'UTC big-endian known value'
        Check (($tm[18]*256+$tm[19]) -eq 0 -and $tm[58] -eq 0) 'idle sweep/rx telemetry zero without radio'
        [void](At 'AT+SETTXDC=0,300,400')
        Send 6 @(254)
        Write-Output 'COMMANDS PASS; final DC channel0=300,400, rfMask=254; inspect Bank7 for persistence'
    } elseif($Phase -eq 'Extended') {
        # Bad headers/checksums for every command, including reset, never execute.
        foreach($code in (@(1..13)+@(204))){
            [byte[]]$good=0x76,0x25,$code,1,2,3,4,5,6,0
            $sum=0;foreach($value in $good[2..8]){$sum+=$value};$good[9]=$sum -band 255
            foreach($position in @(0,1,9)){
                [byte[]]$bad=$good.Clone();$bad[$position]=$bad[$position] -bxor 1
                Raw $bad $(if($position -eq 9){'RC ERR checksum'}else{'RC ERR header'})
            }
        }
        $after=Tm
        Check (($before[20..28] -join ',') -eq ($after[20..28] -join ',') -and $before[112] -eq $after[112]) '42 malformed frames preserve work config and reset count'
        Check (($before[64..71] -join ',') -eq ($after[64..71] -join ',')) 'malformed register commands preserve telemetry cache'
        foreach($code in @(0,14,15,255)){Send $code @(1,2,3,4,5,6) 'RC ERR unsupported'}
        Send 10 @(0x12,0x34,0x89,0xAB,0xCD,0xEF) 'RC ERR unsupported'
        Send 11 @(0,0,0x12,0x34) 'RC ERR unsupported'
        $after=Tm
        Check (($before[64..71] -join ',') -eq ($after[64..71] -join ',')) 'no-radio read/write reports unavailable and preserves register cache'
        Check (($after[117..120] -join ',') -eq '0,0,0,8') 'unavailable register access sets communication alarm bit3'
        $self=At 'AT+SELFTEST';Check ($self -match 'faults=0x00000008') 'communication alarm stays latched'
        Send 7 @() 'RC OK CMD_07';Start-Sleep -Seconds 4;[void](At 'AT')
        $after=Tm;Check (($after[117..120] -join ',') -eq '0,0,0,0') 'reset clears previous communication alarm'
        foreach($value in @(1,255)){Send 3 @($value);$tm=Tm;Check ($tm[22] -eq $value) ('slot boundary '+$value)}
        foreach($value in @(0,255,4)){Send 4 @($value);$tm=Tm;Check ($tm[23] -eq $value) ('power boundary '+$value)}
        $priorFreq=$tm[24..27];Send 5 @(0,0,0,0) 'RC ERR range';$tm=Tm
        Check (($tm[24..27] -join ',') -eq ($priorFreq -join ',')) 'zero frequency rejected without changing active value'
        foreach($freq in @(@(0,0,0,1),@(0x12,0x34,0x56,0x78),@(255,255,255,255),@(0x1D,0x5F,0x88,0))){
            Send 5 $freq;$tm=Tm;Check (($tm[24..27] -join ',') -eq ($freq -join ',')) 'frequency u32 big endian roundtrip'
        }
        foreach($mask in @(0,1,2,85,170,255)){Send 6 @($mask);$tm=Tm;Check ($tm[28] -eq $mask) ('RF mask '+$mask)}
        Send 204 @(0,0,0,0,0,0)
        $utc=At 'AT+FPGATM';Check ($utc -match 'utcTime=2024-11-29 00:00:0') 'UTC zero epoch'
        [void](At 'AT+DTCLEAR');[void](At 'AT+DTWRITE=H,37,01')
        Start-Sleep -Seconds 3
        [void](At 'AT+DTWRITE=H,37,02')
        $utc=At 'AT+DTPRINT=9,9';Check ($utc -match '1D EC FC 8[3-9] 02 25 00 01 02') 'UTC advances in record timestamps (FPGATM displays last sync value)'
        Raw @(0x76,0x25,204,1,2,3,4,0,0,0) 'RC ERR checksum'
        [void](At 'AT+DTWRITE=H,37,03')
        $utc=At 'AT+DTPRINT=18,9';Check ($utc -match '1D EC FC 8[3-9] 02 25 00 01 03') 'bad UTC frame preserves running clock'
        Send 204 @(1,2,3,4,0,0)
        [void](At 'AT+DTCLEAR');[void](At 'AT+DTWRITE=H,37,010203')
        $record=At 'AT+DTPRINT=0,11'
        Check ($record -match '1E EE FF 8[4-9] 02 25 00 03 01 02 03') 'record UTC timestamp/type/length/payload'
        [void](At 'AT+DTCLEAR')
        $self=At 'AT+SELFTEST';Check ($self -match 'faults=0x00000000') 'board selftest has no currently detected fault'
        Send 1 @(5);Send 2 @(1);Send 3 @(3);Send 4 @(4);Send 5 @(0x1D,0x5F,0x88,0);Send 6 @(255)
        $tm=Tm;Check (($tm[20..28] -join ',') -eq '5,1,3,4,29,95,136,0,255') 'combined configuration final telemetry'
        Write-Output 'EXTENDED PASS'
    } elseif($Phase -eq 'Stress') {
        $control=[GuiControl]::GetDlgItem($window,1007)
        $display=[GuiControl]::GetDlgItem($window,1015)
        [void][GuiControl]::SendMessageString($display,0xC,[IntPtr]::Zero,'')
        [void][GuiControl]::SendMessagePtr($control,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        $watch=[Diagnostics.Stopwatch]::StartNew();$cycles=0
        try {
            while($watch.Elapsed.TotalSeconds -lt $DurationSeconds){
                Send 204 @(1,2,3,4,0,0) 'RC OK CMD_CC'
                Send 1 @($before[20]) 'RC OK CMD_01'
                Send 2 @($before[21]) 'RC OK CMD_02'
                Send 3 @($before[22]) 'RC OK CMD_03'
                Send 4 @($before[23]) 'RC OK CMD_04'
                Send 5 $before[24..27] 'RC OK CMD_05'
                Send 6 @($before[28]) 'RC OK CMD_06'
                $cycles++
            }
        } finally {
            [void][GuiControl]::SendMessagePtr($control,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
            for($attempt=0;$attempt -lt 50;$attempt++){
                if((Get-Text $display) -match 'SPI1 telemetry monitor stopped'){break}
                Start-Sleep -Milliseconds 100
            }
            $log.WriteLine((Get-Text $display))
            $state=At 'AT+FPGATM'
            Check ($state -match 'rxQueued=0 rxOverflow=0') 'stress receive queue drained without overflow'
        }
        $after=Tm
        Check (($after[20..28] -join ',') -eq ($before[20..28] -join ',')) 'stress original configuration preserved'
        Check ($after[112] -eq $before[112]) 'stress no reset'
        Write-Output ('STRESS PASS cycles='+$cycles+' commands='+($cycles*7)+' seconds='+[int]$watch.Elapsed.TotalSeconds)
    } elseif($Phase -eq 'Burst') {
        $control=[GuiControl]::GetDlgItem($window,1007)
        $display=[GuiControl]::GetDlgItem($window,1015)
        [void][GuiControl]::SendMessagePtr($control,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        for($round=0;$round -lt 4;$round++){
            $serial.DiscardInBuffer();$reply='';$sent=[Diagnostics.Stopwatch]::StartNew()
            for($index=0;$index -le 8;$index++){
                [byte[]]$frame=0x76,0x25,204,1,2,3,($round*8+$index),0,0,0
                if($index -eq 0){$frame[2]=1;$frame[3]=$before[20];$frame[4]=0xAA;$frame[5]=0xAA;$frame[6]=0xAA}
                $sum=0;for($j=2;$j -le 8;$j++){$sum+=$frame[$j]};$frame[9]=$sum -band 255
                $cmd=[GuiControl]::GetDlgItem($window,1011)
                [void][GuiControl]::SendMessagePtr($cmd,0x14E,[IntPtr]14,[IntPtr]::Zero)
                [void][GuiControl]::SendMessagePtr($window,0x111,[IntPtr]66547,$cmd)
                $txt=($frame|ForEach-Object {$_.ToString('X2')}) -join ' '
                [void][GuiControl]::SendMessageString([GuiControl]::GetDlgItem($window,1012),0xC,[IntPtr]::Zero,$txt)
                [void][GuiControl]::SendMessageString($display,0xC,[IntPtr]::Zero,'')
                [void][GuiControl]::SendMessagePtr([GuiControl]::GetDlgItem($window,1013),0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
                $deadline=[Diagnostics.Stopwatch]::StartNew()
                do {
                    Start-Sleep -Milliseconds 5
                    $text=Get-Text $display
                    $reply+=$serial.ReadExisting()
                } while($text -notmatch 'SPI1 (command|manual transfer) sent once:' -and $deadline.Elapsed.TotalSeconds -lt 2)
                Check ($text -match 'SPI1 (command|manual transfer) sent once:' -and $text -notmatch 'ERROR ') 'burst GUI transmitted accepted command'
                $log.WriteLine($text)
            }
            $log.WriteLine('BURST submitted 9 commands ms='+$sent.ElapsedMilliseconds)
            $deadline=[Diagnostics.Stopwatch]::StartNew()
            while([regex]::Matches($reply,'RC OK CMD_').Count -lt 9 -and $deadline.Elapsed.TotalSeconds -lt 4){
                Start-Sleep -Milliseconds 20;$reply+=$serial.ReadExisting()
            }
            $log.Write($reply)
            $utc=[regex]::Matches($reply,'RC OK CMD_CC utcSeconds=(\d+)')
            Check ($utc.Count -eq 8 -and [regex]::Matches($reply,'RC OK CMD_01').Count -eq 1) 'burst all 9 commands acknowledged'
            for($index=0;$index -lt 8;$index++){
                Check ([uint32]$utc[$index].Groups[1].Value -eq (0x01020301+$round*8+$index)) 'burst FIFO order'
            }
        }
        [void][GuiControl]::SendMessagePtr($control,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        Start-Sleep -Seconds 1
        $state=At 'AT+FPGATM';Check ($state -match 'rxQueued=0 rxOverflow=0') 'burst drained without overflow'
        Write-Output 'BURST PASS 4 bursts of 9 commands, all acknowledged in order'
    } elseif($Phase -eq 'Concurrent') {
        $control=[GuiControl]::GetDlgItem($window,1007)
        $display=[GuiControl]::GetDlgItem($window,1015)
        [void][GuiControl]::SendMessageString($display,0xC,[IntPtr]::Zero,'')
        [void][GuiControl]::SendMessagePtr($control,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        foreach($value in @(0,255,[int]$before[23])){
            Send 4 @($value)
            Start-Sleep -Seconds 4
            $text=Get-Text $display;$log.WriteLine($text)
            $frames=[regex]::Matches($text,'TM: ([0-9A-Fa-f ]+)')
            if(!$frames.Count){throw 'No concurrent telemetry'}
            [byte[]]$tm=($frames[$frames.Count-1].Groups[1].Value.Trim() -split ' +')|ForEach-Object {[Convert]::ToByte($_,16)}
            Check ($tm.Length -eq 122 -and $tm[23] -eq $value) ('concurrent telemetry reflects changed power '+$value)
        }
        $restore=Get-Content (Join-Path $evidence 'original_params.json') -Raw | ConvertFrom-Json
        foreach($pair in @(@(-32768,32767),@(123,-456),@([int]$restore.dcI[0],[int]$restore.dcQ[0]))){
            $i=$pair[0] -band 65535;$q=$pair[1] -band 65535
            Send 13 @(1,($i -shr 8),($i -band 255),($q -shr 8),($q -band 255),0xAA) 'RC OK CMD_0D'
            Send 204 @(1,2,3,4,0,0) 'RC OK CMD_CC'
        }
        $state=At 'AT+FPGATM';Check ($state -match 'rxQueued=0 rxOverflow=0') 'changed work/DC writes preserve SPI1 reception'
        [void][GuiControl]::SendMessagePtr($control,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        Start-Sleep -Seconds 1
        Write-Output 'CONCURRENT PASS active SPI1 monitor receives changed work/DC config; original values restored'
    } elseif($Phase -eq 'Framing') {
        [byte[]]$command=0x76,0x25,1,5,0xAA,0xAA,0xAA,0xAA,0xAA,0x58
        Raw ($command+([byte[]](,(0xA5)*112))) 'RC OK CMD_01'
        $tm=Tm;Check ($tm[20] -eq 5) '122-byte transfer with noisy tail executes its first RC only'
        [byte[]]$second=0x76,0x25,1,6,0xAA,0xAA,0xAA,0xAA,0xAA,0x59
        Raw ($command+$second) 'RC OK CMD_01'
        $tm=Tm;Check ($tm[20] -eq 5) 'second RC in same transfer is ignored'
        Raw $command[0..8] 'RC ERR checksum'
        $tm=Tm;Check ($tm[20] -eq 5) '9-byte GUI payload padded to 122 rejects missing checksum'
        Write-Output 'FRAMING PASS; physical short CS/clock interruption not generated by this GUI'
    } elseif($Phase -eq 'Transfer') {
        [void](At 'AT+DTCLEAR');Send 9 @(1);Start-Sleep -Milliseconds 200
        $state=At 'AT+FPGATM';Check ($state -match 'pending=0 active=1') 'empty queue retains ON'
        foreach($length in @(1,2,493,494,495)){
            $name='boundary-'+$length;QueueBytes $name @($length)
            $state=Capture $name
            Check ($state -match 'ram=0 pending=0 active=1') ('SPI2 drain '+$name)
            [void](At 'AT+DTWRITE=H,37,010203')
            $state=At 'AT+FPGATM';Check ($state -match 'pending=11 active=1') 'new data retains ON while waiting for SPI2 clocks'
        }
        [void](At 'AT+DTCLEAR')
        foreach($command in @('AT+DTWRITE=H,256,01','AT+DTWRITE=H,1,0','AT+DTWRITE=H,1,GG','AT+DTWRITE=X,1,01',('AT+DTWRITE=H,1,'+('AA'*496)))){
            [void](At $command 'ERROR DTWRITE')
        }
        $state=At 'AT+FPGATM';Check ($state -match 'pending=0 active=0') 'invalid AT writes preserve empty queue'
        QueueBytes 'pause' @(494,494,494,494,494,494,494,494)
        Raw @(0x76,0x25,9,1,0,0,0,0,0,0) 'RC ERR checksum'
        $state=At 'AT+FPGATM';Check ($state -match 'pending=4016 active=0') 'bad start frame cannot start transfer'
        Send 9 @(1);Start-Sleep -Seconds 3
        $state=At 'AT+FPGATM';Check ($state -match 'pending=4016 active=1') 'SPI2 clock pause retains all queued bytes'
        Raw @(0x76,0x25,9,0,0,0,0,0,0,0) 'RC ERR checksum'
        [void](At 'AT+DTWRITE=H,37,11')
        $state=At 'AT+FPGATM';Check ($state -match 'pending=4025 active=1') 'append while active and bad stop frame preserve transfer'
        $reply=At 'AT+DTPRINT=4016,9';$m=[regex]::Match($reply,'count=9\r?\n([0-9A-Fa-f ]+)\r?\nOK')
        if(!$m.Success){throw 'Appended record readback'}
        [byte[]]$tail=($m.Groups[1].Value.Trim() -split ' +')|ForEach-Object {[Convert]::ToByte($_,16)}
        $path=Join-Path $evidence 'pause-expected.bin'
        [IO.File]::WriteAllBytes($path,([IO.File]::ReadAllBytes($path)+$tail))
        Send 9 @(0);$state=At 'AT+FPGATM';Check ($state -match 'pending=4025 active=0') 'stop before clocks preserves queue'
        $state=Capture 'pause-part1' 3
        Check ($state -match 'pending=[1-9][0-9]* active=0') 'stop during transfer retains unfinished window'
        $state=Capture 'pause-part2'
        Check ($state -match 'ram=0 pending=0 active=1') 'restart replays and drains retained window, retaining ON'
        Write-Output 'TRANSFER PASS; independently compare wire bytes with AT readback'
    } elseif($Phase -eq 'Soak') {
        $control=[GuiControl]::GetDlgItem($window,1007)
        [void][GuiControl]::SendMessageString([GuiControl]::GetDlgItem($window,1015),0xC,[IntPtr]::Zero,'')
        [void][GuiControl]::SendMessagePtr($control,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        $watch=[Diagnostics.Stopwatch]::StartNew();$cycles=0
        while($watch.Elapsed.TotalSeconds -lt $DurationSeconds){
            Send 1 @($before[20]);Send 2 @($before[21]);Send 3 @($before[22]);Send 4 @($before[23]);Send 5 $before[24..27];Send 6 @($before[28])
            Send 204 @(1,2,3,4,0,0)
            QueueBytes ('soak-'+$cycles) @(495,494,1,2)
            $state=Capture ('soak-'+$cycles)
            Check ($state -match 'ram=0 pending=0 active=1') ('soak drain '+$cycles)
            Check ($state -match 'rxQueued=0 rxOverflow=0') ('soak receive queue '+$cycles)
            $cycles++
            if(($cycles % 5) -eq 0){Write-Output ('soak elapsed='+[int]$watch.Elapsed.TotalSeconds+' cycles='+$cycles)}
        }
        [void][GuiControl]::SendMessagePtr($control,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        for($attempt=0;$attempt -lt 50;$attempt++){
            if((Get-Text ([GuiControl]::GetDlgItem($window,1015))) -match 'SPI1 telemetry monitor stopped'){break}
            Start-Sleep -Milliseconds 100
        }
        $log.WriteLine((Get-Text ([GuiControl]::GetDlgItem($window,1015))))
        $after=Tm
        Check (($before[20..28] -join ',') -eq ($after[20..28] -join ',') -and $before[112] -eq $after[112]) 'soak no reset and config unchanged'
        Check (($after[117..120] -join ',') -eq '0,0,0,0') 'soak no fault bitmap'
        [void](At 'AT+TM');[void](At 'AT+SELFTEST')
        Write-Output ('SOAK PASS seconds='+[int]$watch.Elapsed.TotalSeconds+' cycles='+$cycles)
    } elseif($Phase -eq 'Same') {
        for($n=0;$n -lt 100;$n++){Send 13 @(1,1,44,1,144,0xAA)}
        Send 1 @($before[20]);Send 2 @($before[21]);Send 3 @($before[22]);Send 4 @($before[23]);Send 5 $before[24..27];Send 6 @($before[28])
        foreach($cmd in @(8,12)){Send $cmd @(0,0,0,0,0,0) 'RC ERR unsupported'}
        Write-Output 'SAME PASS 100 DC and 6 work config repeats; compare Bank7 before/after'
    } elseif($Phase -eq 'Reset') {
        Send 7 @() 'RC OK CMD_07'
        Start-Sleep -Seconds 4
        [void](At 'AT')
        $tm=Tm
        Check (($before[20..28] -join ',') -eq ($tm[20..28] -join ',')) 'config survives reset'
        Check ($tm[112] -eq (($before[112]+1) -band 255)) 'reset counter increments once'
        Write-Output 'RESET PASS; inspect Bank7 DC and reset counter'
    } else {
        [byte[]]$original=[IO.File]::ReadAllBytes((Join-Path $evidence 'original_tm.bin'))
        Send 2 @($original[21]);Send 1 @($original[20]);Send 3 @($original[22]);Send 4 @($original[23]);Send 5 $original[24..27];Send 6 @($original[28])
        $restore=Get-Content (Join-Path $evidence 'original_params.json') -Raw | ConvertFrom-Json
        for($n=0;$n -lt 8;$n++){
            if(($restore.dcValidMask -band (1 -shl $n)) -ne 0){
                $i=[int]$restore.dcI[$n] -band 65535;$q=[int]$restore.dcQ[$n] -band 65535
                Send 13 @((1 -shl $n),($i -shr 8),($i -band 255),($q -shr 8),($q -band 255),0xAA)
            }
        }
        $tm=Tm;Check (($tm[20..28] -join ',') -eq ($original[20..28] -join ',')) 'original work parameters restored'
        Write-Output 'RESTORE PASS'
    }
} finally {
    if($window -ne [IntPtr]::Zero){$log.WriteLine('FINAL GUI SPI1 LOG:');$log.WriteLine((Get-Text ([GuiControl]::GetDlgItem($window,1015))))}
    if($serial){if($serial.IsOpen){$serial.Close()};$serial.Dispose()}
    if($window -ne [IntPtr]::Zero){[void][GuiControl]::SendMessagePtr($window,0x10,[IntPtr]::Zero,[IntPtr]::Zero)}
    if(!$process.WaitForExit(15000)){Write-Warning 'GUI did not exit'}
    $log.Dispose()
}
