# Presses Win in a way the shell does not see, as when Windows does not wait for it, and reports who gets the focus
Add-Type @'
using System; using System.Diagnostics; using System.Runtime.InteropServices;
public static class St { [DllImport("user32.dll")] static extern void keybd_event(byte k, byte s, uint f, UIntPtr e);
[DllImport("user32.dll")] static extern IntPtr GetForegroundWindow(); [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
public static string Front() { uint p; GetWindowThreadProcessId(GetForegroundWindow(), out p); try { return Process.GetProcessById((int)p).ProcessName; } catch { return "?"; } }
public static void Go() { var own = new UIntPtr(0xCAE1E57); string last = Front(); Console.WriteLine("before: " + last); keybd_event(0x5B, 0, 1, own); System.Threading.Thread.Sleep(50); keybd_event(0x5B, 0, 3, own);
 var w = Stopwatch.StartNew(); while (w.ElapsedMilliseconds < 1500) { var n = Front(); if (n != last) { Console.WriteLine("  +" + w.ElapsedMilliseconds + " ms  " + n); last = n; } System.Threading.Thread.Sleep(4); } } }
'@
[St]::Go()
