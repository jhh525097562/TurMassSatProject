param(
    [ValidateSet('Commands','Same','Reset','Restore')][string]$Phase='Commands',
    [string]$Port='COM6'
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
$evidence = Join-Path $PSScriptRoot '../tmp/v08'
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
    function At([string]$line) {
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
        if (!$reply.Contains('SAT> ') -or $reply -match '(?m)^ERROR') { throw ('AT failed: '+$line+' '+$reply) }
        return $reply
    }
    $rootIo=At 'AT+FPGATM'
    if ($rootIo -notmatch 'ROOT_IO spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=115200') { throw 'Unexpected firmware roles' }
    function Raw([byte[]]$frame,[string]$expected) {
        $serial.DiscardInBuffer()
        $cmd=[GuiControl]::GetDlgItem($window,1011)
        [void][GuiControl]::SendMessagePtr($cmd,0x14E,[IntPtr]14,[IntPtr]::Zero)
        [void][GuiControl]::SendMessagePtr($window,0x111,[IntPtr]66547,$cmd)
        $txt=($frame | ForEach-Object {$_.ToString('X2')}) -join ' '
        [void][GuiControl]::SendMessageString([GuiControl]::GetDlgItem($window,1012),0xC,[IntPtr]::Zero,$txt)
        [void][GuiControl]::SendMessagePtr([GuiControl]::GetDlgItem($window,1013),0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        $reply=''; $watch=[Diagnostics.Stopwatch]::StartNew()
        while ($watch.Elapsed.TotalSeconds -lt 4) {
            Start-Sleep -Milliseconds 40
            $reply+=$serial.ReadExisting()
            if ($reply -match $expected) { break }
        }
        $log.WriteLine('GUI SPI1> '+$txt); $log.Write($reply)
        if ($reply -notmatch $expected) { throw ('SPI1 response mismatch: '+$txt+' '+$reply) }
    }
    function Send([int]$cmd,[byte[]]$p,[string]$expected='RC OK') {
        [byte[]]$f=0x76,0x25,$cmd,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0
        for($j=0;$j -lt $p.Length;$j++){ $f[$j+3]=$p[$j] }
        $sum=0; for($j=2;$j -le 8;$j++){$sum+=$f[$j]};$f[9]=$sum -band 255
        Raw $f $expected
    }
    function Tm {
        $control=[GuiControl]::GetDlgItem($window,1007)
        [void][GuiControl]::SendMessageString([GuiControl]::GetDlgItem($window,1015),0xC,[IntPtr]::Zero,'')
        [void][GuiControl]::SendMessagePtr($control,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        Start-Sleep -Milliseconds 2400
        [void][GuiControl]::SendMessagePtr($control,0xF5,[IntPtr]::Zero,[IntPtr]::Zero)
        Start-Sleep -Milliseconds 150
        $text=Get-Text ([GuiControl]::GetDlgItem($window,1015));$log.WriteLine($text)
        $matches=[regex]::Matches($text,'TM: ([0-9A-Fa-f ]+)')
        if(!$matches.Count){throw 'No GUI telemetry'}
        [byte[]]$tm=($matches[$matches.Count-1].Groups[1].Value.Trim() -split ' +') | ForEach-Object {[Convert]::ToByte($_,16)}
        $sum=0; for($j=2;$j -lt 143;$j++){$sum+=$tm[$j]}
        if($tm.Length -ne 144 -or $tm[0] -ne 235 -or $tm[1] -ne 144 -or $tm[143] -ne ($sum -band 255)){throw 'Telemetry length/header/checksum'}
        return ,$tm
    }
    function Check([bool]$condition,[string]$message) {if(!$condition){throw $message};$log.WriteLine('PASS '+$message)}
    $before=Tm
    if($Phase -eq 'Commands') {
        if (!(Test-Path (Join-Path $evidence 'original_tm.bin'))) {
            [IO.File]::WriteAllBytes((Join-Path $evidence 'original_tm.bin'),$before)
        }
        foreach($cmd in @(8,12)){Send $cmd @(0xC0,0x20,0x12,0x34,0x56,0x78) 'RC ERR unsupported'}
        Write-Output 'SKIP CMD_0A register write/readback: requires TK8710 and production firmware'
        $after=Tm
        Check (($before[20..28] -join ',') -eq ($after[20..28] -join ',') -and $before[44] -eq $after[44]) 'retired APP 08/0C preserve config and reset count'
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
            Send 14 (@(1)+$dc+@(0xAA))
        }
        Send 14 @(0,0,0,0,0,0) 'RC ERR range'
        Send 14 @(9,0,0,0,0,0) 'RC ERR range'
        Send 13 @(1,2,3,4)
        $utc=At 'AT+FPGATM';Check ($utc -match 'utcTime=2009-07-15 16:57:4') 'UTC big-endian known value'
        Check (($tm[18]*256+$tm[19]) -eq 0 -and $tm[57] -eq 0) 'idle sweep/rx telemetry zero without radio'
        [void](At 'AT+SETTXDC=0,300,400')
        Send 6 @(254)
        Write-Output 'COMMANDS PASS; final DC antenna1=300,400, rfMask=254; inspect Bank7 for persistence'
    } elseif($Phase -eq 'Same') {
        for($n=0;$n -lt 100;$n++){Send 14 @(1,1,44,1,144,0xAA)}
        Send 1 @($before[20]);Send 2 @($before[21]);Send 3 @($before[22]);Send 4 @($before[23]);Send 5 $before[24..27];Send 6 @($before[28])
        foreach($cmd in @(8,12)){Send $cmd @(0,0,0,0,0,0) 'RC ERR unsupported'}
        Write-Output 'SAME PASS 100 DC and 6 work config repeats; compare Bank7 before/after'
    } elseif($Phase -eq 'Reset') {
        Send 7 @() 'RC OK CMD_07'
        Start-Sleep -Seconds 4
        [void](At 'AT')
        $tm=Tm
        Check (($before[20..28] -join ',') -eq ($tm[20..28] -join ',')) 'config survives reset'
        Check ($tm[44] -eq (($before[44]+1) -band 255)) 'reset counter increments once'
        Write-Output 'RESET PASS; inspect Bank7 DC and reset counter'
    } else {
        [byte[]]$original=[IO.File]::ReadAllBytes((Join-Path $evidence 'original_tm.bin'))
        Send 2 @($original[21]);Send 1 @($original[20]);Send 3 @($original[22]);Send 4 @($original[23]);Send 5 $original[24..27];Send 6 @($original[28])
        $restore=Get-Content (Join-Path $evidence 'original_params.json') -Raw | ConvertFrom-Json
        for($n=0;$n -lt 8;$n++){
            if(($restore.dcValidMask -band (1 -shl $n)) -ne 0){
                $i=[int]$restore.dcI[$n] -band 65535;$q=[int]$restore.dcQ[$n] -band 65535
                Send 14 @(($n+1),($i -shr 8),($i -band 255),($q -shr 8),($q -band 255),0xAA)
            }
        }
        $tm=Tm;Check (($tm[20..28] -join ',') -eq ($original[20..28] -join ',')) 'original work parameters restored'
        Write-Output 'RESTORE PASS'
    }
} finally {
    if($serial){if($serial.IsOpen){$serial.Close()};$serial.Dispose()}
    if($window -ne [IntPtr]::Zero){[void][GuiControl]::SendMessagePtr($window,0x10,[IntPtr]::Zero,[IntPtr]::Zero)}
    if(!$process.WaitForExit(15000)){Write-Warning 'GUI did not exit'}
    $log.Dispose()
}
