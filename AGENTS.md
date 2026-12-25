This is a Blood package (`package.blood` + `.blood` files).
Run `blood guide` for syntax/laws, `blood guide std` for typed stdlib signatures, and `blood guide list` for all topics.
Run `blood check` and `blood test` after edits (both auto-sync disk).

## Release Policy

Every verified working change must be released:

1. Update `CHANGELOG.md` and bump the version in `package.blood`, `dock_runtime.blood` (`APP_VERSION`), packaging metadata/scripts (`packaging/blooddock.spec`, `packaging/blooddock.metainfo.xml`, `packaging/build-packages.sh`, `packaging/build-windows.ps1`), and versioned docs/fallback paths.
2. Re-run `blood check blooddock.main`, `blood test dock_model_tests.blood`, the Windows package build, and live verification of the changed Windows dock flow.
3. Rebuild `dist/BloodDock-<version>-windows-x64.zip`, and Linux packages when a Linux build environment is available.
4. Commit the change and version bump, tag `v<version>`, push `main` and the tag, and publish a GitHub release with the built artifacts and matching release notes.
5. If only Windows could be built, say so plainly in the release notes: keep Linux docs/commands version-agnostic and note that the last Linux packages remain on their earlier release.

## Platform Parity

Linux and Windows are co-equal targets and must stay in sync:

- Shared behavior lives in the Blood sources (`main.blood`, `dock_model.blood`, `dock_runtime.blood`, `dock_settings.blood`, `dock_preview.blood`). Platform-specific behavior goes behind `bd_*` hooks declared in `pub extern service X11Dock` (`dock_runtime.blood`) and implemented or safely stubbed in both `native/dock_x11.c` and `native/dock_win.c`.
- Platform host fixes and optimizations belong in the shared Blood code first, then mirrored in both hosts where applicable (for example `vendor/ui/win/d3d12_win.c` and `vendor/ui/linux/wgpu_linux.c` texture reuse, window filtering, and preview capture).
- Any feature or fix touching one platform must be checked against the other, reflected in both Linux docs (`docs/user-guide.md`, `docs/installation.md`, `docs/troubleshooting.md`, `docs/architecture.md`) and Windows docs (`docs/windows.md`), and covered by shared model tests and both live smoke tests (`tests/linux_smoke.sh`, `tests/windows_smoke.ps1`) where possible.
- Run `python tests/check_platform_parity.py` before every release. Both the Linux and Windows jobs in `.github/workflows/ci.yml` must pass on the same commit, including both live smoke tests, and version metadata (`package.blood`, `dock_runtime.blood`, `packaging/`, `docs/`, `CHANGELOG.md`) must stay synchronized.
