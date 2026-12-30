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

### “GLIBC_2.xx not found” or immediate illegal instruction

Release packages before 1.7.2 were built on a newer Ubuntu runner (`ubuntu-latest`, glibc 2.42) without a generic CPU target. On older distributions the loader reports `GLIBC_2.42 not found`; on CPUs without AVX2/BMI2 the process stops with `SIGILL` (illegal instruction). BloodDock 1.7.2 and newer packages are built on Ubuntu 24.04 with `BLOOD_CPU=generic` (glibc 2.39+, baseline x86-64). On older-glibc systems, build from source.

### Release package starts and exits immediately

Run the wrapper in a terminal to see errors:

```sh
/usr/bin/BloodDock
```

Check that the package installed both `BloodDock` and `libwgpu_native.so` under `/usr/lib/blooddock` or `/usr/lib64/blooddock`, and that `libX11`/`libXext` are present. The wrapper chooses the correct lib directory automatically.

### Windows does not start or shows an error dialog

Startup failures are appended to `%APPDATA%\blooddock\blooddock.log` and shown in a native error dialog; `BloodDock is already running.` is logged without a popup. Inspect the log:

```powershell
Get-Content "$env:APPDATA\blooddock\blooddock.log" -Tail 40
```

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

- **Pinned app missing**: on Linux check `~/.config/blooddock/apps.conf`; on Windows check `%APPDATA%\blooddock\apps.conf`. Each line is an app id/stem (for example `firefox` or Calculator's `calculator`), not a full path. Use **Preferences → Pinned Applications** to add/remove/reorder apps.
- **Newly installed app not listed**: BloodDock scans applications at startup; restart it after installing apps. On Windows this scans Start Menu `.lnk` shortcuts and packaged UWP/Microsoft Store apps from `AppsFolder`.
- **Generic monogram tile instead of an icon**: on Linux the icon theme does not provide a decodable PNG or usable SVG for that desktop entry or running window class. Running-only windows try candidates derived from their WM_CLASS (full class, dotted component, `.desktop`-stripped and `-bin`/`.bin` names). Install an icon-theme PNG or a `.png` in a standard hicolor size (16–256 px) or `/usr/share/pixmaps`; SVG-only themes are rasterized only when `rsvg-convert` (for example the `librsvg2-bin` package) is on `PATH`, with results cached under `~/.cache/blooddock`. Broken symlinks are skipped and the next candidate is tried. On Windows, app icons come from the shortcut, the actual running executable, or the hosted UWP package AUMID and are cached as `%APPDATA%\blooddock\icons\icon-*.png`; if an app exe has no icon resource, Windows' generic executable icon is shown instead of a monogram. Delete the `icons` folder to force a clean refresh if a custom icon changed.
- **Running app not shown as running**: on Linux running windows are matched by EWMH class/desktop-entry aliases; some apps need the `.desktop` `StartupWMClass`. On Windows running windows are matched by normalized process/class key (with alias matching from Start Menu shortcut names/arguments), or by normalized window title for UWP `ApplicationFrameWindow` and top-level `CoreWindow` apps; shell hosts such as Start Menu, Search, Text Input, and Lock remain ignored.
- **Workspace filtering hides an app**: if **Show only the current workspace's running apps** is on, running-only apps and indicators appear only for windows on the current EWMH desktop on Linux or current virtual desktop on Windows (sticky windows and pinned apps remain).

## Preferences

### Preferences changes do not stick

- Changes made in Preferences save automatically to `~/.config/blooddock/settings.conf` on Linux or `%APPDATA%\blooddock\settings.conf` on Windows.
- Manual edits to `settings.conf` or `apps.conf` require restarting BloodDock.
- Out-of-range values are clamped on load; malformed values fall back to defaults.
- **Reset to defaults** restores default settings and disables start at login.
- **No feedback when clicking dock icons:** check **Preferences → Behavior → Clicks → Click effect**; **Off** disables press and click feedback while leaving launch, focus, and minimize actions active. The other styles (Ripple, Glow, Spring, Tactile) only animate while the click occurs.

### Vertical dock action strip looks clipped

Update to the current build: vertical action menus widen the dock to `144 px` while open so all buttons and labels are visible inside the pill. If it still clips, check for a stale installed binary (`which BloodDock`, package version) or a modified binary outside the release.

### Settings window appears in an odd place

On Linux Preferences is positioned with EWMH `_NET_MOVERESIZE_WINDOW`. Some window managers ignore that request for certain window types; move the window manually. The dock still stays visible as a live preview regardless of position. On Windows Preferences and the preview card follow the dock monitor's DPI scale. The sidebar Preferences window's Appearance and Placements pages include a live dock preview, and the Previews page explains the auto-hide preview behavior and minimized-window frame cache.

## Hover window preview

### Preview card does not appear

- Rest the pointer on an icon for the configured **Preview delay** (350 ms by default) in **Preferences → Previews**. Moving between icons restarts the delay; **Show previews when hovering an app** can turn previews off entirely, and **0 ms** shows the card immediately.
- The preview is suppressed while the action strip, Preferences, or a hidden dock is active. With classic auto-hide or intelligent auto-hide, an open preview card keeps the dock visible while the pointer is over the card, so moving from the dock icon onto the card does not hide the dock or dismiss the preview. Opening or closing Preferences or the action strip clears hover state, so a preview does not reappear with the pointer elsewhere.
- Closed pinned apps show no preview card. A running app with no open window shows **Running in background** / **No open window**. Minimized windows are included and show their latest captured frame with a **Minimized** badge; clicking the tile restores/focuses the window. If a minimized or hidden window has no cached frame yet (for example a protected or unresponsive window), the tile falls back to **Minimized or hidden**.
- Apps with several windows show all of their open windows at once as live thumbnail tiles; there are no paging arrows. One tile is large, and larger window counts grow columns/rows and shrink tiles to keep every window visible. Click a tile to focus that window; clicking anywhere outside the card dismisses it.

### Thumbnail is blank, frozen, or only updates slowly

- Thumbnails refresh while the preview card is visible: one tile per 50 ms tick (~20 fps), rotating through the app's windows, so a single window updates at ~20 fps and many windows share the capture budget. Capture size matches the displayed tile dimensions. On Linux it captures each X11 window drawable; on non-composited X11 desktops, parts of a window covered by other windows (including the preview card itself) may show stale or dark pixels. Enabling the desktop compositor gives the cleanest capture.
- Minimized or hidden windows use a small per-window preview cache (16 entries) primed by a synchronous poll-time pass once per poll (skipped while a preview card is open) from responsive visible windows. Windows captures the foreground window first, then up to one more uncached window, skips hung windows with `IsHungAppWindow`, and bounds responsiveness checks to four 25 ms `SendMessageTimeoutW` pings per poll; Linux scans viewable EWMH client windows and prunes closed entries. A dock-triggered minimize captures a frame before minimizing. The cached frame is the last visible capture, so it may lag behind content that changed immediately before minimizing; a window minimized externally before any cache pass has no frame and falls back to **Minimized or hidden**.
- On Windows capture is best-effort through `PrintWindow` with a screen-DC fallback. Protected/DRM windows, some UWP apps, and unresponsive or never-captured minimized windows may return a blank frame or placeholder.
- The preview card is interactive without stealing focus: clicking a tile focuses or restores that window, clicking anywhere outside the card dismisses it, and hovering the card keeps it open while you move from the dock icon. With auto-hide or smart-hide the dock stays visible while the card is active; the card fades out after focusing a window, or after leaving both the dock and preview for the grace period.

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

On Linux, disabling rewrites the entry with `Hidden=true` and `X-GNOME-Autostart-enabled=false` instead of deleting it. Remove `$XDG_CONFIG_HOME/autostart/blooddock.desktop` manually if you prefer no file at all. On Windows, disabling removes `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\BloodDock.lnk` and any legacy `BloodDock.cmd`.

## Wayland and XWayland

- BloodDock opens an X11 window through XWayland in Wayland sessions; a native Wayland layer-shell backend is not implemented yet.
- Global window placement/raise requests are subject to your compositor's XWayland policy.
- With workspace filtering enabled, BloodDock disables its `/proc` process-name fallback so apps from other workspaces are not pulled in from process names alone.
- For native Wayland-only applications with no XWayland window, running detection depends on the fallback and may be incomplete.

## Performance

- Idle wakeups are capped by the runner's 1 s wait interval, the 1 s running-window poll, and, while auto-hide is active, the 60 ms pointer/edge check. With intelligent auto-hide, overlap checks on that 60 ms timer reuse a native cache invalidated immediately by window move/visibility events, with a 1 s expiry as a fallback, so idle checks stay cheap.
- The 16 ms animation timer is declared only while the dock is actively sliding; it disappears after the animation finishes.
- Persistent high CPU usually indicates many running apps/processes on Wayland fallback, a stuck pointer/animation timer, or a duplicate process. Check with:

```sh
pgrep -a BloodDock
ps -o pid,pcpu,pmem,etime,args -p "$(pgrep -x BloodDock | head -1)"
```

## Updates

The update controls live in **Preferences → About → Updates** (current version, **Latest release**, **Check for updates**, **Install update**, **Relaunch BloodDock**, the progress panel, **What's New**, and **Check for updates on startup**).

### Update check fails

- On Linux the check needs network access to `api.github.com` and either `curl` or `wget` on `PATH`; transient files live in `~/.config/blooddock/update-check.*`.
- On Windows the hidden `update-check.ps1` helper needs network access to `api.github.com` and PowerShell; transient files live in `%APPDATA%\blooddock\update-check.*` (`update-check.error` holds the failure detail).
- Status `Update check failed` means the request failed, timed out, or the release JSON did not contain the expected assets.
- Try **Check for updates** again after fixing connectivity; `BLOODDOCK_UPDATE_API_URL` can point checks at a local fixture server for testing.

### Install update fails

- **Linux:** installation uses `pkexec`, so a polkit authentication dialog is required and the system package manager (`apt-get`/`dpkg`, or `dnf`/`yum`/`zypper`) must exist. Checksum mismatches abort before installation; the downloaded package and `SHA256SUMS` are verified with `sha256sum -c` inside the config directory. Details are written to `~/.config/blooddock/update-install.log` and a short reason to `update-install.error`; the Updates card shows the error reason. On success the Updates card shows **Installed and verified** with a **Relaunch BloodDock** button; clicking it exits BloodDock and schedules the detached launcher restart after about two seconds. If the launcher is missing, restart BloodDock manually.
- **Windows:** the hidden `update-install.ps1` helper streams the portable ZIP and `SHA256SUMS` into a temporary folder while reporting progress, verifies SHA-256 with `Get-FileHash`, extracts the ZIP, and writes `ready` plus `update-install.rc=0`. It then waits without a timeout for BloodDock to exit: click **Relaunch BloodDock**, after which the helper replaces the install folder files and starts the new `BloodDock.exe`. Failures are written to `%APPDATA%\blooddock\update-install.error` and `update-install.log`; the Updates card shows the short error reason.
- If the release does not contain the expected platform assets plus `SHA256SUMS`, the updater reports that no downloadable package is available.

## Build and packaging problems

- **`blood` not found**: source the environment or install the Blood toolchain.
- **Native headers missing**: make sure the dependency bundle contains X11/Xext headers and `dev-env.sh` points at it.
- **`rpmbuild` / `dpkg-deb` missing**: install the `rpm`/`rpm-build` and `dpkg-dev` packages before running `packaging/build-packages.sh`.
- **`blood test` fails with a transient emulator crash**: rerun once; native runs are stable.
- **Binary cannot find `libwgpu_native.so`**: run through the package wrapper or `source dev-env.sh` before `./run.sh` from a source checkout. Packaged builds set `RUNPATH=$ORIGIN` when `patchelf` is available and the wrapper also exports `LD_LIBRARY_PATH`.
- **Package script RUNPATH**: install `patchelf` to stamp `RUNPATH=$ORIGIN`; if it is absent the script still builds packages and the wrapper's `LD_LIBRARY_PATH` fallback finds the bundled library.
- **Linux smoke test fails under Xvfb**: install `xvfb`, `xfwm4`, `xterm`, `x11-apps`, and `mesa-vulkan-drivers` (lavapipe); run `SMOKE_DEBUG=1 bash tests/linux_smoke.sh ./BloodDock` for diagnostics.
- **Windows portable ZIP**: run `powershell -ExecutionPolicy Bypass -File .\packaging\build-windows.ps1` from the repo root (prefix Blood/LLVM to `PATH`). The script writes `dist\BloodDock-<version>-windows-x64.zip` and checks the Blood GUI subsystem in CI.

## Updates and Relaunch

- **The progress panel stays on Installing for a while:** on Linux the system package manager is still running behind `pkexec`; finish the authentication dialog or wait for the package transaction. On Windows extraction of the ZIP is still in progress. The helper writes `ready` only after verification and extraction complete.
- **Relaunch BloodDock seems to do nothing:** on Linux BloodDock exits and the launcher starts the new binary after about two seconds; on Windows the helper is still copying the staged files. Check the taskbar/process list for the new instance and inspect `update-install.log` in the config directory. If the helper is still waiting for an old process, close any remaining BloodDock window.
- **No What's New highlights:** the GitHub release body was empty or contained only headings/links; the card still appears with a fallback pointing to the GitHub release. Publish release notes in the GitHub release body to populate highlights.
