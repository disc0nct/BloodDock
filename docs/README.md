# BloodDock Documentation

BloodDock is a slim, fast application dock for Linux desktops and Windows 11, built in Blood with native X11/EWMH and Win32/D3D12 backends. The main [README](../README.md) is the short project overview; this directory contains the complete documentation.

## Start here

- [Installation](installation.md) — packages, source builds, launcher setup, and uninstall
- [User guide](user-guide.md) — dock controls, app icons, Preferences, animations, auto-hide, workspace filtering, and startup
- [Configuration reference](configuration.md) — every `settings.conf` key, ranges, defaults, and `apps.conf` format
- [Architecture](architecture.md) — modules, event/timer flow, animation engine, X11/EWMH helper, and packaging
- [Development guide](development.md) — build, test, adding settings/messages, release checks, and contribution notes
- [Troubleshooting](troubleshooting.md) — common launch, icon, auto-hide, startup, Wayland, and build issues
- [Windows 11](windows.md) — native Windows build/test instructions and preview limitations

## Quick start

Install a release package from [GitHub Releases](https://github.com/disc0nct/BloodDock/releases). Linux packages come from Linux build releases; Windows preview builds ship the portable ZIP.

```sh
# Debian / Ubuntu / Linux Mint
sudo apt install ./blooddock_*_amd64.deb

# Fedora / RHEL / openSUSE
sudo dnf install ./blooddock-*.x86_64.rpm
```

Launch `BloodDock` from your desktop's application menu, or run `BloodDock` in a terminal.

Run from a source checkout:

```sh
./run.sh
```

Open Preferences by right-clicking any dock icon and choosing **Settings**.

## At a glance

| Area | Summary |
|---|---|
| Platform | Linux X11 (Wayland through XWayland), Windows 11 preview (Win32/D3D12) |
| Preferences | BloodHeroUI sidebar with a themed scrollbar, Appearance (live preview, six indicator shapes, Accent or App-icon indicator colors), Behavior (motion, auto-hide, Click effect), Previews, Placements (live preview), Pinned Applications, and About (info + updater with animated progress, Relaunch, and What's New) |
| Default theme / style | Blood / Neon |
| Default pins | Web browser, file manager, terminal, text editor |
| Hide/show motion | Glide, Spring, Snappy, Instant with adjustable duration |
| Click effects | Ripple, Glow, Spring, Tactile, Off |
| Hover preview | Configurable dwell (350 ms default) → interactive card with centered app name/window count showing every open window of the app as live thumbnail tiles (~20 fps capture budget, one tile per tick at displayed tile size); minimized windows use a cached last frame with a Minimized badge; click a tile to focus/restore, click outside or move away to dismiss; dock and card stay visible together with auto-hide/smart-hide |
| Attention / motion | Pulsing amber attention badge until focus; fade/spring app open-close tile transitions; real Glass, Solid, Outline, and Neon styles |
| Auto-hide | Full off-screen auto-hide or intelligent overlap-only auto-hide, with delay and edge trigger controls |
| Configuration | `~/.config/blooddock/settings.conf` and `apps.conf` |
| Packages | `.deb`, `.rpm`, and `SHA256SUMS` releases |
| License | MIT (vendored BloodHeroUI: Apache-2.0; Lucide icons: ISC; Feather icons: MIT) |
