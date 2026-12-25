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
using System.Collections.Generic;
using System.Threading;
public static class WinSmoke {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc p, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern int GetWindowRgn(IntPtr h, IntPtr r);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr GetProp(IntPtr h, string name);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h, int x, int y, int w, int ht, bool repaint);
    [DllImport("user32.dll")] public static extern bool DestroyWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int idx);
    [DllImport("shell32.dll", CharSet=CharSet.Unicode)] public static extern uint ExtractIconEx(string file, int index, IntPtr large, IntPtr small, uint count);
    [DllImport("user32.dll", EntryPoint="GetClassLongPtrW")] public static extern IntPtr GetClassLongPtr(IntPtr h, int idx);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr CreateWindowEx(
        uint exStyle, string className, string windowName, uint style,
        int x, int y, int w, int ht, IntPtr parent, IntPtr menu, IntPtr inst, IntPtr param);
    [DllImport("gdi32.dll")] public static extern IntPtr CreateRectRgn(int l, int t, int r, int b);
    [DllImport("gdi32.dll")] public static extern bool DeleteObject(IntPtr o);
    [DllImport("gdi32.dll")] public static extern bool PtInRegion(IntPtr r, int x, int y);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT p);
    public struct POINT { public int X, Y; }
    public static string CursorPos() {
        POINT p; GetCursorPos(out p); return p.X + "," + p.Y;
    }
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, uint dx, uint dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetDC(IntPtr h);
    [DllImport("user32.dll")] public static extern int ReleaseDC(IntPtr h, IntPtr dc);
    [DllImport("gdi32.dll")] public static extern uint GetPixel(IntPtr dc, int x, int y);
    [DllImport("gdi32.dll")] public static extern IntPtr CreateSolidBrush(uint color);
    [DllImport("user32.dll")] public static extern bool FillRect(IntPtr dc, ref RECT r, IntPtr brush);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] public static extern int GetMessage(out MSG msg, IntPtr h, uint min, uint max);
    [DllImport("user32.dll")] public static extern bool TranslateMessage(ref MSG msg);
    [DllImport("user32.dll")] public static extern IntPtr DispatchMessage(ref MSG msg);
    [DllImport("user32.dll")] public static extern void PostQuitMessage(int code);
    [StructLayout(LayoutKind.Sequential)] public struct MSG {
        public IntPtr hwnd; public uint message; public UIntPtr wParam; public IntPtr lParam;
        public uint time; public int ptX; public int ptY;
    }
    public delegate IntPtr WndProc(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct WNDCLASSEX {
        public uint cbSize; public uint style; public WndProc lpfnWndProc;
        public int cbClsExtra; public int cbWndExtra; public IntPtr hInstance;
        public IntPtr hIcon; public IntPtr hCursor; public IntPtr hbrBackground;
        public string lpszMenuName; public string lpszClassName; public IntPtr hIconSm;
    }
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern ushort RegisterClassExW(ref WNDCLASSEX wc);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr CreateWindowExW(
        uint exStyle, string className, string windowName, uint style,
        int x, int y, int w, int ht, IntPtr parent, IntPtr menu, IntPtr inst, IntPtr param);
    [DllImport("user32.dll")] public static extern IntPtr DefWindowProcW(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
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
    public static long FindTitleContains(string part) {
        long found = 0;
        EnumWindows((h, l) => {
            if (IsWindowVisible(h)) {
                var sb = new StringBuilder(256);
                GetWindowText(h, sb, 256);
                if (sb.ToString().IndexOf(part, StringComparison.OrdinalIgnoreCase) >= 0) {
                    found = h.ToInt64();
                    return false;
                }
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
    public static int ScreenHeight() {
        return GetSystemMetrics(1);
    }
    public static int ScreenWidth() {
        return GetSystemMetrics(0);
    }
    public static void MovePointer(int x, int y) {
        SetCursorPos(x, y);
    }
    public static void LeftClick(int x, int y) {
        SetCursorPos(x, y);
        System.Threading.Thread.Sleep(80);
        mouse_event(0x0002u, 0u, 0u, 0u, UIntPtr.Zero);
        System.Threading.Thread.Sleep(40);
        mouse_event(0x0004u, 0u, 0u, 0u, UIntPtr.Zero);
    }
    static IntPtr probeBrush = IntPtr.Zero;
    public static string probeError = "";
    public static IntPtr ProbeWnd(IntPtr h, uint msg, IntPtr wp, IntPtr lp) {
        if (msg == 0x0014u) {
            try {
                RECT rc;
                if (GetClientRect(h, out rc)) FillRect(wp, ref rc, probeBrush);
            } catch (Exception ex) { probeError = ex.Message; }
            return new IntPtr(1);
        }
        if (msg == 0x0002u) {
            PostQuitMessage(0);
            return IntPtr.Zero;
        }
        return DefWindowProcW(h, msg, wp, lp);
    }
    static WndProc probeProc = new WndProc(ProbeWnd);
    static bool probeRegistered = false;
    public static long CreateColorProbe(string cls, string title, int x, int y, int w, int ht) {
        long result = 0;
        var ready = new ManualResetEvent(false);
        var thread = new Thread(() => {
            try {
                if (!probeRegistered) {
                    // COLORREF 0x00BBGGRR: RGB(190, 40, 60) red-ish probe background.
                    probeBrush = CreateSolidBrush(0x003C28BEu);
                    WNDCLASSEX wc = new WNDCLASSEX();
                    wc.cbSize = (uint)Marshal.SizeOf(typeof(WNDCLASSEX));
                    wc.lpfnWndProc = probeProc;
                    wc.hInstance = IntPtr.Zero;
                    wc.hbrBackground = probeBrush;
                    wc.lpszClassName = cls;
                    probeRegistered = RegisterClassExW(ref wc) != 0;
                }
                if (probeRegistered) {
                    IntPtr h = CreateWindowExW(0u, cls, title, 0x00CF0000u | 0x10000000u,
                                               x, y, w, ht, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
                    if (h != IntPtr.Zero) {
                        ShowWindow(h, 5);
                        result = h.ToInt64();
                    }
                }
                ready.Set();
                if (result != 0) {
                    MSG msg;
                    while (GetMessage(out msg, IntPtr.Zero, 0u, 0u) > 0) {
                        TranslateMessage(ref msg);
                        DispatchMessage(ref msg);
                    }
                }
            } catch (Exception ex) {
                probeError = ex.ToString();
                ready.Set();
            }
        });
        thread.SetApartmentState(ApartmentState.STA);
        thread.IsBackground = true;
        thread.Start();
        ready.WaitOne(5000);
        return result;
    }
    public static void CloseColorProbe(long h) {
        if (h != 0) PostMessageW(new IntPtr(h), 0x0010u, IntPtr.Zero, IntPtr.Zero);
    }
    public static int[] PreviewColorStats(long h) {
        int[] r = Rect(h);
        int x0 = r[0] + (int)(r[2] * 0.12);
        int x1 = r[0] + (int)(r[2] * 0.88);
        int y0 = r[1] + (int)(r[3] * 0.25);
        int y1 = r[1] + (int)(r[3] * 0.78);
        IntPtr dc = GetDC(IntPtr.Zero);
        int red = 0, total = 0;
        var distinct = new HashSet<uint>();
        for (int y = y0; y < y1; y += 3) {
            for (int x = x0; x < x1; x += 3) {
                uint c = GetPixel(dc, x, y);
                int rr = (int)(c & 255u);
                int gg = (int)((c >> 8) & 255u);
                int bb = (int)((c >> 16) & 255u);
                if (rr > 120 && rr > gg + 50 && rr > bb + 40) red++;
                total++;
                distinct.Add(c);
            }
        }
        ReleaseDC(IntPtr.Zero, dc);
        return new int[] { red, total, distinct.Count };
    }
    public static int IconCount(string path) {
        return (int)ExtractIconEx(path, -1, IntPtr.Zero, IntPtr.Zero, 0);
    }
    public static bool WindowHasIcons(long h) {
        IntPtr hwnd = new IntPtr(h);
        IntPtr big = GetClassLongPtr(hwnd, -14);
        IntPtr sm = GetClassLongPtr(hwnd, -34);
        IntPtr wmBig = SendMessage(hwnd, 0x007F, new IntPtr(1), IntPtr.Zero);
        IntPtr wmSm = SendMessage(hwnd, 0x007F, IntPtr.Zero, IntPtr.Zero);
        return big != IntPtr.Zero && sm != IntPtr.Zero && wmBig != IntPtr.Zero && wmSm != IntPtr.Zero;
    }
    public static long CreateProbe() {
        IntPtr h = CreateWindowEx(
            0u, "STATIC", "BloodDock AutoHide Probe",
            0x00CF0000u | 0x10000000u,
            20, 20, 320, 200, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
        if (h == IntPtr.Zero) return 0;
        ShowWindow(h, 5);
        return h.ToInt64();
    }
    public static bool MoveWin(long h, int x, int y, int w, int ht) {
        return MoveWindow(new IntPtr(h), x, y, w, ht, true);
    }
    public static long[] MinimizeOthers(uint skipPid) {
        var list = new List<long>();
        uint self = (uint)System.Diagnostics.Process.GetCurrentProcess().Id;
        EnumWindows((h, l) => {
            if (!IsWindowVisible(h) || IsIconic(h)) return true;
            uint p; GetWindowThreadProcessId(h, out p);
            if (p == 0u || p == self || p == skipPid) return true;
            var sb = new StringBuilder(128);
            GetWindowText(h, sb, 128);
            if (sb.Length == 0) return true;
            var cb = new StringBuilder(128);
            GetClassName(h, cb, 128);
            string cls = cb.ToString();
            if (cls == "Progman" || cls == "WorkerW" || cls == "Shell_TrayWnd" || cls == "Shell_SecondaryTrayWnd") return true;
            ShowWindow(h, 6);
            list.Add(h.ToInt64());
            return true;
        }, IntPtr.Zero);
        return list.ToArray();
    }
    public static void RestoreAll(long[] handles) {
        if (handles == null) return;
        foreach (long h in handles) ShowWindow(new IntPtr(h), 9);
    }
}
"@

[WinSmoke]::SetProcessDPIAware() | Out-Null
$smokeRoot = Join-Path $env:TEMP ("blooddock-win-smoke-" + [Guid]::NewGuid().ToString("N"))
$appData = Join-Path $smokeRoot "appdata"
$configDir = Join-Path $appData "blooddock"
New-Item -ItemType Directory -Force -Path $configDir | Out-Null
$oldAppData = $env:APPDATA
$proc = $null
$probe = 0
$colorProbe = 0
$unpinnedWin = 0
$minimized = @()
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
    Set-Content -LiteralPath (Join-Path $configDir "apps.conf") -Encoding Ascii -Value "notepad`nexplorer`n"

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
    $iconCount = [WinSmoke]::IconCount($Binary)
    if ($iconCount -lt 1) { throw "BloodDock.exe has no embedded Win32 icon resource" }
    if (-not [WinSmoke]::WindowHasIcons($handle)) { throw "BloodDock window class/window is missing the embedded application icon" }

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

    # Smart auto-hide: isolate the desktop, then move a probe window onto/away from the dock.
    if (-not $proc.HasExited) {
        Stop-Process -Id $proc.Id -Force
        try { [void]$proc.WaitForExit(3000) } catch {}
    }
    Start-Sleep -Milliseconds 300
    $minimized = [WinSmoke]::MinimizeOthers(0)
    Start-Sleep -Milliseconds 500

    $appData2 = Join-Path $smokeRoot "appdata2"
    $configDir2 = Join-Path $appData2 "blooddock"
    New-Item -ItemType Directory -Force -Path $configDir2 | Out-Null
    Set-Content -LiteralPath (Join-Path $configDir2 "settings.conf") -Encoding Ascii -Value @"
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
smart_hide=true
anim_style=3
anim_ms=0
hide_delay_ms=0
edge_trigger=3
workspace_only=false
dock_size=0
auto_adjust=false
update_auto_check=false
"@
    Set-Content -LiteralPath (Join-Path $configDir2 "apps.conf") -Encoding Ascii -Value "notepad`nexplorer`n"
    $env:APPDATA = $appData2
    $proc = Start-Process -FilePath $Binary -WorkingDirectory $binaryDir -PassThru
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    $handle2 = 0
    $shown = $null
    $screenH = [WinSmoke]::ScreenHeight()
    while ((Get-Date) -lt $deadline) {
        if ($proc.HasExited) { throw "BloodDock exited early during smart auto-hide test with code $($proc.ExitCode)" }
        $handle2 = [WinSmoke]::Find([uint32]$proc.Id, "BloodDock")
        if ($handle2 -ne 0) {
            $r = [WinSmoke]::Rect($handle2)
            if ($r[0] -ge 0 -and $r[1] -ge 0 -and $r[2] -gt 120 -and $r[3] -gt 30 -and $r[1] + $r[3] -le $screenH) {
                $shown = $r
                break
            }
        }
        Start-Sleep -Milliseconds 100
    }
    if (-not $shown) { throw "Smart auto-hide dock did not appear on-screen" }

    $probe = [WinSmoke]::CreateProbe()
    if ($probe -eq 0) { throw "Could not create smart auto-hide probe window" }
    [WinSmoke]::MoveWin($probe, 20, 20, 320, 200) | Out-Null
    # The probe's process may appear as a running-only dock tile after the next poll.
    $lastSig = ""
    $stable = 0
    $settleDeadline = (Get-Date).AddSeconds(5)
    while ((Get-Date) -lt $settleDeadline) {
        Start-Sleep -Milliseconds 200
        $r = [WinSmoke]::Rect($handle2)
        if ($r[1] + $r[3] -gt $screenH) {
            throw "Smart auto-hide dock is hidden on a clear desktop: $($r -join ',')"
        }
        $sig = "$($r[0]),$($r[1]),$($r[2]),$($r[3])"
        if ($sig -eq $lastSig) { $stable++ } else { $lastSig = $sig; $stable = 0 }
        if ($stable -ge 2) { $shown = $r; break }
    }
    if (-not $shown) { throw "Smart auto-hide dock geometry did not settle" }
    $probeX = [Math]::Max(0, $shown[0] - 80)
    $probeY = [Math]::Max(0, $shown[1] - 120)
    $maxHide = 0
    $maxShow = 0
    foreach ($pause in @(0, 350, 700)) {
        if ($pause -gt 0) { Start-Sleep -Milliseconds $pause }
        [WinSmoke]::MoveWin($probe, $probeX, $probeY, 320, 200) | Out-Null
        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        $hideMs = -1
        do {
            Start-Sleep -Milliseconds 5
            $r = [WinSmoke]::Rect($handle2)
            if ($r[1] -gt ($shown[1] + 5)) { $hideMs = $sw.ElapsedMilliseconds; break }
        } while ($sw.ElapsedMilliseconds -lt 1500)
        if ($hideMs -lt 0 -or $hideMs -gt 500) {
            throw "Smart auto-hide did not hide promptly: ${hideMs}ms dock=$(([WinSmoke]::Rect($handle2)) -join ',') shown=$($shown -join ',')"
        }
        if ($hideMs -gt $maxHide) { $maxHide = $hideMs }

        [WinSmoke]::MoveWin($probe, 20, 20, 320, 200) | Out-Null
        $sw.Restart()
        $showMs = -1
        do {
            Start-Sleep -Milliseconds 5
            $r = [WinSmoke]::Rect($handle2)
            if ([Math]::Abs($r[1] - $shown[1]) -le 1) { $showMs = $sw.ElapsedMilliseconds; break }
        } while ($sw.ElapsedMilliseconds -lt 1500)
        if ($showMs -lt 0 -or $showMs -gt 500) {
            throw "Smart auto-hide did not reveal promptly: ${showMs}ms dock=$(([WinSmoke]::Rect($handle2)) -join ',') shown=$($shown -join ',')"
        }
        if ($showMs -gt $maxShow) { $maxShow = $showMs }
    }
    [WinSmoke]::DestroyWindow([IntPtr]$probe) | Out-Null
    $probe = 0

    # Preview auto-hide + minimized preview: pin the PowerShell process via an isolated Start Menu
    # shortcut, show a red probe window, prime its cached thumbnail, minimize it, reveal the dock
    # with auto-hide, hover into the preview, check thumbnail pixels, click the tile to restore.
    if (-not $proc.HasExited) {
        Stop-Process -Id $proc.Id -Force
        try { [void]$proc.WaitForExit(3000) } catch {}
    }
    Start-Sleep -Milliseconds 300
    $appData3 = Join-Path $smokeRoot "appdata3"
    $configDir3 = Join-Path $appData3 "blooddock"
    New-Item -ItemType Directory -Force -Path $configDir3 | Out-Null
    $programsDir = Join-Path $appData3 "Microsoft\Windows\Start Menu\Programs"
    New-Item -ItemType Directory -Force -Path $programsDir | Out-Null
    $selfExe = (Get-Process -Id $PID).Path
    $probeStem = [System.IO.Path]::GetFileNameWithoutExtension($selfExe).ToLowerInvariant()
    $lnkPath = Join-Path $programsDir "BloodDock Preview Probe.lnk"
    $wsh = New-Object -ComObject WScript.Shell
    $sc = $wsh.CreateShortcut($lnkPath)
    $sc.TargetPath = $selfExe
    $sc.Save()
    Set-Content -LiteralPath (Join-Path $configDir3 "settings.conf") -Encoding Ascii -Value @"
icon_size=48
zoom_pct=0
spacing=4
radius=28
edge_margin=4
position=3
align=1
theme_id=2
style_id=3
show_indicators=true
minimize_on_click=true
auto_hide=true
smart_hide=false
anim_style=3
anim_ms=0
hide_delay_ms=0
edge_trigger=3
workspace_only=false
show_unpinned=false
dock_size=0
auto_adjust=false
update_auto_check=false
"@
    Set-Content -LiteralPath (Join-Path $configDir3 "apps.conf") -Encoding Ascii -Value "$probeStem`n"
    $colorProbe = [WinSmoke]::CreateColorProbe("BloodDockPreviewProbe", "BloodDock Preview Probe", 80, 80, 420, 260)
    if ($colorProbe -eq 0) { throw "Could not create preview probe window ($([WinSmoke]::probeError))" }
    # A separate minimized File Explorer window is an unpinned running app used to verify show_unpinned.
    $unpinnedDir = Join-Path $smokeRoot "unpinned-probe"
    New-Item -ItemType Directory -Force -Path $unpinnedDir | Out-Null
    Start-Process explorer.exe -ArgumentList ('"' + $unpinnedDir + '"') | Out-Null
    $deadline = (Get-Date).AddSeconds(6)
    while ((Get-Date) -lt $deadline -and $unpinnedWin -eq 0) {
        $unpinnedWin = [WinSmoke]::FindTitleContains("unpinned-probe")
        if ($unpinnedWin -eq 0) { Start-Sleep -Milliseconds 150 }
    }
    if ($unpinnedWin -eq 0) { throw "Could not open unpinned File Explorer probe window" }
    [WinSmoke]::ShowWindow([IntPtr]$unpinnedWin, 6) | Out-Null
    [WinSmoke]::SetForegroundWindow([IntPtr]$colorProbe) | Out-Null
    $env:APPDATA = $appData3
    $proc = Start-Process -FilePath $Binary -WorkingDirectory $binaryDir -PassThru
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    $handle3 = 0
    while ((Get-Date) -lt $deadline) {
        if ($proc.HasExited) { throw "BloodDock exited early during preview test with code $($proc.ExitCode)" }
        $handle3 = [WinSmoke]::Find([uint32]$proc.Id, "BloodDock")
        if ($handle3 -ne 0) { break }
        Start-Sleep -Milliseconds 100
    }
    if ($handle3 -eq 0) { throw "Auto-hide dock did not open for preview test" }
    $screenW = [WinSmoke]::ScreenWidth()
    $screenH = [WinSmoke]::ScreenHeight()
    Start-Sleep -Milliseconds 250
    [WinSmoke]::MovePointer($screenW - 1, [int]($screenH / 2))
    $shown3 = $null
    $deadline = (Get-Date).AddSeconds(4)
    while ((Get-Date) -lt $deadline) {
        [WinSmoke]::MovePointer($screenW - 1, [int]($screenH / 2))
        $r = [WinSmoke]::Rect($handle3)
        if ($r[0] -ge 0 -and ($r[0] + $r[2]) -le $screenW - 1 -and $r[2] -gt 50 -and $r[3] -gt 50) { $shown3 = $r; break }
        Start-Sleep -Milliseconds 60
    }
    if (-not $shown3) { throw "Right-edge auto-hide dock did not reveal for preview test: $(([WinSmoke]::Rect($handle3)) -join ',')" }
    # Let the poll-time preview cache prime the visible probe before minimizing it, then verify
    # show_unpinned=false keeps the minimized File Explorer window off the one-icon compact dock.
    Start-Sleep -Milliseconds 1400
    $shown3 = [WinSmoke]::Rect($handle3)
    $expectedCompactH = $shown3[2] * 90.0 / 80.0
    if ($shown3[2] -lt 50 -or [Math]::Abs($shown3[3] - $expectedCompactH) -gt 6) {
        throw "show_unpinned=false dock included an unpinned app: compact=$($shown3 -join ',') expectedH~$([Math]::Round($expectedCompactH,1))"
    }
    [WinSmoke]::ShowWindow([IntPtr]$colorProbe, 6) | Out-Null
    Start-Sleep -Milliseconds 300
    if (-not [WinSmoke]::IsIconic([IntPtr]$colorProbe)) { throw "Preview probe did not minimize" }
    $pScale = [double]$shown3[2] / 80.0
    $iconX = [int]($shown3[0] + 45.0 * $pScale)
    $iconY = [int]($shown3[1] + 45.0 * $pScale)
    [WinSmoke]::MovePointer($iconX, $iconY)
    $prev = 0
    $deadline = (Get-Date).AddSeconds(4)
    while ((Get-Date) -lt $deadline) {
        $prev = [WinSmoke]::Find([uint32]$proc.Id, "BloodDock Preview")
        if ($prev -ne 0) { break }
        Start-Sleep -Milliseconds 80
    }
    if ($prev -eq 0) { throw "Preview did not appear for minimized probe" }
    Start-Sleep -Milliseconds 800
    $stats = [WinSmoke]::PreviewColorStats($prev)
    if ($stats[0] -lt 100 -or $stats[2] -lt 12) {
        throw "Minimized preview tile looks like a placeholder (red=$($stats[0]) total=$($stats[1]) distinct=$($stats[2]))"
    }
    $pr = [WinSmoke]::Rect($prev)
    $px = [int]($pr[0] + $pr[2] / 2)
    $py = [int]($pr[1] + $pr[3] * 0.55)
    for ($s = 1; $s -le 6; $s++) {
        [WinSmoke]::MovePointer([int]($iconX + ($px - $iconX) * $s / 6), [int]($iconY + ($py - $iconY) * $s / 6))
        Start-Sleep -Milliseconds 22
    }
    Start-Sleep -Milliseconds 450
    $dr3 = [WinSmoke]::Rect($handle3)
    $prevStill = [WinSmoke]::Find([uint32]$proc.Id, "BloodDock Preview")
    if ($dr3[0] -lt 0 -or ($dr3[0] + $dr3[2]) -gt $screenW - 1) {
        throw "Dock hid while hovering minimized preview: dock=$($dr3 -join ',')"
    }
    if ($prevStill -eq 0) { throw "Preview closed while hovering it with auto-hide active" }
    [WinSmoke]::LeftClick($px, $py)
    Start-Sleep -Milliseconds 800
    if ([WinSmoke]::IsIconic([IntPtr]$colorProbe)) { throw "Clicking minimized preview tile did not restore the window" }
    if ([WinSmoke]::GetForegroundWindow() -ne [IntPtr]$colorProbe) { throw "Clicking minimized preview tile did not focus the restored window" }
    if ([WinSmoke]::Find([uint32]$proc.Id, "BloodDock Preview") -ne 0) { throw "Preview did not close after clicking the tile" }

    # Restart with show_unpinned=true and verify the unpinned File Explorer window is now added.
    Stop-Process -Id $proc.Id -Force
    try { [void]$proc.WaitForExit(3000) } catch {}
    Start-Sleep -Milliseconds 300
    $settings3 = Join-Path $configDir3 "settings.conf"
    $settingsText = (Get-Content -LiteralPath $settings3 -Raw).Replace("show_unpinned=false", "show_unpinned=true")
    Set-Content -LiteralPath $settings3 -Encoding Ascii -Value $settingsText
    $env:APPDATA = $appData3
    $proc = Start-Process -FilePath $Binary -WorkingDirectory $binaryDir -PassThru
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    $handle3full = 0
    while ((Get-Date) -lt $deadline) {
        if ($proc.HasExited) { throw "BloodDock exited early during show_unpinned test with code $($proc.ExitCode)" }
        $handle3full = [WinSmoke]::Find([uint32]$proc.Id, "BloodDock")
        if ($handle3full -ne 0) { break }
        Start-Sleep -Milliseconds 100
    }
    if ($handle3full -eq 0) { throw "Dock did not open for show_unpinned=true test" }
    Start-Sleep -Milliseconds 250
    [WinSmoke]::MovePointer($screenW - 1, [int]($screenH / 2))
    $fullRect = $null
    $deadline = (Get-Date).AddSeconds(5)
    while ((Get-Date) -lt $deadline) {
        [WinSmoke]::MovePointer($screenW - 1, [int]($screenH / 2))
        $r = [WinSmoke]::Rect($handle3full)
        if ($r[0] -ge 0 -and ($r[0] + $r[2]) -le $screenW - 1 -and $r[2] -gt 50 -and $r[3] -gt ($shown3[3] + 20.0 * $pScale)) {
            $fullRect = $r
            break
        }
        Start-Sleep -Milliseconds 80
    }
    if (-not $fullRect) {
        throw "show_unpinned=true did not add the unpinned app: compact=$($shown3 -join ',') full=$(([WinSmoke]::Rect($handle3full)) -join ',')"
    }

    Write-Host "WINDOWS_SMOKE_OK dock=$($rect[0]),$($rect[1]),$($rect[2])x$($rect[3]) mode=$mode region=$shape duplicate=logged autohide=${maxHide}ms/${maxShow}ms icons=$iconCount preview=auto-hide+minimized unpinned=excluded+included"
} catch {
    Write-Error "WINDOWS_SMOKE_FAIL: $($_.Exception.Message)"
    exit 1
} finally {
    if ($probe -ne 0) {
        try { [WinSmoke]::DestroyWindow([IntPtr]$probe) | Out-Null } catch {}
        $probe = 0
    }
    if ($colorProbe -ne 0) {
        try { [WinSmoke]::CloseColorProbe($colorProbe) } catch {}
        $colorProbe = 0
    }
    if ($unpinnedWin -ne 0) {
        try { [WinSmoke]::PostMessageW([IntPtr]$unpinnedWin, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null } catch {}
        $unpinnedWin = 0
    }
    if ($minimized.Count -gt 0) {
        try { [WinSmoke]::RestoreAll($minimized) } catch {}
        $minimized = @()
    }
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
