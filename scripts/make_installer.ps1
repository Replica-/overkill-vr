# Builds the mod and packs it into dist\overkill-vr-setup.exe (needs Inno Setup 6).
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$iscc = "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" |
    Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw 'Inno Setup 6 not found (jrsoftware.org)' }
& (Join-Path $PSScriptRoot 'build.ps1') | Out-Null
& $iscc /Q (Join-Path $root 'installer\overkill-vr.iss')
if ($LASTEXITCODE) { throw "Inno Setup failed ($LASTEXITCODE)" }
Get-Item (Join-Path $root 'dist\overkill-vr-setup.exe') | Select-Object FullName, Length
