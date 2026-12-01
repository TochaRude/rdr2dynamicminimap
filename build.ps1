$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$repoRoot = $PSScriptRoot
$buildDir = Join-Path $repoRoot "build"
$distDir = Join-Path $repoRoot "dist"
$packageDir = Join-Path $distDir "package"

if (Test-Path $buildDir) {
    Remove-Item -Recurse -Force $buildDir
}

$generatorArgs = @()
if (Get-Command ninja -ErrorAction SilentlyContinue) {
    $generatorArgs = @("-G", "Ninja")
}

& cmake -S $repoRoot -B $buildDir @generatorArgs -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) {
    throw "CMake configuration failed with exit code $LASTEXITCODE"
}

& cmake --build $buildDir --config Release
if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE"
}

& ctest --test-dir $buildDir --output-on-failure -C Release
if ($LASTEXITCODE -ne 0) {
    throw "Unit tests failed with exit code $LASTEXITCODE"
}

$asiPath = Join-Path $buildDir "DynamicMinimap.asi"
if (-not (Test-Path $asiPath)) {
    $asiPath = Join-Path (Join-Path $buildDir "Release") "DynamicMinimap.asi"
}
if (-not (Test-Path $asiPath)) {
    throw "DynamicMinimap.asi was not produced in $buildDir"
}

if (Test-Path $packageDir) {
    Remove-Item -Recurse -Force $packageDir
}
New-Item -ItemType Directory -Force -Path $packageDir | Out-Null
New-Item -ItemType Directory -Force -Path $distDir | Out-Null

Copy-Item $asiPath -Destination (Join-Path $packageDir "DynamicMinimap.asi")
Copy-Item (Join-Path $repoRoot "config\DynamicMinimap.ini") -Destination (Join-Path $packageDir "DynamicMinimap.ini")
Copy-Item (Join-Path $repoRoot "README.md") -Destination (Join-Path $packageDir "README.md")

$zipPath = Join-Path $distDir "DynamicMinimap.zip"
if (Test-Path $zipPath) {
    Remove-Item -Force $zipPath
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($packageDir, $zipPath)

Write-Host "Build and packaging succeeded: $zipPath"
