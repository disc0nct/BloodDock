# Changelog

## [1.7.2] - 2026-12-30

### Fixed

- **Linux release package compatibility:** the Linux CI job now builds on `ubuntu-24.04` (glibc 2.39) instead of `ubuntu-latest` and compiles the release binary with `BLOOD_CPU=generic`. Published `.deb` and `.rpm` packages no longer fail on Ubuntu 24.04 / Linux Mint 22.3 with `GLIBC_2.42 not found`, and no longer execute AVX2/BMI2 instructions on CPUs that lack them.
- **Documentation:** installation and development guides document the glibc 2.39 / baseline x86-64 package baseline, and troubleshooting covers the `GLIBC_2.xx not found` and illegal-instruction startup failures from earlier packages.

### Changed

- Version metadata bumped to 1.7.2 across the package, runtime, packaging, and docs.

## [1.7.1] - 2026-12-28

### Fixed

- **What's New release notes parsing:** GitHub releases with a missing, `null`, or non-string `body` no longer produce a bogus `assets` highlight; `json_string_field` now requires the JSON value after the colon to actually be a string. Highlight extraction prefers bullet/numbered list items over introductory paragraphs, preserves common user-facing headings such as **Release Highlights**, **Release Notes**, and **Installation** instead of treating the heading word alone as internal metadata, strips single-asterisk emphasis (for example `*Fixed* crash` becomes `Fixed crash`), and continues to skip tests, verification, docs, packaging, CI, changelog/version metadata, packages/assets, and upgrade sections. Regression assertions cover null bodies, heading preservation, and emphasis cleanup.
- **Settings scrollbar interaction edge cases:** scrollbar hit-testing now goes through the admitted `.Scroll` pick used by the wheel path, so a base scrollbar behind a modal/popover blocker or disabled subtree is not dragged. Scrollbars whose thumb fills the entire track in very short viewports no longer consume clicks without moving; only the wheel remains active there.
- **Updater progress completeness:** the Linux `wget` fallback now reads `Content-Length` from response headers (using portable awk case folding rather than a gawk-only extension) so download progress is determinate when the server supplies a length; the Windows helper now writes the initial `preparing` progress snapshot before reading URLs or starting the download.
- **Warm-frame budgets:** `FrameBuffers.ensure_for` now reserves two quads and rounded-clip slots per visible scrollbar, and `reserve_shown` grows `Shown.scrollbars` alongside the other row buffers, preserving the zero-allocation warm-frame contract.
- **Documentation:** corrected stale troubleshooting notes that still described automatic restarts and the old 45-second Windows handoff timeout, and clarified in the development guide that the automated smoke tests do not drive the Settings updater/scrollbar flows; those checks are manual and use the fixture server flow.

### Changed

- Version metadata bumped to 1.7.1 across the package, runtime, packaging, and docs.

## [1.7.0] - 2026-12-28

### Added

- **Settings scrollbar:** scrollable Preferences content now draws a native, theme-matched scrollbar through the vendored `ui` scroll renderer. Each overflowing scroll container records track, thumb, and pointer-target geometry in `Shown.scrollbars`; overflowing Settings content reserves a 14 px right lane so cards never sit under the thumb. The thumb supports dragging, clicking the track jumps to that position, and the mouse wheel still scrolls as before; `ui.Style.scrollbar` / `scrollbar_track` let Settings use translucent light-gray track and thumb inks on the dark BloodRed theme. Section changes, pin-query edits, and pin removals keep their fresh-key scroll reset.
- **Animated update progress:** the Updates card now shows a dedicated progress panel while an update is downloading, verifying, or installing. Linux and Windows helpers atomically write `update-progress` snapshots (`phase`, `percent`, `detail`) into the config directory; the app polls them at 150 ms while an updater job is active. The panel shows a phase title and percentage (or an indeterminate value when the package size is unknown), a spring-smoothed determinate gradient bar with a drifting sheen and top gloss, an accessible progress description, a three-step **Download → Verify → Install** rail, and the helper's detail line (for example `24.8 of 38.7 MB`). The main action button reflects the active phase (`Downloading...`, `Verifying...`, `Installing...`).
- **Explicit Relaunch after verified installs:** installing an update no longer restarts BloodDock automatically. When the helper confirms the download/checksum/install (Linux package install or Windows extraction) and writes success, the panel turns green with **Installed and verified** at 100%, and the Updates card shows a primary **Relaunch BloodDock** button. On Linux, clicking it schedules the detached launcher restart via `restart_dock()` and exits; on Windows, the hidden PowerShell helper waits until the app exits, copies the staged files into the install directory, and starts the new `BloodDock.exe`. The old automatic post-install restart flag is removed; closing the app normally after a verified install still lets the Windows helper complete the file handoff.
- **What's New section:** when a newer release is available or has been installed and verified, About adds a **What's New** card titled with the release version. `parse_release_info` now decodes the GitHub release `body` (including escaped quotes, newlines/control characters, `\uXXXX` escapes, and surrogate pairs) into `ReleaseInfo.notes`; `release_highlights` cleans Markdown headings, bullets, numbered items, links, bold/emphasis markers (including asterisk emphasis), and inline-code ticks into up to five user-facing highlight lines, skipping internal sections and lines such as tests, verification, docs, packaging, CI, and changelog/version metadata so What's New shows only new, fixed, and improved items. If a release has no notes, the card shows a short fallback pointing to the GitHub release. The Updates card also gains a **Latest release** row while an update is pending or installed.

### Changed

- **Updater pipeline:** helpers report the visible phase order **Downloading → Verifying → Installing → Installed and verified** with explicit `preparing`, `downloading`, `verifying`, `installing`, `ready`, and `failed` snapshots; verification holds for 300 ms so the Verify step is visibly distinct even on fast connections. Windows downloads stream through `HttpWebRequest` with progress events and no longer use `Invoke-WebRequest` for the package; Linux streams via `curl` (or `wget`) to a `.part` file while polling its size against `Content-Length` and reports `percent=-1` when the length is unknown. The Windows helper now waits for the explicit app exit instead of its old 45-second auto-copy deadline.
- **Settings layout:** the About tab shows the progress panel and Relaunch action in place, plus What's New below the Updates card; the progress block matches the card's dark surface with red accent while active and green success styling when verified.
- **Tests and docs:** model tests now cover decoded release notes/highlight cleanup and update-progress parsing plus phase-step mapping (35 tests); README, user guide, configuration, architecture, development, installation, and Windows docs describe the scrollbar, progress flow, Relaunch action, and What's New card. Version metadata is bumped to 1.7.0.

## [1.6.0] - 2026-12-28

### Added

- **Selectable dock click effects:** new `click_fx_style` setting (`0` Ripple, `1` Glow, `2` Spring, `3` Tactile, `4` Off; default Ripple) and a **Click effect** segmented control in **Preferences → Behavior → Clicks** with a one-line description of the selected style.
  - **Ripple:** a soft icon-colored radial bloom (accent fallback for monochrome or missing icons), one thin low-alpha hairline ring, and a gentle release lift after a restrained press compression; bloom, ring, and lift are bounded to the dock window so the effect does not clip.
  - **Glow:** a wider, brighter icon-colored bloom that fades out after the press, with a subtle lift.
  - **Spring:** deeper press compression followed by a quick spring lift with a small damped overshoot and settle.
  - **Tactile:** deeper press compression and a crisp release lift with no glow or ring.
  - **Off:** disables press and click feedback completely; launching, focusing, and minimizing apps are unchanged.
  - The feedback timer runs at 16 ms only while a 340 ms click animation is active, and click styles are applied to dock icons in both horizontal and vertical docks.

- **BloodHeroUI Preferences:** rebuilt the Settings window on vendored BloodHeroUI v0.2.0 components using the dark `BloodRed` skin and compact typography. It now uses `hero.page`, `hero.surface`, `hero.card`, `hero.card_header`/`card_title`/`card_description`, `hero.alert`, `hero.chip`, `hero.avatar`, `hero.button`, `hero.toggle_button_group`, `hero.slider`, `hero.switch`, `hero.search_field`, `hero.empty_state`, `hero.separator`, `hero.heading`, and `hero.text` throughout. Sidebar sections, live dock preview, pin search/reorder/add/remove, updater, Done/Escape, Reset to defaults, and the 790 px minimum width are preserved. Pinned Applications now uses the HeroUI search field with a built-in clear action, count chips, icon actions with accessible labels for reorder/remove, and empty states for unmatched searches; switching sections, editing the pin query, or removing a pinned app resets the scroll position; search text and caret are vertically centered.
- **Vendored BloodHeroUI workspace packages:** added `vendor/hero.core`, `vendor/hero.theme`, and `vendor/hero` (Apache-2.0 LICENSE and NOTICE included) wired to the local `vendor/ui` fork. `vendor/ui` gained the compatibility surface needed by BloodHeroUI v0.2.0: `ui.Direction`, `ui.engine.probe_enter`, `View.rtl`, `View.describe_heading` with native heading-role accessibility, extra `ui.Font` line/spacing fields and `Font.block_height`, `ui.Style.scale`, and `ui.motion`-typed transitions; HeroUI's modal tokens now resolve against the vendored `ui.motion` definitions. The unused HeroUI textarea module and its `ui.doc`/external `motion` package requirements were removed, leaving five locked Blood packages (`abi`, `color`, `image`, `svg`, `xml`).

### Changed

- **Blood 0.0.25 toolchain:** refreshed `package.lock` to Blood v0.0.25 (`abi`/`color`/`image`/`svg`/`xml` at commit `427981f4d5a5`), and CI now installs the v0.0.25 Linux and Windows toolchains.
- **Model tests:** added assertions for style-aware click curves and press scales, `click_fx_style` parsing/clamping/round-trip, and click style names/hints; 33 tests pass.
- **Docs and packaging:** documented the five click styles, `click_fx_style`, BloodHeroUI Preferences, and Blood 0.0.25; About now reports `Blood + vendored ui + BloodHeroUI` and `MIT · BloodHeroUI Apache-2.0`; bumped version metadata to 1.6.0 across the package, runtime, packaging, and docs. Linux packages and the Windows ZIP/installer ship `BLOODHEROUI-LICENSE.txt` and `BLOODHEROUI-NOTICE.txt`, and packaging license metadata now declares `MIT AND Apache-2.0 AND ISC` (including Lucide/Feather attribution in the Debian copyright and NOTICE).

## [1.5.0] - 2026-12-26

### Fixed

- **Solid dock and preview shadow artifact:** removed the drop-shadow styles on the Solid dock surface and hover-preview card that filled the whole window, so the shadow was clipped at the window bounds and appeared as a rectangular fringe around rounded corners. Solid keeps its opaque surface, radius and hairline border without the rectangle.
- **Preview header alignment:** the hover preview card's app name and window count are centered.

### Added

- **App-icon indicator colors:** new `indicator_color_mode` setting (`0` Accent, `1` App icon) and Appearance control. In App icon mode each app's indicator samples its icon's dominant saturated hue (for example Spotify green or Firefox orange), lifting dark brand tones for visibility and falling back to the dock accent for monochrome or unavailable icons. Applies to active and running indicators on the dock and in the live preview.
- **More indicator shapes:** `indicator_style` now supports six shapes: Dots (`0`), Pills (`1`), Bars (`2`), Rings (`3`), Squares (`4`), and Diamond (`5`). Every shape renders in horizontal and vertical docks and in the Preferences live preview, including off-state markers and active/running glow or halo states.
- **Tests:** model tests cover icon-color extraction (dominant green/orange, mixed dominance, grayscale/transparent/empty fallbacks, dark-color lifting, mode selection) and the expanded settings round-trip; 32 tests pass.

### Changed

- `DockApp` stores the extracted `icon_rgb`; icons remain RGBA-cached after upload so both the dock and Preferences preview can share color extraction. `Settings.indicator_base` / `Settings.indicator_running` centralize accent vs icon tint behavior.
- Preferences Appearance adds an **Indicator color** segmented control (Accent / App icon) and expands **Indicator style** to six labels.

## [1.4.0] - 2026-12-26

### Fixed

- **Preview clicks with auto-hide:** moving the pointer from a dock icon to an open preview card no longer hides the dock or dismisses the card. Classic auto-hide and intelligent auto-hide now treat an active preview card as part of the dock keep zone while the card is open or hovered, so the dock and preview stay visible together and clicking a window tile focuses or restores that window. Clicking a tile still fades the preview away after focusing; leaving both the dock and preview dismisses them after the existing grace period.
- **Minimized window previews:** minimized windows no longer show an empty placeholder. Both native backends keep a small per-window preview cache (up to 16 windows, canonical 296x166 frame, bilinear reuse at other tile sizes) and a poll-time cache primer runs once per running-app poll (skipped while a preview card is open): Windows captures the foreground window first, then up to one more uncached visible normal window, skipping hung windows with `IsHungAppWindow` and bounding responsiveness probes to four 25 ms `SendMessageTimeoutW` checks per poll; Linux does the same for up to two viewable EWMH client windows and prunes closed entries against `_NET_CLIENT_LIST`. `bd_minimize` seeds a frame before minimizing a visible window invoked from the dock, so dock-triggered minimizes show a cached thumbnail immediately. Minimized or hidden windows serve their cached frame with a `Minimized` badge on the tile, and clicking the tile restores/focuses the window. The new `bd_preview_prime` FFI hook is implemented in both `native/dock_win.c` and `native/dock_x11.c`.

### Added

- **Seven new dock customization settings** (saved to `settings.conf`, clamped, and editable in Preferences):
  - `accent_id` (0 Auto, 1 Red, 2 Blue, 3 Green, 4 Amber, 5 Violet, 6 Rose) overrides the theme accent used by indicators and Outline/Neon dock rims.
  - `opacity_pct` (40-100%, default 100) scales the dock surface opacity.
  - `indicator_style` (0 Dots, 1 Pills) switches running/active indicators between glowing dots and glowing pills.
  - `show_separator` (default true) toggles the pinned/running separator hairline.
  - `show_previews` (default true) toggles hover window previews.
  - `preview_delay_ms` (0-1200 ms, default 350) controls hover dwell before the preview card appears (`0` is Instant).
  - `show_unpinned` (default true) shows or hides unpinned running apps on the dock.
- **Redesigned Preferences:** a six-section sidebar (Appearance, Behavior, Previews, Placements, Pinned Applications, About) replaces the top tab strip; Appearance and Placements include a live dock preview card rendered with the current theme, style, accent, opacity, radius, padding, indicators and separator, using the real app icons and running/active states and scaling with icon size, magnification and spacing, with fresh icons/state on app changes; sliders show inline values, switches include descriptions, and a new Previews tab explains and controls the interactive preview behavior. The page title and subtitle follow the active section, and Pinned Applications adds pinned/available counts. The Settings window minimum width is 790 px so all controls fit without clipping.
- **Smoke coverage:** Linux and Windows live smoke tests now verify auto-hide preview interaction, hover bridge/dock visibility, minimized-window preview thumbnails, clicking a minimized tile to restore and focus the target (including an active-window assertion on Linux), right-edge auto-hide placement with a re-minimized tile restore/focus check, and `show_unpinned` excluding an unpinned running app when false and including it when true; Linux uses `libXtst` for real click injection and both platforms run the new preview checks.

### Changed

- **Blood 0.0.23 toolchain:** package lock dependencies updated from Blood v0.0.22 to v0.0.23 (`blood pkg update`; `abi`/`image` commits `f3fc22cb0bea`), CI installs the v0.0.23 Linux and Windows toolchains, and local verification uses Blood 0.0.23. Blood 0.0.23's workspace cache now lives in the user cache instead of `.blood` in the checkout.
- `dock_preview.blood` / `PreviewItem` now track a `minimized` flag so cached minimized frames show a subtle `Minimized` badge; tile focus dismissal still completes while the pointer remains over the card.
- `refresh_running` accepts the `show_unpinned` flag and removes unpinned running apps when disabled; `preview_dwell_ready_for` accepts the configured hover delay while keeping the default 350 ms helper for callers/tests. `show_separator=false` now also omits the separator's reserved layout space and hover/preview anchor shift, and a custom accent tints running indicators as well as active indicators/rims.
- Model tests now cover parsing/clamping/round-trips for all seven new keys plus accent names/colors, opacity scaling, indicator style names, and custom preview delays (31 tests passing).

## [1.3.9] - 2026-12-25

### Fixed

- **Windows application icon:** `BloodDock.exe` now embeds the BloodDock brand icon (16-256 px ICO; BMP/DIB entries for 16-128 and PNG-compressed 256) as a Win32 icon resource. The vendored Windows UI host registers its window class with the icon and assigns it to each window via `WM_CREATE`/`WM_SETICON`, so Task Manager's Processes list, Explorer, and Start Menu/uninstall shortcuts show the BloodDock logo instead of the generic executable icon. The dock and preview floating panels have no titlebar/taskbar button but still receive the class/window icon; the Preferences window shows it in its titlebar and taskbar button.
- **Windows icon resource packaging:** added `assets/icon/blooddock.ico` (generated by `assets/icon/generate_icon.py`), `assets/icon/blooddock_icon.rc`, its compiled `native/blooddock_icon.lib` input, and `assets/icon/compile_windows_resource.ps1`. `package.blood` links the resource through `lib_dirs: ["native"]` / `libs: ["blooddock_icon"]`; lld-link merges it with Blood's generated version/manifest resources.
- **Smoke coverage:** `tests/windows_smoke.ps1` now asserts the executable exposes an embedded Win32 icon (`ExtractIconExW`) and the dock window/class reports large and small icons (`GetClassLongPtrW` + `WM_GETICON`), reporting `icons=<count>` in `WINDOWS_SMOKE_OK`; the parity gate also checks the Windows icon resource files and link entry.

## [1.3.8] - 2026-12-25

### Changed

- **Smart auto-hide smoke coverage:** `tests/linux_smoke.py` and `tests/windows_smoke.ps1` now verify intelligent auto-hide hide/reveal timing with `smart_hide=true`, `hide_delay_ms=0`, and a probe window moved onto and away from the dock across three poll phases. Linux drives the probe through `_NET_MOVERESIZE_WINDOW`; Windows isolates the dock by minimizing other desktop windows and restores them afterward. Smoke output now includes `autohide=<hide>ms/<show>ms`, and both platforms fail if hiding or revealing exceeds 500 ms. The Linux smoke also reports an informational 2 s single-core `idle_cpu` sample while `smart_hide` is active.
- No application/runtime code changed in this release; it packages the v1.3.7 auto-hide fix with the new regression checks.

## [1.3.7] - 2026-12-25

### Fixed

- **Intelligent auto-hide latency:** `smart_hide` overlap state was only refreshed on the 1 s running-app poll, so even with Hide delay set to 0 ms the dock could stay visible for up to a second after a window moved onto it (and wait just as long to reappear after the window moved away). The 60 ms auto-hide watch tick now refreshes overlap while the pointer is outside the dock.
- `bd_window_overlaps` now caches its result and invalidates it from native window geometry/visibility events: Windows registers `SetWinEventHook` notifications for move/resize/show/hide/minimize/cloak/foreground/desktop changes, and Linux selects root `SubstructureNotifyMask`/`PropertyChangeMask` notifications on the helper display. The 1 s poll and settings-change checks remain as a fallback.

### Changed

- **Cheaper overlap scans:** Windows `overlap_proc` quick-rejects non-intersecting windows from `GetWindowRect` before shell/DWM checks, and the cached dock HWND avoids `FindWindowW` on overlap cache hits, reducing idle CPU with intelligent auto-hide enabled.
- **Linux auto-hide cadence:** removed the unused `Shell.fd` registration for the X11 pointer watch. The Linux UI host does not implement `watch_fd`, so registering it forced the runner into its 4 ms degraded poll loop and synthetic `Msg.Watch` turns whenever auto-hide was active. The 60 ms auto-hide timer now drives pointer and overlap checks on both platforms.

## [1.3.6] - 2026-12-25

### Changed

- **CPU usage:** the runner now waits up to 1 s when idle instead of 250 ms; the 1 s running-app poll only raises the dock when app state changes; and Windows multi-window shells (Main + Settings) use the shared thread message queue wait instead of a 16 ms poll cap. Linux hosts with per-window wake queues poll secondary windows at 20 Hz (50 ms) rather than 62 Hz (16 ms).
- **Hover preview cost:** previews now refresh one rotating tile per 50 ms tick (~20 fps) at the displayed tile resolution instead of two tiles per 33 ms at 296×166, rebuild tile lists/titles only when needed, redraw only when a thumbnail/title/state actually changed, and create the Preview window only while visible — closing it after fade-out releases its renderer/font resources.
- **Memory footprint:** vendored D3D12/WGPU per-window budgets were trimmed (1024×1024 R8 glyph atlas, 2048 quads / 16384 glyphs / 512 image instances per ring slot, 1 MB DirectWrite shaped-glyph cache), cutting both idle memory and memory while Preview/Settings are open.
- **Native capture:** Windows drops a redundant full-buffer background pass in `bd_preview_capture`; Linux reads 32-bpp LSB `XImage` pixels directly instead of calling `XGetPixel` for every sample.

### Fixed

- **Sticky hover preview on Windows:** `WM_MOUSELEAVE` now synthesizes a far-outside move event (matching the Linux X11 `LeaveNotify` handler), so moving the pointer off the dock fades/dismisses the preview instead of leaving it open and continuously capturing CPU/GPU work.
- `native/dock_win.c` caches `HWND` + PID → process-exe keys between polls (invalidated on `HSHELL_WINDOWDESTROYED`) so idle polling no longer reopens every desktop process each second.

## [1.3.5] - 2026-12-25

### Added

- **Preferences → About tab:** shows BloodDock's tagline and description, version, active platform/backend (Linux X11/WGPU with XWayland support or Windows 11 Win32/D3D12/DirectComposition), toolkit (Blood + vendored UI), MIT license, and GitHub project address, plus the release/changelog note.
- The **Updates** card (current version, Check for updates, Install update, and Check for updates on startup) moved from **Behavior** to the new **About** tab; Behavior keeps Motion, Auto-hide, Workspace & startup.

### Changed

- Settings tabs now number five (`Appearance`, `Behavior`, `Placements`, `Pinned Applications`, `About`); `SetTab` clamps the new index.

## [1.3.4] - 2026-12-25

### Added

- All-windows hover previews: resting on a running/open app shows every open window of that app at once as a live thumbnail grid (no paging arrows), with the app name, window count, and each window title. Click any tile to focus that exact window; click anywhere outside the card to dismiss it immediately; hovering the card keeps it open via a hover bridge; moving away fades it out after a short grace period. Cards fade/enter and fade/exit smoothly, resize reactively to the window count, capture up to two rotating tiles per 33 ms tick, and release each tile's image slot when a window closes or the card dismisses.
- Attention indicators: apps whose windows request attention show a pulsing amber badge on their dock tile until focused. Linux reads `_NET_WM_STATE_DEMANDS_ATTENTION` or ICCCM `XUrgencyHint`; Windows registers a shell hook for `HSHELL_FLASH` and clears attention on activation or window destruction.
- Pinned Applications search: the Preferences Pinned Applications tab now filters both pinned and available app lists by name or id (case-insensitive), with a **Clear** button, via a live text field.
- App open/close dock motion: keyed app tiles fade/slide in with a spring when a new app opens and leave a fading exit ghost when an app closes; running/attention indicator state changes cross-fade with spring transitions.
- New `bd_pointer_over_rect` and `bd_pointer_down` FFI hooks (implemented on both Linux and Windows) support the interactive preview hover bridge and click-away dismissal. Vendored UI `TextField.new()` and `TextField.text()` accessors support the pinned-app search field.

### Changed

- Dock style refresh: Glass now uses the cross-platform glass shader as real translucent tinted glass with rim highlight, prism, and sheen; Solid has an opaque surface with a crisp hairline and drop shadow; Outline uses dark glass with an accent rim and glow; Neon uses luminous accent-rimmed glass.
- Hover previews are now interactive `FloatingPanel` windows (`NoKey` focus, no click-through/empty input mask) rather than pointer-ignoring panels, so window tiles accept clicks without taking keyboard focus.

### Fixed

- Dock no longer flashes at the top-left corner before its first placement: Windows floating panels and Linux X11 windows are created off-screen at `-32000,-32000` and placed explicitly by BloodDock; both live smoke tests now require on-screen coordinates before accepting placement.
- Linux smoke test verifies the dock moved from its off-screen start to an on-screen position instead of treating `-32000` as placed.

## [1.3.3] - 2026-12-25

### Fixed

- Windows running apps now resolve their icons from the real window/process: regular windows extract the icon from the actual executable, UWP `ApplicationFrameWindow`/`CoreWindow` hosts resolve the hosted package AUMID (with a hosted-process exe fallback), and cached icons use a new `icon-*.png` cache filename so stale wrong icons are regenerated on first launch.
- Windows Start Menu shortcuts now extract icons from the shortcut itself (honoring custom shortcut icon locations) instead of the target executable, normalize executable keys (for example `Riot Client.exe` -> `riot_client`), and carry extra aliases for shortcut display names and executable arguments so running-only and pinned apps match their rows.
- Windows UWP/top-level `CoreWindow` apps are no longer rejected as shell windows; shell hosts (`StartMenuExperienceHost`, `SearchHost`, `ShellExperienceHost`, `TextInputHost`, `LockApp`, `Cortana`) remain filtered.
- Linux running-only apps with no matching desktop entry now try icon-theme lookup candidates derived from the window class (full class, dotted component, `.desktop`-stripped, and `-bin`/`.bin` wrapper names) before falling back to a monogram tile.
- Windows dock/preview windows using DirectComposition no longer apply the 1-bit GDI `SetWindowRgn` rounded clip, so the premultiplied alpha swapchain renders the anti-aliased rounded border smoothly; fallback HWND surfaces still use the rounded region. Rounded corner hit-testing now returns `HTTRANSPARENT` so the transparent corner area passes clicks through.

### Added

- New `bd_win_window_icon` FFI hook (implemented on Windows, stubbed on Linux) returns the cached icon PNG path for a running window, with UTF-8 byte-length return semantics.
- Windows app rows now include an aliases column parsed by `WinAppEntry`/`parse_win_app_line`; the Windows smoke test now accepts the DirectComposition alpha path (`mode=dcomp region=0,0,0`) or rounded-region fallback (`mode=region region=3,0,1`).

## [1.3.2] - 2026-12-25

### Fixed

- Linux codebase parity: `vendor/ui/linux/wgpu_linux.c` now reuses the slot texture, view, and bind group when an uploaded image keeps the same dimensions, matching the D3D12 texture-reuse path on Windows instead of allocating a new texture every preview frame.
- Linux codebase parity: `bd_window_overlaps` in `native/dock_x11.c` now applies desktop filtering only when workspace-only mode is enabled, matching Windows overlap behavior and avoiding hidden smart-hide windows from other workspaces when the filter is off.
- Shared updater comment and docs now describe the platform-specific helper flow instead of Linux-only `pkexec` wording.

### Added

- Windows live smoke test (`tests/windows_smoke.ps1`): launches `BloodDock.exe` with isolated `%APPDATA%`, verifies dock placement and rounded window region (transparent corner + solid center), checks duplicate-launch logging, and runs in the Windows CI job next to the Linux Xvfb smoke test.
- Parity gate now also verifies `package.blood` has matching Linux/Windows link blocks, native sources, C23 flags, and shared `bd_*` symbol filter, plus that both live smoke scripts exist and run in CI.

## [1.3.1] - 2026-12-25

### Added

- Linux/Windows platform parity gate (`tests/check_platform_parity.py`): verifies that every `bd_*` FFI hook declared in `dock_runtime.blood` is defined in both `native/dock_x11.c` and `native/dock_win.c`, that version metadata in `package.blood`, `dock_runtime.blood`, `packaging/`, `docs/`, and `CHANGELOG.md` matches, and that CI covers check/test/lint/build/packaging/smoke and the parity gate on both Linux and Windows runners.
- CI now runs the parity gate on both the Ubuntu and Windows jobs, alongside the existing `blood check`, `blood test`, `blood lint`, Linux package/smoke, and Windows GUI-subsystem checks.
- Documented the parity rules in `AGENTS.md` and `docs/development.md` so future changes keep shared Blood logic, platform hooks, docs, versions, and verification in sync.

## [1.3.0] - 2026-12-25

### Added

- Windows in-app updater: checks the latest GitHub release, selects the Windows ZIP, downloads it with `SHA256SUMS` through hidden PowerShell helpers, verifies the SHA-256, extracts it, replaces the running install after exit, and relaunches BloodDock.
- Windows UWP/Microsoft Store app discovery from the `AppsFolder` shell namespace, limited to packaged apps with stable title-based stems, per-item shell icons, `shell:AppsFolder` launching, and window-title matching for running indicators; desktop Start Menu apps keep executable-based deduplication.
- Windows workspace filtering using `IVirtualDesktopManager`, so workspace-only mode now filters running apps and overlap checks on Windows.
- Drag-to-reorder pinned dock icons (persisted to `apps.conf`) and Up/Down reorder buttons in Preferences -> Pinned Applications.
- Optional Linux SVG icon fallback via `rsvg-convert` when an icon theme only ships SVG artwork.
- Linux live smoke test (`tests/linux_smoke.sh`) using Xvfb, xfwm4, lavapipe, xterm, and real window/preview inspection, plus a GitHub Actions CI workflow for Linux (check, test, build, packages, smoke) and Windows (check, test, build, subsystem check).

### Changed

- Windows Start-at-login creates a Startup `BloodDock.lnk` shortcut via `IShellLinkW` instead of a `BloodDock.cmd` script; legacy `.cmd` files are removed on toggle.
- Windows installer writes `version.txt`, registers an uninstall entry, copies an uninstaller, discovers `BloodDock.exe` regardless of extracted folder name, and stops a running dock before replacing files; `-Uninstall` removes shortcuts, registry entry, and install folder.
- Windows hover-preview capture now reuses cached GDI bitmaps/DCs and updates existing D3D12 textures in place instead of reallocating capture buffers and GPU textures each frame.
- Windows mixed-DPI handling normalizes overlap checks and preview/settings placement against the dock monitor scale.
- Fatal startup errors are appended to `%APPDATA%\blooddock\blooddock.log`, and Windows shows a native error dialog; "already running" is logged without a popup.
- Extracted preview presentation state into the deep `dock_preview.blood` module (`PreviewState`) and added pure drag-target and preview-state tests (27 tests total).
- Fixed the vendored UI sealed-field reads and added `blood-lint.json` allowlist entries for `clone_in_loop` and `unwired_export`, so `blood lint` passes.
- Opening the action strip or Preferences now clears hover and preview state, so a stale preview card no longer reappears after Preferences closes with the pointer elsewhere.

## [1.2.1] - 2026-12-25

### Fixed

- Windows: `BloodDock.exe` is now linked as a GUI-subsystem executable, so launching it starts the dock directly without opening a console/terminal window.
- Windows: floating dock and preview panels no longer request the DWM Mica backdrop, removing the dark rectangular fill around the rounded dock corners.
- Hover previews now appear only for running or open apps; closed pinned apps no longer show a preview card or a "Not running" placeholder.
- Hover preview thumbnails now capture at 296×166 (1:1 with the card) and refresh every 33 ms (~30 fps) instead of 160×90 at 250 ms (~4 fps), removing blur and choppiness.

## [1.2.0] - 2026-12-25

### Added

- Hover window previews: resting the pointer on a dock icon for 350 ms shows a borderless, click-through, non-activating preview card above/below horizontal docks or beside vertical docks. It displays a live ~4 fps thumbnail of the app's active window (falling back to its first window), the app name, and the window title. Minimized/hidden windows and apps without open windows show clear placeholders; the card hides immediately on hover-out and is suppressed for menus, Preferences, and auto-hide.
- Native preview helpers on Linux (`bd_place_preview`, `bd_preview_title`, `bd_preview_capture` using X11 window-drawable capture) and Windows (best-effort `PrintWindow` with screen-DC fallback), plus pure preview dwell/window-choice/card-placement helpers and unit coverage.

### Changed

- README banner uses the hosted animated promo preview; promo media is kept outside the repository and packages.
- README kept as a concise BloodDock overview (features, controls, platform summaries, and doc links); platform install/build/preview details live in `docs/`.

## [1.1.0] - 2026-12-24

### Added

- Right-click **Pin** action for running-but-unpinned apps: pinning appends the app to `apps.conf`, moves it into the pinned section immediately, closes the action strip, and persists across restarts. The action strip shows **Pin** for running-only apps and **Unpin** for pinned apps.
- Unit coverage for platform-aware pin config entries (Windows stems vs Linux `.desktop` paths).

## [1.0.1] - 2026-12-24

### Added

- Windows builds now ship as `BloodDock-1.0.1-windows-x64.zip` and target the Blood `v0.0.22` toolchain with the updated package lock.
- Windows app icons are extracted from 256 px shell icon lists (with a 32 px fallback); old 32 px caches are regenerated automatically, and Windows Terminal/Notepad use their packaged icons.

### Fixed

- Windows right-click and middle-click now reach the dock: the vendored Windows UI host encodes Left/Right/Middle buttons in pointer events instead of forwarding only the left button.
- Windows Terminal no longer appears twice (a pinned entry with a generic alias icon plus an unpinned `windowsterminal` placeholder); its running-window class matches the pinned entry.
- The Windows portable installer replaces `assets` and `docs` on reinstall instead of nesting duplicate folders, and its scripts run in PowerShell 7 or Windows PowerShell 5.1.

## [1.0.0] - 2026-12-24

### Added

- Native X11/EWMH dock controller, rounded XShape mask, focus/minimize/close actions, and ICCCM fallback.
- Unified pinned and running applications, desktop-entry discovery, symlink-safe icon lookup, and monogram fallbacks.
- First-run defaults pin the web browser, file manager, terminal, and text editor.
- Continuous bell-curve magnification with pointer-tied spring scaling and animated neighbour spacing.
- Glowing circular running indicators, active halo, and a hairline separator between pinned and running apps.
- Tabbed Preferences window (`Appearance`, `Behavior`, `Placements`, `Pinned Applications`) with live dock preview.
- Themes (`Blood`, `Midnight`, `Graphite`) and dock styles (`Neon`, `Glass`, `Solid`, `Outline`), with Blood + Neon as the default.
- Full off-screen auto-hide with work-area edge reveal.
- Animated 60 fps hide/show slides with Glide, Spring, Snappy, and Instant styles plus an adjustable duration slider.
- Behavior tab with Motion, Auto-hide, Workspace & startup, and Updates cards.
- Configurable auto-hide delay (0-1200 ms) and edge reveal trigger (1-12 px).
- Current-workspace-only running-app filter and a start-at-login toggle.
- Dock size slider (0-24 px bar padding) plus Auto-adjust size shrink-to-fit behavior for the available screen edge.
- In-app updater with background GitHub Releases checks, SHA256 verification, pkexec installation, and automatic restart.
- Native Windows 11 preview backend (`native/dock_win.c`), Windows app/icon discovery and config/autostart support, plus PowerShell build/install scripts.
- Intelligent auto-hide that stays visible on a clear desktop and hides only when a visible window overlaps the dock.
- Custom BloodDock brand icon in hicolor sizes from 16 to 512 px.
- Debian and RPM packaging plus release automation assets.
- Comprehensive documentation in `docs/` covering installation, usage, configuration, architecture, development, Windows 11, and troubleshooting.

### Fixed

- Vertical dock action menus expand the dock width so every button and label stays fully visible inside the pill.
