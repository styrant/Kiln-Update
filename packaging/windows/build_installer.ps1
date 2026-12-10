# Builds Kiln (Release, x64) and its Windows installer in one go.
#
#   powershell -ExecutionPolicy Bypass -File packaging\windows\build_installer.ps1
#   ... -JucePath "H:\path\to\JUCE"     build against a local JUCE checkout (default: fetch the pinned one)
#   ... -Version 1.1.0                  installer version (default: the version in CMakeLists.txt)
#
# Needs: Visual Studio 2022+ / Build Tools with the C++ workload (CMake comes with it),
# and Inno Setup 6 (winget install JRSoftware.InnoSetup).
# Output: dist\Kiln-<version>-Windows-Setup.exe

param(
    [string]$JucePath = "",
    [string]$Version = "",
    [switch]$SkipBuild
)
$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
Set-Location $root

function Find-Tool([string]$name, [string[]]$candidates) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($c in $candidates) { if ($c -and (Test-Path $c)) { return $c } }
    throw "$name not found."
}

if (-not $Version) {
    $m = Select-String -Path CMakeLists.txt -Pattern 'project\(KILN VERSION ([0-9.]+)'
    $Version = $m.Matches[0].Groups[1].Value
}

if (-not $SkipBuild) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vsCmake = $null
    if (Test-Path $vswhere) {
        $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if ($vs) { $vsCmake = Join-Path $vs "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" }
    }
    $cmake = Find-Tool "cmake" @($vsCmake)

    $configure = @("-S", ".", "-B", "build", "-A", "x64")
    if ($JucePath) { $configure += "-DKILN_JUCE_PATH=$JucePath" }
    & $cmake @configure
    if ($LASTEXITCODE) { throw "CMake configure failed." }
    & $cmake --build build --config Release --target Kiln_VST3 Kiln_Standalone -j 8
    if ($LASTEXITCODE) { throw "Build failed." }
}

$iscc = Find-Tool "ISCC" @(
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe")
& $iscc "/DMyAppVersion=$Version" "packaging\windows\Kiln.iss"
if ($LASTEXITCODE) { throw "Inno Setup failed." }
Write-Host "Installer: $(Join-Path $root "dist\Kiln-$Version-Windows-Setup.exe")"
