# Install BloodDock from an extracted Windows ZIP into the current user's profile.
# Usage (from the extracted folder):
#   powershell -ExecutionPolicy Bypass -File .\install-windows.ps1
param(
    [string]$Source = $PSScriptRoot,
    [switch]$Uninstall
)

$ErrorActionPreference = "Stop"
$dest = Join-Path $env:LOCALAPPDATA "Programs\BloodDock"
$startMenu = Join-Path $env:APPDATA "Microsoft\Windows\Start Menu\Programs"
$shortcut = Join-Path $startMenu "BloodDock.lnk"

if ($Uninstall) {
    if (Test-Path $shortcut) { Remove-Item -Force $shortcut }
    if (Test-Path $dest) { Remove-Item -Recurse -Force $dest }
    Write-Host "Uninstalled BloodDock from $dest"
    exit 0
}

New-Item -ItemType Directory -Force -Path $dest | Out-Null
$exe = Join-Path $Source "BloodDock.exe"
if (-not (Test-Path $exe)) {
    $exe = Join-Path $Source "BloodDock-1.2.1-windows-x64\BloodDock.exe"
}
if (-not (Test-Path $exe)) {
    Write-Error "BloodDock.exe not found beside this script. Extract the release ZIP first."
    exit 1
}
$srcDir = Split-Path -Parent $exe
Copy-Item $exe (Join-Path $dest "BloodDock.exe") -Force
foreach ($d in @("assets", "docs")) {
    $src = Join-Path $srcDir $d
    if (Test-Path $src) {
        $target = Join-Path $dest $d
        if (Test-Path $target) { Remove-Item -Recurse -Force $target }
        Copy-Item -Recurse $src $target -Force
    }
}
foreach ($f in @("README.md", "CHANGELOG.md", "LICENSE")) {
    $src = Join-Path $srcDir $f
    if (Test-Path $src) { Copy-Item $src (Join-Path $dest $f) -Force }
}

$shell = New-Object -ComObject WScript.Shell
$lnk = $shell.CreateShortcut($shortcut)
$lnk.TargetPath = Join-Path $dest "BloodDock.exe"
$lnk.WorkingDirectory = $dest
$lnk.Description = "BloodDock application dock"
$lnk.Save()

Write-Host "Installed BloodDock to $dest"
Write-Host "Launch from the Start menu, or run: $dest\BloodDock.exe"
