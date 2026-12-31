# Builds and runs the unit tests (no game, no headset).
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
New-Item -ItemType Directory -Force "$root\build" | Out-Null
$bat = "$root\build\test.cmd"
$lines = @('@echo off', "call `"$vs\VC\Auxiliary\Build\vcvarsall.bat`" x86 >nul 2>nul || exit /b 1", "cd /d `"$root`"")
foreach ($t in Get-ChildItem "$root\tests\test_*.cpp") {
    $exe = "build\$($t.BaseName).exe"
    $lines += "cl /nologo /std:c++17 /W4 /EHsc /O2 /D_CRT_SECURE_NO_WARNINGS /Fobuild\ /Fe$exe tests\$($t.Name) >build\test.log || (type build\test.log & exit /b 1)"
    $lines += "$exe || exit /b 1"
}
$lines | Set-Content -Encoding ascii $bat
cmd /c $bat
if ($LASTEXITCODE) { throw 'tests failed' }
if (Test-Path "$root\dist\overkill-vr-setup.exe") {
    & "$root\tests\test_installer.ps1"
    if ($LASTEXITCODE) { throw 'installer test failed' }
}
