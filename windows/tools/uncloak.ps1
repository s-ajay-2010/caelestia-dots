# Shows windows that a tiling window manager left hidden: uncloak.ps1 <handle>...
Add-Type @'
using System; using System.Runtime.InteropServices;
[ComImport, Guid("6D5140C1-7436-11CE-8034-00AA006009FA"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface ISp { [PreserveSig] int QueryService(ref Guid service, ref Guid iid, out IntPtr obj); }
public static class Uncloak {
  [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int GetView(IntPtr self, IntPtr hwnd, out IntPtr view);
  [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int SetCloak(IntPtr self, uint type, int value);
  static T Method<T>(IntPtr obj, int index) { return (T)(object)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(Marshal.ReadIntPtr(obj), index * IntPtr.Size), typeof(T)); }
  public static string Go(long hwnd) {
    var shell = (ISp)Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("C2F03A33-21F5-47FA-B4BB-156362A2F239")));
    var iid = new Guid("1841C6D7-4F9D-42C0-AF41-8747538F10E5"); IntPtr views, view;
    int hr = shell.QueryService(ref iid, ref iid, out views); if (hr != 0) return "views " + hr.ToString("x");
    hr = Method<GetView>(views, 6)(views, (IntPtr)hwnd, out view); if (hr != 0) return "view " + hr.ToString("x");
    hr = Method<SetCloak>(view, 12)(view, 1, 0); return hwnd + " " + hr.ToString("x"); } }
'@
foreach ($handle in $args) { [Uncloak]::Go([long]$handle) }
