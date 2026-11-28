# Builds src\*.cpp into build\wsock32.dll (32-bit, MSVC, static runtime).
# Usage:  .\build.ps1                     build
#         .\build.ps1 -Install            build and copy wsock32.dll (+ civ3win.ini if missing) into the game
#         .\build.ps1 -Package            build and create dist\Civ3C-Windowed-<version>.zip
#         -GameDir <path>                 Conquests folder (default: the Steam install)
#         -Version <x.y.z>                version used in the zip name (default 1.0.0)
#         -ExtraSources <files>           extra .cpp files to compile in (defines CIV3WIN_EXTRA_HOOKS)
#         -DebugBuild                     unoptimised build with wsock32.pdb (for the VS Code debugger)
param(
    [switch]$Install,
    [switch]$Package,
    [string]$GameDir = "C:\Program Files (x86)\Steam\steamapps\common\Sid Meier's Civilization III Complete\Conquests",
    [string]$Version = "1.0.0",
    [string]$OutDir = "",
    [string[]]$ExtraSources = @(),
    [switch]$DebugBuild          # no optimisation + wsock32.pdb, for stepping through in a debugger
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if (-not $OutDir) { $OutDir = Join-Path $root "build" }

$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * `
      -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw "Visual Studio with the C++ x86/x64 build tools was not found." }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars32.bat'
New-Item -ItemType Directory -Force $OutDir | Out-Null

$files = @(Get-ChildItem "$root\src\*.cpp" | ForEach-Object { $_.FullName }) + $ExtraSources
$src = ($files | ForEach-Object { '"' + $_ + '"' }) -join ' '
$defs = if ($ExtraSources.Count) { "/DCIV3WIN_EXTRA_HOOKS /I`"$root\src`"" } else { "" }
$opt = if ($DebugBuild) { "/Od /Zi /FS" } else { "/O2" }
$lnk = if ($DebugBuild) { "/DEBUG" } else { "" }
$cmd = "`"$vcvars`" >nul && cd /d `"$OutDir`" && cl /nologo $opt /W3 /MT /EHsc /LD $defs $src " +
       "/Fe:wsock32.dll /link $lnk user32.lib gdi32.lib kernel32.lib"   # exports: see src\exports.cpp
$env:PATH = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer;$env:PATH"   # vcvars wants vswhere
$ErrorActionPreference = 'Continue'
cmd /c "$cmd 2>&1"
$ErrorActionPreference = 'Stop'
if ($LASTEXITCODE -ne 0) { throw "build failed ($LASTEXITCODE)" }
Write-Host "Built $OutDir\wsock32.dll"

if ($Install) {
    Copy-Item "$OutDir\wsock32.dll" $GameDir -Force
    if ($DebugBuild) { Copy-Item "$OutDir\wsock32.pdb" $GameDir -Force }
    elseif (Test-Path "$GameDir\wsock32.pdb") { Remove-Item "$GameDir\wsock32.pdb" }
    if (-not (Test-Path "$GameDir\civ3win.ini")) { Copy-Item "$root\civ3win.ini" $GameDir }
    Write-Host "Installed to $GameDir"
}

if ($Package) {
    $dist = Join-Path $root "dist"
    $stage = Join-Path $dist "Civ3C-Windowed-$Version"
    Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Force $stage | Out-Null
    Copy-Item "$OutDir\wsock32.dll", "$root\civ3win.ini", "$root\LICENSE" $stage
    Copy-Item "$root\docs\INSTALL.txt" "$stage\README.txt"
    $zip = Join-Path $dist "Civ3C-Windowed-$Version.zip"
    Compress-Archive -Force -DestinationPath $zip -Path "$stage\*"
    Write-Host "Packaged $zip"
}
