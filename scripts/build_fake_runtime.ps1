# Builds the stand-in for SteamVR that tests use: build\fake_runtime.dll
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
$bat = "$root\build\fake.cmd"
@"
@echo off
call "$vs\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul 2>nul || exit /b 1
cd /d "$root\build"
cl /nologo /std:c++17 /O2 /W3 /EHsc /MT /D_CRT_SECURE_NO_WARNINGS /I"$root\third_party\openxr\include" /LD "$root\tests\fake_runtime.cpp" /Fe:fake_runtime.dll /link /EXPORT:xrNegotiateLoaderRuntimeInterface=_xrNegotiateLoaderRuntimeInterface@8 d3d11.lib dxgi.lib || exit /b 1
"@ | Set-Content -Encoding ascii $bat
cmd /c $bat
if ($LASTEXITCODE) { throw "build failed ($LASTEXITCODE)" }
