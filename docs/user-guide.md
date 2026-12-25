# User guide

## The dock

BloodDock is a compact 72 px dock (about 100 px wide when docked vertically) containing pinned applications and running-only applications. By default it starts on the bottom edge centered on the screen, using the **Blood** theme and **Neon** dock style.

Each application tile is one of:

- a pinned application from `apps.conf`, always shown
- a running-only application, shown while it has a window or running process
- a pinned application that is also running, with a glowing indicator

A hairline separator appears between pinned applications and running-only applications when both are present.

Running-only applications resolve their own icons instead of showing a placeholder: on Windows regular windows use the actual process executable icon, UWP windows resolve the hosted package AUMID icon, and Start Menu shortcuts extract their shortcut icon; on Linux unknown window classes try icon-theme candidates derived from `WM_CLASS` before falling back to a monogram tile. On Windows 11 the DirectComposition rounded dock border is alpha-composited and anti-aliased, with transparent corner clicks passing through.

### Controls

| Input | Action |
|---|---|
| Left click | Launch the app, focus its first window, or minimize its windows if it is active and **Minimize the active app on click** is enabled |
| Middle click | Launch a new window or instance |
| Right click | Open the action strip for that app |
| Hover | Continuous bell-curve magnification with springy neighbour spacing; rest 350 ms for a live window preview card |
| Drag a pinned icon | Reorder pinned applications along the dock; the new order is saved to `apps.conf` (also available as Up/Down in Preferences) |

### Hover window previews

Rest the pointer on a running or open dock icon for about 350 ms and a rounded preview card floats above a bottom/top dock or beside a left/right dock. Closed pinned apps do not show a preview card. The card shows:

- a smooth live thumbnail (refreshed up to ~30 times per second at 296×166) of the app's active window, falling back to its first open window
- the app name
- the window title

Previews appear only for running or open apps; closed pinned apps show no card. A running app with no open window shows **Running in background** / **No open window**. A minimized or hidden window shows **Window minimized or hidden** instead of a stale thumbnail.

The card is a non-activating, click-through floating panel: it never takes keyboard focus or intercepts clicks. It disappears as soon as the pointer leaves the icon, and is suppressed while the action strip, Preferences, or auto-hide is active. Opening or closing Preferences clears stale hover state so a card cannot reappear while the pointer is elsewhere. Moving to another icon resets the 350 ms delay. When an app has several windows, the active window is shown, falling back to the first open window; a multi-window picker is not implemented yet.

On Linux the thumbnail is captured from the X11 window drawable; on Windows it uses a best-effort Win32 window capture. Composited desktops and normal app windows give the smoothest results. See [Troubleshooting](troubleshooting.md#hover-window-preview) if a thumbnail is blank.

### App action strip

Right-clicking an app replaces the dock content with a compact action strip:

- **Open** — launch, focus, or minimize depending on current state
- **New** — launch another instance or window
- **Close** — request EWMH close for the app's windows
- **Pin** — keep a running-only app in `apps.conf` and move it into the pinned section (shown for unpinned running apps)
- **Unpin** — remove a pinned app from `apps.conf` (shown for pinned apps)
- **Settings** — open Preferences
- **Quit** — exit BloodDock
- **Back** — return to the dock icons

The strip closes automatically after about 14 seconds of inactivity.

## Preferences

Open Preferences with **right-click → Settings**. The dock stays visible as a live preview while Preferences is open, even when auto-hide is enabled. Changes apply immediately and are saved automatically.

Use the tabs to reach each group:

### Appearance

- **Theme** — Midnight, Graphite, or Blood
- **Dock style** — Glass, Solid, Outline, or Neon
- **Icon size** — 36 to 56 px
- **Dock size** — 0 to 24 px extra bar padding around icons (horizontal height / vertical width), independent of icon size
- **Auto-adjust size** — when enabled (default), tightens icon spacing first, then shrinks effective icon size down to 20 px when the dock would exceed 90% of the available screen edge; restores your configured size when space returns
- **Magnification** — 0 to 60 % hover zoom
- **Icon spacing** — 0 to 6 px between icons
- **Corner radius** — 12 to 36 px rounded pill corners
- **Show running indicators** — toggle glowing indicators
- **Minimize the active app on click** — toggle click-to-minimize behavior
- **Auto-hide** — full off-screen hiding with edge reveal
- **Intelligent auto-hide** — visible on a clear desktop; hides only when a visible window overlaps the dock

Auto-hide and intelligent auto-hide are mutually exclusive. Enabling one disables the other.

### Behavior

- **Motion**
  - **Hide/show animation** — Glide, Spring, Snappy, or Instant
  - **Animation duration** — 80 to 400 ms, in 20 ms steps
- **Auto-hide**
  - **Hide delay** — 0 to 1200 ms; time the pointer must stay away before the dock hides
  - **Edge trigger** — 1 to 12 px; how close the pointer must get to the screen edge to reveal a hidden dock
- **Workspace & startup**
  - **Show only the current workspace's running apps** — filters running-only apps and indicators to the active EWMH desktop on Linux or current virtual desktop (`IVirtualDesktopManager`) on Windows; sticky windows and pinned apps remain
  - **Start BloodDock at login** — create or remove an XDG autostart entry on Linux or a Startup `BloodDock.lnk` shortcut on Windows (removes legacy `BloodDock.cmd`)
- **Updates**
  - **Current version** — displays the running BloodDock version
  - **Check for updates** — asks GitHub Releases for the latest release in the background
  - **Install update** — appears when a newer release is available; on Linux it downloads the matching `.deb` or `.rpm` and `SHA256SUMS`, verifies the checksum, installs via `pkexec`, and restarts BloodDock; on Windows it downloads the portable ZIP and `SHA256SUMS`, verifies the checksum, replaces the install after BloodDock exits, and relaunches it
  - **Check for updates on startup** — automatically checks once when BloodDock starts (default on)

### Placements

- **Screen edge** — Bottom, Top, Left, or Right
- **Alignment** — Start, Center, or End along the chosen edge
- **Edge margin** — 0 to 24 px gap from the screen edge

Left and Right docks stack icons vertically; Bottom and Top docks lay icons horizontally.

### Pinned Applications

- Review pinned apps and remove any except the last remaining pinned app
- Reorder pinned apps with the **Up** and **Down** buttons (or drag a pinned icon on the dock)
- Add any discovered launchable application (Start Menu shortcuts and packaged UWP/Microsoft Store apps on Windows)

The last pinned app is always kept so the dock remains recoverable. Pinned order is saved to `apps.conf`.

### Reset to defaults

The **Reset to defaults** button restores default appearance, placement, motion, auto-hide, workspace, size, and update-check settings, and disables start at login. Pinned applications are kept.

## Motion styles

Hide/show motion slides the dock window itself along its placement edge. An animation timer runs only while the dock is moving.

| Style | Feel |
|---|---|
| Glide | Smooth ease-in/ease-out motion |
| Spring | Slight overshoot past the resting point for a bouncy arrival/settle |
| Snappy | Fast ease-out motion that settles quickly |
| Instant | No animation; jumps directly between shown and hidden positions |

Reversing direction mid-animation starts from the current visual offset instead of snapping. Animations work on all four edges and for both auto-hide modes.

## Auto-hide behavior

### Classic auto-hide

When enabled, the dock hides completely off-screen after the pointer leaves its keep zone and the hide delay elapses (immediate by default). Move the pointer into the configured edge trigger strip to reveal it.

### Intelligent auto-hide

The dock stays visible while the desktop is clear. It hides only when a visible normal window on the current workspace overlaps the dock area. Docked panels, desktop windows, popups, tooltips, notifications, and helper windows are ignored. Edge-touch reveal still works, and the dock reappears automatically when no visible window overlaps its area.

While Preferences is open, auto-hide is paused so the dock stays visible as a live preview. When Preferences closes, normal hide behavior resumes.

## Workspace filtering

When **Show only the current workspace's running apps** is enabled:

- On Linux, running-only applications and running indicators come from windows on the current EWMH desktop; sticky windows (shown on all desktops) still count as running, and the `/proc` fallback used on Wayland/XWayland is skipped so windows from other desktops cannot leak in through process names.
- On Windows, running apps and overlap checks are filtered through `IVirtualDesktopManager` to the current virtual desktop.
- Pinned applications always remain visible.

## Start at login

The **Start BloodDock at login** switch writes an XDG desktop entry to `$XDG_CONFIG_HOME/autostart/blooddock.desktop` on Linux. See [Installation](installation.md#enable-start-at-login) for the exact launcher priority and file location. On Windows it creates `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\BloodDock.lnk` through `IShellLinkW` and removes any legacy `BloodDock.cmd`; turning the switch off removes the `.lnk`.

## Updater

The **Updates** card in Preferences → Behavior checks the latest GitHub release in the background. The status line reports checking, up to date, update available, download/install progress, or errors. Linux uses `curl` (falling back to `wget`) and verifies/installs through `pkexec`; Windows writes hidden PowerShell helpers under `%APPDATA%\blooddock` and downloads through PowerShell.

When an update is available, **Install update** selects the matching asset:

- **Linux:** `.deb` on Debian-family systems or `.rpm` on RPM-family systems, plus `SHA256SUMS`; verifies the package checksum and installs through `pkexec` (`apt-get`/`dpkg` or `dnf`/`yum`/`zypper`). After success BloodDock schedules a relaunch through its launcher and exits. Installation needs an administrator/polkit authentication dialog; failures are reported in the card and logged to `update-install.log` in the config directory.
- **Windows:** portable `BloodDock-<version>-windows-x64.zip` plus `SHA256SUMS`; verifies SHA-256, extracts the new ZIP, waits for the running dock to exit, replaces the install folder contents, and relaunches `BloodDock.exe`. Failures are reported in `update-install.error`/`update-install.log` under `%APPDATA%\blooddock`. Startup errors and "already running" notices are appended to `%APPDATA%\blooddock\blooddock.log`.

## Configuration files

Preferences are stored in `~/.config/blooddock/settings.conf` on Linux or `%APPDATA%\blooddock\settings.conf` on Windows; pinned apps are stored in `apps.conf` beside it. Editing them manually requires restarting BloodDock. See the [Configuration reference](configuration.md) for every key and valid range.

## Wayland sessions

BloodDock is an X11 dock. In Wayland sessions it runs through XWayland with the same features available on X11. Some compositor-specific window rules vary by desktop environment. A native Wayland layer-shell backend is not implemented yet; an XWayland display is required.
