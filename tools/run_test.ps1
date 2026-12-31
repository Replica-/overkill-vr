# Headless test run: hidden window, no focus, no sound, simulated headset. The game closes
# itself after -MaxSeconds. Prints the captures it took; pictures and traces are in out\.
#   -Settings 'sim_yaw=20 cinema=1'   extra settings for this run only
#   -Script '8:0.5 0.5 1 0; 9:0.5 0.5 0 0'   input at a time in seconds: x y buttons key (virtual key code)
#           '3:L -0.2 -0.5 -0.1 0 0 1'  simulated controller: x y z pitch yaw buttons (enum Button); '3:none' lets it aim
#   -At '12,20,30'                    capture times
# Times count from the first 3D frame (loading takes 15 to 40 s), or from the first frame
# of all with -Level 0. With -Play the cutscenes are clicked away and times count from the start of play.
param([int]$Level = 1, [string]$Extra = '', [string]$Settings = '', [string]$Script = '',
      [string]$At = '2,8', [int]$MaxSeconds = 100, [switch]$Play)
$root = Split-Path $PSScriptRoot
$out = Join-Path $root 'out'
$log = Join-Path $out 'proxy.log'
$mutex = New-Object System.Threading.Mutex $false, 'overkill-vr-test'
try { $mine = $mutex.WaitOne(0) } catch [System.Threading.AbandonedMutexException] { $mine = $true }
if (-not $mine) { 'FAILED: another test is running'; exit 1 }
function Fail([string]$why) {
    "FAILED: $why"
    Get-Content $log -Tail 5 -ErrorAction SilentlyContinue
    Get-Process HOTD_NG -ErrorAction SilentlyContinue | Stop-Process -Force  # started by this script
    $mutex.ReleaseMutex()
    exit 1
}
# A game that the last test ended may take a moment to go; one that stays is somebody else's.
for ($i = 0; $i -lt 40 -and (Get-Process HOTD_NG -ErrorAction SilentlyContinue); $i++) { Start-Sleep -Milliseconds 250 }
if (Get-Process HOTD_NG -ErrorAction SilentlyContinue) { 'FAILED: the game is already running; not touching it'; $mutex.ReleaseMutex(); exit 1 }
Get-ChildItem $out -File | Where-Object Name -match '^(proxy\.log|capture|input\.txt|hands_.\.txt|controls\.ini|test.*\.ini|(frame|eye|hud|trace|objects|data)_\d+.*)$' | Remove-Item
# The first line for a setting wins, so -Settings comes before the defaults.
@('[overkill_vr]') + @($Settings -split ' ' | Where-Object { $_ }) + @('headless=1', "max_seconds=$MaxSeconds", 'vr=2') |
    Set-Content -Encoding ascii (Join-Path $out 'test.ini')
if (Test-Path $log) { 'FAILED: proxy.log is still in use'; $mutex.ReleaseMutex(); exit 1 }
& (Join-Path $root 'scripts\play.ps1') -Level $Level -Extra (@('overkill-vr-test') + @($Extra -split ' ' | Where-Object { $_ }))

# On a busy PC Steam alone can take a minute; the clock for loading starts when the game is there.
$end = (Get-Date).AddSeconds(150)
while (-not (Get-Process HOTD_NG -ErrorAction SilentlyContinue) -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 200 }
$end = (Get-Date).AddSeconds(45)
while (-not ((Test-Path $log) -and (Select-String -Path $log -Pattern '^CreateDevice' -Quiet))) {
    if ((Get-Date) -gt $end) {
        Remove-Item (Join-Path $out 'test.ini') -ErrorAction SilentlyContinue
        'FAILED: the game did not start'; $mutex.ReleaseMutex(); exit 1
    }
    Start-Sleep -Milliseconds 200
}
function Send([string]$text) {  # 'none': let the (simulated) controller aim
    if ($text -match '^([LR]) (.*)$') { $file = "hands_$($Matches[1]).txt"; $text = $Matches[2] } else { $file = 'input.txt' }
    if ($text -eq 'none') { Remove-Item (Join-Path $out 'input.txt') -ErrorAction SilentlyContinue; return }
    for ($try = 0; $try -lt 20; $try++) {  # the game may be reading the file just now
        try { [IO.File]::WriteAllText((Join-Path $out $file), $text); return } catch { Start-Sleep -Milliseconds 15 }
    }
}
if ($Level) {
    $end = (Get-Date).AddSeconds(50)
    while (-not (Select-String -Path $log -Pattern '^first 3D frame' -Quiet)) {
        if ((Get-Date) -gt $end) { Fail 'no 3D frame within 50 s' }
        Start-Sleep -Milliseconds 200
    }
}
if ($Play) {
    # Play has begun when the picture turns immersive again after a cutscene, or has been immersive for 8 s.
    $end = (Get-Date).AddSeconds(35)
    $n = 0; $before = -1; $since = Get-Date
    while ($true) {
        if ((Get-Date) -gt $end) { Fail 'play did not begin' }
        $modes = @(Select-String -Path $log -Pattern '^frame \d+: (immersive|cinema)' | ForEach-Object { $_.Matches[0].Groups[1].Value })
        if ($modes.Count -ne $before) { $before = $modes.Count; $since = Get-Date }
        if ($modes.Count -and $modes[-1] -eq 'immersive' -and ($modes.Count -ge 3 -or ((Get-Date) - $since).TotalSeconds -gt 8)) { break }
        $n++
        Send "0.$(45 + $n % 2) 0.5 $($n % 2) 0"
        Start-Sleep -Milliseconds 350
    }
    Send '0.5 0.5 0 0'
    Start-Sleep -Milliseconds 300
}
$t0 = Get-Date
$seen = 0
$events = @($At -split ',' | Where-Object { $_ } | ForEach-Object { [pscustomobject]@{ T = [double]$_; Do = 'capture'; Arg = '' } })
$events += @($Script -split ';' | Where-Object { $_.Trim() } | ForEach-Object {
    $t, $what = $_.Trim() -split ':', 2
    [pscustomobject]@{ T = [double]$t; Do = 'input'; Arg = $what } })
foreach ($e in $events | Sort-Object T) {
    $wait = $e.T - ((Get-Date) - $t0).TotalSeconds
    if ($wait -gt 0) { Start-Sleep -Milliseconds ([int]($wait * 1000)) }
    if ($e.Do -eq 'input') { Send $e.Arg; Start-Sleep -Milliseconds 90 }  # late events still last a few frames
    else {
        # Writing it stops the game for a moment; later events wait as well, and keep their distance.
        $from = Get-Date
        $seen++
        New-Item -ItemType File -Force (Join-Path $out 'capture') | Out-Null
        while (@(Select-String -Path $log -Pattern '^capture \d+ done').Count -lt $seen -and ((Get-Date) - $from).TotalSeconds -lt 6) { Start-Sleep -Milliseconds 30 }
        Start-Sleep -Milliseconds 100
        $t0 = $t0.AddSeconds(((Get-Date) - $from).TotalSeconds)
    }
}
$wanted = @($events | Where-Object Do -eq 'capture').Count
for ($try = 0; $try -lt 60; $try++) {  # a capture may still be being written
    if (@(Get-Content $log | Where-Object { $_ -match '^capture \d+ done' }).Count -ge $wanted) { break }
    if (-not (Get-Process HOTD_NG -ErrorAction SilentlyContinue)) { break }
    Start-Sleep -Milliseconds 250
}
$shown = Get-Process HOTD_NG -ErrorAction SilentlyContinue | Where-Object MainWindowHandle -ne 0
"window visible: $([bool]$shown)"
$p = Get-Process HOTD_NG -ErrorAction SilentlyContinue
if ($p) { $p | Stop-Process -Force; $p | Wait-Process -Timeout 10 -ErrorAction SilentlyContinue }

Add-Type -AssemblyName System.Drawing
Get-ChildItem $out -Filter *.bmp | ForEach-Object {
    $img = [System.Drawing.Image]::FromFile($_.FullName)
    $small = New-Object System.Drawing.Bitmap $img, 720, ([int](720 * $img.Height / $img.Width))
    $small.Save(($_.FullName -replace '\.bmp$', '.png'), [System.Drawing.Imaging.ImageFormat]::Png)
    $small.Dispose(); $img.Dispose()
}
Get-Content $log | Where-Object { $_ -notmatch '^twin post' } | Select-Object -First 60
$mutex.ReleaseMutex()
