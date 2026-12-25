<div align="center">
  <img src="assets/icon/blooddock-128.png" width="112" alt="BloodDock logo">
  <h1>BloodDock</h1>
  <p><strong>A slim, fast application dock for Linux desktops and Windows 11 — built in Blood.</strong></p>

  [![Latest release](https://img.shields.io/github/v/release/disc0nct/BloodDock?display_name=tag&sort=semver)](https://github.com/disc0nct/BloodDock/releases)
  [![License](https://img.shields.io/badge/license-MIT-2ea44f.svg)](LICENSE)
  ![Platform](https://img.shields.io/badge/platform-Linux%20X11%20%7C%20Windows%2011-1f6feb)
  ![Built with Blood](https://img.shields.io/badge/built%20with-Blood-crimson)
</div>

![BloodDock promo video](https://github.com/user-attachments/assets/212ebbaf-ed71-4070-8510-7dff6b41b8ad)

## Highlights

- **Pinned + running apps** — desktop-entry discovery, icon themes (with optional SVG fallback on Linux), running-only icons after a hairline separator, and drag-to-reorder pinned icons; Start Menu + UWP AppsFolder discovery and cached shell icons on Windows.
- **Smart first run** — starts with your web browser, file manager, terminal, and text editor pinned.
- **Smooth zoom** — continuous bell-curve magnification with springy neighbour spacing.
- **Lean runtime** — event/timer-driven waits, one-tile 20 fps preview refresh, lazy preview windows, and compact GPU/font caches keep idle and active CPU/RAM low on both Linux and Windows.
- **Hover window previews** — rest on a running or open app for 350 ms to see every open window of that app at once as live thumbnail tiles, with the app name and window titles. Click a tile to focus that window, click anywhere outside to dismiss, or move away for a smooth fade-out. Closed pinned apps do not show previews.
- **Attention indicators** — apps whose windows request attention show a pulsing amber badge on the dock until focused (EWMH urgency on Linux, taskbar flash notifications on Windows), while app tiles fade/spring in and out as apps open and close.
- **Dock size + auto-fit** — adjust bar thickness with the Dock size slider; Auto-adjust size shrinks icons and spacing to stay within 90% of the screen edge.
- **Smooth hide/show motion** — animated edge slides in Glide, Spring, Snappy, or Instant styles with adjustable duration, plus springy app-open/close icon transitions.
- **Blood + Neon by default** — Blood, Midnight, and Graphite themes with Glass (translucent tinted glass with rim light and sheen), Solid, Outline, and Neon finishes.
- **Tabbed Preferences** — Appearance, Behavior, Placements, Pinned Applications (with live pinned/available app search), and About (app/platform/license info plus the GitHub Release updater); the dock stays visible as a live preview.
- **Behavior controls** — hide delay, edge trigger width, current-workspace-only running apps, and start at login.
- **About tab** — version, platform/backend, toolkit, license, project address, and the GitHub Release update controls.
- **Built-in updater** — background GitHub Releases check, SHA256 verification, and automatic package install/restart on Linux; Windows downloads the verified portable ZIP and replaces/restarts the dock.
- **Auto-hide** — full off-screen auto-hide, or **intelligent auto-hide** that stays visible on a clear desktop and hides only when a window overlaps the dock; pauses while Preferences is open.
- **Native backends** — one persistent X11/EWMH controller on Linux and a native Win32/D3D12 host on Windows 11 (preview).

> Linux X11 sessions are fully supported; Wayland sessions run through XWayland. The native Windows 11 port is in preview.

## Controls

| Action | Result |
|---|---|
| Left click | Launch, focus, or minimize the active app |
| Hover | Smooth bell-curve zoom; rest 350 ms on a running app for a live preview card showing all of its windows; click a window tile to focus it |
| Drag a pinned icon | Reorder pinned apps (also Up/Down in Preferences) |
| Middle click | New window/instance |
| Right click | Action strip: Open, New, Close, Pin (running apps) / Unpin (pinned apps), Settings, Quit, Back |
| Right click → Settings | Tabbed Preferences with live dock preview |
| Preferences → Behavior | Motion style/duration, auto-hide timing, workspace filter, start at login |
| Preferences → About | App/platform/license info and update checks/install |
| Preferences → Pinned Applications | Filter pinned and available apps, add/remove, and reorder with Up/Down |

Configuration lives in `~/.config/blooddock` on Linux or `%APPDATA%\blooddock` on Windows (`apps.conf`, `settings.conf`).

## Platforms

- **Linux** — X11/EWMH dock for Debian, Ubuntu, Linux Mint, Fedora, RHEL, and openSUSE; Wayland sessions run through XWayland (a native Wayland layer-shell backend is not implemented yet).
- **Windows 11 (preview)** — native Win32/D3D12 host that starts without a console window, with Start Menu/UWP app discovery, cached shell icons, virtual-desktop filtering, in-app ZIP updates, portable ZIP with uninstall entry, drag reordering, and best-effort window previews for running apps.

Install steps, build prerequisites, and platform limitations live in [Installation](docs/installation.md), [Development](docs/development.md), and [Windows 11](docs/windows.md).

## Documentation

Full guides live in [`docs/`](docs/README.md):

- [Installation](docs/installation.md)
- [User guide](docs/user-guide.md)
- [Configuration reference](docs/configuration.md)
- [Architecture](docs/architecture.md)
- [Development](docs/development.md)
- [Troubleshooting](docs/troubleshooting.md)
- [Windows 11](docs/windows.md) — native Windows build, install, and behavior

## License

MIT © 2026 disc0nct · see [LICENSE](LICENSE)
