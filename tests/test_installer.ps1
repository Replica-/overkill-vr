# Installs into a mock game folder and takes it out again. The real game is not touched.
$ErrorActionPreference = 'Stop'
$setup = Join-Path (Split-Path $PSScriptRoot) 'dist\overkill-vr-setup.exe'
$dir = Join-Path $env:TEMP "overkill-vr-mock-$PID"
New-Item -ItemType Directory $dir | Out-Null
$bad = 0
function Check([string]$what, [bool]$ok) { if ($ok) { "ok      $what" } else { "FAILED  $what"; $script:bad++ } }
function Install { (Start-Process $setup "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /NOICONS /TASKS=`"`" /DIR=`"$dir`"" -Wait -PassThru).ExitCode }

Check 'refuses a folder without the game' ((Install) -ne 0 -and -not (Test-Path "$dir\d3d9.dll"))
Set-Content "$dir\HOTD_NG.exe" 'mock'
Set-Content "$dir\d3d9.dll" 'another mod'
Check "refuses another mod's d3d9.dll" ((Install) -ne 0 -and (Get-Content "$dir\d3d9.dll") -eq 'another mod')
Remove-Item "$dir\d3d9.dll"
Check 'installs' ((Install) -eq 0)
Check 'mod is there' ((Get-Item "$dir\d3d9.dll").VersionInfo.ProductName -eq 'overkill-vr')
Check '14 models, 6 sounds' (@(Get-ChildItem "$dir\overkill_vr\*.owm").Count -eq 14 -and @(Get-ChildItem "$dir\overkill_vr\*.wav").Count -eq 6)
Check 'settings written' ((Get-Content "$dir\overkill_vr.ini" -Raw) -match [regex]::Escape("out=$dir\overkill_vr\log"))
Add-Content "$dir\overkill_vr.ini" 'eye_max=2000'
Set-Content "$dir\overkill_vr\controls.ini" '[options]'
New-Item -ItemType Directory "$dir\overkill_vr\log" -Force | Out-Null; Set-Content "$dir\overkill_vr\log\proxy.log" 'x'
Check 'updates over itself, settings kept' ((Install) -eq 0 -and (Get-Content "$dir\overkill_vr.ini" -Raw) -match 'eye_max=2000' -and (Test-Path "$dir\overkill_vr\controls.ini"))
Start-Process "$dir\overkill_vr\unins000.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -Wait
for ($i = 0; $i -lt 40 -and (Test-Path "$dir\overkill_vr"); $i++) { Start-Sleep -Milliseconds 250 }
Check 'uninstall leaves only the game' (((Get-ChildItem $dir).Name -join ',') -eq 'HOTD_NG.exe')
if ($bad) { "$bad failed; see $dir"; exit 1 }
Remove-Item "$dir\HOTD_NG.exe"; Remove-Item $dir
'installer: all passed'
