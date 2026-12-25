#!/usr/bin/env bash
# Headless Linux smoke test for a built BloodDock binary.
# Usage: tests/linux_smoke.sh [path-to-BloodDock]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BIN="${1:-$ROOT/BloodDock}"
if [ ! -x "$BIN" ]; then
  echo "error: binary not found/executable: $BIN" >&2
  exit 2
fi
exec python3 "$ROOT/tests/linux_smoke.py" "$BIN"
