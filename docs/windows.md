# Windows 11

BloodDock has a native Windows backend (`native/dock_win.c`) using Win32 APIs and the vendored Blood `ui` Windows host (DirectComposition/D3D12/DirectWrite). The Windows port is in preview; the core dock flow has been verified on Windows 11 x64 (build 10.0.26100).

## Requirements

- Windows 11 x64
- [Blood](https://github.com/anomalyco/blood) 0.0.25 or newer Windows toolchain (Clang 16+, `lld-link`, MSVC C++ Build Tools with the Desktop C++ workload, and the Windows 10/11 SDK). Blood's own bootstrap needs PowerShell 7; the BloodDock build and install scripts run in PowerShell 7 or Windows PowerShell 5.1.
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

This produces `dist\BloodDock-1.7.0-windows-x64.zip`. Extract it and run:

```powershell
powershell -ExecutionPolicy Bypass -File .\install-windows.ps1
```

The installer copies the app to `%LOCALAPPDATA%\Programs\BloodDock`, creates a Start Menu shortcut, and registers a **BloodDock** uninstall entry under Settings → Apps. Use `powershell -ExecutionPolicy Bypass -File .\install-windows.ps1 -Uninstall` (or that Settings → Apps entry) to remove the app, its shortcuts (including Startup), registry entry, and install folder.

## Platform behavior

- **Config:** `%APPDATA%\blooddock\settings.conf` and `apps.conf`
- **Icons cache:** `%APPDATA%\blooddock\icons\icon-*.png` (older unprefixed cache files are ignored and regenerate on first launch)
- **Application icon:** `BloodDock.exe` embeds the BloodDock brand icon (16-256 px ICO: BMP/DIB sizes 16-128 plus a PNG-compressed 256 px entry) as a Win32 icon resource. The Windows UI host registers its window class with the icon and applies it to each window via `WM_SETICON`, so Task Manager's Processes list, Explorer, Start Menu and uninstall shortcuts (`IconLocation`/`DisplayIcon` point at `BloodDock.exe,0`) show the BloodDock logo instead of the generic executable icon. The dock and preview floating panels have no titlebar or taskbar button but still receive the icon as their class/window icon; the Preferences window shows it in its titlebar and taskbar button.
- **Start at login:** creates or removes `BloodDock.lnk` under `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup` through `IShellLinkW`; a legacy `BloodDock.cmd` entry is removed when toggled.
- **Apps:** discovers Start Menu `.lnk` shortcuts, builtin File Explorer/browser/terminal/Notepad entries, and UWP/Microsoft Store apps from `AppsFolder` (`shell:AppsFolder` launch with per-item shell icons). Start Menu icons are extracted from the shortcut itself (honoring custom icon locations), builtins resolve packaged icons where needed, and UWP apps use `AppsFolder` shell icons; all are cached as PNG under `%APPDATA%\blooddock\icons`. Running-only windows resolve their icon from the actual process executable or hosted UWP package AUMID, so unknown/portable programs still get the correct icon instead of a monogram. Shortcuts keep executable, display-name, and argument aliases so pinned/running matches work even when the launcher exe differs from the app exe (for example Squirrel/Electron launchers).
- **Windows:** `BloodDock.exe` links as a GUI-subsystem executable, so launching or double-clicking it starts the dock directly with no console/terminal window. Floating panels are created off-screen and placed explicitly by BloodDock, so the dock does not flash at the top-left corner before its first placement. Floating dock and preview panels opt out of the DWM system backdrop, so the area outside the rounded dock stays transparent instead of showing a dark rectangular fill. DirectComposition panels render through the premultiplied-alpha swapchain without a 1-bit GDI `SetWindowRgn` clip, giving a smooth anti-aliased rounded border; rounded corners still pass clicks through (`HTTRANSPARENT`), and only non-DirectComposition fallback surfaces use the rounded window region. The dock is a topmost tool window; placement, auto-hide, intelligent auto-hide, magnification, animations, app open/close fade-spring transitions, real Glass plus Solid/Outline/Neon styles with accent overrides and dock opacity, six indicator shapes (Dots/Pills/Bars/Rings/Squares/Diamond), Accent or per-app App-icon indicator color, the optional pinned/running separator, hover window previews with centered headers, attention badges, Pinned Applications search, and the sidebar Preferences with live dock preview (real app icons and running/active indicators, scaled by icon size/magnification/spacing) work the same way as Linux. The active preview card keeps the dock visible under auto-hide and smart-hide while the pointer crosses the gap or rests on the card. Intelligent auto-hide refreshes overlap state on the 60 ms watch tick; `SetWinEventHook` move/resize/show/hide/minimize/cloak/foreground/desktop notifications invalidate the cached overlap check, with the 1 s running-app poll as a fallback. Drag a pinned icon to reorder pinned apps, or use the Up/Down buttons in Preferences -> Pinned Applications. Left, middle, and right mouse buttons are forwarded by the Windows UI host; right-click opens the action strip and middle-click opens a new instance.
- **Workspace filtering:** when **Show only the current workspace's running apps** is enabled, Windows filters running apps and overlap checks with `IVirtualDesktopManager` to the current virtual desktop.
- **Updates and errors:** the updater lives in **Preferences → About**, which also shows BloodDock version, platform/backend, toolkit, license, repository details, and a **What's New** card for newer releases. The Windows helper checks GitHub Releases, streams the portable ZIP with progress through `HttpWebRequest`, verifies `SHA256SUMS`, extracts the new ZIP, and writes `ready` plus `update-install.rc=0`; the Updates card animates **Downloading → Verifying → Installing**, turns green at **Installed and verified**, and shows **Relaunch BloodDock** instead of restarting automatically. The helper waits for the app to exit, then replaces the install folder contents and starts the new `BloodDock.exe`. Fatal startup errors are written to `%APPDATA%\blooddock\blooddock.log` and shown in a native dialog; already-running launches are logged without a popup.
- **Installer:** the portable ZIP creates a Start Menu shortcut and an uninstall entry under Settings -> Apps, and copies the LICENSE plus `BLOODHEROUI-LICENSE.txt` / `BLOODHEROUI-NOTICE.txt` attribution files beside the app; uninstall removes the shortcut, Startup shortcut, registry entry, and `%LOCALAPPDATA%\Programs\BloodDock`.
- **Hover previews:** resting the pointer on a running or open app for the configured preview delay (350 ms default, adjustable 0-1200 ms or disabled in Preferences -> Previews) shows an interactive, non-activating preview card with the centered app name and window count and every open window of that app as live thumbnail tiles captured best-effort through `PrintWindow` (screen-DC fallback). The grid grows columns/rows so all windows are visible at once without arrows; one tile refreshes per 50 ms tick (~20 fps, rotating for multi-window apps) at the displayed tile resolution. Clicking a tile focuses or restores that window and fades the card away; clicking anywhere outside the card dismisses it; moving away fades it out after a short hover bridge/grace. With classic auto-hide or intelligent auto-hide enabled, the dock stays visible while the preview card is open or hovered so the pointer can move from the icon onto the card and click a tile. Closed pinned apps show no preview card. A synchronous poll-time preview cache primes up to two visible normal windows once per running-app poll (foreground window first, then one uncached window, skipping hung windows with `IsHungAppWindow` and bounding responsiveness to four 25 ms `SendMessageTimeoutW` checks; skipped while a preview card is open), and a dock-triggered minimize captures a frame before minimizing; minimized/hidden windows serve their cached last frame with a **Minimized** badge instead of an empty placeholder, and clicking the tile restores/focuses the window. Protected/DRM windows or unresponsive windows without a cached frame may still show a placeholder or blank thumbnail.
- **Attention indicators:** BloodDock registers a shell hook and tracks `HSHELL_FLASH` (for example from `FlashWindowEx`). An app with a flashing window shows a pulsing amber badge on its dock tile until the app is focused or its window closes. Clicking the tile marks the app active and clears the badge.
- **Preferences:** the BloodHeroUI sidebar layout has Appearance, Behavior, Previews, Placements, Pinned Applications, and About sections on the dark BloodRed theme, with a themed draggable scrollbar on overflowing content, a live dock preview in Appearance/Placements, accent color/opacity/indicator style and color/click effect/separator/auto-adjust controls, preview toggle/delay and minimized-preview notes, running-app visibility/workspace/startup controls, Pinned Applications search with pinned/available count chips, and About update progress, Relaunch, and What's New.
- **Pinned Applications search:** the Preferences Pinned Applications tab has a HeroUI search field that filters both pinned and available apps by display name or id, with a built-in clear action (or Escape) when a query is active; unmatched searches show empty states and the section header shows pinned and available count chips.
- **Click effects:** the five selectable styles (Ripple, Glow, Spring, Tactile, Off) are rendered in shared `main.blood` canvas/layout code, so both Windows and Linux get the same press compression, glow/ring, and release motion; the click-animation timer only runs while an effect is active.

## Limitations

- Mixed-DPI multi-monitor overlap and preview/settings placement normalize to the dock monitor scale; single-monitor scaling is the primary tested path.
- Hover window previews are best-effort: minimized/hidden windows use their latest captured frame from the poll-time preview cache (a window minimized before any frame was captured, a protected/DRM surface, or an unresponsive window may show a placeholder or blank thumbnail). All open windows of an app are shown as a tile grid; very large window counts shrink tile sizes after five columns, and preview capture geometry is tested live with multi-window apps plus unit-tested layout/hit-grid cases up to 16+ windows.
- Linux attention detection (`_NET_WM_STATE_DEMANDS_ATTENTION` / `XUrgencyHint`) and the preview click-away/hover behavior are covered by the shared model tests and Linux live smoke (including right-edge auto-hide preview clicks using `libXtst`), while the attention-badge live check was performed on Windows 11 only.
- UWP running indicators/previews are matched by normalized window title; apps whose window title differs substantially from their Start-menu name may not highlight the pinned row, although their running-only icon is still resolved through the hosted package AUMID.
- The portable ZIP is unsigned; Windows SmartScreen may warn. Code signing / MSI packaging requires a signing certificate and is not included yet.
- Native Linux verification runs on the Linux build host or GitHub Actions with Xvfb/xfwm4/lavapipe; see `docs/development.md`.

## Verification checklist

When testing on Windows 11, check:

1. `blood check blooddock.main`, `blood test dock_model_tests.blood`, and `blood lint`.
2. `blood build blooddock.main -o BloodDock.exe --release` succeeds.
3. Launching `BloodDock.exe` (including double-click) starts the dock with no console window; it does not flash at the top-left corner, and the dock appears centered on the bottom edge with four default pinned icons and transparent rounded corners. Task Manager -> Processes and Explorer show the BloodDock brand icon rather than the generic executable icon, and the dock/Preferences windows use the same large/small icons.
4. Hover zoom, theme/style (Glass/Solid/Outline/Neon), accent color, dock opacity, indicators (Dots/Pills/Bars/Rings/Squares/Diamond, Accent or App-icon color), click effect (Ripple/Glow/Spring/Tactile/Off), separator toggle, BloodHeroUI Preferences with live dock preview, the themed scrollbar (wheel, thumb drag, track click, and reset on tab/search/remove), Previews tab toggle/delay, Pinned Applications search with built-in clear and counts, and About tab (app/platform/license info, Updates card with progress/Relaunch/What's New), and animations work; opening/closing an app fades and springs its tile; turning off Show unpinned running apps leaves only pinned icons.
5. Resting the pointer on a running/open icon shows a preview card with every open window as live tiles; clicking a tile focuses that window, clicking anywhere outside the card dismisses it, moving away fades it out, and hovering a closed pinned icon shows no preview card. Minimize a window, hover its icon: the tile shows the last captured frame with a **Minimized** badge; click it to restore/focus the window. With auto-hide (or smart-hide) enabled on a right-edge dock, move from the dock icon onto the preview card: both stay visible, and clicking a tile focuses the window.
6. A flashing window (for example `FlashWindowEx`) shows a pulsing amber badge on its icon until clicked/focused.
7. Clicking, middle-clicking, minimizing, drag-reordering pinned icons, and right-click actions work.
8. Auto-hide and intelligent auto-hide work on all four edges.
9. Start-at-login toggle creates/removes `BloodDock.lnk` in Startup without leaving `BloodDock.cmd`.
10. In **Preferences → About**, **Check for updates** reaches GitHub, shows the Latest release row, and reveals What's New (user-facing new/fixed/improved items only). **Install update** shows live progress in the order **Downloading → Verifying → Installing**, then turns green at **Installed and verified** with **Relaunch BloodDock**. Clicking Relaunch exits BloodDock, lets the helper replace the install files, and starts the new `BloodDock.exe`; verify the scrollbar works in Settings as well.
11. With workspace-only filtering enabled, switch virtual desktops: running-only apps and indicators follow the current desktop, while pinned apps stay visible.
12. Run `install-windows.ps1` from the extracted ZIP: Start Menu shortcut, `%LOCALAPPDATA%\Programs\BloodDock`, and the **BloodDock** entry in Settings → Apps appear; `install-windows.ps1 -Uninstall` removes them along with Startup entries.
13. Run `powershell -ExecutionPolicy Bypass -File .\tests\windows_smoke.ps1 -Binary .\.windows-build\BloodDock.exe` and confirm `WINDOWS_SMOKE_OK` with `mode=dcomp region=0,0,0` (or fallback `mode=region region=3,0,1`), duplicate-launch logging, `icons=1` (embedded exe icon + window class icons), `autohide=<hide>ms/<show>ms`, and `preview=auto-hide+minimized`, and `unpinned=excluded+included` (right-edge auto-hide preview cache thumbnail, hover bridge, tile click restore/focus, compact `show_unpinned=false` dock, and `show_unpinned=true` adding the minimized File Explorer probe).

Share the exact PowerShell output and any error messages when reporting issues so the Windows path can be iterated quickly.
