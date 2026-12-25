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

This produces `dist\BloodDock-1.2.1-windows-x64.zip`. Extract it and run:

```powershell
powershell -ExecutionPolicy Bypass -File .\install-windows.ps1
```

The installer copies the app to `%LOCALAPPDATA%\Programs\BloodDock` and creates a Start Menu shortcut. Use `-Uninstall` to remove them.

## Platform behavior

- **Config:** `%APPDATA%\blooddock\settings.conf` and `apps.conf`
- **Icons cache:** `%APPDATA%\blooddock\icons\*.png`
- **Start at login:** writes `BloodDock.cmd` under
  `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup`
- **Apps:** discovers Start Menu `.lnk` shortcuts and builtin File Explorer, browser, terminal, and Notepad entries. Icons are extracted from 256 px shell icons and cached as PNG under `%APPDATA%\blooddock\icons`. Windows Terminal and Notepad resolve their packaged icons while still launching through their normal aliases.
- **Windows:** `BloodDock.exe` links as a GUI-subsystem executable, so launching or double-clicking it starts the dock directly with no console/terminal window. Floating dock and preview panels opt out of the DWM system backdrop, so the area outside the rounded dock stays transparent instead of showing a dark rectangular fill. The dock is a topmost tool window with a rounded window region; placement, auto-hide, intelligent auto-hide, magnification, animations, themes/styles, hover window previews, and Preferences work the same way as Linux. Left, middle, and right mouse buttons are forwarded by the Windows UI host; right-click opens the action strip and middle-click opens a new instance.
- **Hover previews:** resting the pointer on a running or open app for 350 ms shows a click-through, non-activating preview card with the app name, window title, and a smooth ~30 fps 296×166 thumbnail captured best-effort through `PrintWindow` (screen-DC fallback). Closed pinned apps show no preview card. Minimized/hidden windows and protected/DRM windows may show a placeholder or blank thumbnail.

## Preview limitations

- The in-app updater install/download flow is Linux-only for now; the Windows preview shows an update-unavailable message instead of installing packages.
- Workspace-only running-app filtering is a no-op on Windows.
- UWP/Microsoft Store-only shortcuts that do not resolve to a normal `.exe` target are skipped.
- Multi-monitor mixed-DPI placement uses simple per-window DPI conversion; single-monitor scaling is the primary supported path.
- Hover window previews are best-effort: minimized/hidden windows, protected/DRM surfaces, and some UWP apps may show a placeholder instead of a live thumbnail.
- No signed installer/MSI is produced yet; use the portable ZIP.

## Verification checklist

When testing on Windows 11, check:

1. `blood check blooddock.main` and `blood test dock_model_tests.blood`.
2. `blood build blooddock.main -o BloodDock.exe --release` succeeds.
3. Launching `BloodDock.exe` (including double-click) starts the dock with no console window; the dock appears centered on the bottom edge with four default pinned icons and transparent rounded corners.
4. Hover zoom, theme/style, Preferences, and animations work.
5. Resting the pointer on a running/open icon shows a click-through preview card with a live thumbnail, app name, and window title; it hides on hover-out, and hovering a closed pinned icon shows no preview card.
6. Clicking, middle-clicking, minimizing, and right-click actions work.
7. Auto-hide and intelligent auto-hide work on all four edges.
8. Start-at-login toggle creates/removes `BloodDock.cmd` in Startup.

Share the exact PowerShell output and any error messages when reporting issues so the Windows path can be iterated quickly.
