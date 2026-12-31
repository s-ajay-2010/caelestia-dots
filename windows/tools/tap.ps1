# Taps Super and reports, every few milliseconds, what Explorer shows because of it: tap.ps1 [taps] [ms held]
param([int]$taps = 2, [int]$hold = 70)
$ErrorActionPreference = 'Stop'
Add-Type @'
using System; using System.Diagnostics; using System.Runtime.InteropServices; using System.Text; using System.Threading;
public static class Tap { [StructLayout(LayoutKind.Sequential)] struct R { public int l,t,r,b; }
[DllImport("user32.dll")] static extern void keybd_event(byte k, byte s, uint f, UIntPtr e);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr p, IntPtr a, string c, string t);
[DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h); [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out R r);
[DllImport("user32.dll")] static extern IntPtr GetForegroundWindow(); [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
[DllImport("user32.dll")] static extern bool GetLayeredWindowAttributes(IntPtr h, out uint c, out byte a, out uint f);
static string Name(IntPtr h) { uint p; GetWindowThreadProcessId(h, out p); try { return Process.GetProcessById((int)p).ProcessName; } catch { return "?"; } }
static string Look() { var s = new StringBuilder(); foreach (var c in new[]{"Shell_TrayWnd","Shell_SecondaryTrayWnd"}) { IntPtr h = IntPtr.Zero; while ((h = FindWindowEx(IntPtr.Zero, h, c, null)) != IntPtr.Zero) { if (Name(h) != "explorer") continue; R r; GetWindowRect(h, out r); uint k, f; byte a; if (!GetLayeredWindowAttributes(h, out k, out a, out f)) a = 255; s.Append((c.Length > 14 ? "second" : "main") + (IsWindowVisible(h) ? " VISIBLE" : " hidden") + " top=" + r.t + " alpha=" + a + " | "); } }
 var g = GetForegroundWindow(); var n = new StringBuilder(99); GetClassName(g, n, 99); return s + "foreground " + Name(g) + " " + n; }
public static void Go(int taps, int hold) { for (int i = 0; i < taps; i++) { var w = Stopwatch.StartNew(); string last = Look(); Console.WriteLine("tap " + (i+1) + "  before: " + last); keybd_event(0x5B, 0, 1, UIntPtr.Zero); bool up = false; long next = 500;
 while (w.ElapsedMilliseconds < 1600 + hold) { if (!up && w.ElapsedMilliseconds > next) { keybd_event(0x5B, 0, 1, UIntPtr.Zero); next += 33; } if (!up && w.ElapsedMilliseconds > hold) { keybd_event(0x5B, 0, 3, UIntPtr.Zero); up = true; } var now = Look(); if (now != last) { Console.WriteLine("  +" + w.ElapsedMilliseconds + " ms  " + now); last = now; } Thread.Sleep(3); } } } }
'@
[Tap]::Go($taps, $hold)
