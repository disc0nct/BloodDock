# Development guide

## Environment

The repository builds with the Blood 0.0.25+ toolchain and a local native dependency bundle. `dev-env.sh` currently points `DEPS` at `/home/silini/.local/blood-dock-deps`, exports `BLOOD_CC` as the bundled clang, and sets `LD_LIBRARY_PATH` for the vendored UI host/native libraries. Adjust `DEPS` if your dependencies are elsewhere.

```sh
source dev-env.sh
blood check blooddock.main
blood test dock_model_tests.blood
blood lint
blood build blooddock.main -o BloodDock --release
./run.sh
```

`blood check` and `blood test` can be slow under emulated environments; a passing test summary looks like:

```text
ok listed=0 picked=28 executed=28 passed=28 failed=0 skipped=0 refused=0
```

`blood lint` exits 0 with advisory lints; warnings are treated as failures by the project's release gate.

Run `./install.sh` to expose a source build in the desktop menu and `~/.local/bin/BloodDock`.

## Tests

`dock_model_tests.blood` contains fast, pure tests covering:

- desktop-entry parsing, IDs, launchability, and shell quoting
- default first-run pins and category selection
- settings defaults, parse/clamp/round-trip validation
- dock geometry, dock-size padding, vertical/horizontal content sizes, menu split widths
- hover magnification and continuous zoom curves
- hide/show easing curves and offsets
- auto-fit spacing/icon shrink rules and 20 px floor
- updater restart background command shape
- Windows app line parsing and default first-run pins
- updater version comparison, release metadata parsing (including the Windows ZIP asset), `update_asset_url` platform selection, checksum parsing, and package-kind choice
- hide-delay nanosecond conversion
- autostart desktop-entry generation and enabled-state parsing
- hover-preview dwell timing, running-app eligibility, all-window grid layout/tile hit-testing, fade ramps, and four-edge card placement/clamping
- `PreviewState`/`PreviewItem` reset behavior (including the minimized flag), snapshot urgent-flag parsing, and drag-to-reorder target clamping
- new settings fields, parsing/clamping/round-trip, accent names/colors, opacity scaling, indicator style/color-mode names, click-effect style names/hints, and custom preview delay helpers
- click feedback animation curves: press compression, release lift/spring/glow/ring curves, style-aware scale mapping for Ripple/Glow/Spring/Tactile/Off
- icon accent extraction (dominant green/orange, mixed dominance, grayscale/transparent/empty fallbacks, dark-color lifting) and accent-vs-icon indicator color selection
- running icon-theme lookup candidates derived from window classes (dotted, `.desktop`, and `-bin`/`.bin` names)

Keep new pure logic in `dock_settings.blood`, `dock_model.blood`, or `dock_preview.blood` so it can be unit-tested. UI and X11 behavior are validated with a virtual X server:

```sh
Xvfb :99 -screen 0 1366x768x24 &
DISPLAY=:99 xfwm4 --compositor=off &
env DISPLAY=:99 XDG_CONFIG_HOME=/tmp/blooddock-test ./run.sh
```

### Linux live smoke test and CI

`tests/linux_smoke.sh [binary]` runs `tests/linux_smoke.py` against a real Linux binary with Xvfb, xfwm4, xterm, `libXtst` (for click injection), and the lavapipe software Vulkan ICD when available. It verifies the dock moves on-screen from its off-screen initial position, transparent rounded corners, no preview for a closed pinned app, a minimized-window preview thumbnail from the poll-time preview cache, hovering the preview card without it closing, clicking the tile to restore/focus xterm via `XTestFakeButtonEvent` (asserting the window is viewable and `_NET_ACTIVE_WINDOW` is the probe), preview hiding on hover-out, intelligent auto-hide hide/reveal latency (`smart_hide=true`, `hide_delay_ms=0`) while the xterm probe is moved onto and away from the dock through `_NET_MOVERESIZE_WINDOW` across three poll phases (`<=500 ms` each; reported as `autohide=<hide>ms/<show>ms`, plus an informational 2 s single-core `idle_cpu=<percent>%` sample from `/proc/<dock>/stat` while `smart_hide` is active), and a second right-edge classic auto-hide run with `show_unpinned=false` where a separate unpinned xterm is excluded (compact geometry), a re-minimized xterm probe keeps the dock and preview visible together, clicking the tile restores and focuses xterm, and restarting with `show_unpinned=true` includes the unpinned app (`preview_right=auto-hide+minimized unpinned=excluded+included`). Run it with:

```sh
bash tests/linux_smoke.sh ./BloodDock
```

The server build environment runs Blood under QEMU (`-cpu max`) because the host lacks AVX2/BMI2; first-frame shader compilation under lavapipe can take several seconds, so the smoke test waits up to 60 s for dock placement. The Windows counterpart is `tests/windows_smoke.ps1`:

```powershell
powershell -ExecutionPolicy Bypass -File .\tests\windows_smoke.ps1 -Binary .\.windows-build\BloodDock.exe
```

It launches BloodDock with an isolated temporary `%APPDATA%`, verifies the dock window is placed and uses the DirectComposition alpha path (`mode=dcomp region=0,0,0` with a round radius hit-test property) or the rounded-region fallback (`mode=region region=3,0,1`), checks that a second launch exits cleanly and logs `BloodDock is already running.`, then isolates the desktop by minimizing other windows (restoring them in `finally`), launches a `smart_hide=true` / `hide_delay_ms=0` dock, moves a temporary probe window onto and away from it across three poll phases, asserts hide/reveal `<=500 ms` (`autohide=<hide>ms/<show>ms`), verifies the executable's embedded Win32 icon (`ExtractIconExW`) and the window class/window icons (`GetClassLongPtrW` + `WM_GETICON`, reported as `icons=<count>`), and runs a third right-edge `auto_hide=true` / `show_unpinned=false` dock pinned to a temporary Start Menu shortcut for the PowerShell process itself: a pumped red probe window is created, minimized after the poll-time preview cache primes it while a separate minimized File Explorer window verifies `show_unpinned=false` compact geometry, the right-edge dock is revealed by edge touch, the preview is checked for cached red thumbnail pixels, the pointer is moved across the dock-to-card bridge while verifying the dock and preview stay visible, a left click on the tile is checked to restore/focus the probe and close the preview, and a restart with `show_unpinned=true` verifies the unpinned Explorer app is added (`preview=auto-hide+minimized unpinned=excluded+included`). It then cleans up processes and the temp config.

`.github/workflows/ci.yml` runs parity, `blood check`, `blood test`, `blood lint`, `blood build` (on `ubuntu-24.04` with `BLOOD_CPU=generic` so release packages target glibc 2.39 and baseline x86-64 CPUs), packaging, and the live smoke test on Ubuntu, plus parity, check/test/lint, build, a Windows GUI-subsystem check, and the live Windows smoke test on `windows-latest`.

### Platform parity gate

Linux and Windows are co-equal targets. Run the parity gate locally before committing or releasing:

```sh
python tests/check_platform_parity.py
# expected: PLATFORM_PARITY_OK version=1.7.2 ffi=31 backends=linux+windows ci=linux+windows
```

It verifies that every `bd_*` FFI hook declared in `pub extern service X11Dock` is defined in both `native/dock_x11.c` and `native/dock_win.c`, that `package.blood` has matching Linux and Windows link targets with `-std=c23`, the shared `bd_*` symbol filter, and the Windows icon resource link/files, that version metadata in `package.blood`, `dock_runtime.blood`, `packaging/`, `docs/windows.md`, `docs/installation.md`, and `CHANGELOG.md` matches, and that CI runs check/test/lint/build/packaging plus both live smoke tests and this gate on Linux and Windows runners. Both CI jobs must pass on the same commit before tagging a release.

Manual checks beyond the automated smoke suite (the smoke tests do not open Settings or drive the updater UI) in the virtual display: placement on all four edges, hide/show animation progress and overshoot, auto-hide delay and trigger widths, vertical action strip width (`144 px` when open), workspace filtering across EWMH desktops, dock-size/auto-fit geometry, Preferences live preview and pinned-app search, Settings scrollbar drag/track click/wheel and scroll reset, hover-preview dwell/all-window grid/card placement across all four edges/click-to-focus/click-away dismiss, and updater check/download flow against a local fixture server with a fake `pkexec` in `PATH` (including Downloading → Verifying → Installing progress, explicit Relaunch, and What's New highlights).

## Adding a setting

1. Add a field with a default to `Settings` in `dock_settings.blood`.
2. Clamp it in `Settings.clamped`.
3. Parse it in `parse_settings` and write it in `format_settings`.
4. Extend the settings unit test in `dock_model_tests.blood`.
5. Add a `Msg` variant and control in `main.blood`, wire `on()` and the settings-dirty post-loop if runtime behavior changes.
6. Document the key in `docs/configuration.md` and update README/CHANGELOG if it is user-visible.

## Adding a transient message or timer

- Add the message to `Msg` in `main.blood`.
- Handle it in `on()`; avoid doing native/IO work there unless needed.
- For runner/native work, set a State flag in `on()` and process it in the post-turn loop in `main()`.
- Declare repeating timers in `shell()` only while their feature is active (as with `autohide`, `anim`, the 16 ms `click_fx` tick while a click effect is playing, the 50 ms `preview` tick used only while hovering or previewing, the 16 ms `preview_fx` fade tick, and the 120 ms `attention` pulse tick while an app is urgent) so idle turns stay cheap. The dock runner waits up to 1 s when idle; keep event-driven wakeups immediate and avoid unconditional per-poll native calls or redraws.

## Native helper changes

`native/dock_x11.c` and `native/dock_win.c` are compiled through `package.blood` FFI linkage per platform. When adding a native function:

1. Add the C function to both backends (or a stub returning a safe value on the other platform) and a declaration in `pub extern service X11Dock` in `dock_runtime.blood`.
2. Keep the symbol prefix `bd_*` to match the package FFI filter.
3. Run `python tests/check_platform_parity.py` to confirm both backends provide every declared hook.
4. Compile-check with the local clang and X11 headers:

```sh
source dev-env.sh
"$BLOOD_CC" -std=c23 -I"$DEPS/include" -c native/dock_x11.c -Wall -Wextra -o /tmp/dock_x11.o
```

`bd_query` output is line-oriented (`A <hex>` and `W <hex> <instance.class> <0|1>` with the trailing urgency flag); preserve this format when extending runtime parsing.

Hover-preview native hooks are `bd_place_preview` (move/shape/raise the interactive borderless preview window without activating it), `bd_preview_title` (UTF-8 window title), `bd_preview_capture` (RGBA thumbnail of a window drawable), `bd_pointer_over_rect` (logical root-coordinate rectangle pointer check for the hover bridge), and `bd_pointer_down` (mouse-button polling for click-away dismissal). Do not apply an empty X11 `ShapeInput` mask or `WS_EX_TRANSPARENT` to the preview window, because clicking a window tile must reach the preview; instead the app polls `bd_pointer_down` and dismisses on presses outside the card rectangle.

Windows-only hooks (`bd_win_message_box`, `bd_win_autostart_set`, `bd_win_autostart_enabled`) have safe stubs in `native/dock_x11.c`. The Windows updater helpers `bd_update_check_start` and `bd_update_install_start` write hidden PowerShell scripts into `%APPDATA%\blooddock` and run them with `CreateProcessW`; the same status files (`update-check.rc/.json`, `update-install.rc/.error/.log`, and the atomic `update-progress` snapshot) are polled by `main.blood` on both platforms.

## Windows 11 build

Native Windows builds run on Windows 11 with Blood's Windows toolchain; see [Windows 11](windows.md) for prerequisites, PowerShell scripts, and platform behavior. The Windows executable links with `/SUBSYSTEM:WINDOWS` (via linker directives in `native/dock_win.c`) so it starts without a console window; keep that directive when changing the Windows backend or linker flags. The brand icon is generated into `assets/icon/blooddock.ico` by `python assets/icon/generate_icon.py` (BMP/DIB entries for 16-128 px plus a PNG 256 px entry) and compiled by `powershell -ExecutionPolicy Bypass -File .\assets\icon\compile_windows_resource.ps1` into `native/blooddock_icon.lib`, which is a compiled Win32 `.res` passed through `package.blood`'s `lib_dirs`/`libs`. Keep it as `.res` content rather than a COFF `.rsrc` object: Blood injects its own version/manifest resource and lld-link merges a single extra `.res` input while rejecting a second resource object. The Windows UI host loads icon resource ID 1 for its window class and applies it in `WM_CREATE` via `WM_SETICON`. Floating panel windows skip the DWM system backdrop in the vendored Windows UI host so transparent rounded corners stay clean. Windows discovery scans Start Menu `.lnk` files plus packaged UWP entries from `AppsFolder`; UWP entries use `explorer.exe shell:AppsFolder\<AUMID>` and stable title-based stems, and icons come from combined-PIDL shell icon lists cached under `%APPDATA%\blooddock\icons`.

## Packaging and release checks

```sh
source dev-env.sh
python tests/check_platform_parity.py
blood check blooddock.main
blood test dock_model_tests.blood
blood lint
blood build blooddock.main -o BloodDock --release
PATH="$PATH" ./packaging/build-packages.sh
bash tests/linux_smoke.sh ./BloodDock
```

Packaging needs `dpkg-deb` and `rpmbuild`; `patchelf` is optional but recommended to set `RUNPATH=$ORIGIN`.

### Vendored BloodHeroUI

Preferences uses vendored BloodHeroUI v0.2.0 workspace packages under `vendor/hero.core`, `vendor/hero.theme`, and `vendor/hero`; keep their `LICENSE` and `NOTICE` files. `vendor/ui` is a patched fork of an older Blood `ui`, so compatibility shims live there (`Direction`, `probe_enter`, `View.rtl`, `View.describe_heading`, `Font` line/spacing fields + `block_height`, `Style.scale`, and `ui.motion`-typed transitions). If you update BloodHeroUI or `vendor/ui`, re-run `blood pkg lock`, `blood check blooddock.main`, `blood test dock_model_tests.blood`, and `blood lint` before releasing. The workspace deliberately omits HeroUI's textarea module and its external `motion`/`ui.doc` package requirements; keep that in mind when syncing upstream files.

Before publishing:

- update `CHANGELOG.md` and bump the version in `package.blood`, `dock_runtime.blood`, packaging metadata, and versioned docs
- verify `dist/SHA256SUMS` (or the Windows ZIP checksum when only Windows was built)
- extract both packages and confirm binary hash, `$ORIGIN` runpath, docs, icons, desktop entry, and wrapper layout
- run the Linux live smoke test and the Windows dock/installer flow
- only build Linux packages when `dpkg-deb` and `rpmbuild` are available; otherwise say plainly in the release notes that last Linux packages remain on their earlier release
- smoke-test the extracted wrapper or the Windows dock flow
- confirm no legacy/third-party brand references in source, history, docs, packages, or release notes
- keep the public commit history clean and conventional
- commit, tag `v<version>`, push `main` and the tag, and publish a GitHub release with the built artifacts

## Code style

- Follow existing Blood style: small pure helpers, explicit structs, comments only where behavior is non-obvious.
- Keep the dock compact: motion and new controls should not grow the resting bar size.
- Prefer native X11/EWMH calls in `native/dock_x11.c` over spawning external utilities.
- Keep the public README short; put detailed material in `docs/`.
- Tests should assert real behavior, not re-implement the production formula in the test.

## Documentation

Documentation lives in `docs/` and is linked from the main README. When adding a feature or setting, update:

- `docs/user-guide.md` for visible behavior
- `docs/configuration.md` for config keys/ranges
- `docs/architecture.md` for internal design changes
- `docs/troubleshooting.md` for new failure modes and fixes
- `CHANGELOG.md` for release notes
