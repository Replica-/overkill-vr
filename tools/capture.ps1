# Ask the running proxy for one frame and wait for it. Prints the PNG and trace paths.
# usage: capture.ps1 [-Count 1] [-Gap 5] [-Timeout 40]
param([int]$Count = 1, [double]$Gap = 5, [int]$Timeout = 40)
$out = Join-Path (Split-Path $PSScriptRoot) 'out'
Add-Type -AssemblyName System.Drawing
if (-not (Test-Path (Join-Path $out 'proxy.log'))) { 'proxy.log not there: the game has not loaded the proxy'; exit 1 }
for ($n = 0; $n -lt $Count; $n++) {
    if ($n) { Start-Sleep -Milliseconds ($Gap * 1000) }
    $log = Join-Path $out 'proxy.log'
    $had = @(Select-String -Path $log -Pattern '^capture \d+ done' -ErrorAction SilentlyContinue).Count
    New-Item -ItemType File -Force (Join-Path $out 'capture') | Out-Null
    $end = (Get-Date).AddSeconds($Timeout)
    do {
        Start-Sleep -Milliseconds 200
        $done = @(Select-String -Path $log -Pattern '^capture (\d+) done.*' -ErrorAction SilentlyContinue)
    } until ($done.Count -gt $had -or (Get-Date) -gt $end)
    if ($done.Count -le $had) { "no frame within $Timeout s"; exit 1 }
    $id = '{0:000}' -f [int]$done[-1].Matches[0].Groups[1].Value
    $bmp = Join-Path $out "frame_$id.bmp"
    if (Test-Path $bmp) {
        $img = [System.Drawing.Image]::FromFile($bmp)
        $small = New-Object System.Drawing.Bitmap $img, 960, ([int](960 * $img.Height / $img.Width))
        $small.Save((Join-Path $out "frame_$id.png"), [System.Drawing.Imaging.ImageFormat]::Png)
        $small.Dispose(); $img.Dispose()
    }
    $done[-1].Line
}
