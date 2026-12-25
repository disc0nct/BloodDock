#!/usr/bin/env python3
"""Parity gate for the Linux and Windows BloodDock targets.

Checks that:
- every bd_* FFI hook declared in dock_runtime.blood is defined in both native backends;
- version metadata for both platform packages and docs is synchronized;
- CI covers check, tests, lint, native builds, Linux smoke, packaging, and this guard
  on both Linux and Windows runners.
"""
from pathlib import Path
import re
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


def ffi_declarations():
    text = read("dock_runtime.blood")
    blocks = re.findall(r"pub\s+extern\s+service\s+\w+\s*\{(.*?)\n\}", text, re.S)
    names = []
    for block in blocks:
        names.extend(re.findall(r"fn\s+(bd_[A-Za-z0-9_]+)\s*\(", block))
    return sorted(set(names))


def c_definitions(rel):
    text = read(rel)
    pattern = re.compile(
        r"(?m)^(?:static\s+)?(?:const\s+)?(?:unsigned\s+)?[A-Za-z_][\w\s*]*?\b"
        r"(bd_[A-Za-z0-9_]+)\s*\([^;{}]*\)\s*\{"
    )
    return sorted(set(pattern.findall(text)))


def expect_version(errors, label, text, pattern, version, flags=0):
    match = re.search(pattern, text, flags)
    if not match:
        errors.append(f"{label}: expected version pattern not found")
        return
    found = match.group(1)
    if found != version:
        errors.append(f"{label}: expected {version}, found {found}")


def check_versions(errors):
    package = read("package.blood")
    match = re.search(r'version:\s*"([^"]+)"', package)
    if not match:
        errors.append("package.blood: version not found")
        return None
    version = match.group(1)
    if not re.fullmatch(r"\d+\.\d+\.\d+", version):
        errors.append(f"package.blood: version {version!r} is not x.y.z")
        return None

    expect_version(
        errors, "dock_runtime.blood APP_VERSION",
        read("dock_runtime.blood"), r'APP_VERSION:\s*str\s*=\s*"([^"]+)"', version,
    )
    expect_version(
        errors, "CHANGELOG.md latest section",
        read("CHANGELOG.md"), r"(?m)^##\s*\[([^\]]+)\]", version,
    )
    expect_version(
        errors, "packaging/build-windows.ps1 default Version",
        read("packaging/build-windows.ps1"), r'\[string\]\$Version\s*=\s*"([^"]+)"', version,
    )
    expect_version(
        errors, "packaging/build-packages.sh default VERSION",
        read("packaging/build-packages.sh"), r'VERSION="\$\{VERSION:-([^}]+)\}"', version,
    )
    spec = read("packaging/blooddock.spec")
    expect_version(errors, "packaging/blooddock.spec Version", spec, r"(?m)^Version:\s+(\S+)", version)
    expect_version(
        errors, "packaging/blooddock.spec latest %changelog entry",
        spec, r"(?m)^\*\s+\w+\s+\w+\s+\d+\s+\d{4}\s+.*?-\s+(\d+\.\d+\.\d+)-1", version,
    )
    expect_version(
        errors, "packaging/blooddock.metainfo.xml latest release",
        read("packaging/blooddock.metainfo.xml"), r'<release\s+version="([^"]+)"', version,
    )
    expect_version(
        errors, "docs/windows.md Windows ZIP path",
        read("docs/windows.md"), r"BloodDock-([0-9]+\.[0-9]+\.[0-9]+)-windows-x64\.zip", version,
    )
    expect_version(
        errors, "docs/installation.md package defaults",
        read("docs/installation.md"), r"override(?:s)? the defaults \(`([^`]+)` and `1`\)", version,
    )
    return version


def check_ci(errors):
    workflow = read(".github/workflows/ci.yml").replace("\\", "/")
    checks = [
        ("ubuntu-latest runner", workflow.count("ubuntu-latest") >= 1),
        ("windows-latest runner", workflow.count("windows-latest") >= 1),
        ("Linux smoke test", "tests/linux_smoke.sh" in workflow),
        ("Windows smoke test", "tests/windows_smoke.ps1" in workflow),
        ("Linux package build", "build-packages.sh" in workflow),
        ("Windows package build", "build-windows.ps1" in workflow),
        ("blood check on both platforms", len(re.findall(r"blood check blooddock\.main", workflow)) >= 2),
        ("blood test on both platforms", len(re.findall(r"blood test dock_model_tests\.blood", workflow)) >= 2),
        ("blood lint on both platforms", len(re.findall(r"blood lint", workflow)) >= 2),
        ("parity check on both platforms", len(re.findall(r"tests/check_platform_parity\.py", workflow)) >= 2),
    ]
    for label, ok in checks:
        if not ok:
            errors.append(f".github/workflows/ci.yml: missing {label}")

    for rel in ("tests/linux_smoke.sh", "tests/windows_smoke.ps1"):
        if not (ROOT / rel).exists():
            errors.append(f"{rel}: smoke test script missing")

    package = read("package.blood")
    link_checks = [
        ("linux Link block", "linux: Link {" in package),
        ("windows Link block", "windows: Link {" in package),
        ("Linux native backend source", 'c_sources: ["native/dock_x11.c"]' in package),
        ("Windows native backend source", 'c_sources: ["native/dock_win.c"]' in package),
        ("shared bd_* FFI symbol filter", 'symbols: ["bd_*"]' in package),
        ("C23 flags on both link targets", package.count('"-std=c23"') >= 2),
        ("Windows icon resource lib", '"blooddock_icon"' in package),
        ("Windows icon lib dir", '"native"' in package[package.find("windows: Link"):]),
    ]
    for label, ok in link_checks:
        if not ok:
            errors.append(f"package.blood: missing {label}")

    for rel in ("assets/icon/blooddock.ico", "assets/icon/blooddock_icon.rc", "native/blooddock_icon.lib"):
        if not (ROOT / rel).is_file():
            errors.append(f"{rel}: Windows icon resource file missing")
    check_windows_icon_sync(errors)


def check_windows_icon_sync(errors):
    ico_path = ROOT / "assets/icon/blooddock.ico"
    rc_path = ROOT / "assets/icon/blooddock_icon.rc"
    res_path = ROOT / "native/blooddock_icon.lib"
    if not (ico_path.is_file() and rc_path.is_file() and res_path.is_file()):
        return
    rc = rc_path.read_text(encoding="utf-8").strip()
    if rc != '1 ICON "blooddock.ico"':
        errors.append("assets/icon/blooddock_icon.rc: expected '1 ICON \"blooddock.ico\"'")
    ico = ico_path.read_bytes()
    if len(ico) < 6:
        errors.append("assets/icon/blooddock.ico: truncated ICO header")
        return
    reserved, kind, count = struct.unpack_from("<HHH", ico, 0)
    if reserved != 0 or kind != 1 or count < 1:
        errors.append("assets/icon/blooddock.ico: invalid ICO header")
        return
    res = res_path.read_bytes()
    for i in range(count):
        off = 6 + i * 16
        if off + 16 > len(ico):
            errors.append("assets/icon/blooddock.ico: truncated directory")
            return
        size, data_off = struct.unpack_from("<II", ico, off + 8)
        blob = ico[data_off:data_off + size]
        if len(blob) != size or blob not in res:
            errors.append(f"native/blooddock_icon.lib: stale icon resource (frame {i} missing from RES)")
            return


def main():
    errors = []
    declarations = ffi_declarations()
    if not declarations:
        errors.append("dock_runtime.blood: no bd_* FFI hooks found")
    for backend in ("native/dock_x11.c", "native/dock_win.c"):
        defined = set(c_definitions(backend))
        missing = sorted(set(declarations) - defined)
        if missing:
            errors.append(f"{backend}: missing FFI hooks: {', '.join(missing)}")
    version = check_versions(errors)
    check_ci(errors)

    if errors:
        print("PLATFORM_PARITY_FAIL")
        for item in errors:
            print(f"  - {item}")
        return 1
    print(
        f"PLATFORM_PARITY_OK version={version} ffi={len(declarations)} "
        f"backends=linux+windows ci=linux+windows"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
