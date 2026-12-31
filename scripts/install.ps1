# Put the proxy in the game folder, or take it out again with -Remove.
# Only ever touches d3d9.dll (when it is ours) and overkill_vr.ini.
param(
    [string]$Game = 'D:\SteamLibrary\steamapps\common\Typing of the Dead Overkill',
    [switch]$Remove
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$dll = Join-Path $Game 'd3d9.dll'
$ini = Join-Path $Game 'overkill_vr.ini'
if (-not (Test-Path (Join-Path $Game 'HOTD_NG.exe'))) { throw "HOTD_NG.exe not found in $Game" }
if ((Test-Path $dll) -and (Get-Item $dll).VersionInfo.ProductName -ne 'overkill-vr') {
    throw "$dll belongs to something else; not touching it"
}
if ($Remove) {
    foreach ($f in $dll, $ini) { if (Test-Path $f) { Remove-Item $f } }
    $models = Join-Path $Game 'overkill_vr'
    if (Test-Path $models) { Remove-Item (Join-Path $models '*') -Include *.owm, *.wav, controls.ini; if (-not (Get-ChildItem $models)) { Remove-Item $models } }
    'removed'
    return
}
Copy-Item (Join-Path $root 'build\d3d9.dll') $dll -Force
New-Item -ItemType Directory -Force (Join-Path $Game 'overkill_vr') | Out-Null
Copy-Item (Join-Path $root 'assets\weapons\*.owm'), (Join-Path $root 'assets\sounds\*.wav') (Join-Path $Game 'overkill_vr') -Force
if (-not (Test-Path $ini)) {
    "[overkill_vr]`r`nout=$(Join-Path $root 'out')`r`nwindowed=1" | Set-Content -Encoding ascii $ini
}
"installed in $Game"
