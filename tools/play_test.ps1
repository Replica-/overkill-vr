# Plays a scripted scene headless: play_test.ps1 'reload magnum' -Settings 'reload=1'   (see play_test.py)
param([string]$Scene, [string]$Settings = '', [int]$MaxSeconds = 60)
$at, $script = (python (Join-Path $PSScriptRoot 'play_test.py') @($Scene -split ' ')) -split '\|', 2
$r = & (Join-Path $PSScriptRoot 'run_test.ps1') -Level 1 -Play -At $at -Script $script -Settings $Settings -MaxSeconds $MaxSeconds
$r | Select-String 'FAILED|visible|cannot|already'
Get-Content (Join-Path (Split-Path $PSScriptRoot) 'out\proxy.log') | Where-Object { $_ -match '^(sound|magazine|weapon [0-9a-f]{8}|cannot|menu|capture|player)' } | ForEach-Object { $_ -replace ' at frame.*', '' }
