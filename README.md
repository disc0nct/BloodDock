<div align="center">
  <img src="assets/icon/blooddock-128.png" width="112" alt="BloodDock logo">
  <h1>BloodDock</h1>
  <p><strong>A slim, fast application dock for Linux desktops and Windows 11 — built in Blood.</strong></p>

  [![Latest release](https://img.shields.io/github/v/release/disc0nct/BloodDock?display_name=tag&sort=semver)](https://github.com/disc0nct/BloodDock/releases)
  [![License](https://img.shields.io/badge/license-MIT-2ea44f.svg)](LICENSE)
  ![Platform](https://img.shields.io/badge/platform-Linux%20X11%20%7C%20Windows%2011-1f6feb)
  ![Built with Blood](https://img.shields.io/badge/built%20with-Blood-crimson)
</div>

![BloodDock dock on a desktop](assets/screenshot.png)

## Highlights

- **Pinned + running apps** — desktop-entry discovery, icon themes, and running-only icons after a hairline separator.
- **Smart first run** — starts with your web browser, file manager, terminal, and text editor pinned.
- **Smooth zoom** — continuous bell-curve magnification with springy neighbour spacing.
- **Dock size + auto-fit** — adjust bar thickness with the Dock size slider; Auto-adjust size shrinks icons and spacing to stay within 90% of the screen edge.
- **Smooth hide/show motion** — animated edge slides in Glide, Spring, Snappy, or Instant styles with adjustable duration.
- **Blood + Neon by default** — Blood, Midnight, and Graphite themes with Glass, Solid, Outline, and Neon finishes.
- **Tabbed Preferences** — Appearance, Behavior, Placements, and Pinned Applications; the dock stays visible as a live preview.
- **Behavior controls** — hide delay, edge trigger width, current-workspace-only running apps, start at login, and update checks.
- **Built-in updater** — background GitHub Releases check, SHA256 verification, pkexec install, and automatic restart.
- **Auto-hide** — full off-screen auto-hide, or **intelligent auto-hide** that stays visible on a clear desktop and hides only when a window overlaps the dock; pauses while Preferences is open.
- **Native backends** — one persistent X11/EWMH controller on Linux and a native Win32/D3D12 host on Windows 11 (preview).

> X11 sessions are fully supported; Wayland sessions run through XWayland.

## Install

Grab the latest package from [Releases](https://github.com/disc0nct/BloodDock/releases). Linux packages come from Linux build releases; Windows preview builds ship the portable ZIP described in [docs/windows.md](docs/windows.md).

```sh
# Debian / Ubuntu / Linux Mint
sudo apt install ./blooddock_*_amd64.deb

# Fedora / RHEL / openSUSE
sudo dnf install ./blooddock-*.x86_64.rpm
```

Or run from source:

```sh
./run.sh        # launch
./install.sh    # add menu entry and ~/.local/bin/BloodDock
```

## Controls

| Action | Result |
|---|---|
| Left click | Launch, focus, or minimize the active app |
| Hover | Smooth bell-curve zoom |
| Middle click | New window/instance |
| Right click | Action strip: Open, New, Close, Pin (running apps) / Unpin (pinned apps), Settings, Quit, Back |
| Right click → Settings | Tabbed Preferences with live dock preview |
| Preferences → Behavior | Motion style/duration, auto-hide timing, workspace filter, start at login, update checks/install |

Configuration lives in `~/.config/blooddock` (`apps.conf`, `settings.conf`).

## Documentation

Full guides live in [`docs/`](docs/README.md):

- [Installation](docs/installation.md)
- [User guide](docs/user-guide.md)
- [Configuration reference](docs/configuration.md)
- [Architecture](docs/architecture.md)
- [Development](docs/development.md)
- [Troubleshooting](docs/troubleshooting.md)
- [Windows 11](docs/windows.md) — native Windows build, install, and preview limitations

## Build

```sh
source dev-env.sh
blood build blooddock.main -o BloodDock --release
blood test dock_model_tests.blood
./packaging/build-packages.sh   # builds .deb + .rpm into dist/
```

Packaging needs `dpkg-deb` and `rpmbuild`. Native Windows 11 build/test instructions live in [docs/windows.md](docs/windows.md).

## Project layout

- `main.blood` — dock UI, Preferences window, placement, auto-hide, input flow
- `dock_model.blood`, `dock_settings.blood` — pure model, geometry, zoom curve, settings
- `dock_runtime.blood` — desktop/icon discovery, X11 bridge, running-window sync
- `native/dock_x11.c`, `native/dock_win.c` — native Linux X11/EWMH and Windows 11 Win32 helpers
- `packaging/` — Debian/RPM packaging plus Windows PowerShell build/install scripts
- `docs/` — full user, configuration, architecture, development, and troubleshooting guides
- `vendor/` — vendored Blood UI workspace packages

## License

MIT © 2026 disc0nct · see [LICENSE](LICENSE)
