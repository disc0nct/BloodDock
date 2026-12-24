#!/usr/bin/env bash
# Expose BloodDock as a user application (menu entry, launcher, and hicolor icons).
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"
BIN_DIR="$HOME/.local/bin"
APP_DIR="$HOME/.local/share/applications"
ICON_ROOT="$HOME/.local/share/icons/hicolor"
mkdir -p "$BIN_DIR" "$APP_DIR"
ln -sfn "$DIR/run.sh" "$BIN_DIR/BloodDock"

# Install the BloodDock icon at every standard hicolor size.
for size in 16 24 32 48 64 128 256 512; do
  src="$DIR/assets/icon/blooddock-$size.png"
  if [ -f "$src" ]; then
    dst="$ICON_ROOT/${size}x${size}/apps"
    mkdir -p "$dst"
    cp "$src" "$dst/blooddock.png"
  fi
done
gtk-update-icon-cache -f -t "$ICON_ROOT" >/dev/null 2>&1 || true

cat > "$APP_DIR/BloodDock.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Version=1.0
Name=BloodDock
Comment=Sleek application dock built in Blood
Exec=$BIN_DIR/BloodDock
Icon=blooddock
Terminal=false
Categories=Utility;
StartupNotify=false
DESKTOP
update-desktop-database "$APP_DIR" >/dev/null 2>&1 || true
echo "Installed BloodDock launcher, desktop entry, and hicolor icons."
