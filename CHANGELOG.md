# Changelog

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
