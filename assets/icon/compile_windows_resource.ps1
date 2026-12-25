# Compile the BloodDock icon resource consumed by package.blood's Windows link.
# Usage: powershell -ExecutionPolicy Bypass -File .\assets\icon\compile_windows_resource.ps1
param(
    [string]$Out = (Join-Path $PSScriptRoot "..\..\native\blooddock_icon.lib")
)

$ErrorActionPreference = "Stop"
$rcExe = $null
$cmd = Get-Command llvm-rc -ErrorAction SilentlyContinue
if ($cmd) { $rcExe = $cmd.Source }
if (-not $rcExe -and $env:BLOOD_CC) {
    $cand = Join-Path (Split-Path -Parent $env:BLOOD_CC) "llvm-rc.exe"
    if (Test-Path -LiteralPath $cand) { $rcExe = $cand }
}
if (-not $rcExe) {
    foreach ($cand in @(
        (Join-Path $env:LOCALAPPDATA "Programs\LLVM\bin\llvm-rc.exe"),
        "C:\Program Files\LLVM\bin\llvm-rc.exe"
    )) {
        if (Test-Path -LiteralPath $cand) { $rcExe = $cand; break }
    }
}
if (-not $rcExe) {
    throw "llvm-rc.exe not found. Add LLVM's bin folder to PATH or set BLOOD_CC beside it."
}

$outPath = [System.IO.Path]::GetFullPath($Out)
Push-Location $PSScriptRoot
try {
    & $rcExe /fo $outPath blooddock_icon.rc
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
} finally {
    Pop-Location
}
Write-Host "Compiled $outPath"
