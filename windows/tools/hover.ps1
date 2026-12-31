# Moves the pointer somewhere, takes screenshots, optionally clicks, and puts the pointer back
#   tools/hover.ps1 -At 29,730 -Ms 1500 -Shot build/shots/a.png [-Then 150,700 -Click]
# Only clicks on the shell, never on an app behind it.
# Prints which program has the focus, whenever that changes. Waits until nobody has used the computer for 3 s, except with -Now.
param([string]$At, [int]$Ms = 1500, [string]$Shot, [string]$Then, [switch]$Click, [int]$After = 1000, [string]$Shot2, [switch]$Now)
Add-Type @'
using System; using System.Diagnostics; using System.Runtime.InteropServices; using System.Threading;
public static class Ho { [StructLayout(LayoutKind.Sequential)] public struct P { public int x, y; } [StructLayout(LayoutKind.Sequential)] public struct L { public uint s, t; }
[DllImport("user32.dll")] public static extern bool GetCursorPos(out P p); [DllImport("user32.dll")] static extern void mouse_event(uint f, int x, int y, int d, UIntPtr e);
[DllImport("user32.dll")] static extern bool SetProcessDpiAwarenessContext(IntPtr v); [DllImport("user32.dll")] static extern int GetSystemMetrics(int i);
[DllImport("user32.dll")] static extern bool GetLastInputInfo(ref L l); [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow(); [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
public static void Init() { SetProcessDpiAwarenessContext(new IntPtr(-4)); }
public static bool Idle() { for (int i = 0; i < 120; i++) { var l = new L(); l.s = 8; GetLastInputInfo(ref l); if ((uint)Environment.TickCount - l.t > 3000) return true; Thread.Sleep(250); } return false; }
public static void Move(int x, int y) { int w = GetSystemMetrics(78), h = GetSystemMetrics(79), l = GetSystemMetrics(76), t = GetSystemMetrics(77); mouse_event(0xC001, (int)(((x - l) * 65536L + 32768) / w), (int)(((y - t) * 65536L + 32768) / h), 0, UIntPtr.Zero); }
public static void Glide(int x, int y) { P p; GetCursorPos(out p); for (int i = 1; i <= 12; i++) { Move(p.x + (x - p.x) * i / 12, p.y + (y - p.y) * i / 12); Thread.Sleep(10); } }
[DllImport("user32.dll")] static extern IntPtr WindowFromPoint(P p);
public static bool OnShell() { P p; GetCursorPos(out p); uint id; GetWindowThreadProcessId(WindowFromPoint(p), out id); try { return Process.GetProcessById((int)id).ProcessName == "caelestia-shell"; } catch { return false; } }
public static void Press() { mouse_event(2, 0, 0, 0, UIntPtr.Zero); Thread.Sleep(40); mouse_event(4, 0, 0, 0, UIntPtr.Zero); }
static string last = ""; static Stopwatch w = Stopwatch.StartNew();
public static void Watch(int ms) { var u = Stopwatch.StartNew(); while (u.ElapsedMilliseconds < ms) { uint p; GetWindowThreadProcessId(GetForegroundWindow(), out p); string n; try { n = Process.GetProcessById((int)p).ProcessName; } catch { n = "?"; } if (n != last) { Console.WriteLine("  +" + w.ElapsedMilliseconds + " ms focus: " + n); last = n; } Thread.Sleep(3); } } }
'@
$to = [int[]]($At -split ","); $next = if ($Then) { [int[]]($Then -split ",") }
[Ho]::Init()
if (-not $Now -and -not [Ho]::Idle()) { 'The computer is in use'; exit 3 }
$from = New-Object Ho+P; [void][Ho]::GetCursorPos([ref]$from)
function Save-Screen($path) { if ($path) { & "$PSScriptRoot\screenshot.ps1" (Join-Path (Get-Location) $path) | Out-Null } }
try {
    [Ho]::Watch(20); [Ho]::Glide($to[0], $to[1]); $here = New-Object Ho+P; [void][Ho]::GetCursorPos([ref]$here); "pointer from $($from.x),$($from.y) to $($here.x),$($here.y)"; [Ho]::Watch($Ms); Save-Screen $Shot
    if ($Then) { [Ho]::Glide($next[0], $next[1]); [Ho]::Watch(250); if ($Click) { if ([Ho]::OnShell()) { [Ho]::Press() } else { "no click, the shell is not there" } }; [Ho]::Watch($After); Save-Screen $Shot2 }
} finally { [Ho]::Move($from.x, $from.y) }
