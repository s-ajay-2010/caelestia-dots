# Presses real keys and moves the real mouse: keys.ps1 'lwin' 'lwin+2' 'wait:500' 'at:30,60' 'click' 'rclick' 'wheel:-1' 'spin:40' 'hold:lwin' 'down' 'glide:900,500' 'up' 'let:lwin' 'list' 'shot:name'
$ErrorActionPreference = 'Stop' # An unknown key must end the script, not press the one before it
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class K { [DllImport("user32.dll")] public static extern void keybd_event(byte k, byte s, uint f, UIntPtr e);
[DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, int d, UIntPtr e); [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
[DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
public static void Spin(int n) { for (int i = 0; i < n; i++) { mouse_event(0x800, 0, 0, i % 2 == 0 ? -120 : 120, UIntPtr.Zero); System.Threading.Thread.Sleep(2); } } }
'@
[void][K]::SetProcessDpiAwarenessContext([IntPtr](-4))
Add-Type -AssemblyName System.Windows.Forms
$desk = [Windows.Forms.SystemInformation]::VirtualScreen
# As a mouse event: SetCursorPos alone never reaches mouse hooks
function Move-Mouse($x, $y) { [K]::mouse_event(0xC001, [int][math]::Ceiling(($x - $desk.X) * 65536 / $desk.Width), [int][math]::Ceiling(($y - $desk.Y) * 65536 / $desk.Height), 0, [UIntPtr]::Zero) }
function Send-Mouse($flags, $data = 0) { [K]::mouse_event($flags, 0, 0, $data, [UIntPtr]::Zero); Start-Sleep -Milliseconds 40 }
$codes = @{ lwin = 0x5B; shift = 0xA0; ctrl = 0xA2; alt = 0xA4; esc = 0x1B; enter = 0x0D; tab = 9; left = 0x25; up = 0x26; right = 0x27; down = 0x28; end = 0x23; space = 0x20; f13 = 0x7C }
foreach ($step in $args) {
    if ($step -like 'wait:*') { Start-Sleep -Milliseconds ([int]$step.Substring(5)); continue }
    if ($step -like 'at:*') { # A few steps, as a hand would
        $x, $y = $step.Substring(3).Split(','); 
        foreach ($left in 12, 9, 6, 4, 2, 1, 0) { Move-Mouse ([int]$x) ([int]$y + $(if ([int]$y -gt 500) { -$left } else { $left })); Start-Sleep -Milliseconds 15 }
        continue
    }
    if ($step -eq 'click') { Send-Mouse 2; Send-Mouse 4; continue }
    if ($step -eq 'rclick') { Send-Mouse 8; Send-Mouse 16; continue }
    if ($step -in 'down', 'up', 'rdown', 'rup') { Send-Mouse (@{ down = 2; up = 4; rdown = 8; rup = 16 }[$step]); continue }
    if ($step -like 'hold:*') { [K]::keybd_event($codes[$step.Substring(5)], 0, 1, [UIntPtr]::Zero); Start-Sleep -Milliseconds 60; continue }
    if ($step -like 'let:*') { [K]::keybd_event($codes[$step.Substring(4)], 0, 3, [UIntPtr]::Zero); Start-Sleep -Milliseconds 60; continue }
    if ($step -like 'glide:*') {
        $x, $y = $step.Substring(6).Split(',') | ForEach-Object { [int]$_ }
        $from = [Windows.Forms.Cursor]::Position
        foreach ($i in 1..30) { Move-Mouse ($from.X + ($x - $from.X) * $i / 30) ($from.Y + ($y - $from.Y) * $i / 30); Start-Sleep -Milliseconds 12 }
        continue
    }
    if ($step -eq 'list') {
        foreach ($w in ((& 'C:\Program Files\glzr.io\GlazeWM\cli\glazewm.exe' query windows | ConvertFrom-Json).data.windows | Where-Object displayState -eq 'shown')) { "  $($w.processName) $($w.state.type) $($w.x),$($w.y) $($w.width)x$($w.height) $(('{0:x}' -f $w.handle))" }
        '  --'; continue
    }
    if ($step -like 'spin:*') { [K]::Spin([int]$step.Substring(5)); continue } # A fast wheel, there and back
    if ($step -like 'wheel:*') { Send-Mouse 0x800 (120 * [int]$step.Substring(6)); continue }
    if ($step -like 'shot:*') { & "$PSScriptRoot\screenshot.ps1" "$PSScriptRoot\..\build\shots\$($step.Substring(5)).png" | Out-Null; continue }
    $keys = @($step.Split('+') | ForEach-Object { if ($codes.ContainsKey($_)) { [byte]$codes[$_] } elseif ($_.Length -ne 1) { throw "Unknown key: $_" } else { [byte][char]$_.ToUpper() } })
    foreach ($key in $keys) { $flag = if ($key -in 0x5B, 0x23, 0x25, 0x26, 0x27, 0x28) { 1 } else { 0 }; [K]::keybd_event($key, 0, $flag, [UIntPtr]::Zero); Start-Sleep -Milliseconds 30 }
    [array]::Reverse($keys)
    foreach ($key in $keys) { $flag = if ($key -in 0x5B, 0x23, 0x25, 0x26, 0x27, 0x28) { 3 } else { 2 }; [K]::keybd_event($key, 0, $flag, [UIntPtr]::Zero); Start-Sleep -Milliseconds 30 }
}
