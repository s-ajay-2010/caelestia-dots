# Lists the app windows and whether they are hidden (cloaked)
Add-Type @'
using System; using System.Runtime.InteropServices; using System.Text;
public static class Lw { delegate bool W(IntPtr h, IntPtr l); [StructLayout(LayoutKind.Sequential)] public struct R { public int l,t,r,b; }
[DllImport("user32.dll")] static extern bool EnumWindows(W p, IntPtr l); [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
[DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint p); [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out R r);
[DllImport("dwmapi.dll")] static extern int DwmGetWindowAttribute(IntPtr h, int a, out int v, int s);
public static void Go() { EnumWindows((h,l)=>{ var s=new StringBuilder(200); GetWindowText(h,s,200); uint p; GetWindowThreadProcessId(h,out p); int c; DwmGetWindowAttribute(h,14,out c,4); R r; GetWindowRect(h,out r);
 string n=""; try { n=System.Diagnostics.Process.GetProcessById((int)p).ProcessName; } catch {}
 if (s.Length>0 && r.r-r.l>300 && IsWindowVisible(h) && n!="explorer" && n!="TextInputHost" && n!="caelestia-shell") Console.WriteLine((c==0?"shown  ":"HIDDEN ")+n+" "+r.l+","+r.t+" "+(r.r-r.l)+"x"+(r.b-r.t)); return true; }, IntPtr.Zero); } }
'@
[Lw]::Go()
