# Architecture

BloodDock is a single Blood application compiled to a native Linux executable with one C companion compiled into the same process. There is no helper daemon or shell polling subprocess.

## Source layout

| Path | Responsibility |
|---|---|
| `main.blood` | Window definitions, messages, state, dock/menu/Preferences/hover-preview UI, drag-reorder wiring, placement, auto-fit, auto-hide, animation ticks, updater UI, app actions |
| `dock_model.blood` | Pure desktop-entry parsing, application IDs, default pins, class matching, zoom curves, shell quoting, version/updater JSON and checksum parsing, update asset selection, hover-preview dwell/window-choice/card-position helpers, drag-reorder target clamping |
| `dock_preview.blood` | `PreviewState` presentation state and reset helper for the floating hover-preview card |
| `dock_settings.blood` | `Settings` struct, clamping, parse/format, theme colors, dock geometry and split sizing, animation curves, hide-delay tick conversion |
| `dock_runtime.blood` | Config file I/O, Linux desktop/icon discovery (including optional SVG fallback), Windows Start Menu/UWP discovery, EWMH/Win32 bridge FFI, running-window sync, launcher actions, autostart and update helpers |
| `dock_model_tests.blood` | Pure unit tests for the model, settings, curves, geometry, preview state, drag targets, and helper text |
| `native/dock_x11.c` | Native Linux X11/EWMH helper linked into the Blood binary, with safe stubs for Windows-only hooks |
| `native/dock_win.c` | Native Windows Win32 helper (dock window, snapshots, Start Menu/UWP apps and icons, virtual-desktop filtering, launch, Startup `.lnk`, premultiplied updater workers, preview capture) |
| `package.blood`, `workspace.blood`, `package.lock`, `blood-lint.json` | Blood package/workspace metadata, FFI link configuration, and lint allowlist |
| `tests/` | Linux Xvfb/xfwm4/lavapipe live smoke script and Python inspector, Windows live smoke script, plus the Linux/Windows FFI/link/version/CI parity gate |
| `.github/workflows/ci.yml` | Linux build/package/smoke CI and Windows check/test/build/subsystem CI |
| `vendor/` | Vendored Blood UI workspace packages (`ui`, `ui.app`, `ui.tokens`, etc.) |
| `packaging/` | Debian/RPM build script, wrapper, desktop entry, AppStream metainfo, RPM spec, Windows PowerShell build/install scripts |
| `assets/` | Brand icons and README preview image |
| `docs/` | Full documentation (this directory) |
| `run.sh`, `install.sh`, `dev-env.sh` | Launch, local menu/launcher install, and local build environment helpers |

## Package graph

`package.blood` defines:

- entry namespace: `blooddock.main`
- pinned dependency versions: `ui`, `ui.app`, `ui.tokens`, and Blood-source `image`
- FFI symbols matching `bd_*`
- Linux linkage with `native/dock_x11.c`, `-std=c23`, and `X11`, `Xext`, `m`

The workspace file includes the repository root and vendored UI packages. The vendored packages should be treated as library code; application changes live in the top-level Blood files and `native/dock_x11.c`.

## UI and event loop

`main.blood` uses the vendored runner (`ui.app.Runner`) with three `Win` values:

- `Main` — override-redirect dock window, `FloatingPanel` with `NoKey` focus
- `Settings` — standard Preferences window, created on demand
- `Preview` — optional borderless hover-preview card, `FloatingPanel` with `NoKey` focus and `ignores_mouse`; declared only while hovering or visible, hidden until the 350 ms dwell elapses

The main function opens the runner and loops on `r.next(mut s, shell, draw, on)`.

- `shell(s, sh)` declares windows and timers:
  - `poll` every 1000 ms → `Msg.Tick`
  - `autohide` every 60 ms while auto-hide is active → `Msg.Watch`
  - `anim` every 16 ms only while `anim_active` → `Msg.AnimTick`
  - `preview` every 33 ms only while hovering or previewing → `Msg.PreviewTick`
  - X11 pointer fd from `bd_watch_pointer` → `Msg.Watch`
- `draw(win, s, v)` renders the dock, action strip, Preferences, or hover preview.
- `on(mut s, msg, cmds)` updates state immediately in response to UI/events.
- The post-turn loop in `main()` performs side effects that need the runner or native display: initial placement, pending app actions, settings persistence/application, autostart writes, animated placement frames, running-window polling, auto-hide decisions, Preferences placement, dock sizing updates, and hover-preview dwell/capture/placement updates.

Pinned icon reordering uses `Press`/`Hover`/`Release` messages: dragging past 7 px activates drag mode, `drag_reorder_target` maps movement along the dock axis to a clamped pinned index, and `Pending.Reorder` rewrites the dock order and `apps.conf`. Preferences → Pinned Applications emits `Msg.ReorderPin(from, to)` for the Up/Down buttons.

### Placement and edge geometry

`place_dock` queries the window's visible work area and frame rectangle, computes the window size from `dock_w_split_px`/`dock_h_split_px`, and positions the dock along the selected edge with the configured margin and alignment.

Before sizing the dock, `place_dock` calls `Settings.fitted(pinned, total, available_edge)` using the visible screen edge length. When `auto_adjust` is enabled and content would exceed 90% of the edge, it reduces spacing first and then icon size (down to 20 px); the result is stored in `State.fit` and used consistently for icon layout, window sizing, and menu-open sizing so menus also stay within the screen edge.

It also computes two control rectangles used by auto-hide:

- **keep zone** — area near the dock/edge where the pointer prevents hiding
- **trigger strip** — edge strip (`edge_trigger` px thick) that reveals a hidden dock

`show_x/show_y/show_w/show_h` always record the visible resting rectangle, so overlap checks remain stable while the dock is hidden or animating.

Vertical docks use `bar_w_vertical_px` (icon holder + gutter + padding) while icons are shown. When the action strip opens, `dock_w_split_px` expands the window to at least `144 px` so the `112 px` buttons keep `16 px` pill margins and stay fully visible. Horizontal action strips similarly expand to at least `460 px`.

### Animation engine

`dock_anim_curve(style, p)` maps normalized progress `0..1` to an eased curve:

- Glide: smoothstep `p²(3 − 2p)`
- Spring: ease-out-back polynomial with a slight overshoot (extends the travel direction)
- Snappy: `1 − (1 − p)⁴`
- Instant: step at completion

`dock_anim_offset(from, target, style, p)` interpolates between offsets. State tracks:

- `anim_offset` — current displayed progress (`0` shown, `1` hidden, may overshoot for Spring)
- `anim_from`, `anim_goal` — current segment start and target offsets
- `anim_start_ns` — monotonic timestamp when the current segment started
- `anim_active` — whether the 16 ms timer is declared
- `anim_due` — set by `Msg.AnimTick`

Animation progress is derived from monotonic time (`ui.WindowHost.now_ns()`) rather than assuming each timer tick is exactly 16 ms, so the configured `anim_ms` duration stays accurate even when frame callbacks are delayed.

`set_dock_hidden` starts a new segment from the current visual offset whenever the logical hidden target changes, so reversing mid-flight is continuous. `snap_dock_anim` applies the initial hidden/shown state at startup without animating. `place_dock` interpolates between the shown and fully hidden coordinates using `anim_offset`; while Preferences is open the dock is forced to its shown position for live preview.

Idle CPU stays low because the 16 ms timer exists only while `anim_active` is true and is pruned once the curve reaches its target.

### Hover window preview

Hovering an icon records `hover_idx`; `update_preview` watches the pointer dwell and drives the `Preview` window.

Pure helpers in `dock_model.blood`:

- `preview_delay_ms()` (350 ms) and `preview_dwell_ready(now_ns, since_ns)`
- `preview_eligible(proc_running, window_count)` - only running processes or apps with open windows are preview candidates; closed pinned apps are excluded
- `preview_window_choice(windows, active)` — prefers the app's active EWMH window, else its first window, else `0`
- `preview_card_pos(...)` — positions the fixed 320×252 card 10 px above/below horizontal docks or beside vertical docks, centered on the hovered icon along the dock axis and clamped inside the visible screen with an 8 px margin

The preview presentation fields (visible flag, app/target window, title/placeholder, frame flag, image id, placement origin, dwell due/next timestamps) live in the `PreviewState` struct in `dock_preview.blood`; `PreviewState.new()` initializes them and `PreviewState.hide()` clears all presentation fields. Moving to another icon hides the current card and restarts the dwell; leaving the dock, opening the action strip or Preferences, or hiding the dock clears the hover/preview state immediately (including resetting stale hover so a preview cannot reappear after Preferences closes). `dock_runtime.blood` keeps each app's `active_win` updated from the snapshot so the preview chooses the right window; a multi-window picker is not implemented yet, so apps with several windows show the active window or the first open window.

`Preview` is declared conditionally as a `FloatingPanel` with `NoKey` focus and `ignores_mouse`, hidden until ready. The post-turn loop calls `refresh_preview` on first show and every 33 ms (~30 fps) thereafter, updates the uploaded 296×166 thumbnail image through `replace_image` on the same image slot, and calls native `bd_place_preview` to move, shape, raise, and make the card click-through without stealing focus. Minimized/hidden windows show placeholder text instead of a stale frame; closed pinned apps are excluded by `preview_eligible`, while a running app without an open window shows a background/no-window placeholder.

On Windows the vendored D3D12 host reuses the uploaded texture when dimensions match and keeps a persistent upload staging buffer (`image_stage`) instead of allocating a new staging buffer and texture every preview frame. On Linux the vendored WGPU host mirrors that behavior: `ui_gpu_upload_image` writes into the existing slot texture through the ordered queue when dimensions match, reusing the texture, view, and bind group instead of creating a new texture per preview frame.

Native capture functions:

- `bd_place_preview(x, y, w, h, r)` — finds the preview window by title, applies the rounded shape and empty XShape input region, moves and raises it
- `bd_preview_title(win, out, cap)` — reads `_NET_WM_NAME` (UTF-8) with `WM_NAME` fallback, trims controls, and returns UTF-8 bytes
- `bd_preview_capture(win, out, cap, w, h)` — captures the X11 window drawable with `XGetImage`, aspect-fits it into the output with a dark letterbox, returns `0` for unmapped/iconic/hidden windows, and on non-composited displays reuses the previous frame where the preview card itself obscures the window

On Windows the same FFI functions use topmost `SetWindowPos`/rounded region placement, `GetWindowTextW` for titles, and a best-effort `PrintWindow` capture with cached GDI target/source bitmaps and device contexts plus a screen-DC `StretchBlt` fallback. Preview and Preferences placement use the dock monitor's DPI scale, and overlap checks normalize window rectangles against that scale on mixed-DPI desktops.

### Auto-hide logic

- The auto-hide timer runs at 60 ms only while `auto_on` is true.
- On each watch tick while Preferences is closed:
  - If hidden: reveal when the pointer enters the trigger strip, or when intelligent auto-hide sees no overlap.
  - If visible: check pointer against the keep zone; when outside, record `hide_since_ns` and request hiding once `hide_delay_ns(hide_delay_ms)` has elapsed on the monotonic clock.
- `smart_hide` overlap state is checked by `bd_window_overlaps` on each 1 s poll, when auto-hide settings change, and when Preferences closes.
- Opening Preferences clears the hidden target, resets the delay counter, and pauses auto-hide; closing Preferences applies placement again and resumes normal watch behavior.

## Settings model

`Settings` lives in `dock_settings.blood`. `parse_settings` starts from defaults, reads `key=value` lines, ignores unknown keys and malformed numeric entries (boolean keys treat `true`/`1` as true and any other value as false), then calls `Settings.clamped()` to enforce ranges and the mutual exclusion between `auto_hide` and `smart_hide`. `format_settings` writes a commented, stable key order.

New settings must be added consistently in:

1. `Settings` fields and defaults
2. `Settings.clamped`
3. `parse_settings`
4. `format_settings`
5. unit tests in `dock_model_tests.blood`
6. `main.blood` message/state/UI wiring
7. this documentation

## Desktop application and icon discovery

`dock_runtime.blood` scans XDG application directories, parses desktop entries, filters non-launchable/hidden entries, and resolves icons through standard icon roots and themes. Icon lookup tries each candidate path and decodes candidate-by-candidate; broken theme symlinks simply fall through to the next size/theme instead of producing a missing icon. After PNG candidates, an optional SVG fallback rasterizes matching `.svg` icons with `rsvg-convert` at 128×128 and caches the PNG under `~/.cache/blooddock`; if the converter is absent or fails, the lookup falls through. If no icon decodes, the dock draws a colored monogram tile.

On Windows, discovery scans Start Menu `.lnk` shortcuts (deduplicated by executable as before) plus packaged UWP/Microsoft Store entries from the `AppsFolder` shell namespace. Only AppsFolder entries whose AppUserModelID contains `!` are treated as UWP entries; they launch through `explorer.exe shell:AppsFolder\<AUMID>`, get stable title-based stems/class keys, and extract a 256 px icon using the combined AppsFolder absolute PIDL. Desktop AppsFolder duplicates are skipped so the app table stays within its 256-entry bound.

Running applications are matched by EWMH class/aliases on Linux and by normalized process/window-class keys or normalized UWP window titles on Windows, with unpinned running-only apps appended after pinned apps and removed once closed. Windows app rows carry an alias column (`WinAppEntry.aliases`) covering target executable, shortcut display name, and executable arguments; running-only windows with no matching row resolve icons through `bd_win_window_icon` (actual process executable, hosted UWP package AUMID via `GetApplicationUserModelId` + `IShellItemImageFactory`, or hosted-process fallback), cached as `icons\icon-*.png`. Linux running-only windows without a desktop entry try `running_icon_candidates` (full class, dotted component, `.desktop`/wrapper-stripped names) against the icon theme before a monogram fallback. Windows Start Menu shortcuts extract icons from the `.lnk` itself, and top-level UWP `CoreWindow` apps are included while shell hosts (Start/Shell/Search/TextInput/Lock/Cortana) are filtered.

## Native X11/EWMH helper

`native/dock_x11.c` maintains one persistent `Display` connection reused from the UI thread.

Key functions:

- `bd_force_x11` — clears Wayland client selection variables when `DISPLAY` is usable
- `bd_find_window` — finds the override-redirect dock window by title
- `bd_move_raise` — positions and raises the dock window
- `bd_shape` — clips the window to a rounded rectangle with XShape
- `bd_place_settings` — moves the Preferences window with `_NET_MOVERESIZE_WINDOW`
- `bd_place_preview`, `bd_preview_title`, `bd_preview_capture` — borderless hover-preview placement/click-through, UTF-8 window title lookup, and live window-drawable thumbnail capture
- `bd_query` — snapshots `_NET_ACTIVE_WINDOW` and `_NET_CLIENT_LIST` (with ICCCM fallback), ignoring docks/desktops/toolbars/popups/skip-taskbar windows and outputting `A <active>` plus `W <window> <class>` lines
- `bd_set_workspace_only` — toggles desktop filtering; when enabled, `bd_query` compares each window's `_NET_WM_DESKTOP` against `_NET_CURRENT_DESKTOP`, keeping sticky (`0xFFFFFFFF`) and unknown-desktop windows
- `bd_window_overlaps` — checks whether any visible normal window overlaps a given root rectangle, accounting for `_NET_FRAME_EXTENTS`; workspace filtering applies only when `bd_set_workspace_only` is enabled, matching Windows; used by intelligent auto-hide
- `bd_watch_pointer`, `bd_pointer_inside` — X11 pointer enter/leave watch and pointer/keep-zone queries
- `bd_focus`, `bd_minimize`, `bd_close` — EWMH/ICCCM window actions
- `bd_query_procs` — `/proc` fallback used on Wayland/XWayland when workspace filtering is off
- `bd_update_check_start` — detached shell worker that queries the GitHub latest-release API (curl, wget fallback) and writes JSON/exit-code files
- `bd_update_install_start` — detached shell worker that downloads the selected package and `SHA256SUMS`, verifies the checksum with `sha256sum`, installs through `pkexec` (`apt-get`/`dpkg` or `dnf`/`yum`/`zypper`), and writes result/error/log files

## Updater

`dock_model.blood` provides pure helpers: `parse_version`, `version_newer` (major/minor/patch comparison), `parse_release_info` (extracts `tag_name` and `.deb`/`.rpm`/`.zip`/`SHA256SUMS` asset URLs), `update_asset_url` (platform/package selection), `checksum_for_asset`, and `choose_package_kind`.

`main.blood` starts an automatic background check once after startup when `update_auto_check` is enabled, and polls the rc files during the 1 s existing poll. Manual **Check for updates** / **Install update** buttons set request flags processed by the post-turn loop. On Linux, install success sets a pending-restart flag; the post-turn loop calls `restart_dock()` (detached relaunch via the installed launcher) and requests the runner quit. On Windows, the hidden PowerShell install helper writes `update-install.rc` = `0` as a handoff, waits for the dock process to exit, replaces files in the install folder from the extracted ZIP, and relaunches `BloodDock.exe` itself, so main does not run the Linux `restart_dock()` path. State files live in the config directory (`%APPDATA%\blooddock` on Windows): `update-check.ps1/.rc/.json/.error`, `update-install.ps1/.rc/.error/.log`, `update-package.url`, `update-sums.url`, and `update-kind`. The API URL can be overridden with `BLOODDOCK_UPDATE_API_URL` for fixture testing on both platforms.

## Windows 11 backend

On Windows the UI uses the vendored `ui` Win32/DirectComposition host. `native/dock_win.c` implements all `bd_*` symbols: DPI-scaled topmost placement (`SetWindowPos`), rounded shape handling (DirectComposition premultiplied alpha with no 1-bit GDI region when `BloodUiDComp` is present, rounded region fallback otherwise, plus `BloodUiRoundRadius` hit-test corners), pointer polling via `GetCursorPos`, `EnumWindows` snapshots/overlap checks, `IVirtualDesktopManager` workspace filtering, focus/minimize/close actions, Start Menu `.lnk` plus packaged AppsFolder UWP discovery and combined-PIDL icon caching, window icon resolution (`bd_win_window_icon`), `ShellExecuteW` launching via `<config>/launch.txt` (including `explorer.exe shell:AppsFolder\...` for UWP), Startup `.lnk` creation via `IShellLinkW`, hidden PowerShell updater workers, a native fatal-error message box, and best-effort hover-preview capture (`PrintWindow` with cached GDI buffers and a screen-DC fallback). `BloodDock.exe` links with `/SUBSYSTEM:WINDOWS` so launching it never opens a console, and floating panel windows opt out of the DWM system backdrop so the area outside the rounded corners stays transparent. `dock_runtime.blood` branches on `OS=Windows_NT` for `%APPDATA%\blooddock` config, Windows app discovery/default pins, `.lnk` autostart, and Windows ZIP updates; fatal startup errors are appended to `%APPDATA%\blooddock\blooddock.log` and shown in a native dialog, while already-running launches are logged without a popup.

## Autostart

`autostart_desktop_text` builds a deterministic XDG desktop entry. `set_autostart` writes it under `$XDG_CONFIG_HOME/autostart/blooddock.desktop`. `autostart_exec_path` prefers `/usr/bin/BloodDock` (packaged install), then `~/.local/bin/BloodDock` (local `install.sh`), then the current executable path. `autostart_is_enabled` treats the entry as active only when it contains `[Desktop Entry]` and lacks `Hidden=true`.

On Windows, `bd_win_autostart_set` creates/removes `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\BloodDock.lnk` via `IShellLinkW` pointing at the running executable, deletes the legacy `BloodDock.cmd`, and `bd_win_autostart_enabled` checks the `.lnk` (or a legacy enabled `.cmd` marker for migration).

## Packaging

`packaging/build-packages.sh` stages the release binary, `libwgpu_native.so`, wrapper, desktop entry, metainfo, icons, license, README, CHANGELOG, and docs, then:

- sets `RUNPATH` to `$ORIGIN` with `patchelf` when available
- builds the `.deb` with `dpkg-deb`
- builds the `.rpm` with `rpmbuild` and the checked-in spec
- writes `SHA256SUMS`

`packaging/build-windows.ps1` runs check/tests, builds `BloodDock.exe`, stages it with `assets`, `docs`, docs/installer, and `version.txt`, then creates `dist/BloodDock-<version>-windows-x64.zip`. `packaging/install-windows.ps1` installs into `%LOCALAPPDATA%\Programs\BloodDock`, creates a Start Menu shortcut, writes an HKCU uninstall entry pointing at the copied script, and supports `-Uninstall` to remove shortcuts, Startup entries, registry key, and install folder.

The shell wrapper probes both `lib/blooddock` (Debian layout) and `lib64/blooddock` (RPM layout), exports `LD_LIBRARY_PATH`, and execs the real binary.
