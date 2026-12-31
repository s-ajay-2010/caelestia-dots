# Seconds since the last key or mouse input
Add-Type 'using System; using System.Runtime.InteropServices; public static class Li { [StructLayout(LayoutKind.Sequential)] public struct L { public uint s, t; } [DllImport("user32.dll")] static extern bool GetLastInputInfo(ref L l); public static double Get() { var l = new L(); l.s = 8; GetLastInputInfo(ref l); return ((uint)Environment.TickCount - l.t) / 1000.0; } }'
[Li]::Get()
