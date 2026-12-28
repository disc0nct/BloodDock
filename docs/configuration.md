# Configuration reference

BloodDock stores user files under:

```text
$XDG_CONFIG_HOME/blooddock/    (default: ~/.config/blooddock/; Windows: %APPDATA%\blooddock\)
├── apps.conf                  pinned applications
└── settings.conf              dock preferences
```

On Linux the autostart entry lives under `$XDG_CONFIG_HOME/autostart/blooddock.desktop`; on Windows it is `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\BloodDock.lnk`.

## apps.conf

Plain text with one desktop application ID (desktop-entry stem) per line. Blank lines and lines starting with `#` are ignored.

```ini
# BloodDock pinned apps: one .desktop id per line.
firefox
thunar
xfce4-terminal
org.xfce.mousepad
```

On first run, BloodDock picks one installed app from each of four categories: web browser, file manager, terminal, and default text editor. Running-only applications appear automatically without being listed here; right-click → **Pin** adds a running app to `apps.conf`, right-click → **Unpin** removes a pinned app, and **Preferences → Pinned Applications** can add discovered apps.

## settings.conf

Plain `key=value` lines. Unknown keys and malformed numeric values are ignored; boolean keys accept `true`/`1` as true and treat any other value as false. Out-of-range values are clamped on load, and changes made in Preferences are written back with comments.

| Key | Default | Range / values | Description |
|---|---|---|---|
| `icon_size` | `48` | 36–56 | Base icon size in pixels |
| `zoom_pct` | `25` | 0–60 | Hover magnification percentage |
| `spacing` | `0` | 0–6 | Extra spacing between icons in pixels |
| `radius` | `16` | 12–36 | Dock pill corner radius in pixels |
| `edge_margin` | `4` | 0–24 | Gap from the chosen screen edge in pixels |
| `position` | `0` | `0` Bottom, `1` Top, `2` Left, `3` Right | Dock screen edge |
| `align` | `1` | `0` Start, `1` Center, `2` End | Alignment along the edge |
| `theme_id` | `2` | `0` Midnight, `1` Graphite, `2` Blood | Color theme |
| `style_id` | `3` | `0` Glass, `1` Solid, `2` Outline, `3` Neon | Dock surface style |
| `accent_id` | `0` | `0` Auto, `1` Red, `2` Blue, `3` Green, `4` Amber, `5` Violet, `6` Rose | Accent override for active indicators (running indicators use a softer accent tint) and Outline/Neon rims (`0` follows the theme) |
| `opacity_pct` | `100` | 40–100 | Dock surface opacity percentage |
| `show_indicators` | `true` | `true` / `false` | Draw running/active indicators |
| `indicator_style` | `0` | `0` Dots, `1` Pills, `2` Bars, `3` Rings, `4` Squares, `5` Diamond | Running/active indicator shape |
| `indicator_color_mode` | `0` | `0` Accent, `1` App icon | Indicator color source: the selected/theme accent, or each app icon's dominant saturated color (accent fallback for monochrome/missing icons) |
| `click_fx_style` | `0` | `0` Ripple, `1` Glow, `2` Spring, `3` Tactile, `4` Off | Press and release click feedback style for dock icons; `Off` disables the feedback without changing click actions |
| `show_separator` | `true` | `true` / `false` | Draw the hairline (and its gap) between pinned and running-only apps |
| `minimize_on_click` | `true` | `true` / `false` | Clicking the active app minimizes its windows |
| `auto_hide` | `false` | `true` / `false` | Full off-screen auto-hide until edge touch |
| `smart_hide` | `false` | `true` / `false` | Hide only when a visible window overlaps the dock |
| `anim_style` | `0` | `0` Glide, `1` Spring, `2` Snappy, `3` Instant | Hide/show animation curve |
| `anim_ms` | `220` | 80–400 | Hide/show animation duration in milliseconds |
| `hide_delay_ms` | `0` | 0–1200 | Delay before auto-hide fires (monotonic-clock timed) |
| `edge_trigger` | `3` | 1–12 | Edge reveal strip thickness in pixels |
| `show_previews` | `true` | `true` / `false` | Show interactive hover window previews |
| `preview_delay_ms` | `350` | 0–1200 | Hover dwell before the preview card appears (`0` is Instant) |
| `workspace_only` | `false` | `true` / `false` | Show running apps/windows only from the current workspace |
| `show_unpinned` | `true` | `true` / `false` | Show unpinned running apps; when false only pinned apps appear |
| `dock_size` | `4` | 0–24 | Extra bar padding around icons (0 makes horizontal bars 68 px high at default icon size; 24 makes them 92 px) |
| `auto_adjust` | `true` | `true` / `false` | Shrink spacing then icon size (min 20 px) to fit within 90% of the available screen edge |
| `update_auto_check` | `true` | `true` / `false` | Check GitHub Releases for updates once at startup |

`auto_hide` and `smart_hide` are mutually exclusive: if both are true in a file, `smart_hide` wins and `auto_hide` loads as `false`.

Boolean values accept `true`/`false` (also `1`/`0` in the parser).

### Example

```ini
# BloodDock settings. Edit via Preferences; values are clamped on load.
icon_size=44
zoom_pct=15
spacing=2
radius=36
edge_margin=8
position=2
align=1
theme_id=2
style_id=3
accent_id=1
opacity_pct=90
show_indicators=true
indicator_style=1
indicator_color_mode=0
click_fx_style=0
show_separator=true
minimize_on_click=true
auto_hide=false
smart_hide=true
anim_style=1
anim_ms=280
hide_delay_ms=300
edge_trigger=6
show_previews=true
preview_delay_ms=350
workspace_only=true
show_unpinned=true
```

## Autostart entry

### Runtime update files

The updater stores transient files in `$XDG_CONFIG_HOME/blooddock/` on Linux or `%APPDATA%\blooddock\` on Windows: `update-check.json`, `update-check.rc`, `update-package.url`, `update-sums.url`, `update-kind`, `update-progress` (and its `.tmp` during atomic writes), `update-install.rc`, `update-install.error`, `update-install.log`, plus the downloaded package and `SHA256SUMS`. They can be deleted when idle.

`update-progress` is a small line-oriented snapshot written by the helper while an install is running:

```ini
phase=downloading
percent=64
detail=24.8 of 38.7 MB
```

`phase` is one of `preparing`, `downloading`, `verifying`, `installing`, `ready`, or `failed`; `percent` is `0`–`100` or `-1` when the total size is unknown; `detail` is a short status line shown under the progress bar. BloodDock polls this file at 150 ms while an updater job is active and combines it with `update-install.rc` (`0` success, `1` failure).

### Autostart entry

`$XDG_CONFIG_HOME/autostart/blooddock.desktop` is written and updated by the **Start BloodDock at login** switch:

```ini
[Desktop Entry]
Type=Application
Name=BloodDock
Comment=Application dock
Exec=/usr/bin/BloodDock
Terminal=false
X-GNOME-Autostart-enabled=true
Hidden=false
```

When disabled, BloodDock rewrites the file with:

```ini
X-GNOME-Autostart-enabled=false
Hidden=true
```

You can remove the file manually to fully delete the autostart entry. BloodDock only considers the entry enabled when the file contains `[Desktop Entry]` and not `Hidden=true`.

## Applying manual edits

- Preferences changes apply immediately and save automatically.
- Manually edited `apps.conf` or `settings.conf` files are loaded when BloodDock starts; restart BloodDock after editing.
- `Preferences → Reset to defaults` restores default settings (including `accent_id=0`, `opacity_pct=100`, `indicator_style=0`, `indicator_color_mode=0`, `click_fx_style=0`, `show_separator=true`, `show_previews=true`, `preview_delay_ms=350`, `show_unpinned=true`, `dock_size=4`, `auto_adjust=true`, `update_auto_check=true`) and turns off start at login. Pinned apps are kept.
- Hover previews stay interactive when `auto_hide` or `smart_hide` is enabled: while the preview card is open or hovered the dock remains visible, and moving the pointer from the dock icon onto the card keeps both open until focus or dismissal.
