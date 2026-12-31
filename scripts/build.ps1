# Build the 32-bit proxy DLL into build\d3d9.dll
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$out = Join-Path $root 'build'
New-Item -ItemType Directory -Force $out | Out-Null
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -property installationPath
$src = 'proxy', 'headless', 'input', 'xr', 'weapons', 'profile', 'game', 'controls', 'menu', 'hands', 'effects', 'record', 'player' | ForEach-Object { "`"$root\src\$_.cpp`"" }
$bat = Join-Path $out 'build.cmd'
@"
@echo off
call "$vs\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul 2>nul || exit /b 1
cd /d "$out"
rc /nologo /fo version.res "$root\src\version.rc" || exit /b 1
cl /nologo /std:c++17 /O2 /MP /W4 /EHsc /MT /D_CRT_SECURE_NO_WARNINGS /I"$root\third_party\openxr\include" /LD $src version.res /Fe:d3d9.dll /link /DEF:"$root\src\d3d9.def" user32.lib gdi32.lib advapi32.lib d3d11.lib dxgi.lib d3dcompiler.lib winmm.lib || exit /b 1
"@ | Set-Content -Encoding ascii $bat
cmd /c $bat
if ($LASTEXITCODE) { throw "build failed ($LASTEXITCODE)" }
Get-Item (Join-Path $out 'd3d9.dll') | Select-Object FullName, Length
