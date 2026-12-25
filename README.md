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
- **Hover window previews** — rest on a running or open app for 350 ms to see a smooth ~30 fps thumbnail of its active (or first) window with the app name and window title; the card never steals focus or clicks and hides when the pointer leaves. Closed pinned apps do not show previews.
- **Dock size + auto-fit** — adjust bar thickness with the Dock size slider; Auto-adjust size shrinks icons and spacing to stay within 90% of the screen edge.
- **Smooth hide/show motion** — animated edge slides in Glide, Spring, Snappy, or Instant styles with adjustable duration.
- **Blood + Neon by default** — Blood, Midnight, and Graphite themes with Glass, Solid, Outline, and Neon finishes.
- **Tabbed Preferences** — Appearance, Behavior, Placements, and Pinned Applications; the dock stays visible as a live preview.
- **Behavior controls** — hide delay, edge trigger width, current-workspace-only running apps, start at login, and update checks.
- **Built-in updater** — background GitHub Releases check, SHA256 verification, and automatic package install/restart on Linux; Windows downloads the verified portable ZIP and replaces/restarts the dock.
- **Auto-hide** — full off-screen auto-hide, or **intelligent auto-hide** that stays visible on a clear desktop and hides only when a window overlaps the dock; pauses while Preferences is open.
- **Native backends** — one persistent X11/EWMH controller on Linux and a native Win32/D3D12 host on Windows 11 (preview).

> Linux X11 sessions are fully supported; Wayland sessions run through XWayland. The native Windows 11 port is in preview.

## Controls

| Action | Result |
|---|---|
| Left click | Launch, focus, or minimize the active app |
| Hover | Smooth bell-curve zoom; rest 350 ms on a running app for a live preview card |
| Drag a pinned icon | Reorder pinned apps (also Up/Down in Preferences) |
| Middle click | New window/instance |
| Right click | Action strip: Open, New, Close, Pin (running apps) / Unpin (pinned apps), Settings, Quit, Back |
| Right click → Settings | Tabbed Preferences with live dock preview |
| Preferences → Behavior | Motion style/duration, auto-hide timing, workspace filter, start at login, update checks/install |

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
