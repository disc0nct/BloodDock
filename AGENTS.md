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
