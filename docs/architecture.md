# Architecture

BloodDock is a single Blood application compiled to a native Linux executable with one C companion compiled into the same process. There is no helper daemon or shell polling subprocess.

## Source layout

| Path | Responsibility |
|---|---|
| `main.blood` | Window definitions, messages, state, dock/menu/Preferences/hover-preview UI, drag-reorder wiring, placement, auto-fit, auto-hide, animation ticks, updater UI, app actions |
| `dock_model.blood` | Pure desktop-entry parsing, application IDs, default pins, class matching, zoom curves, shell quoting, version/updater JSON and checksum parsing, update asset selection, hover-preview dwell/grid-layout/tile-hit/card-position helpers, drag-reorder target clamping |
| `dock_preview.blood` | `PreviewState` and `PreviewItem` presentation state, fade ramps, and reset helpers for the all-windows hover-preview card |
| `dock_settings.blood` | `Settings` struct, clamping, parse/format, theme colors, dock geometry and split sizing, animation curves, hide-delay tick conversion |
| `dock_runtime.blood` | Config file I/O, Linux desktop/icon discovery (including optional SVG fallback), Windows Start Menu/UWP discovery, EWMH/Win32 bridge FFI, running-window sync, launcher actions, autostart and update helpers |
| `dock_model_tests.blood` | Pure unit tests for the model, settings, curves, geometry, preview state, drag targets, and helper text |
| `native/dock_x11.c` | Native Linux X11/EWMH helper linked into the Blood binary, with safe stubs for Windows-only hooks |
| `native/dock_win.c` | Native Windows Win32 helper (dock window, snapshots, Start Menu/UWP apps and icons, virtual-desktop filtering, launch, Startup `.lnk`, premultiplied updater workers, preview capture) |
| `package.blood`, `workspace.blood`, `package.lock`, `blood-lint.json` | Blood package/workspace metadata, FFI link configuration, and lint allowlist |
| `tests/` | Linux Xvfb/xfwm4/lavapipe live smoke script and Python inspector, Windows live smoke script, plus the Linux/Windows FFI/link/version/CI parity gate |
| `.github/workflows/ci.yml` | Linux build/package/smoke CI and Windows check/test/build/subsystem CI |
| `vendor/` | Vendored Blood UI workspace packages (`ui`, `ui.app`, `ui.tokens`, etc.) and BloodHeroUI v0.2.0 (`hero.core`, `hero.theme`, `hero`) |
| `packaging/` | Debian/RPM build script, wrapper, desktop entry, AppStream metainfo, RPM spec, Windows PowerShell build/install scripts |
| `assets/` | Brand icons and README preview image |
| `docs/` | Full documentation (this directory) |
| `run.sh`, `install.sh`, `dev-env.sh` | Launch, local menu/launcher install, and local build environment helpers |

## Package graph

`package.blood` defines:

- entry namespace: `blooddock.main`
- pinned dependencies: workspace `ui`, `ui.app`, `ui.tokens`, `hero.core`, `hero.theme`, `hero`, and Blood-source `image` (`color`, `svg`, and `xml` arrive transitively through HeroUI; `package.lock` pins all five external Blood packages at v0.0.25)
- FFI symbols matching `bd_*`
- Linux linkage with `native/dock_x11.c`, `-std=c23`, and `X11`, `Xext`, `m`

The workspace file includes the repository root, vendored UI packages, and the vendored BloodHeroUI packages (`vendor/hero.core`, `vendor/hero.theme`, `vendor/hero`). Those packages are Apache-2.0 with `LICENSE`/`NOTICE` retained in `vendor/hero/`; they are wired to the local patched `vendor/ui` fork rather than the upstream `.Blood` `ui` package because `vendor/ui` carries BloodDock-specific host fixes. To bridge BloodHeroUI v0.2.0 against this fork, `vendor/ui` adds `ui.Direction`, `ui.engine.probe_enter`, `View.rtl`, `View.describe_heading` (mapped to `Role.Heading` in accessibility), extra `ui.Font` line/spacing fields plus `Font.block_height`, and `ui.Style.scale`; HeroUI transitions reference the local `ui.motion` tokens, and its unused textarea module and external `motion`/`ui.doc` requirements were dropped. The vendored packages should be treated as library code; application changes live in the top-level Blood files and `native/dock_x11.c`.

## UI and event loop

`main.blood` uses the vendored runner (`ui.app.Runner`) with three `Win` values:

- `Main` — override-redirect dock window, `FloatingPanel` with `NoKey` focus
- `Settings` — standard Preferences window, created on demand
- `Preview` — optional interactive borderless hover-preview card, `FloatingPanel` with `NoKey` focus; declared only while actually visible (not during the 350 ms hover dwell or a quick hover), created off-screen, and resized reactively to the window-tile grid so its per-window GPU/renderer resources exist only while the card is open

The main function opens the runner and loops on `r.next(mut s, shell, draw, on)`.

- `shell(s, sh)` declares windows and timers:
  - `poll` every 1000 ms → `Msg.Tick`
  - `autohide` every 60 ms while auto-hide is active → `Msg.Watch`
  - `anim` every 16 ms only while `anim_active` → `Msg.AnimTick`
  - `click_fx` every 16 ms only while `click_fx_stem` is non-empty → `Msg.ClickFxTick`
  - `preview` every 33 ms only while previews are enabled and hovering, previewing, dwelling or closing → `Msg.PreviewTick` (refresh itself runs one tile per 50 ms tick)
  - `preview_fx` every 16 ms while the preview is fading in or out → `Msg.PreviewFx`
  - `attention` every 120 ms while any app is urgent → `Msg.AttentionTick`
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

- `preview_delay_ms()` (default 350 ms), `preview_dwell_ready_for(now_ns, since_ns, delay_ms)` (configured `preview_delay_ms`), and `preview_dwell_ready(now_ns, since_ns)` (default delay compatibility)
- `preview_eligible(proc_running, window_count)` - only running processes or apps with open windows are preview candidates; closed pinned apps are excluded
- `preview_layout(count)` — computes the all-windows grid: one large tile for a single window, then up to six columns and responsive tile/thumbnail sizes so every open window is visible at once without paging or arrows; returns `card_w`, `card_h`, columns/rows, tile geometry, padding, and grid origin
- `preview_tile_x/y(layout, col/row)` and `preview_tile_index(layout, count, x, y)` — tile placement and card-local click hit-testing (returns `-1` outside every tile, including gaps and header)
- `preview_card_pos(...)` — positions the variable-size card 10 px above/below horizontal docks or beside vertical docks, centered on the hovered icon along the dock axis and clamped inside the visible screen with an 8 px margin
- `preview_enter_alpha` / `preview_exit_alpha` (in `dock_preview.blood`) — smooth 140 ms fade-in and 180 ms fade-out ramps

`PreviewState` in `dock_preview.blood` owns the presentation state (visible/closing flags, alpha/fade timestamps, app/candidate dwell fields, per-tile `PreviewItem` list with window id/title/placeholder/frame/minimized/image id, rotating capture cursor, placement origin and size, pointer-down edge state, leave grace timestamp). `PreviewState.new()` initializes it; `show()` resets per-card fields; `begin_close()` starts the fade; `step(now_ns)` advances opacity and returns true when the fade completes; `hide()` clears all presentation fields and tiles.

`preview_pointer_hover` and `preview_keeps_dock` coordinate auto-hide with the preview: an active preview card (or the pointer over its rectangle) counts as part of the dock keep zone, so classic auto-hide and intelligent auto-hide do not hide the dock while the preview is open or hovered. Clicking a tile focuses/restores the target and then begins the normal fade; the fade is never cancelled so pointer-resting on the card cannot leave a focused preview sticky.

`update_preview` polls pointer presence inside the card rectangle (`bd_pointer_over_rect`) and mouse-button edges (`bd_pointer_down`): hovering the card keeps it open as a hover bridge, and moving away starts a 260 ms leave grace before the 180 ms fade. A new press outside the card dismisses it immediately (clearing hover/candidate state); a press inside lets the card handle tile clicks. `Msg.PreviewFocus(tile_idx)` resolves the tile's window id and the main loop focuses that (restoring minimized) window and fades the card away. Moving to another icon closes the current card and restarts the dwell; opening the action strip or Preferences, disabling previews, or hiding the dock begins dismissal. `PreviewState.pointer_down` is reset on show/hide so stale clicks do not dismiss the next card. `show_previews=false` suppresses dwell/candidates and the preview timer.

`Preview` is declared as a `FloatingPanel` with `NoKey` focus (not `ignores_mouse`) only while `preview.visible` is true; its size comes from `preview_layout(items.len())` and updates reactively when windows open or close. On first show and every 50 ms tick (~20 fps), `refresh_preview` rebuilds tiles only when the app's window list actually changes (otherwise it updates in place, avoiding per-tick cloning/allocations), captures one rotating tile per tick via `bd_preview_capture` at the displayed tile's `tile_w × thumb_h` resolution, updates only that tile's title, uploads it with `replace_image` into the tile's own Preview-window image slot, and reports whether anything changed so idle/static cards do not redraw. Capture return codes distinguish a live frame (`1`, stored in cache) from a minimized/hidden cached frame (`2`, resampled if needed); for `2` the tile marks `PreviewItem.minimized`, shows a `Minimized` badge, and skips redundant texture uploads when that frame is already displayed. `bd_place_preview` moves/shapes/raises the card, sized to the current layout. Minimized/hidden windows serve their cached last frame; only if no frame was cached yet does the tile show **Minimized or hidden** and release any stale image. Closed pinned apps are excluded by `preview_eligible`, while a running app without an open window shows a single background/no-window placeholder card. When the fade finishes the Preview window is omitted from `shell()` and closed, releasing its renderer/font resources.

On Windows the vendored D3D12 host reuses the uploaded texture when dimensions match and keeps a persistent upload staging buffer (`image_stage`) instead of allocating a new staging buffer and texture every preview frame. On Linux the vendored WGPU host mirrors that behavior: `ui_gpu_upload_image` writes into the existing slot texture through the ordered queue when dimensions match, reusing the texture, view, and bind group instead of creating a new texture per preview frame.

Native capture functions:

- `bd_place_preview(x, y, w, h, r)` — finds the preview window by title, applies the rounded shape, moves and raises it without activating or making it click-through (the preview stays interactive so window tiles can be clicked)
- `bd_pointer_over_rect(win, x, y, w, h)` — true while the pointer is inside a logical root-coordinate card rectangle, used for the hover bridge
- `bd_pointer_down()` — true while a primary/secondary/middle mouse button is held, used to dismiss the preview on clicks outside the card
- `bd_preview_title(win, out, cap)` — reads `_NET_WM_NAME` (UTF-8) with `WM_NAME` fallback, trims controls, and returns UTF-8 bytes
- `bd_preview_capture(win, out, cap, w, h)` — captures a viewable X11/Windows window, aspect-fits it into the output with a dark letterbox, stores the frame in the per-window cache and returns `1`; for minimized/hidden/cloaked windows returns `2` with the cached frame resampled to the requested tile size if available; returns `0` when no frame is available (destroyed/unmapped before any capture, or capture failure). On non-composited X11 displays the capture reuses the previous unobscured frame where the preview card itself overlaps the window
- `bd_preview_prime()` — synchronous poll-time cache pass called once per running-app poll (skipped while a preview card is open): primes up to two small (296x166) frames per call. Windows prioritizes the foreground visible normal window, then uncached visible normal windows, skips hung windows with `IsHungAppWindow`, bounds responsiveness probes to four 25 ms `SendMessageTimeoutW` pings, and rotates through cached windows when nothing else was captured; Linux scans viewable EWMH client windows (skipping BloodDock/panels/hidden/iconic windows) with the same prioritization and prunes cache entries missing from `_NET_CLIENT_LIST` or failing `XGetWindowAttributes`. `bd_minimize` seeds a frame before minimizing a visible window invoked from the dock. Cache entries are a 16-slot ring keyed by window id, invalidated on Windows shell-destroy events / Linux `DestroyNotify` plus poll-time pruning, and preserved across preview card open/close so minimized windows keep their last visible content.

On Windows the same FFI functions use topmost `SetWindowPos`/rounded-shape placement, `GetWindowTextW` for titles, `GetCursorPos` + DPI normalization for `bd_pointer_over_rect`, and `GetAsyncKeyState` for `bd_pointer_down`, plus a best-effort `PrintWindow` capture with cached GDI target/source bitmaps and device contexts and a screen-DC `StretchBlt` fallback. Preview and Preferences placement use the dock monitor's DPI scale, and overlap checks normalize window rectangles against that scale on mixed-DPI desktops. `WM_MOUSELEAVE` synthesizes a far-outside `EV_MOVE` (matching the Linux X11 `LeaveNotify` handler) so hover previews dismiss rather than staying open after the pointer leaves the dock. While previews are enabled, the 1 s running-app poll calls `bd_preview_prime()` synchronously on the UI thread (skipped while a preview card is visible or closing) so minimized windows normally have a recent cached frame even if they were never previewed while visible; turning previews off skips the primer. `bd_minimize` captures a frame before minimizing a visible window from the dock, covering quick launch-then-minimize flows between polls.

### Performance budget

The dock avoids per-second wake work and oversized renderer allocations while preserving the same behavior:

- After first placement the runner uses a 1 s idle wait; timers (`poll` 1 s, `update` 150 ms while an update check or install is active, `autohide` 60 ms, `anim` 16 ms, `click_fx` 16 ms, `preview` 33 ms tick with one tile refreshed per 50 ms, `preview_fx` 16 ms, `attention` 120 ms) wake it early only while needed and the preview, click, and update timers are omitted when inactive. On Windows the thread message queue wakes all windows (`MsgWaitForMultipleObjectsEx` + `QS_ALLINPUT`), so multi-window shells such as Main + Settings keep the full idle wait instead of a 16 ms poll cap; hosts with per-window wake queues poll secondary windows at 50 ms.
- The 1 s running-app poll only raises the dock window when app state actually changed; `native/dock_win.c` caches `HWND` + PID → process-exe keys (invalidated by `HSHELL_WINDOWDESTROYED`) so it does not reopen every desktop process each poll. Intelligent auto-hide reuses a cached `bd_window_overlaps` result invalidated by window move/visibility events, and the Windows overlap scan quick-rejects windows whose outer rect does not intersect the dock before shell/DWM checks.
- Hover previews create the Preview window only while visible, refresh one tile per 50 ms at the displayed tile resolution, rebuild tile lists only when the window set changes, release stale image slots, skip redundant minimized-frame texture uploads, and close the Preview window after fade-out so its GPU/font resources are freed.
- The minimized-preview cache is a fixed 16-slot ring of small RGBA frames (at most 296x166 each) with bilinear resampling on reuse; the synchronous primer captures at most two frames per 1 s poll when no preview card is open. On Windows it skips hung windows with `IsHungAppWindow` and bounds responsiveness pings to four 25 ms `SendMessageTimeoutW` checks per poll; Linux scans viewable EWMH client windows and prunes closed entries.
- The vendored D3D12 and WGPU hosts use smaller per-window budgets: 1024×1024 R8 glyph atlases, 2048 quads / 16384 glyphs / 512 image instances per ring slot, and a bounded 1 MB DirectWrite shaped-glyph cache. Linux reads 32-bpp LSB `XImage` pixels directly during capture instead of calling `XGetPixel` per sample; Windows omits a redundant background pass in `bd_preview_capture`.

### Attention indicators

Linux `bd_query` appends an urgency flag per window (`_NET_WM_STATE_DEMANDS_ATTENTION` or `XUrgencyHint`), parsed into `WmWindow.urgent`; Windows `native/dock_win.c` registers a hidden shell-hook window (`RegisterShellHookWindow`), records window handles from `HSHELL_FLASH`, and clears them on `HSHELL_WINDOWACTIVATED` variants or `HSHELL_WINDOWDESTROYED`. `refresh_running` aggregates any urgent window into `DockApp.urgent`. While any inactive app is urgent, `shell` arms the 120 ms attention timer (`Msg.AttentionTick`), `draw_icon_art` draws a pulsing amber badge on that app tile (independent of running-indicator visibility), and focusing the app makes it active, which clears the badge.

### App tile motion

Dock icon rows/columns use keyed app stems and a `Style` with `animate`, `fade_enter`, `fade_exit`, `enter_dy`, and a spring transition; newly opened apps fade/slide into place and removed apps leave an exit ghost while the dock recenters. Running/attention indicator stacks use fade/enter transitions so indicator state changes cross-fade instead of snapping. Indicators render six shapes (dots, pills, bars, rings, squares, and canvas-painted diamonds) in the 8 px gutter/foot, using the selected accent or each app's extracted icon color; the Preferences live preview mirrors the same shapes and colors. Root-level dock and preview card surfaces avoid drop shadows because shadows on a full-window box are clipped to the window rectangle and appear as rectangular corner fringes.

### Click feedback

`click_fx_style` selects one of five press/release styles for dock icons (`0` Ripple, `1` Glow, `2` Spring, `3` Tactile, `4` Off). `dock_model.blood` holds the pure curves and scales: `click_fx_progress`, `click_fx_ease`, `click_fx_lift_scale`, `click_fx_spring_scale`, `click_fx_scale_for`, `click_fx_ring_alpha`, `click_fx_glow_alpha`, `press_feedback_scale_for`, and `CLICK_FX_DURATION_MS = 340`; `dock_settings.blood` holds `click_fx_style_name`, `click_fx_style_hint`, and `Settings.click_fx_base` (each app's dominant icon color, with selected-accent fallback). The currently animating app stem (`click_fx_stem`), monotonic start timestamp, age in milliseconds, and a `click_fx_due` flag live in `State`; matching by stem keeps the effect attached to the intended app if the running list reorders. `Msg.Press` records the pressed app for compression, then non-drag `Msg.Release` starts the 340 ms release timer; action-strip `Msg.Click` and middle-click `Msg.New` also start it. The timer updates `click_fx_age_ms` from `ui.WindowHost.now_ns()` and clears the effect when done. `draw_icon_art` reads the active effect and uses a centered radial triangle-fan canvas (`paint_radial_glow`), a 1.25 px canvas arc for Ripple's hairline, and `press_feedback_scale_for` / `click_fx_scale_for` on the icon glyph. Bloom/ring radii and the horizontal dock's glyph growth are clamped to the available window bleed so effects are not clipped at the top edge. `Msg.SetClickFxStyle` persists the selection and cancels an in-flight effect when switching to Off. Click actions themselves (launch, focus, minimize) are unchanged.

### Auto-hide logic

- The auto-hide timer runs at 60 ms only while `auto_on` is true.
- On each watch tick while Preferences is closed:
  - If hidden: reveal when the pointer enters the trigger strip, or when intelligent auto-hide sees no overlap.
  - If visible: check pointer against the keep zone plus `preview_keeps_dock` (active preview card or pointer over the preview rectangle) while previews are enabled; when outside, record `hide_since_ns` and request hiding once `hide_delay_ns(hide_delay_ms)` has elapsed on the monotonic clock. An open or hovered preview therefore prevents both classic and intelligent auto-hide from hiding the dock until the preview closes/finishes fading.
- `smart_hide` overlap state is refreshed on each 60 ms watch tick when the pointer is outside the dock and preview keep zone, plus on each 1 s poll, when auto-hide settings change, and when Preferences closes. `bd_window_overlaps` caches its result and invalidates it from native window geometry/visibility events (Windows `SetWinEventHook` move/resize/show/hide/minimize/cloak/foreground/desktop notifications; Linux root `SubstructureNotifyMask`/`PropertyChangeMask` events on the helper display), with a 1 s expiry as fallback.
- Opening Preferences clears the hidden target, resets the delay counter, and pauses auto-hide; closing Preferences applies placement again and resumes normal watch behavior.

## Settings model

`Settings` lives in `dock_settings.blood`. `parse_settings` starts from defaults, reads `key=value` lines, ignores unknown keys and malformed numeric entries (boolean keys treat `true`/`1` as true and any other value as false), then calls `Settings.clamped()` to enforce ranges and the mutual exclusion between `auto_hide` and `smart_hide`. `format_settings` writes a commented, stable key order. Customization helpers live there too: `accent_color_for(theme_id, accent_id)`, `Settings.accent()`, `opacity_factor(pct)` / `Settings.opacity_scale()`, `indicator_style_name(id)` (Dots, Pills, Bars, Rings, Squares, Diamond), `indicator_color_mode_name(id)` (Accent, App icon), `click_fx_style_name(id)` (Ripple, Glow, Spring, Tactile, Off), `click_fx_style_hint(id)`, `icon_indicator_color(rgb)`, and `Settings.indicator_base` / `Settings.indicator_running` for per-app icon colors; `Settings` now carries accent/opacity/indicator-style/indicator-color-mode/click-effect-style/separator, preview enable/delay, and unpinned-running-app visibility fields. `dock_model.blood` provides `icon_accent_rgb(rgba)`, a dominant-color extractor that filters transparent/grayscale/near-black-or-white pixels, clusters saturated colors into 24 fifteen-degree hue sectors weighted by chroma and alpha, and averages the winning sector into the RGB stored on each `DockApp.icon_rgb`. `main.blood` owns the Preferences UI built on vendored BloodHeroUI v0.2.0: `settings_hero_theme` resolves a compact dark `BloodRed` `hero.theme.Theme` stored in `State.hero_theme`; `draw_settings` renders a `hero.page` with a `hero.surface` sidebar, HeroUI navigation buttons, headings/text, cards, alerts, chips, sliders, switches, empty states, and a `hero.toggle_button_group` for each segmented control. `settings_sidebar`, `settings_slider_row`, `settings_segments_row`, `settings_switch_row`, and `settings_info_row` wrap the controls; `Msg.HeroFocus` forwards toggle-group roving focus to `ui.Cmds.focus`. The pin search is a controlled `hero.search_field` backed by `State.pins_query` (`Msg.PinsField`) with built-in clear/Escape. `State.settings_scroll_epoch` increments on section changes, pin-search edits, and pinned-app removals, and the scroll container key `body:${settings_scroll_epoch}` gives fresh content a new node id so it starts at the top instead of reusing stale scroll offsets. `draw_settings_preview_card` renders the live dock preview inside a `hero.card` with a `hero.surface` stage. The preview card renders uploaded app icons in the Settings window (`upload_settings_icons`, `DockApp.settings_icon`), reflects live `active`/running/urgent-independent indicator state, scales tiles/gaps with icon size, magnification and spacing, and redraws when `apps_changed` fires; `DockApp.rgba` is retained after the Main upload so icons can be uploaded to Settings later. The Settings window minimum width is 790 px so the sidebar plus row controls fit without clipping. The scroll container reserves a 14 px right lane and sets translucent `Style.scrollbar` / `scrollbar_track` inks; vendored `ui` records overflowing scroll containers' track, thumb, and expanded hit rectangles in `Shown.scrollbars` during projection, paints them above scroll content (`encode.blood` `emit_scrollbars`), and handles thumb drags and track clicks in `step.blood` via `Ephemera.scroll_drag`, alongside existing wheel routing.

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
- `bd_place_preview`, `bd_preview_title`, `bd_preview_capture`, `bd_preview_prime` — interactive borderless hover-preview placement, UTF-8 window title lookup, live/cached window-drawable thumbnail capture, and the poll-time minimized-preview cache primer
- `bd_pointer_over_rect`, `bd_pointer_down` — root-coordinate pointer rectangle and mouse-button polling for preview hover-bridge/click-away behavior
- `bd_query` — snapshots `_NET_ACTIVE_WINDOW` and `_NET_CLIENT_LIST` (with ICCCM fallback), ignoring docks/desktops/toolbars/popups/skip-taskbar windows and outputting `A <active>` plus `W <window> <class> <urgent>` lines; urgency comes from `_NET_WM_STATE_DEMANDS_ATTENTION` or ICCCM `XUrgencyHint`
- `bd_set_workspace_only` — toggles desktop filtering; when enabled, `bd_query` compares each window's `_NET_WM_DESKTOP` against `_NET_CURRENT_DESKTOP`, keeping sticky (`0xFFFFFFFF`) and unknown-desktop windows
- `bd_window_overlaps` — checks whether any visible normal window overlaps a given root rectangle, accounting for `_NET_FRAME_EXTENTS`; workspace filtering applies only when `bd_set_workspace_only` is enabled, matching Windows; used by intelligent auto-hide. While the pointer watch is armed it caches the result, invalidates it from root geometry/visibility/property events drained on the helper display, and expires it after 1 s
- `bd_watch_pointer`, `bd_pointer_inside` — X11 pointer enter/leave watch and pointer/keep-zone queries
- `bd_focus`, `bd_minimize`, `bd_close` — EWMH/ICCCM window actions
- `bd_query_procs` — `/proc` fallback used on Wayland/XWayland when workspace filtering is off
- `bd_update_check_start` — detached shell worker that queries the GitHub latest-release API (curl, wget fallback) and writes JSON/exit-code files
- `bd_update_install_start` — detached shell worker that streams the selected package with curl/wget into a `.part` file, writes atomic `update-progress` snapshots (`phase`, `percent`, `detail`) with a 300 ms verifying display hold, verifies SHA-256 with `sha256sum`, installs through `pkexec` (`apt-get`/`dpkg` or `dnf`/`yum`/`zypper`), and writes `ready`, result, and error/log files

## Updater

`dock_model.blood` provides pure updater helpers: `parse_version`, `version_newer` (major/minor/patch comparison), `parse_release_info` (extracts `tag_name`, `.deb`/`.rpm`/`.zip`/`SHA256SUMS` asset URLs, and decoded `body` release notes into `ReleaseInfo.notes` with JSON escape and surrogate-pair decoding), `release_highlights` (cleans Markdown headings, bullets, numbered items, links, bold/asterisk emphasis, and inline code into up to five user-facing highlight lines while skipping internal test/verification/docs/packaging/CI/changelog sections and lines), `update_asset_url`, `checksum_for_asset`, `choose_package_kind`, `UpdatePhase`, `UpdateProgress`, `parse_update_progress`, and `update_phase_step`.

`main.blood` starts an automatic background check once after startup when `update_auto_check` is enabled and polls on the 1 s tick as a fallback. While `update_busy` is true, `shell` arms a 150 ms `update` timer that sets `update_poll_due`; the post-turn loop calls `poll_update_progress`, which reads check results or the helper's `update-progress` snapshot and invalidates Settings when phase, percentage, indeterminate flag, or detail changes. Manual **Check for updates** / **Install update** buttons in **Preferences → About** set request flags processed by the post-turn loop. Helpers report the visible order **Downloading → Verifying → Installing → Installed and verified**; Windows holds Verifying for 300 ms so the step is always seen, streams downloads through `HttpWebRequest`, and Linux streams curl/wget downloads to a `.part` file while polling size against `Content-Length` (`percent=-1` when unknown).

On success, the helper writes phase `ready` and `update-install.rc` = `0`; `main` sets `update_installed`, keeps BloodDock open, turns the progress panel green, and shows **Relaunch BloodDock** instead of restarting automatically. Clicking Relaunch sets `update_relaunch_req`: Linux calls `restart_dock()` (detached relaunch through the installed launcher) and requests runner quit; Windows requests quit and the hidden PowerShell helper — which waits without a timeout after writing ready — copies staged files into the install folder and starts the new `BloodDock.exe`. `draw_update_progress_panel` renders a spring-filled gradient bar with `v.canvas` sheen drift, a Download → Verify → Install rail mapped by `update_phase_step`, percentage or indeterminate text, and an accessible description.

State files live in the config directory (`%APPDATA%\blooddock` on Windows; `$XDG_CONFIG_HOME/blooddock` on Linux): `update-check.ps1/.rc/.json/.error`, `update-install.ps1/.rc/.error/.log`, `update-progress` (+ `.tmp` for atomic writes), `update-package.url`, `update-sums.url`, and `update-kind`. The API URL can be overridden with `BLOODDOCK_UPDATE_API_URL` for fixture testing on both platforms. `update_notes` stores the GitHub release body for the **What's New** card, shown when `update_available || update_installed`; `release_highlights` renders up to five cleaned user-facing new/fixed/improved bullets (skipping internal tests, verification, docs, packaging, CI, and metadata content), or the card shows a short GitHub-release fallback when notes are empty.

## Windows 11 backend

On Windows the UI uses the vendored `ui` Win32/DirectComposition host. `native/dock_win.c` implements all `bd_*` symbols: DPI-scaled topmost placement (`SetWindowPos`), rounded shape handling (DirectComposition premultiplied alpha with no 1-bit GDI region when `BloodUiDComp` is present, rounded region fallback otherwise, plus `BloodUiRoundRadius` hit-test corners), pointer polling via `GetCursorPos`, `EnumWindows` snapshots and cached/event-invalidated overlap checks (`SetWinEventHook` plus fast outer-rect rejection), `IVirtualDesktopManager` workspace filtering, focus/minimize/close actions, Start Menu `.lnk` plus packaged AppsFolder UWP discovery and combined-PIDL icon caching, window icon resolution (`bd_win_window_icon`), `ShellExecuteW` launching via `<config>/launch.txt` (including `explorer.exe shell:AppsFolder\...` for UWP), Startup `.lnk` creation via `IShellLinkW`, hidden PowerShell updater workers, a native fatal-error message box, and best-effort hover-preview capture (`PrintWindow` with cached GDI buffers and a screen-DC fallback) with the 16-slot minimized-frame cache and `bd_preview_prime` poll-time primer using `IsHungAppWindow` plus bounded `SendMessageTimeoutW` probes. `BloodDock.exe` links with `/SUBSYSTEM:WINDOWS` so launching it never opens a console, and floating panel windows opt out of the DWM system backdrop so the area outside the rounded corners stays transparent. `dock_runtime.blood` branches on `OS=Windows_NT` for `%APPDATA%\blooddock` config, Windows app discovery/default pins, `.lnk` autostart, and Windows ZIP updates; fatal startup errors are appended to `%APPDATA%\blooddock\blooddock.log` and shown in a native dialog, while already-running launches are logged without a popup.

## Autostart

`autostart_desktop_text` builds a deterministic XDG desktop entry. `set_autostart` writes it under `$XDG_CONFIG_HOME/autostart/blooddock.desktop`. `autostart_exec_path` prefers `/usr/bin/BloodDock` (packaged install), then `~/.local/bin/BloodDock` (local `install.sh`), then the current executable path. `autostart_is_enabled` treats the entry as active only when it contains `[Desktop Entry]` and lacks `Hidden=true`.

On Windows, `bd_win_autostart_set` creates/removes `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\BloodDock.lnk` via `IShellLinkW` pointing at the running executable, deletes the legacy `BloodDock.cmd`, and `bd_win_autostart_enabled` checks the `.lnk` (or a legacy enabled `.cmd` marker for migration).

## Packaging

`packaging/build-packages.sh` stages the release binary, `libwgpu_native.so`, wrapper, desktop entry, metainfo, icons, license, README, CHANGELOG, docs, and the `BLOODHEROUI-LICENSE.txt` / `BLOODHEROUI-NOTICE.txt` attribution files, then:

- sets `RUNPATH` to `$ORIGIN` with `patchelf` when available
- builds the `.deb` with `dpkg-deb`
- builds the `.rpm` with `rpmbuild` and the checked-in spec
- writes `SHA256SUMS`

`packaging/build-windows.ps1` runs check/tests, builds `BloodDock.exe`, stages it with `assets`, `docs`, `docs/installer`, `version.txt`, and the `BLOODHEROUI-LICENSE.txt` / `BLOODHEROUI-NOTICE.txt` attribution files, then creates `dist/BloodDock-<version>-windows-x64.zip`. `packaging/install-windows.ps1` installs into `%LOCALAPPDATA%\Programs\BloodDock` (including both attribution files), creates a Start Menu shortcut, writes an HKCU uninstall entry pointing at the copied script, and supports `-Uninstall` to remove shortcuts, Startup entries, registry key, and install folder.

The shell wrapper probes both `lib/blooddock` (Debian layout) and `lib64/blooddock` (RPM layout), exports `LD_LIBRARY_PATH`, and execs the real binary.
