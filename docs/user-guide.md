# User guide

## The dock

BloodDock is a compact 72 px dock (about 100 px wide when docked vertically) containing pinned applications and running-only applications. By default it starts on the bottom edge centered on the screen, using the **Blood** theme and **Neon** dock style.

Each application tile is one of:

- a pinned application from `apps.conf`, always shown
- a running-only application, shown while it has a window or running process
- a pinned application that is also running, with a glowing indicator
- a tile whose window requests attention, marked with a pulsing amber badge until that app is focused

A hairline separator appears between pinned applications and running-only applications when both are present. Icons fade and spring into place when an app opens or closes, and running/attention indicators cross-fade as app state changes.

Running-only applications resolve their own icons instead of showing a placeholder: on Windows regular windows use the actual process executable icon, UWP windows resolve the hosted package AUMID icon, and Start Menu shortcuts extract their shortcut icon; on Linux unknown window classes try icon-theme candidates derived from `WM_CLASS` before falling back to a monogram tile. On Windows 11 the DirectComposition rounded dock border is alpha-composited and anti-aliased, with transparent corner clicks passing through.

### Controls

| Input | Action |
|---|---|
| Left click | Launch the app, focus its first window, or minimize its windows if it is active and **Minimize the active app on click** is enabled |
| Middle click | Launch a new window or instance |
| Right click | Open the action strip for that app |
| Hover | Continuous bell-curve magnification with springy neighbour spacing; rest for the configured preview delay (350 ms default) for a live window preview card |
| Drag a pinned icon | Reorder pinned applications along the dock; the new order is saved to `apps.conf` (also available as Up/Down in Preferences) |

### Hover window previews

Rest the pointer on a running or open dock icon for the configured **Preview delay** (350 ms by default; **Preferences → Previews** can set 0–1200 ms or turn previews off) and a rounded preview card floats above a bottom/top dock or beside a left/right dock. Closed pinned apps do not show a preview card. The card shows:

- every open window of the app at once as a live thumbnail tile in a grid, with no paging arrows; a single window uses one large tile, and multi-window apps grow columns and rows so all windows stay visible
- the app name and window count, centered in the preview header
- each tile's window title under its thumbnail
- a **Minimized** badge on tiles that are currently minimized or hidden and are using their latest captured frame

Previews appear only for running or open apps; closed pinned apps show no card. A running app with no open window shows **Running in background** / **No open window**. Minimized windows are included and show their latest captured preview frame; clicking their tile restores and focuses the window. If a minimized window had no capturable frame yet (for example a protected or unresponsive window), its tile falls back to **Minimized or hidden**.

The card is interactive without stealing focus. Hovering the card keeps it open and a live hover bridge lets you move from the dock icon to the card; moving away fades it out smoothly after a short grace period. With classic auto-hide or intelligent auto-hide enabled, the dock and preview stay visible together while the preview card is open or hovered, so you can click a window tile without the dock hiding or the card closing. Click a window tile to focus that window (restoring it if minimized) and fade the preview away. Clicking anywhere outside the card dismisses it immediately. The card is suppressed while the action strip, Preferences, or the hidden dock is active; opening or closing Preferences clears stale hover state so a card cannot reappear while the pointer is elsewhere. Moving to another icon dismisses the current preview and resets the preview delay.

On Linux thumbnails are captured from X11 window drawables; on Windows they use best-effort Win32 window captures. The preview refreshes one tile per 50 ms tick (~20 fps; a single window updates at 20 fps, multi-window apps rotate tiles and capture each at the displayed tile resolution) so many-window previews stay live without high CPU use. Minimized or hidden windows use a small poll-updated per-window frame cache (Windows primes up to two responsive visible windows once per poll, foreground first, with bounded responsiveness checks; Linux caches viewable EWMH windows; a dock-triggered minimize captures a frame first) so they still display their last visible content instead of a placeholder. Composited desktops and normal app windows give the smoothest results. See [Troubleshooting](troubleshooting.md#hover-window-preview) if a thumbnail is blank.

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

Preferences uses a six-section sidebar: **Appearance**, **Behavior**, **Previews**, **Placements**, **Pinned Applications**, and **About**, built with BloodHeroUI components on its dark BloodRed theme. Appearance and Placements share a live dock preview card at the top of the page that renders your current theme, style, accent, opacity, radius, padding, icons, running/active indicators and separator as you change them; the preview uses the real app icons, scales tiles and gaps with icon size, magnification and spacing, and refreshes when apps or running state change. The header shows the active section title and description; **Done** (or Escape) closes Preferences, and the footer keeps **Reset to defaults**. When a section is taller than the window, a theme-matched scrollbar appears on the right; drag the thumb, click the track to jump, or use the mouse wheel. Changing sections, editing the pin search, or removing a pinned app resets the scroll position to the top.

### Appearance

- **Live preview** — miniature dock rendered with the current surface, accent, opacity, real app icons, selected indicator shape and color mode, and icon-size/magnification/spacing scaling
- **Theme** — Midnight, Graphite, or Blood
- **Dock style** — Glass (translucent tinted glass with rim highlight and sheen), Solid (opaque surface with crisp hairline and rounded corners), Outline (dark glass with an accent rim and glow), or Neon (vivid accent-rimmed luminous glass)
- **Accent color** — Auto (theme default), Red, Blue, Green, Amber, Violet, or Rose; applies to active indicators, tints running indicators, and colors Outline/Neon rims
- **Dock opacity** — 40 to 100 % surface opacity
- **Corner radius** — 12 to 36 px rounded pill corners
- **Icon size** — 36 to 56 px
- **Magnification** — 0 to 60 % hover zoom
- **Icon spacing** — 0 to 6 px between icons
- **Dock padding** — 0 to 24 px extra bar padding around icons (horizontal height / vertical width), independent of icon size
- **Show running indicators** — toggle running indicators; the amber attention badge for windows that request attention stays visible until the app is focused
- **Indicator style** — Dots, Pills, Bars, Rings, Squares, or Diamond for running/active indicators
- **Indicator color** — Accent (theme or selected accent) or App icon (samples each app icon's dominant color, such as Spotify green or Firefox orange, with accent fallback for monochrome/missing icons)
- **Show pinned / running separator** — show or hide the hairline (and its gap) between pinned apps and running-only apps
- **Auto-adjust size to fit the screen edge** — when enabled (default), tightens icon spacing first, then shrinks effective icon size down to 20 px when the dock would exceed 90% of the available screen edge; restores your configured size when space returns

### Behavior

- **Motion**
  - **Hide / show animation** — Glide, Spring, Snappy, or Instant
  - **Animation duration** — 80 to 400 ms, in 20 ms steps
- **Auto-hide**
  - **Auto-hide** — full off-screen hiding with edge reveal
  - **Intelligent auto-hide** — visible on a clear desktop; hides only when a visible window overlaps the dock
  - **Hide delay** — 0 to 1200 ms; time the pointer must stay away before the dock hides
  - **Edge trigger** — 1 to 12 px; how close the pointer must get to the screen edge to reveal a hidden dock
- **Running apps & startup**
  - **Show unpinned running apps** — when enabled (default), running apps without a pinned entry appear automatically; turn off to limit the dock to your pinned apps
  - **Current workspace only** — filters running-only apps and indicators to the active EWMH desktop on Linux or current virtual desktop (`IVirtualDesktopManager`) on Windows; sticky windows and pinned apps remain
  - **Start BloodDock at login** — create or remove an XDG autostart entry on Linux or a Startup `BloodDock.lnk` shortcut on Windows (removes legacy `BloodDock.cmd`)
- **Clicks**
  - **Click effect** — choose Ripple, Glow, Spring, Tactile, or Off for dock-icon press and release feedback; a line below the selector describes the selected style
  - **Minimize the active app on click** — toggle click-to-minimize behavior

Auto-hide and intelligent auto-hide are mutually exclusive. Enabling one disables the other.

### Previews

- **Show previews when hovering an app** — enable or disable hover preview cards
- **Preview delay** — 0 to 1200 ms in 50 ms steps (0 shows **Instant**); time the pointer rests on an icon before the card appears
- Informational cards explain that the dock and preview stay visible together with auto-hide, how minimized windows use their latest captured frame with a **Minimized** hint and restore on click, and the interactive card behavior (all windows in one grid, click to focus, click outside to dismiss, grace/fade timing, ~20 fps rotating refresh)

### Placements

- **Screen edge** — Bottom, Top, Left, or Right
- **Alignment** — Start, Center, or End along the chosen edge
- **Edge margin** — 0 to 24 px gap from the screen edge
- Live dock preview renders horizontally or vertically to match the selected edge

Left and Right docks stack icons vertically; Bottom and Top docks lay icons horizontally.

### Pinned Applications

- Header shows pinned and available count chips
- Use the **Search pinned and available apps** field to filter both lists by app name or id (case-insensitive); its clear button (or Escape) restores the full lists
- Review pinned apps and remove any except the last remaining pinned app using the **Remove app** action; unmatched searches show an empty state explaining the list is filtered
- Reorder pinned apps with the **Move up** and **Move down** icon actions (or drag a pinned icon on the dock)
- Add any discovered launchable application (Start Menu shortcuts and packaged UWP/Microsoft Store apps on Windows) with its **Add** button

The last pinned app is always kept so the dock remains recoverable. Pinned order is saved to `apps.conf`.

### About

- **App information** — BloodDock name, tagline, description, version, active platform/backend, toolkit (`Blood + vendored ui + BloodHeroUI`), license (`MIT · BloodHeroUI Apache-2.0`), and project repository
- **Updates card** — moved here from Behavior:
  - **Current version** — displays the running BloodDock version; while a newer release is available or installed, **Latest release** shows its version
  - **Check for updates** — asks GitHub Releases for the latest release in the background
  - **Install update** — appears when a newer release is available; it runs the updater and shows the animated progress panel described in [Updater](#updater), then becomes **Relaunch BloodDock** once the update is installed and verified
  - **What's New card** — appears below Updates whenever a newer release is available or waiting to relaunch, with a version chip and up to five user-facing new/fixed/improved items cleaned from the GitHub release notes. Internal sections and lines (tests, verification, docs, packaging, CI, changelog/version metadata) are skipped; when no user-facing notes remain, the card shows a short GitHub-release fallback.
  - **Check for updates on startup** — automatically checks once when BloodDock starts (default on)

### Reset to defaults

The **Reset to defaults** button restores default appearance, accent, opacity, indicator style and color mode, click effect (Ripple), separator, preview toggle/delay, unpinned-app visibility, placement, motion, auto-hide, workspace, size, and update-check settings, and disables start at login. Pinned applications are kept.

## Motion styles

Hide/show motion slides the dock window itself along its placement edge. An animation timer runs only while the dock is moving.

| Style | Feel |
|---|---|
| Glide | Smooth ease-in/ease-out motion |
| Spring | Slight overshoot past the resting point for a bouncy arrival/settle |
| Snappy | Fast ease-out motion that settles quickly |
| Instant | No animation; jumps directly between shown and hidden positions |

Reversing direction mid-animation starts from the current visual offset instead of snapping. Animations work on all four edges and for both auto-hide modes. App tiles also fade/slide in with a spring when a new app appears and fade out when an app exits, independent of the dock hide/show style.

## Click effects

Press and release feedback for dock icons is controlled by **Preferences → Behavior → Clicks → Click effect** (`click_fx_style`). Pressing an icon gives a subtle compression; releasing plays the selected 340 ms release effect (unless set to **Off**):

| Style | Feel |
|---|---|
| Ripple | Soft icon-colored bloom, one thin fading hairline ring, and a gentle lift |
| Glow | Wider, brighter icon-colored bloom with a tiny lift; no ring |
| Spring | Deeper press followed by a quick spring lift with a small damped overshoot and settle |
| Tactile | Deeper press and a crisp lift on release; no glow or ring |
| Off | No press or release feedback; click actions are unchanged |

The selected effect applies to every dock icon regardless of whether the click launches, focuses, or minimizes the app. Bloom and ring colors follow each app's dominant icon color, falling back to the selected accent for monochrome or missing icons. Click timers only run while an effect is animating.

## Auto-hide behavior

### Classic auto-hide

When enabled, the dock hides completely off-screen after the pointer leaves its keep zone and the hide delay elapses (immediate by default). Move the pointer into the configured edge trigger strip to reveal it.

### Intelligent auto-hide

The dock stays visible while the desktop is clear. It hides only when a visible normal window on the current workspace overlaps the dock area. Docked panels, desktop windows, popups, tooltips, notifications, and helper windows are ignored. Overlap is refreshed on the 60 ms auto-hide watch tick, so moving a window onto the dock hides it promptly even with **Hide delay** set to 0 ms (**Immediate**), and moving the window away brings the dock back within the same tick. Edge-touch reveal still works.

While a hover preview card is open or hovered, auto-hide and intelligent auto-hide keep the dock visible so you can move from the dock icon onto the preview and click a window tile; leaving both dismisses the preview and then resumes hiding after the configured delay. Minimized windows are shown from their latest captured preview frame and clicking the tile restores and focuses them.

While Preferences is open, auto-hide is paused so the dock stays visible as a live preview. When Preferences closes, normal hide behavior resumes.

## Workspace filtering

When **Show only the current workspace's running apps** is enabled:

- On Linux, running-only applications and running indicators come from windows on the current EWMH desktop; sticky windows (shown on all desktops) still count as running, and the `/proc` fallback used on Wayland/XWayland is skipped so windows from other desktops cannot leak in through process names.
- On Windows, running apps and overlap checks are filtered through `IVirtualDesktopManager` to the current virtual desktop.
- Pinned applications always remain visible.

## Start at login

The **Start BloodDock at login** switch writes an XDG desktop entry to `$XDG_CONFIG_HOME/autostart/blooddock.desktop` on Linux. See [Installation](installation.md#enable-start-at-login) for the exact launcher priority and file location. On Windows it creates `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\BloodDock.lnk` through `IShellLinkW` and removes any legacy `BloodDock.cmd`; turning the switch off removes the `.lnk`.

## Updater

The **Updates** card in Preferences → About checks the latest GitHub release in the background. The status line reports checking, up to date, update available, active phase, ready to relaunch, or errors. Linux uses `curl` (falling back to `wget`) and verifies/installs through `pkexec`; Windows writes hidden PowerShell helpers under `%APPDATA%\blooddock` and downloads through PowerShell.

When an update is available, **Install update** selects the matching asset and starts the visible flow:

1. **Downloading** — the panel shows the package percentage (or an indeterminate state when the server does not report a length), a spring-smoothed gradient bar with a drifting sheen, and the transferred size.
2. **Verifying** — the Download step completes and Verify becomes active while the `SHA256SUMS` file is fetched and the package digest is checked. The phase holds briefly so it is always readable.
3. **Installing** — Download and Verify are marked done and Install becomes active while the Linux package manager installs the package or Windows extracts the verified ZIP.
4. **Installed and verified** — the panel turns green at 100%, every step is done, and a primary **Relaunch BloodDock** button replaces **Install update**. BloodDock does not restart on its own.

- **Linux:** `.deb` on Debian-family systems or `.rpm` on RPM-family systems, plus `SHA256SUMS`; verifies the package checksum and installs through `pkexec` (`apt-get`/`dpkg` or `dnf`/`yum`/`zypper`). Clicking **Relaunch BloodDock** schedules a relaunch through the installed launcher and exits. Installation needs an administrator/polkit authentication dialog; failures are reported in the card and logged to `update-install.log` in the config directory.
- **Windows:** portable `BloodDock-<version>-windows-x64.zip` plus `SHA256SUMS`; downloads with streamed progress, verifies SHA-256, extracts the new ZIP, and marks the update ready. The helper then waits without a timeout for BloodDock to exit; clicking **Relaunch BloodDock** closes the app, after which the helper replaces the install folder contents and starts the new `BloodDock.exe`. Failures are reported in `update-install.error`/`update-install.log` under `%APPDATA%\blooddock`. Startup errors and "already running" notices are appended to `%APPDATA%\blooddock\blooddock.log`.

## Configuration files

Preferences are stored in `~/.config/blooddock/settings.conf` on Linux or `%APPDATA%\blooddock\settings.conf` on Windows; pinned apps are stored in `apps.conf` beside it. Editing them manually requires restarting BloodDock. See the [Configuration reference](configuration.md) for every key and valid range.

## Wayland sessions

BloodDock is an X11 dock. In Wayland sessions it runs through XWayland with the same features available on X11. Some compositor-specific window rules vary by desktop environment. A native Wayland layer-shell backend is not implemented yet; an XWayland display is required.
