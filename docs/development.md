# Development guide

## Environment

The repository builds with the Blood toolchain and a local native dependency bundle. `dev-env.sh` currently points `DEPS` at `/home/silini/.local/blood-dock-deps`, exports `BLOOD_CC` as the bundled clang, and sets `LD_LIBRARY_PATH` for the vendored UI host/native libraries. Adjust `DEPS` if your dependencies are elsewhere.

```sh
source dev-env.sh
blood check blooddock.main
blood test dock_model_tests.blood
blood build blooddock.main -o BloodDock --release
./run.sh
```

`blood check` and `blood test` can be slow under emulated environments; a passing test summary looks like:

```text
ok listed=0 picked=23 executed=23 passed=23 failed=0 skipped=0 refused=0
```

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
- updater version comparison, release metadata parsing, checksum parsing, and package-kind choice
- hide-delay nanosecond conversion
- autostart desktop-entry generation and enabled-state parsing

Keep new pure logic in `dock_settings.blood` or `dock_model.blood` so it can be unit-tested. UI and X11 behavior are validated with a virtual X server:

```sh
Xvfb :99 -screen 0 1366x768x24 &
DISPLAY=:99 xfwm4 --compositor=off &
env DISPLAY=:99 XDG_CONFIG_HOME=/tmp/blooddock-test ./run.sh
```

Useful checks in the virtual display: placement on all four edges, hide/show animation progress and overshoot, auto-hide delay and trigger widths, vertical action strip width (`144 px` when open), workspace filtering across EWMH desktops, dock-size/auto-fit geometry, Preferences live preview, and updater check/download flow against a local fixture server with a fake `pkexec` in `PATH`.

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
- Declare repeating timers in `shell()` only while their feature is active (as with `autohide` and `anim`) so idle turns stay cheap.

## Native helper changes

`native/dock_x11.c` and `native/dock_win.c` are compiled through `package.blood` FFI linkage per platform. When adding a native function:

1. Add the C function to both backends (or a stub returning a safe value on the other platform) and a declaration in `pub extern service X11Dock` in `dock_runtime.blood`.
2. Keep the symbol prefix `bd_*` to match the package FFI filter.
3. Compile-check with the local clang and X11 headers:

```sh
source dev-env.sh
"$BLOOD_CC" -std=c23 -I"$DEPS/include" -c native/dock_x11.c -Wall -Wextra -o /tmp/dock_x11.o
```

`bd_query` output is line-oriented (`A <hex>` and `W <hex> <instance.class>`); preserve this format when extending runtime parsing.

## Windows 11 build

Native Windows builds run on Windows 11 with Blood's Windows toolchain; see [Windows 11](windows.md) for prerequisites, PowerShell scripts, and preview limitations.

## Packaging and release checks

```sh
source dev-env.sh
blood check blooddock.main
blood test dock_model_tests.blood
blood build blooddock.main -o BloodDock --release
PATH="$PATH" ./packaging/build-packages.sh
```

Packaging needs `dpkg-deb` and `rpmbuild`; `patchelf` is optional but recommended to set `RUNPATH=$ORIGIN`.

Before publishing:

- update `CHANGELOG.md` and bump the version in `package.blood`, `dock_runtime.blood`, packaging metadata, and versioned docs
- verify `dist/SHA256SUMS` (or the Windows ZIP checksum when only Windows was built)
- extract both packages and confirm binary hash, `$ORIGIN` runpath, docs, icons, desktop entry, and wrapper layout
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
