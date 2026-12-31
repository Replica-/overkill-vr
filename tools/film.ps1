# Films a scripted player, without sound, to out\film.mp4 (1920x1080, 60 a second), taking turns with other sessions
# that use the graphics card.   film.ps1 -Seconds 26 -Settings 'reload=1'     player=2 shows the VR options.
param([int]$Seconds = 26, [int]$Level = 1, [string]$Settings = '', [int]$MaxSeconds = 100)
$tool = (Get-Command ffmpeg -ErrorAction SilentlyContinue).Source
if (-not $tool) { 'FAILED: ffmpeg is not on the path'; exit 1 }
$turn = New-Object System.Threading.Mutex $false, 'Local\vr-gpu-timing'
try { $mine = $turn.WaitOne(600000) } catch [System.Threading.AbandonedMutexException] { $mine = $true }
if (-not $mine) { 'FAILED: another session kept the graphics card for 10 minutes'; exit 1 }
try {
    # The first line for a setting wins.
    & (Join-Path $PSScriptRoot 'run_test.ps1') -Level $Level -Play -At $Seconds -Script '0.02:none' -MaxSeconds $MaxSeconds `
        -Settings "$Settings weapon1=1 eye_size=1920 sim_hz=60 crosshair=1 player=1 record=$tool" | Select-String 'FAILED'
} finally { $turn.ReleaseMutex() }
