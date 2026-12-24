param(
  [ValidateSet("Release", "Debug")]
  [string]$Config = "Release",
  [switch]$RunTests
)
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $root "build-x86"

# Locate Visual Studio and initialize x86 MSVC environment.
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
  throw "vswhere.exe not found; install Visual Studio with C++ x86 build tools."
}
$vsPath = & $vswhere -latest -property installationPath
if (-not $vsPath) {
  throw "Visual Studio installation not found."
}
$vcvars = Join-Path $vsPath "VC\Auxiliary\Build\vcvarsall.bat"
if (-not (Test-Path $vcvars)) {
  throw "vcvarsall.bat not found at $vcvars"
}

$cmd = "`"$vcvars`" x86 && cmake -S `"$root`" -B `"$buildDir`" -G Ninja -DCMAKE_BUILD_TYPE=$Config && cmake --build `"$buildDir`""
if ($RunTests) {
  $cmd += " && ctest --test-dir `"$buildDir`" --output-on-failure"
}

cmd.exe /c $cmd
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "`nBuilt artifacts in $buildDir\dist"
