# The space Windows leaves to apps on each screen, in physical pixels, and the shell's app bars
Add-Type @'
using System; using System.Runtime.InteropServices; using System.Text;
public static class Wa { [StructLayout(LayoutKind.Sequential)] public struct R { public int l,t,r,b; public override string ToString() { return l+","+t+" - "+r+","+b; } }
[StructLayout(LayoutKind.Sequential)] public struct M { public int size; public R all, work; public int flags; }
delegate bool P(IntPtr m, IntPtr d, IntPtr r, IntPtr l); delegate bool W(IntPtr h, IntPtr l);
[DllImport("user32.dll")] static extern bool SetProcessDpiAwarenessContext(IntPtr v);
[DllImport("user32.dll")] static extern bool EnumDisplayMonitors(IntPtr d, IntPtr r, P p, IntPtr l);
[DllImport("user32.dll")] static extern bool GetMonitorInfo(IntPtr m, ref M i);
[DllImport("user32.dll")] static extern bool EnumWindows(W p, IntPtr l);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
[DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out R r);
public static void Go() { SetProcessDpiAwarenessContext((IntPtr)(-4));
EnumDisplayMonitors(IntPtr.Zero, IntPtr.Zero, (m,d,r,l)=>{ var i=new M(); i.size=Marshal.SizeOf(i); GetMonitorInfo(m,ref i); Console.WriteLine("screen "+i.all+"  work "+i.work); return true; }, IntPtr.Zero);
EnumWindows((h,l)=>{ var s=new StringBuilder(99); GetClassName(h,s,99); R r; GetWindowRect(h,out r); if (s.ToString()=="CaelestiaReserve") Console.WriteLine("  bar "+r); return true; }, IntPtr.Zero); } }
'@
[Wa]::Go()
