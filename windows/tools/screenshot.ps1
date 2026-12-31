# Saves the whole primary screen as a PNG, in physical pixels.
param([string]$Path = "$PSScriptRoot\..\build\screen.png")
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class Dpi { [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
[DllImport("user32.dll")] public static extern int GetSystemMetrics(int i); }
'@
[void][Dpi]::SetProcessDpiAwarenessContext([IntPtr](-4))
$w = [Dpi]::GetSystemMetrics(0); $h = [Dpi]::GetSystemMetrics(1)
$bmp = New-Object System.Drawing.Bitmap $w, $h
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen(0, 0, 0, 0, $bmp.Size)
$bmp.Save([IO.Path]::GetFullPath($Path)); "$w x $h"
