# Headless Windows smoke test for a built BloodDock.exe.
# Usage: powershell -ExecutionPolicy Bypass -File .\tests\windows_smoke.ps1 [-Binary path]
param(
    [string]$Binary = "",
    [int]$TimeoutSeconds = 60
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not $Binary) {
    $Binary = Join-Path $root ".windows-build\BloodDock.exe"
} elseif (-not [System.IO.Path]::IsPathRooted($Binary)) {
    $Binary = Join-Path (Get-Location) $Binary
}
if (-not (Test-Path -LiteralPath $Binary)) {
    Write-Error "BloodDock binary not found: $Binary"
    exit 2
}
$Binary = (Resolve-Path -LiteralPath $Binary).Path
$binaryDir = Split-Path -Parent $Binary

Add-Type @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class WinSmoke {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc p, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern int GetWindowRgn(IntPtr h, IntPtr r);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr GetProp(IntPtr h, string name);
    [DllImport("gdi32.dll")] public static extern IntPtr CreateRectRgn(int l, int t, int r, int b);
    [DllImport("gdi32.dll")] public static extern bool DeleteObject(IntPtr o);
    [DllImport("gdi32.dll")] public static extern bool PtInRegion(IntPtr r, int x, int y);
    public struct RECT { public int L, T, R, B; }
    public static long Find(uint pid, string title) {
        long found = 0;
        EnumWindows((h, l) => {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p == pid && IsWindowVisible(h)) {
                var sb = new StringBuilder(128);
                GetWindowText(h, sb, 128);
                if (sb.ToString() == title) { found = h.ToInt64(); return false; }
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }
    public static int[] Rect(long h) {
        RECT r;
        GetWindowRect(new IntPtr(h), out r);
        return new int[] { r.L, r.T, r.R - r.L, r.B - r.T };
    }
    public static string Shape(long h) {
        IntPtr rgn = CreateRectRgn(0, 0, 0, 0);
        int kind = GetWindowRgn(new IntPtr(h), rgn);
        int[] rect = Rect(h);
        bool corner = PtInRegion(rgn, 1, 1);
        bool center = PtInRegion(rgn, rect[2] / 2, rect[3] / 2);
        DeleteObject(rgn);
        return kind + "," + (corner ? 1 : 0) + "," + (center ? 1 : 0);
    }
    public static bool DComp(long h) {
        return GetProp(new IntPtr(h), "BloodUiDComp") != IntPtr.Zero;
    }
    public static int RoundRadius(long h) {
        return (int)GetProp(new IntPtr(h), "BloodUiRoundRadius").ToInt64();
    }
}
"@

$smokeRoot = Join-Path $env:TEMP ("blooddock-win-smoke-" + [Guid]::NewGuid().ToString("N"))
$appData = Join-Path $smokeRoot "appdata"
$configDir = Join-Path $appData "blooddock"
New-Item -ItemType Directory -Force -Path $configDir | Out-Null
$oldAppData = $env:APPDATA
$proc = $null
try {
    Set-Content -LiteralPath (Join-Path $configDir "settings.conf") -Encoding Ascii -Value @"
icon_size=48
zoom_pct=0
spacing=4
radius=28
edge_margin=4
position=0
align=1
theme_id=2
style_id=3
show_indicators=true
minimize_on_click=true
auto_hide=false
smart_hide=false
anim_style=3
anim_ms=0
hide_delay_ms=0
edge_trigger=3
workspace_only=false
dock_size=0
auto_adjust=false
update_auto_check=false
"@
    Set-Content -LiteralPath (Join-Path $configDir "apps.conf") -Encoding Ascii -Value "notepad`n"

    $env:APPDATA = $appData
    $proc = Start-Process -FilePath $Binary -WorkingDirectory $binaryDir -PassThru
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    $handle = 0
    $rect = $null
    while ((Get-Date) -lt $deadline) {
        if ($proc.HasExited) {
            throw "BloodDock exited early with code $($proc.ExitCode)"
        }
        $handle = [WinSmoke]::Find([uint32]$proc.Id, "BloodDock")
        if ($handle -ne 0) {
            $rect = [WinSmoke]::Rect($handle)
            if ($rect[0] -ge 0 -and $rect[1] -ge 0 -and $rect[2] -gt 0 -and $rect[3] -gt 0) { break }
        }
        Start-Sleep -Milliseconds 250
    }
    if ($handle -eq 0) { throw "BloodDock window did not appear" }
    if (-not $rect -or $rect[0] -lt 0 -or $rect[1] -lt 0 -or $rect[2] -lt 120 -or $rect[3] -lt 30) {
        throw "BloodDock window not placed on-screen / geometry unexpected: $($rect -join ',')"
    }

    $shape = ""
    $mode = ""
    $shapeDeadline = (Get-Date).AddSeconds(10)
    do {
        $shape = [WinSmoke]::Shape($handle)
        if ([WinSmoke]::DComp($handle) -and $shape -eq '0,0,0' -and [WinSmoke]::RoundRadius($handle) -gt 0) {
            $mode = "dcomp"
            break
        }
        if (-not [WinSmoke]::DComp($handle) -and $shape -match '^[23],0,1$') {
            $mode = "region"
            break
        }
        Start-Sleep -Milliseconds 200
    } while ((Get-Date) -lt $shapeDeadline)
    if (-not $mode) {
        throw "Expected DirectComposition alpha path (region 0,0,0 + round radius) or rounded region 3,0,1, got $shape"
    }

    $dup = Start-Process -FilePath $Binary -WorkingDirectory $binaryDir -PassThru
    if (-not $dup.WaitForExit(8000)) {
        try { Stop-Process -Id $dup.Id -Force -ErrorAction SilentlyContinue } catch {}
        throw "Second BloodDock instance did not exit"
    }
    if ($dup.ExitCode -ne 0) { throw "Second BloodDock instance exited with $($dup.ExitCode)" }
    $logPath = Join-Path $configDir "blooddock.log"
    $log = if (Test-Path -LiteralPath $logPath) { Get-Content -LiteralPath $logPath -Raw } else { "" }
    if ($log -notmatch 'BloodDock is already running\.') {
        throw "Second launch did not log already-running notice"
    }

    Write-Host "WINDOWS_SMOKE_OK dock=$($rect[0]),$($rect[1]),$($rect[2])x$($rect[3]) mode=$mode region=$shape duplicate=logged"
} catch {
    Write-Error "WINDOWS_SMOKE_FAIL: $($_.Exception.Message)"
    exit 1
} finally {
    if ($proc -and -not $proc.HasExited) {
        try { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue } catch {}
        try { [void]$proc.WaitForExit(3000) } catch {}
    }
    $env:APPDATA = $oldAppData
    Start-Sleep -Milliseconds 200
    for ($i = 0; $i -lt 5; $i++) {
        if (-not (Test-Path -LiteralPath $smokeRoot)) { break }
        try { Remove-Item -LiteralPath $smokeRoot -Recurse -Force -ErrorAction Stop } catch { Start-Sleep -Milliseconds 300 }
    }
}
