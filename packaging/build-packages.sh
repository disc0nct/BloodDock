#!/usr/bin/env bash
# Build BloodDock Debian (.deb) and RPM (.rpm) packages from the release binary.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="${VERSION:-1.6.0}"
RELEASE="${RELEASE:-1}"
MAINTAINER="disc0nct <disc0nct@users.noreply.github.com>"

BIN="${BLOODDOCK_BIN:-$ROOT/BloodDock}"
if [ ! -x "$BIN" ]; then
  echo "error: release binary not found at $BIN" >&2
  echo "build it first: source dev-env.sh && blood build blooddock.main -o BloodDock --release" >&2
  exit 1
fi

WGPU_LIB="${WGPU_LIB:-}"
if [ -z "$WGPU_LIB" ]; then
  for cand in \
    "$HOME/.local/blood-dock-deps/usr/lib/x86_64-linux-gnu/libwgpu_native.so" \
    "/usr/local/lib/libwgpu_native.so" \
    "/usr/lib/x86_64-linux-gnu/libwgpu_native.so" \
    "/usr/lib64/libwgpu_native.so"; do
    if [ -f "$cand" ]; then WGPU_LIB="$cand"; break; fi
  done
fi
if [ -z "$WGPU_LIB" ] || [ ! -f "$WGPU_LIB" ]; then
  echo "error: libwgpu_native.so not found (set WGPU_LIB)" >&2
  exit 1
fi

for tool in dpkg-deb tar sha256sum; do
  command -v "$tool" >/dev/null 2>&1 || { echo "error: missing $tool" >&2; exit 1; }
done
if ! command -v rpmbuild >/dev/null 2>&1; then
  echo "error: rpmbuild not found (install the rpm package)" >&2
  exit 1
fi

DIST="$ROOT/dist"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$DIST"
rm -f "$DIST"/blooddock_*.deb "$DIST"/blooddock-*.rpm "$DIST/SHA256SUMS"

ICON_SIZES=(16 24 32 48 64 128 256 512)

stage_files() {
  local stage="$1"
  install -d "$stage/usr/bin" \
             "$stage/usr/lib/blooddock" \
             "$stage/usr/share/applications" \
             "$stage/usr/share/metainfo" \
             "$stage/usr/share/doc/blooddock"
  install -m 0755 "$BIN" "$stage/usr/lib/blooddock/BloodDock"
  if command -v patchelf >/dev/null 2>&1; then
    patchelf --set-rpath '$ORIGIN' "$stage/usr/lib/blooddock/BloodDock"
  fi
  install -m 0644 "$WGPU_LIB" "$stage/usr/lib/blooddock/libwgpu_native.so"
  install -m 0755 "$ROOT/packaging/blooddock-wrapper.sh" "$stage/usr/bin/BloodDock"
  install -m 0644 "$ROOT/packaging/blooddock.desktop" "$stage/usr/share/applications/blooddock.desktop"
  install -m 0644 "$ROOT/packaging/blooddock.metainfo.xml" "$stage/usr/share/metainfo/blooddock.metainfo.xml"
  install -m 0644 "$ROOT/LICENSE" "$stage/usr/share/doc/blooddock/LICENSE"
  install -m 0644 "$ROOT/vendor/hero/LICENSE" "$stage/usr/share/doc/blooddock/BLOODHEROUI-LICENSE.txt"
  install -m 0644 "$ROOT/vendor/hero/NOTICE" "$stage/usr/share/doc/blooddock/BLOODHEROUI-NOTICE.txt"
  install -m 0644 "$ROOT/README.md" "$stage/usr/share/doc/blooddock/README.md"
  install -m 0644 "$ROOT/CHANGELOG.md" "$stage/usr/share/doc/blooddock/CHANGELOG.md"
  install -d "$stage/usr/share/doc/blooddock/docs"
  install -m 0644 "$ROOT"/docs/*.md "$stage/usr/share/doc/blooddock/docs/"
  for size in "${ICON_SIZES[@]}"; do
    install -D -m 0644 "$ROOT/assets/icon/blooddock-${size}.png" \
      "$stage/usr/share/icons/hicolor/${size}x${size}/apps/blooddock.png"
  done
}

# ---- Debian package ---------------------------------------------------------
DEB="$WORK/debroot"
stage_files "$DEB"
install -d "$DEB/DEBIAN"
du_kb="$(du -sk "$DEB" | cut -f1)"
cat > "$DEB/DEBIAN/control" <<EOF
Package: blooddock
Version: ${VERSION}
Section: utils
Priority: optional
Architecture: amd64
Depends: libc6, libx11-6, libxext6, libwayland-client0, libxkbcommon0, libxcb1, libxcb-randr0, libharfbuzz0b, libfontconfig1, libfreetype6, libdbus-1-3, libglib2.0-bin
Recommends: libvulkan1, mesa-vulkan-drivers
Installed-Size: ${du_kb}
Maintainer: ${MAINTAINER}
Homepage: https://github.com/disc0nct/BloodDock
Description: sleek application dock built in Blood
 BloodDock is a slim Linux application dock with pinned and running
 applications, continuous bell-curve magnification, selectable click effects,
 glowing running indicators, BloodHeroUI sidebar Preferences with live preview,
 dock styles, and full off-screen auto-hide.
EOF
cat > "$DEB/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database -q /usr/share/applications || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -q -t /usr/share/icons/hicolor || true
fi
exit 0
EOF
cat > "$DEB/DEBIAN/postrm" <<'EOF'
#!/bin/sh
set -e
if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database -q /usr/share/applications || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -q -t /usr/share/icons/hicolor || true
fi
exit 0
EOF
chmod 0755 "$DEB/DEBIAN/postinst" "$DEB/DEBIAN/postrm"
cat > "$DEB/usr/share/doc/blooddock/copyright" <<EOF
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: BloodDock
Upstream-Contact: ${MAINTAINER}
Source: https://github.com/disc0nct/BloodDock

Files: *
Copyright: 2026 disc0nct
License: MIT

Files: vendor/hero/* vendor/hero.core/* vendor/hero.theme/*
Copyright: 2026 BloodHeroUI contributors
Copyright: 2026 RuneHeroUI contributors
Copyright: 2025 NextUI Inc.
Copyright: 2026 HeroGPUI contributors
License: Apache-2.0
 On Debian systems, the complete text of the Apache License 2.0 can be found in
 /usr/share/common-licenses/Apache-2.0; the upstream text and notice are also
 installed under /usr/share/doc/blooddock/BLOODHEROUI-LICENSE.txt and
 /usr/share/doc/blooddock/BLOODHEROUI-NOTICE.txt.

Files: vendor/hero.theme/icons.blood
Copyright: 2026 Lucide Icons and Contributors
License: ISC

Files: vendor/hero.theme/icons.blood
Copyright: 2013-present Cole Bemis
License: MIT

License: MIT
 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:
 .
 The above copyright notice and this permission notice shall be included in all
 copies or substantial portions of the Software.
 .
 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 SOFTWARE.

License: ISC
 Permission to use, copy, modify, and/or distribute this software for any
 purpose with or without fee is hereby granted, provided that the above
 copyright notice and this permission notice appear in all copies.
 .
 THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
EOF
dpkg-deb --build --root-owner-group "$DEB" "$DIST/blooddock_${VERSION}_amd64.deb" >/dev/null

# ---- RPM package ------------------------------------------------------------
RPM_TOPDIR="$WORK/rpm"
SRC_DIR="$RPM_TOPDIR/SOURCES/blooddock-${VERSION}"
install -d "$SRC_DIR" "$RPM_TOPDIR/SPECS"
stage_files "$SRC_DIR"
cp "$SRC_DIR/usr/lib/blooddock/BloodDock" "$SRC_DIR/BloodDock"
cp "$SRC_DIR/usr/lib/blooddock/libwgpu_native.so" "$SRC_DIR/libwgpu_native.so"
mv "$SRC_DIR/usr/bin/BloodDock" "$SRC_DIR/blooddock-wrapper.sh"
cp "$SRC_DIR/usr/share/applications/blooddock.desktop" "$SRC_DIR/blooddock.desktop"
cp "$SRC_DIR/usr/share/metainfo/blooddock.metainfo.xml" "$SRC_DIR/blooddock.metainfo.xml"
cp "$SRC_DIR/usr/share/doc/blooddock/LICENSE" "$SRC_DIR/LICENSE"
cp "$SRC_DIR/usr/share/doc/blooddock/BLOODHEROUI-LICENSE.txt" "$SRC_DIR/BLOODHEROUI-LICENSE.txt"
cp "$SRC_DIR/usr/share/doc/blooddock/BLOODHEROUI-NOTICE.txt" "$SRC_DIR/BLOODHEROUI-NOTICE.txt"
cp "$SRC_DIR/usr/share/doc/blooddock/README.md" "$SRC_DIR/README.md"
cp "$SRC_DIR/usr/share/doc/blooddock/CHANGELOG.md" "$SRC_DIR/CHANGELOG.md"
cp -a "$SRC_DIR/usr/share/doc/blooddock/docs" "$SRC_DIR/docs"
rm -rf "$SRC_DIR/usr/bin" "$SRC_DIR/usr/lib" "$SRC_DIR/usr/share"
cp -a "$ROOT/assets" "$SRC_DIR/assets"
tar -C "$RPM_TOPDIR/SOURCES" -czf "$RPM_TOPDIR/SOURCES/blooddock-${VERSION}.tar.gz" "blooddock-${VERSION}"
cp "$ROOT/packaging/blooddock.spec" "$RPM_TOPDIR/SPECS/"
rpmbuild -bb --quiet \
  --define "_topdir $RPM_TOPDIR" \
  --define "version ${VERSION}" \
  --define "release ${RELEASE}" \
  "$RPM_TOPDIR/SPECS/blooddock.spec"
cp "$RPM_TOPDIR"/RPMS/x86_64/blooddock-*.rpm "$DIST/"

# ---- Checksums --------------------------------------------------------------
(
  cd "$DIST"
  sha256sum blooddock_*.deb blooddock-*.rpm > SHA256SUMS
)

echo "Built packages in $DIST:"
ls -lh "$DIST"
