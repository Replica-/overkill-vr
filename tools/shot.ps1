# Save a screenshot of the game window only (nothing else on the desktop).
# usage: shot.ps1 -Out <file.png>
param([Parameter(Mandatory)][string]$Out)

Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class GameWin {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
}
'@
[void][GameWin]::SetProcessDPIAware()
$game = Get-Process HOTD_NG -ErrorAction SilentlyContinue | Where-Object MainWindowHandle | Select-Object -First 1
if (-not $game) { 'game window not found'; exit 1 }
$r = New-Object GameWin+RECT
[void][GameWin]::GetClientRect($game.MainWindowHandle, [ref]$r)
$w = $r.R - $r.L; $h = $r.B - $r.T
if ($w -le 0 -or $h -le 0) { "window has no visible area ($w x $h)"; exit 1 }
$bmp = New-Object System.Drawing.Bitmap $w, $h
$g = [System.Drawing.Graphics]::FromImage($bmp)
$dc = $g.GetHdc()
# 3 = client area only + render full content (works for Direct3D windows)
$ok = [GameWin]::PrintWindow($game.MainWindowHandle, $dc, 3)
$g.ReleaseHdc($dc)
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose(); $bmp.Dispose()
"$w x $h, captured=$ok -> $Out"
