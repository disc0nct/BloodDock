#!/usr/bin/env bash
# Launch BloodDock. Build: source dev-env.sh && blood build blooddock.main -o BloodDock --release
set -euo pipefail
SELF="${BASH_SOURCE[0]:-$0}"
RESOLVED="$(readlink -f "$SELF" 2>/dev/null || printf '%s' "$SELF")"
DIR="$(cd "$(dirname "$RESOLVED")" && pwd)"
BIN="$DIR/BloodDock"
if [ ! -x "$BIN" ]; then
  echo "BloodDock binary not found at $BIN. Build it first:" >&2
  echo "  cd $DIR && source dev-env.sh && blood build blooddock.main -o BloodDock --release" >&2
  exit 127
fi
exec "$BIN" "$@"
