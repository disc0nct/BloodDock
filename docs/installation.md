# Installation

## Supported systems

BloodDock targets Linux desktops running an X11 session or XWayland, with an EWMH-compatible window manager such as Xfce (`xfwm4`), GNOME, MATE, Cinnamon, KDE Plasma, or LXQt. Rounded dock corners use XShape and do not require a compositor.

## Install a release package

Download the latest Linux `.deb`, `.rpm`, and `SHA256SUMS` from [GitHub Releases](https://github.com/disc0nct/BloodDock/releases). Linux packages come from Linux build releases; Windows preview releases ship the portable ZIP described under [Windows 11](#windows-11).

Linux release packages are built on Ubuntu 24.04 with a baseline x86-64 binary (`BLOOD_CPU=generic`), so they require glibc 2.39 or newer and work on CPUs without AVX2/BMI2. On older-glibc distributions, build from source as described under [Run from source](#run-from-source).

Verify checksums:

```sh
sha256sum -c SHA256SUMS
```

### Debian, Ubuntu, Linux Mint

```sh
sudo apt install ./blooddock_*_amd64.deb
```

### Fedora, RHEL, openSUSE

```sh
sudo dnf install ./blooddock-*.x86_64.rpm
```

Packages install:

- `/usr/bin/BloodDock` — wrapper that sets the library path and starts the dock
- `/usr/lib/blooddock/BloodDock` (or `/usr/lib64/blooddock/BloodDock`) — release binary
- `libwgpu_native.so` beside the binary
- desktop entry and AppStream metainfo
- BloodDock icons in standard hicolor sizes (16 to 512 px)
- README, CHANGELOG, LICENSE, `BLOODHEROUI-LICENSE.txt` / `BLOODHEROUI-NOTICE.txt` (Apache-2.0 / ISC / MIT attributions for vendored BloodHeroUI), and this documentation directory under `/usr/share/doc/blooddock`

Start BloodDock from the application menu or run:

```sh
BloodDock
```

### Windows 11

Native Windows 11 builds use Blood's Windows toolchain and a portable ZIP. See [Windows 11](windows.md) for prerequisites, build commands, the installer/uninstaller, and platform limitations.

### Uninstall

```sh
sudo apt remove blooddock      # Debian / Ubuntu / Mint
sudo dnf remove blooddock      # Fedora / RHEL / openSUSE
```

User configuration in `~/.config/blooddock` is left untouched. On Windows, run `powershell -ExecutionPolicy Bypass -File .\install-windows.ps1 -Uninstall` from an extracted release or remove **BloodDock** from Settings → Apps; `%APPDATA%\blooddock` is left untouched.

## Run from source

### Prerequisites

- Linux with X11 development headers (`libx11`, `libxext`)
- The Blood toolchain available as `blood` (Blood 0.0.25 or newer; CI installs v0.0.25)
- Native dependencies for the vendored UI host and `libwgpu_native.so`
- `clang` (used by the checked-in `dev-env.sh` for C compilation)
- Optional: `rsvg-convert` (for example `librsvg2-bin`) to rasterize SVG-only icon themes; PNG icon lookup works without it

The checked-in `dev-env.sh` currently points `DEPS` at `/home/silini/.local/blood-dock-deps`, sets `BLOOD_CC` to the bundled clang, and extends `LD_LIBRARY_PATH` for the native/UI libraries. If your dependencies live elsewhere, adjust `DEPS` in that script before sourcing it.

### Build and run

```sh
source dev-env.sh
blood check blooddock.main
blood test dock_model_tests.blood
blood build blooddock.main -o BloodDock --release
./run.sh
```

`run.sh` resolves its own directory, checks for the release binary at `BloodDock`, and executes it.

### Add to the desktop menu

```sh
./install.sh
```

This creates:

- `~/.local/bin/BloodDock` → `run.sh`
- `~/.local/share/applications/BloodDock.desktop`
- BloodDock icons in `~/.local/share/icons/hicolor/<size>x<size>/apps/`

## Enable start at login

Open **Preferences → Behavior → Workspace & startup** and enable **Start BloodDock at login**. BloodDock writes an XDG autostart entry to:

```text
$XDG_CONFIG_HOME/autostart/blooddock.desktop
```

(default: `~/.config/autostart/blooddock.desktop`) and picks the launcher in this order:

1. `/usr/bin/BloodDock`
2. `~/.local/bin/BloodDock`
3. the current executable path
4. `BloodDock` from `PATH`

Disabling the switch rewrites the entry with `Hidden=true` and `X-GNOME-Autostart-enabled=false`. On Windows, the same switch creates or removes `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\BloodDock.lnk` (a `.lnk` shortcut to the running executable) and removes any legacy `BloodDock.cmd`.

## Build distribution packages

Install `dpkg-deb`, `rpmbuild`, and (recommended) `patchelf`, then from the repository root:

```sh
./packaging/build-packages.sh
```

Artifacts are written to `dist/`:

- `blooddock_<version>_amd64.deb`
- `blooddock-<version>-<release>.x86_64.rpm`
- `SHA256SUMS`

`VERSION` and `RELEASE` environment variables override the defaults (`1.7.2` and `1`). `BLOODDOCK_BIN` overrides the release binary path and `WGPU_LIB` overrides the bundled `libwgpu_native.so`.
