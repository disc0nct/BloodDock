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
- **Hover window previews** — rest on a running or open app for the configured Preview delay (350 ms default) to see every open window at once as live thumbnail tiles, with the centered app name and window titles. Minimized windows show their latest captured frame with a **Minimized** badge and restore on click. Click a tile to focus that window, click anywhere outside to dismiss, or move away for a smooth fade-out. Closed pinned apps do not show previews.
- **Attention indicators** — apps whose windows request attention show a pulsing amber badge on the dock until focused (EWMH urgency on Linux, taskbar flash notifications on Windows), while app tiles fade/spring in and out as apps open and close.
- **Deep customization** — theme, dock style, accent color (Red/Blue/Green/Amber/Violet/Rose or theme Auto), dock opacity, icon size, magnification, spacing, corner radius, dock padding, six indicator shapes (Dots/Pills/Bars/Rings/Squares/Diamond), Accent or App-icon indicator color, pinned/running separator toggle, preview toggle/delay, unpinned-running-app visibility, workspace filter, and startup controls.
- **Dock size + auto-fit** — adjust bar thickness with the Dock size slider; Auto-adjust size shrinks icons and spacing to stay within 90% of the screen edge.
- **Smooth hide/show motion** — animated edge slides in Glide, Spring, Snappy, or Instant styles with adjustable duration, plus springy app-open/close icon transitions.
- **Selectable click effects** — choose Ripple (soft icon-colored bloom, thin fading hairline ring, gentle lift), Glow (wider bloom), Spring (press and springy lift/settle), Tactile (firm press and crisp release), or Off for dock-icon click feedback.
- **Blood + Neon by default** — Blood, Midnight, and Graphite themes with Glass (translucent tinted glass with rim light and sheen), Solid, Outline, and Neon finishes.
- **Sidebar Preferences with BloodHeroUI** — Appearance, Behavior (including the Click effect selector), Previews, Placements, Pinned Applications (with live pinned/available app search, built-in clear, and counts), and About (app/platform/license info plus the GitHub Release updater); Appearance and Placements show a live dock preview and the dock stays visible while Preferences is open. The Settings window uses vendored BloodHeroUI components on the dark BloodRed skin, with a theme-matched scrollbar for overflowing sections that supports dragging, track clicks, and the mouse wheel.
- **About tab** — version, platform/backend, toolkit (`Blood + vendored ui + BloodHeroUI`), license (`MIT · BloodHeroUI Apache-2.0`), project address, the GitHub Release update controls, live download/verify/install progress, an explicit Relaunch BloodDock action after a verified install, and a What's New card built from GitHub release notes.
- **Built-in updater** — background GitHub Releases check, SHA256 verification, animated Download → Verify → Install progress, an explicit **Relaunch BloodDock** action once an update is installed and verified, and a **What's New** card sourced from GitHub release notes. Linux installs the matching package via `pkexec`; Windows stages the verified portable ZIP and replaces the install on Relaunch.
- **Auto-hide** — full off-screen auto-hide, or **intelligent auto-hide** that stays visible on a clear desktop and hides only when a window overlaps the dock; pauses while Preferences is open. Hovering an open preview card keeps the dock visible with either auto-hide mode so tiles stay clickable.
- **Native backends** — one persistent X11/EWMH controller on Linux and a native Win32/D3D12 host on Windows 11 (preview).

> Linux X11 sessions are fully supported; Wayland sessions run through XWayland. The native Windows 11 port is in preview.

## Controls

| Action | Result |
|---|---|
| Left click | Launch, focus, or minimize the active app |
| Hover | Smooth bell-curve zoom; rest for the configured Preview delay (350 ms default) on a running app for a live preview card showing all of its windows; click a window tile to focus/restore it (minimized windows stay previewable) |
| Drag a pinned icon | Reorder pinned apps (also Up/Down in Preferences) |
| Middle click | New window/instance |
| Right click | Action strip: Open, New, Close, Pin (running apps) / Unpin (pinned apps), Settings, Quit, Back |
| Right click → Settings | Sidebar Preferences with live dock preview |
| Preferences → Appearance | Theme, dock style, accent color, opacity, icon size/magnification/spacing, corner radius, dock padding, indicator style (Dots/Pills/Bars/Rings/Squares/Diamond), indicator color (Accent/App icon), separator toggle, auto-adjust |
| Preferences → Behavior | Motion style/duration, auto-hide timing, show unpinned running apps, workspace filter, start at login, click effect (Ripple/Glow/Spring/Tactile/Off), click-to-minimize |
| Preferences → Previews | Hover preview toggle and delay |
| Preferences → Placements | Screen edge, alignment, margin |
| Preferences → About | App/platform/license info, update checks/install with live progress, Relaunch, and What's New |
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

MIT © 2026 disc0nct — see [LICENSE](LICENSE). Vendored BloodHeroUI components are licensed under Apache-2.0 and include Lucide icons (ISC) and Feather icons (MIT); see `vendor/hero/LICENSE` and `vendor/hero/NOTICE`.
