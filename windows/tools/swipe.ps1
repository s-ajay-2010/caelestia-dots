# Plays a swipe to the shell as if fingers moved on the touchpad
#   tools/swipe.ps1 -Fingers 3 -X -30 -Ms 300 -Rest 0     30 mm to the left in 300 ms, then up without a pause
#   tools/swipe.ps1 -X -30,20                             to the left and then back by 20 mm
param([int]$Fingers = 3, [string]$X = "0", [string]$Y = "0", [int]$Ms = 300, [int]$Rest = 0)
Add-Type @'
using System; using System.Diagnostics; using System.Runtime.InteropServices;
public static class Sw {
[StructLayout(LayoutKind.Sequential)] struct C { public IntPtr d; public int n; public IntPtr p; }
[DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr p, IntPtr a, string c, string t);
[DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr h, int m, IntPtr w, ref C l);
[DllImport("winmm.dll")] static extern int timeBeginPeriod(int ms);
static IntPtr pad;
static void Frame(int n, double x, double y) { var v = new float[n * 3]; for (int i = 0; i < n; i++) { v[i*3] = i; v[i*3+1] = (float)(40 + 18 * i + x); v[i*3+2] = (float)(35 + y); }
 var h = GCHandle.Alloc(v, GCHandleType.Pinned); var c = new C { d = new IntPtr(0xCAE1), n = v.Length * 4, p = h.AddrOfPinnedObject() }; SendMessage(pad, 0x4A, IntPtr.Zero, ref c); h.Free(); }
static void Wait(Stopwatch w, double t) { while (w.Elapsed.TotalMilliseconds < t) System.Threading.Thread.Sleep(1); }
public static void Go(int n, double[] xs, double[] ys, int ms, int rest) { timeBeginPeriod(1);
 pad = FindWindowEx(new IntPtr(-3), IntPtr.Zero, "CaelestiaTouchpad", null); if (pad == IntPtr.Zero) { Console.WriteLine("The shell does not listen"); return; }
 var w = Stopwatch.StartNew(); double x = 0, y = 0, t = 0; for (; t < 60; t += 7) { Wait(w, t); Frame(n, 0, 0); }
 for (int k = 0; k < Math.Max(xs.Length, ys.Length); k++) { double a = k < xs.Length ? xs[k] : 0, b = k < ys.Length ? ys[k] : 0, s = t; for (; t < s + ms; t += 7) { Wait(w, t); double q = Math.Min(1, (t - s + 7) / ms); Frame(n, x + a * q, y + b * q); } x += a; y += b; }
 for (double s = t; t < s + rest; t += 7) { Wait(w, t); Frame(n, x, y); } Wait(w, t); Frame(0, 0, 0); } }
'@
[Sw]::Go($Fingers, [double[]]($X -split ","), [double[]]($Y -split ","), $Ms, $Rest)
