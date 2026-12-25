# Windows 11

BloodDock has a native Windows backend (`native/dock_win.c`) using Win32 APIs and the vendored Blood `ui` Windows host (DirectComposition/D3D12/DirectWrite). The Windows port is in preview; the core dock flow has been verified on Windows 11 x64 (build 10.0.26100).

## Requirements

- Windows 11 x64
- [Blood](https://github.com/anomalyco/blood) Windows toolchain (Clang 16+, `lld-link`, MSVC C++ Build Tools with the Desktop C++ workload, and the Windows 10/11 SDK). Blood's own bootstrap needs PowerShell 7; the BloodDock build and install scripts run in PowerShell 7 or Windows PowerShell 5.1.
- Run commands in the repository root

If Blood is not installed yet, follow the Windows bootstrap instructions in the Blood repository (`docs/windows-bootstrap.md`), then verify:

```powershell
blood --version
```

## Build and run from source

```powershell
blood check blooddock.main
blood test dock_model_tests.blood
blood build blooddock.main -o BloodDock.exe --release
.\BloodDock.exe
```

Or build the portable package:

```powershell
powershell -ExecutionPolicy Bypass -File .\packaging\build-windows.ps1
```

This produces `dist\BloodDock-1.3.3-windows-x64.zip`. Extract it and run:

```powershell
powershell -ExecutionPolicy Bypass -File .\install-windows.ps1
```

The installer copies the app to `%LOCALAPPDATA%\Programs\BloodDock`, creates a Start Menu shortcut, and registers a **BloodDock** uninstall entry under Settings → Apps. Use `powershell -ExecutionPolicy Bypass -File .\install-windows.ps1 -Uninstall` (or that Settings → Apps entry) to remove the app, its shortcuts (including Startup), registry entry, and install folder.

## Platform behavior

- **Config:** `%APPDATA%\blooddock\settings.conf` and `apps.conf`
- **Icons cache:** `%APPDATA%\blooddock\icons\icon-*.png` (older unprefixed cache files are ignored and regenerate on first launch)
- **Start at login:** creates or removes `BloodDock.lnk` under `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup` through `IShellLinkW`; a legacy `BloodDock.cmd` entry is removed when toggled.
- **Apps:** discovers Start Menu `.lnk` shortcuts, builtin File Explorer/browser/terminal/Notepad entries, and UWP/Microsoft Store apps from `AppsFolder` (`shell:AppsFolder` launch with per-item shell icons). Start Menu icons are extracted from the shortcut itself (honoring custom icon locations), builtins resolve packaged icons where needed, and UWP apps use `AppsFolder` shell icons; all are cached as PNG under `%APPDATA%\blooddock\icons`. Running-only windows resolve their icon from the actual process executable or hosted UWP package AUMID, so unknown/portable programs still get the correct icon instead of a monogram. Shortcuts keep executable, display-name, and argument aliases so pinned/running matches work even when the launcher exe differs from the app exe (for example Squirrel/Electron launchers).
- **Windows:** `BloodDock.exe` links as a GUI-subsystem executable, so launching or double-clicking it starts the dock directly with no console/terminal window. Floating dock and preview panels opt out of the DWM system backdrop, so the area outside the rounded dock stays transparent instead of showing a dark rectangular fill. DirectComposition panels render through the premultiplied-alpha swapchain without a 1-bit GDI `SetWindowRgn` clip, giving a smooth anti-aliased rounded border; rounded corners still pass clicks through (`HTTRANSPARENT`), and only non-DirectComposition fallback surfaces use the rounded window region. The dock is a topmost tool window; placement, auto-hide, intelligent auto-hide, magnification, animations, themes/styles, hover window previews, and Preferences work the same way as Linux. Drag a pinned icon to reorder pinned apps, or use the Up/Down buttons in Preferences -> Pinned Applications. Left, middle, and right mouse buttons are forwarded by the Windows UI host; right-click opens the action strip and middle-click opens a new instance.
- **Workspace filtering:** when **Show only the current workspace's running apps** is enabled, Windows filters running apps and overlap checks with `IVirtualDesktopManager` to the current virtual desktop.
- **Updates and errors:** the Windows updater checks GitHub Releases, downloads the portable ZIP and `SHA256SUMS` through hidden PowerShell helpers, verifies SHA-256, extracts, replaces the install after the dock exits, and relaunches. Fatal startup errors are written to `%APPDATA%\blooddock\blooddock.log` and shown in a native dialog; already-running launches are logged without a popup.
- **Installer:** the portable ZIP creates a Start Menu shortcut and an uninstall entry under Settings -> Apps; uninstall removes the shortcut, Startup shortcut, registry entry, and `%LOCALAPPDATA%\Programs\BloodDock`.
- **Hover previews:** resting the pointer on a running or open app for 350 ms shows a click-through, non-activating preview card with the app name, window title, and a smooth ~30 fps 296×166 thumbnail captured best-effort through `PrintWindow` (screen-DC fallback). Closed pinned apps show no preview card. Minimized/hidden windows and protected/DRM windows may show a placeholder or blank thumbnail.

## Limitations

- Mixed-DPI multi-monitor overlap and preview/settings placement normalize to the dock monitor scale; single-monitor scaling is the primary tested path.
- Hover window previews are best-effort: minimized/hidden windows, protected/DRM surfaces, and some UWP apps may show a placeholder instead of a live thumbnail. Apps with several windows preview the active window (or first open window); there is no multi-window picker yet.
- UWP running indicators/previews are matched by normalized window title; apps whose window title differs substantially from their Start-menu name may not highlight the pinned row, although their running-only icon is still resolved through the hosted package AUMID.
- The portable ZIP is unsigned; Windows SmartScreen may warn. Code signing / MSI packaging requires a signing certificate and is not included yet.
- Native Linux verification runs on the Linux build host or GitHub Actions with Xvfb/xfwm4/lavapipe; see `docs/development.md`.

## Verification checklist

When testing on Windows 11, check:

1. `blood check blooddock.main`, `blood test dock_model_tests.blood`, and `blood lint`.
2. `blood build blooddock.main -o BloodDock.exe --release` succeeds.
3. Launching `BloodDock.exe` (including double-click) starts the dock with no console window; the dock appears centered on the bottom edge with four default pinned icons and transparent rounded corners.
4. Hover zoom, theme/style, Preferences, and animations work.
5. Resting the pointer on a running/open icon shows a click-through preview card with a live thumbnail, app name, and window title; it hides on hover-out, and hovering a closed pinned icon shows no preview card.
6. Clicking, middle-clicking, minimizing, drag-reordering pinned icons, and right-click actions work.
7. Auto-hide and intelligent auto-hide work on all four edges.
8. Start-at-login toggle creates/removes `BloodDock.lnk` in Startup without leaving `BloodDock.cmd`.
9. **Check for updates** reaches GitHub and **Install update** downloads, verifies, replaces, and restarts from a matching release ZIP.
10. With workspace-only filtering enabled, switch virtual desktops: running-only apps and indicators follow the current desktop, while pinned apps stay visible.
11. Run `install-windows.ps1` from the extracted ZIP: Start Menu shortcut, `%LOCALAPPDATA%\Programs\BloodDock`, and the **BloodDock** entry in Settings → Apps appear; `install-windows.ps1 -Uninstall` removes them along with Startup entries.
12. Run `powershell -ExecutionPolicy Bypass -File .\tests\windows_smoke.ps1 -Binary .\.windows-build\BloodDock.exe` and confirm `WINDOWS_SMOKE_OK` with `mode=dcomp region=0,0,0` (or fallback `mode=region region=3,0,1`) and duplicate-launch logging.

Share the exact PowerShell output and any error messages when reporting issues so the Windows path can be iterated quickly.
