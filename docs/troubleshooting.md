# Troubleshooting

## BloodDock does not start

### “no X11 or XWayland DISPLAY found”

BloodDock requires an X11 display or XWayland.

```sh
echo "$DISPLAY"      # should be non-empty, e.g. :0 or :1
```

- On Wayland, make sure XWayland is installed and running.
- Starting from a TTY or system service requires an X session environment; launch BloodDock as part of the desktop session or via its autostart entry instead.
- Check that `libX11` and `libXext` are installed.

### “BloodDock is already running.”

Only one instance is allowed. Find it and stop it before relaunching:

```sh
pgrep -a BloodDock
pkill -x BloodDock
```

If the dock window is hidden by auto-hide, it is still running. Touch or move the pointer to the configured screen edge to reveal it.

### Release package starts and exits immediately

Run the wrapper in a terminal to see errors:

```sh
/usr/bin/BloodDock
```

Check that the package installed both `BloodDock` and `libwgpu_native.so` under `/usr/lib/blooddock` or `/usr/lib64/blooddock`, and that `libX11`/`libXext` are present. The wrapper chooses the correct lib directory automatically.

## The dock is not visible

- **Auto-hide enabled**: the dock hides off-screen by design. Move the pointer into the edge trigger strip. If the strip is too narrow, increase **Preferences → Behavior → Edge trigger** (up to 12 px). Hide delay only affects how quickly the dock hides after leaving; it does not affect revealing.
- **Intelligent auto-hide enabled**: the dock stays hidden while a visible normal window overlaps its resting area. Minimize/move that window, or touch the screen edge to reveal it briefly.
- **Dock looks too small or too thick**: adjust **Preferences → Appearance → Dock size** (0–24 px bar padding). If the dock shrinks automatically because many apps are open, turn off **Auto-adjust size** to keep the configured icon size (the dock may extend past the edge).
- **Settings open**: the dock remains visible while Preferences is open as a live preview, then resumes normal hiding after Preferences closes.
- **Vertical dock**: left/right docks are narrow vertical strips on the chosen screen edge. Check **Placements** and alignment.
- **Wrong monitor / work area**: EWMH work-area calculations follow your window manager's struts. Move the dock to another edge or check panel struts.

## Auto-hide timing feels wrong

- **Hide delay** in **Behavior** adds 0–1200 ms after the pointer leaves before hiding. Set it to 0 for immediate response.
- **Edge trigger** sets how close to the screen edge the pointer must get (1–12 px). Increase it if edge reveal feels hard to hit.
- **Animation duration** (80–400 ms) affects how long the slide takes after hiding/revealing is triggered. Choose **Instant** to disable animation.
- Hide delay is measured against a monotonic clock and checked on 60 ms watch ticks, so hiding can begin up to one tick after the delay elapses.

## Apps or icons are missing

- **Pinned app missing**: check `~/.config/blooddock/apps.conf`. Each line is a desktop entry stem (for example `firefox`), not a full path. Use **Preferences → Pinned Applications** to add/remove apps.
- **Newly installed app not listed**: BloodDock scans standard application directories at startup; restart it after installing apps.
- **Generic monogram tile instead of an icon**: the icon theme does not provide a decodable PNG for that desktop entry. Install an icon-theme PNG or a `.png` in a standard hicolor size (16–256 px) or `/usr/share/pixmaps`; SVG-only themes are not used as a fallback image. Broken symlinks are skipped and the next candidate is tried.
- **Running app not shown as running**: running windows are matched by EWMH class/desktop-entry aliases. Some apps set an unusual `WM_CLASS`; check the app's `.desktop` `StartupWMClass`.
- **Workspace filtering hides an app**: if **Show only the current workspace's running apps** is on, running-only apps and indicators appear only for windows on the current EWMH desktop (sticky windows and pinned apps remain).

## Preferences

### Preferences changes do not stick

- Changes made in Preferences save automatically to `~/.config/blooddock/settings.conf`.
- Manual edits to `settings.conf` or `apps.conf` require restarting BloodDock.
- Out-of-range values are clamped on load; malformed values fall back to defaults.
- **Reset to defaults** restores default settings and disables start at login.

### Vertical dock action strip looks clipped

Update to the current build: vertical action menus widen the dock to `144 px` while open so all buttons and labels are visible inside the pill. If it still clips, check for a stale installed binary (`which BloodDock`, package version) or a modified binary outside the release.

### Settings window appears in an odd place

Preferences is positioned with EWMH `_NET_MOVERESIZE_WINDOW`. Some window managers ignore that request for certain window types; move the window manually. The dock still stays visible as a live preview regardless of position.

## Hover window preview

### Preview card does not appear

- Rest the pointer on an icon for at least **350 ms**. Moving between icons restarts the delay.
- The preview is suppressed while the action strip, Preferences, or auto-hide is active.
- Closed pinned apps show no preview card. A running app with no open window shows **Running in background** / **No open window**; a minimized or hidden window shows **Window minimized or hidden** instead of a stale image.

### Thumbnail is blank, frozen, or only updates slowly

- The thumbnail refreshes up to ~30 times per second while the preview card is visible. On Linux it captures the X11 window drawable; on non-composited X11 desktops, parts of a window covered by other windows (including the preview card itself) may show stale or dark pixels. Enabling the desktop compositor gives the cleanest capture.
- On Windows capture is best-effort through `PrintWindow` with a screen-DC fallback. Protected/DRM windows, some UWP apps, and minimized windows may return a blank frame or placeholder.
- The preview card is intentionally click-through and never takes focus; clicking or scrolling on it has no effect.

## Start at login

### Toggle is on, but BloodDock does not start after login

Inspect the generated entry:

```sh
cat ~/.config/autostart/blooddock.desktop
```

- Confirm `Hidden=false` and `X-GNOME-Autostart-enabled=true`.
- Confirm the `Exec=` path exists and is executable:
  - `/usr/bin/BloodDock` for packaged installs
  - `~/.local/bin/BloodDock` for `./install.sh` source installs
- Your desktop environment must support XDG autostart entries (`~/.config/autostart`).
- If the Exec path is wrong, toggle the switch off and on again after fixing the launcher location, or edit the file manually.

### Turning start at login off leaves a file

Disabling rewrites the entry with `Hidden=true` and `X-GNOME-Autostart-enabled=false` instead of deleting it. Remove `$XDG_CONFIG_HOME/autostart/blooddock.desktop` manually if you prefer no file at all.

## Wayland and XWayland

- BloodDock opens an X11 window through XWayland in Wayland sessions.
- Global window placement/raise requests are subject to your compositor's XWayland policy.
- With workspace filtering enabled, BloodDock disables its `/proc` process-name fallback so apps from other workspaces are not pulled in from process names alone.
- For native Wayland-only applications with no XWayland window, running detection depends on the fallback and may be incomplete.

## Performance

- Idle wakeups are capped by the runner's 250 ms wait interval, plus the 1 s running-window poll and, while auto-hide is active, the 60 ms pointer/edge check.
- The 16 ms animation timer is declared only while the dock is actively sliding; it disappears after the animation finishes.
- Persistent high CPU usually indicates many running apps/processes on Wayland fallback, a stuck pointer/animation timer, or a duplicate process. Check with:

```sh
pgrep -a BloodDock
ps -o pid,pcpu,pmem,etime,args -p "$(pgrep -x BloodDock | head -1)"
```

## Updates

### Update check fails

- The check needs network access to `api.github.com` and either `curl` or `wget` on `PATH`.
- Status `Update check failed` means the request failed, timed out (8 s), or the release JSON did not contain the expected assets.
- Try **Check for updates** again after fixing connectivity; transient files live in `~/.config/blooddock/update-check.*`.

### Install update fails

- Installation uses `pkexec`, so a polkit authentication dialog is required and the system package manager (`apt-get`/`dpkg`, or `dnf`/`yum`/`zypper`) must exist.
- Checksum mismatches abort before installation; the downloaded package and `SHA256SUMS` are verified with `sha256sum -c` inside the config directory.
- Details are written to `~/.config/blooddock/update-install.log` and a short reason to `update-install.error`; the Updates card shows the error reason.
- If the release does not contain both `.deb` and `.rpm` assets plus `SHA256SUMS`, the updater reports that no downloadable package is available.
- On success BloodDock schedules a relaunch through its launcher after about one second; if the launcher is missing, restart BloodDock manually.

## Build and packaging problems

- **`blood` not found**: source the environment or install the Blood toolchain.
- **Native headers missing**: make sure the dependency bundle contains X11/Xext headers and `dev-env.sh` points at it.
- **`rpmbuild` / `dpkg-deb` missing**: install the `rpm`/`rpm-build` and `dpkg-dev` packages before running `packaging/build-packages.sh`.
- **`blood test` fails with a transient emulator crash**: rerun once; native runs are stable.
- **Binary cannot find `libwgpu_native.so`**: run through the package wrapper or `source dev-env.sh` before `./run.sh` from a source checkout. Packaged builds set `RUNPATH=$ORIGIN` when `patchelf` is available and the wrapper also exports `LD_LIBRARY_PATH`.
- **Package script RUNPATH**: install `patchelf` to stamp `RUNPATH=$ORIGIN`; if it is absent the script still builds packages and the wrapper's `LD_LIBRARY_PATH` fallback finds the bundled library.
