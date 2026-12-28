# Install or uninstall BloodDock for the current user from an extracted Windows ZIP.
# Usage (from the extracted folder):
#   powershell -ExecutionPolicy Bypass -File .\install-windows.ps1
# Uninstall:
#   powershell -ExecutionPolicy Bypass -File .\install-windows.ps1 -Uninstall
param(
    [string]$Source = $PSScriptRoot,
    [switch]$Uninstall
)

$ErrorActionPreference = "Stop"
$dest = Join-Path $env:LOCALAPPDATA "Programs\BloodDock"
$startMenu = Join-Path $env:APPDATA "Microsoft\Windows\Start Menu\Programs"
$startup = Join-Path $startMenu "Startup"
$shortcut = Join-Path $startMenu "BloodDock.lnk"
$startupShortcut = Join-Path $startup "BloodDock.lnk"
$startupLegacy = Join-Path $startup "BloodDock.cmd"
$uninstallKey = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\BloodDock"

if ($Uninstall) {
    Get-Process BloodDock -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 300
    foreach ($f in @($shortcut, $startupShortcut, $startupLegacy)) {
        if (Test-Path $f) { Remove-Item -Force $f -ErrorAction SilentlyContinue }
    }
    if (Test-Path $uninstallKey) { Remove-Item $uninstallKey -Recurse -Force -ErrorAction SilentlyContinue }
    if (Test-Path $dest) {
        Set-Location $env:TEMP
        Remove-Item -Recurse -Force $dest -ErrorAction SilentlyContinue
    }
    Write-Host "Uninstalled BloodDock from $dest"
    exit 0
}

$exe = Join-Path $Source "BloodDock.exe"
if (-not (Test-Path $exe)) {
    $found = Get-ChildItem -LiteralPath $Source -Recurse -Filter "BloodDock.exe" -File -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($found) { $exe = $found.FullName }
}
if (-not (Test-Path $exe)) {
    Write-Error "BloodDock.exe not found under $Source. Extract the release ZIP first."
    exit 1
}
$srcDir = Split-Path -Parent $exe
$version = "unknown"
foreach ($candidate in @((Join-Path $srcDir "version.txt"), (Join-Path $Source "version.txt"))) {
    if (Test-Path $candidate) {
        $v = (Get-Content -LiteralPath $candidate -Raw).Trim()
        if ($v) { $version = $v; break }
    }
}

Get-Process BloodDock -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 300
New-Item -ItemType Directory -Force -Path $dest | Out-Null
Copy-Item $exe (Join-Path $dest "BloodDock.exe") -Force
foreach ($d in @("assets", "docs")) {
    $src = Join-Path $srcDir $d
    if (Test-Path $src) {
        $target = Join-Path $dest $d
        if (Test-Path $target) { Remove-Item -Recurse -Force $target }
        Copy-Item -Recurse $src $target -Force
    }
}
foreach ($f in @("README.md", "CHANGELOG.md", "LICENSE", "BLOODHEROUI-LICENSE.txt", "BLOODHEROUI-NOTICE.txt", "version.txt")) {
    $src = Join-Path $srcDir $f
    if (Test-Path $src) { Copy-Item $src (Join-Path $dest $f) -Force }
}
Copy-Item -LiteralPath $PSCommandPath (Join-Path $dest "install-windows.ps1") -Force

$shell = New-Object -ComObject WScript.Shell
$lnk = $shell.CreateShortcut($shortcut)
$lnk.TargetPath = Join-Path $dest "BloodDock.exe"
$lnk.WorkingDirectory = $dest
$lnk.Description = "BloodDock application dock"
$lnk.IconLocation = (Join-Path $dest "BloodDock.exe") + ",0"
$lnk.Save()

New-Item -Path $uninstallKey -Force | Out-Null
Set-ItemProperty -Path $uninstallKey -Name DisplayName -Value "BloodDock"
Set-ItemProperty -Path $uninstallKey -Name DisplayVersion -Value $version
Set-ItemProperty -Path $uninstallKey -Name Publisher -Value "disc0nct"
Set-ItemProperty -Path $uninstallKey -Name InstallLocation -Value $dest
Set-ItemProperty -Path $uninstallKey -Name DisplayIcon -Value ((Join-Path $dest "BloodDock.exe") + ",0")
Set-ItemProperty -Path $uninstallKey -Name UninstallString -Value ("powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"" + (Join-Path $dest "install-windows.ps1") + "`" -Uninstall")
Set-ItemProperty -Path $uninstallKey -Name NoModify -Value 1 -Type DWord
Set-ItemProperty -Path $uninstallKey -Name NoRepair -Value 1 -Type DWord

Write-Host "Installed BloodDock $version to $dest"
Write-Host "Launch from the Start menu, or run: $dest\BloodDock.exe"
