# Build BloodDock for native Windows 11 and package a portable ZIP.
# Run from PowerShell 7 or Windows PowerShell 5.1 in the repository root:
#   powershell -ExecutionPolicy Bypass -File .\packaging\build-windows.ps1
param(
    [string]$Version = "1.6.0",
    [string]$Blood = "blood",
    [string]$Dist = "dist"
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

& $Blood check blooddock.main
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $Blood test dock_model_tests.blood
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$work = Join-Path $Root ".windows-build"
New-Item -ItemType Directory -Force -Path $work | Out-Null
$exe = Join-Path $work "BloodDock.exe"
& $Blood build blooddock.main -o $exe --release
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
if (-not (Test-Path $exe)) {
    Write-Error "Build succeeded but $exe was not created."
    exit 1
}

$stage = Join-Path $work "BloodDock-$Version-windows-x64"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force -Path $stage | Out-Null
Copy-Item $exe (Join-Path $stage "BloodDock.exe")
Copy-Item -Recurse (Join-Path $Root "assets") (Join-Path $stage "assets")
Copy-Item -Recurse (Join-Path $Root "docs") (Join-Path $stage "docs")
foreach ($f in @("README.md", "CHANGELOG.md", "LICENSE")) {
    Copy-Item (Join-Path $Root $f) (Join-Path $stage $f)
}
Copy-Item (Join-Path $Root "vendor\hero\LICENSE") (Join-Path $stage "BLOODHEROUI-LICENSE.txt")
Copy-Item (Join-Path $Root "vendor\hero\NOTICE") (Join-Path $stage "BLOODHEROUI-NOTICE.txt")
Copy-Item (Join-Path $PSScriptRoot "install-windows.ps1") (Join-Path $stage "install-windows.ps1")
Set-Content -Path (Join-Path $stage "version.txt") -Value $Version -Encoding Ascii

$distDir = Join-Path $Root $Dist
New-Item -ItemType Directory -Force -Path $distDir | Out-Null
$zip = Join-Path $distDir "BloodDock-$Version-windows-x64.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $zip
Write-Host "Built $zip"
