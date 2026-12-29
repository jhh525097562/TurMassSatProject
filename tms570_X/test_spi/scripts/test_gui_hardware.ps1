[CmdletBinding()]
param([string]$Port = 'COM47', [string]$Batch = '', [switch]$DefaultFlow, [switch]$KeepOpen)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$logRoot = Join-Path $root 'logs'
if ($Batch) {
    if ($Batch -notmatch '^[a-z0-9_]+$') { throw 'Invalid evidence batch name' }
    $logRoot = Join-Path $logRoot $Batch
}
$evidence = Join-Path $logRoot ('gui_controls\' + [DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfff'))
$null = New-Item -ItemType Directory -Path $evidence
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class SpiUi {
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr w, int id);
    [DllImport("user32.dll", EntryPoint="SendMessageW", CharSet=CharSet.Unicode)] public static extern IntPtr SetTextMessage(IntPtr w, uint msg, IntPtr wp, string text);
    [DllImport("user32.dll", EntryPoint="SendMessageW", CharSet=CharSet.Unicode)] public static extern IntPtr GetTextMessage(IntPtr w, uint msg, IntPtr wp, StringBuilder text);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr w, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr w, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr w);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr w, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr w, out Rect r);
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int left, top, right, bottom; }
}
'@
$process = Start-Process -FilePath (Join-Path $root 'gui\bin\spi_bench.exe') -ArgumentList @('--com', $Port, '--out-dir', ('"' + $logRoot + '\gui_hardware"')) `
    -NoNewWindow -PassThru -RedirectStandardOutput (Join-Path $evidence 'stdout.log') -RedirectStandardError (Join-Path $evidence 'stderr.log')
$window = [IntPtr]::Zero
$results = @()
$passed = $false
function Control([int]$id) { return [SpiUi]::GetDlgItem($window, $id) }
function Text([int]$id) {
    $buffer = [Text.StringBuilder]::new(200000)
    $null = [SpiUi]::GetTextMessage((Control $id), 0xD, [IntPtr]$buffer.Capacity, $buffer)
    return $buffer.ToString()
}
function SetText([int]$id, [string]$value) { $null = [SpiUi]::SetTextMessage((Control $id), 0xC, [IntPtr]::Zero, $value) }
function Click([int]$id) { $null = [SpiUi]::SendMessage((Control $id), 0xF5, [IntPtr]::Zero, [IntPtr]::Zero) }
function WaitJob {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        Start-Sleep -Milliseconds 40
        $status = Text 125
        if ($status.StartsWith('Failed')) { throw ('GUI failed: ' + (Text 124)) }
        if ($status.StartsWith('Complete.') -and [SpiUi]::IsWindowEnabled((Control 117))) { return }
    } while ($timer.ElapsedMilliseconds -lt 40000)
    throw ('GUI timeout: ' + $status)
}
try {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($window -eq [IntPtr]::Zero -and $timer.ElapsedMilliseconds -lt 5000) {
        Start-Sleep -Milliseconds 50
        $process.Refresh()
        $window = $process.MainWindowHandle
    }
    if ($window -eq [IntPtr]::Zero) { throw 'GUI window missing' }
    if ([SpiUi]::SendMessage((Control 106),0xF0,[IntPtr]::Zero,[IntPtr]::Zero) -ne [IntPtr]::Zero) { throw 'Unexpected MOCK mode' }
    if ([SpiUi]::SendMessage((Control 104),0xF0,[IntPtr]::Zero,[IntPtr]::Zero) -ne [IntPtr]1) { throw 'UART must be enabled' }
    if ($DefaultFlow) {
        $originalHex = Text 108
        Click 107
        WaitJob
        $scanLog = Text 124
        if ($scanLog -notmatch 'count=2' -or $scanLog -notmatch '9A85A46B0453' -or $scanLog -notmatch '9A85B9A50453') { throw 'GUI scan did not find both adapters' }
        $results += @{ action='Scan'; pass=$true; adapters=2 }
        $cases = @($originalHex)
    } else {
        $cases = @('00', 'FF', '00 FF 81 7E 12 34 56 78 9A BC DE F0 01 23 45 67 89', 'FF 00 55 AA')
        $cases += ((0..255 | ForEach-Object { $_.ToString('X2') }) -join ' ')
        $cases += ((1..33 | ForEach-Object { 'FF' }) -join ' ')
        $cases += ((1..33 | ForEach-Object { '00' }) -join ' ')
        SetText 114 '7'
    }
    foreach ($hex in $cases) {
        SetText 108 $hex
        if ((Text 108) -ne $hex) { throw 'Could not set GUI raw payload' }
        Click 117
        WaitJob
        $tx = (Text 121) -replace '\s',''
        $rx = (Text 122) -replace '\s',''
        if ($tx -ne ($hex -replace '\s','') -or $rx -ne $tx) { throw 'GUI panes do not match exact user payload' }
        $results += @{ action='Send / Read / Compare'; length=$tx.Length/2; tx=$tx; rx=$rx; pass=$true; firmware=(Text 127) }
    }
    if (!$DefaultFlow) {
        SetText 128 '1,17,4096'
        SetText 114 '17'
        SetText 116 '314159'
    }
    $lengths = @((Text 128).Split(',') | ForEach-Object { [int]$_ })
    Click 118
    WaitJob
    $tx = (Text 121) -replace '\s',''
    $rx = (Text 122) -replace '\s',''
    if ($tx.Length -ne 8192 -or $tx -ne $rx) { throw 'GUI autotest result panes mismatch' }
    $results += @{ action='Autotest'; lengths=$lengths; pass=$true; firmware=(Text 127) }
    if ($DefaultFlow) {
        SetText 108 $originalHex
        Click 117
        WaitJob
        $tx = (Text 121) -replace '\s',''
        $rx = (Text 122) -replace '\s',''
        if ($tx -ne ($originalHex -replace '\s','') -or $rx -ne $tx) { throw 'Final default GUI transfer mismatch' }
        $results += @{ action='Final default Send / Read / Compare'; length=$tx.Length/2; tx=$tx; rx=$rx; pass=$true; firmware=(Text 127) }
    }
    [IO.File]::WriteAllText((Join-Path $evidence 'visible_session.log'), (Text 124))
    [IO.File]::WriteAllText((Join-Path $evidence 'visible_uart.log'), (Text 123))
    $rect = [SpiUi+Rect]::new()
    $null = [SpiUi]::GetWindowRect($window,[ref]$rect)
    $bitmap = [Drawing.Bitmap]::new($rect.right-$rect.left,$rect.bottom-$rect.top)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    $dc = $graphics.GetHdc()
    try { $captured = [SpiUi]::PrintWindow($window,$dc,2) } finally { $graphics.ReleaseHdc($dc); $graphics.Dispose() }
    try { if ($captured) { $bitmap.Save((Join-Path $evidence 'gui.png'),[Drawing.Imaging.ImageFormat]::Png) } } finally { $bitmap.Dispose() }
    @{ pass=$true; hardware=$true; jobs=$results; screenshot=$captured } | ConvertTo-Json -Depth 6 |
        Set-Content -LiteralPath (Join-Path $evidence 'verification.json') -Encoding ASCII
    $passed = $true
    "GUI_HARDWARE_PASS jobs=$($results.Count) pid=$($process.Id) keepOpen=$KeepOpen evidence=$evidence"
} finally {
    if ((!$KeepOpen -or !$passed) -and $window -ne [IntPtr]::Zero -and !$process.HasExited) {
        $null = [SpiUi]::PostMessage($window,0x10,[IntPtr]::Zero,[IntPtr]::Zero)
        if (!$process.WaitForExit(10000)) { Write-Warning 'GUI still cleaning up; do not start another hardware operation.' }
    }
}
