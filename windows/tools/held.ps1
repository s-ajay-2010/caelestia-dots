# Which modifier keys Windows thinks are down, and whether the taskbar shows
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class Hk { [DllImport("user32.dll")] public static extern short GetAsyncKeyState(int k); [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr p, IntPtr a, string c, string t); [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint p); }
'@
foreach ($k in 0x5B, 0x5C, 0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5) { if ([Hk]::GetAsyncKeyState($k) -band 0x8000) { 'held {0:x}' -f $k } }
$h = [IntPtr]::Zero
foreach ($class in 'Shell_TrayWnd', 'Shell_SecondaryTrayWnd') { while (($h = [Hk]::FindWindowEx([IntPtr]::Zero, $h, $class, $null)) -ne [IntPtr]::Zero) { $p = 0; [void][Hk]::GetWindowThreadProcessId($h, [ref]$p); "$class $((Get-Process -Id $p).Name) visible $([Hk]::IsWindowVisible($h))" } }
