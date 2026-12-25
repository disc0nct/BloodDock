#!/usr/bin/env python3
"""Headless Xvfb smoke test for a built Linux BloodDock binary.

Verifies launch/window placement, transparent rounded corners, hover preview
suppression for a closed pinned app, and hover preview appearance for a running
app. Uses only Python stdlib + libX11 so it runs on the Linux build server and CI.
"""
import ctypes
import ctypes.util
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

SCREEN_W = 1366
SCREEN_H = 768
BG = (0xD3, 0xD4, 0xD9)


class XColor(ctypes.Structure):
    _fields_ = [
        ("pixel", ctypes.c_ulong),
        ("red", ctypes.c_ushort),
        ("green", ctypes.c_ushort),
        ("blue", ctypes.c_ushort),
        ("flags", ctypes.c_char),
        ("pad", ctypes.c_char),
    ]


class XWindowAttributes(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_int),
        ("y", ctypes.c_int),
        ("width", ctypes.c_int),
        ("height", ctypes.c_int),
        ("border_width", ctypes.c_int),
        ("depth", ctypes.c_int),
        ("visual", ctypes.c_void_p),
        ("root", ctypes.c_ulong),
        ("c_class", ctypes.c_int),
        ("bit_gravity", ctypes.c_int),
        ("win_gravity", ctypes.c_int),
        ("backing_store", ctypes.c_int),
        ("backing_planes", ctypes.c_ulong),
        ("backing_pixel", ctypes.c_ulong),
        ("save_under", ctypes.c_int),
        ("colormap", ctypes.c_ulong),
        ("map_installed", ctypes.c_int),
        ("map_state", ctypes.c_int),
        ("all_event_masks", ctypes.c_long),
        ("your_event_mask", ctypes.c_long),
        ("do_not_propagate_mask", ctypes.c_long),
        ("override_redirect", ctypes.c_int),
        ("screen", ctypes.c_void_p),
    ]


class Geometry(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_int),
        ("y", ctypes.c_int),
        ("w", ctypes.c_int),
        ("h", ctypes.c_int),
    ]


class XClientMessageEvent(ctypes.Structure):
    _fields_ = [
        ("type", ctypes.c_int),
        ("serial", ctypes.c_ulong),
        ("send_event", ctypes.c_int),
        ("display", ctypes.c_void_p),
        ("window", ctypes.c_ulong),
        ("message_type", ctypes.c_ulong),
        ("format", ctypes.c_int),
        ("data", ctypes.c_long * 5),
        ("pad", ctypes.c_long * 12),
    ]


class Smoke:
    def __init__(self, binary):
        self.binary = str(Path(binary).resolve())
        self.work = Path(tempfile.mkdtemp(prefix="blooddock-smoke-"))
        self.procs = []
        self.dpy = None
        self.root = 0
        self.dock = None
        self.xterm = None
        self.xvfb = None
        self.probe_win = None

    def fail(self, msg):
        if os.environ.get("SMOKE_DEBUG") and sys.exc_info()[0] is not None:
            import traceback
            traceback.print_exc()
        print(f"LINUX_SMOKE_FAIL: {msg}", file=sys.stderr)
        log = self.work / "dock.log"
        if log.exists():
            print("--- dock.log ---", file=sys.stderr)
            print(log.read_text(errors="replace")[-4000:], file=sys.stderr)
        raise RuntimeError(msg)

    def load_x11(self):
        name = ctypes.util.find_library("X11") or "libX11.so.6"
        lib = ctypes.CDLL(name)
        lib.XOpenDisplay.argtypes = [ctypes.c_char_p]
        lib.XOpenDisplay.restype = ctypes.c_void_p
        lib.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
        lib.XDefaultRootWindow.restype = ctypes.c_ulong
        lib.XDefaultScreen.argtypes = [ctypes.c_void_p]
        lib.XDefaultScreen.restype = ctypes.c_int
        lib.XDefaultColormap.argtypes = [ctypes.c_void_p, ctypes.c_int]
        lib.XDefaultColormap.restype = ctypes.c_ulong
        lib.XAllocNamedColor.argtypes = [
            ctypes.c_void_p, ctypes.c_ulong, ctypes.c_char_p,
            ctypes.POINTER(XColor), ctypes.POINTER(XColor),
        ]
        lib.XAllocNamedColor.restype = ctypes.c_int
        lib.XSetWindowBackground.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_ulong]
        lib.XClearWindow.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
        lib.XQueryTree.argtypes = [
            ctypes.c_void_p, ctypes.c_ulong,
            ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_ulong),
            ctypes.POINTER(ctypes.POINTER(ctypes.c_ulong)), ctypes.POINTER(ctypes.c_uint),
        ]
        lib.XQueryTree.restype = ctypes.c_int
        lib.XFetchName.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(ctypes.c_char_p)]
        lib.XFetchName.restype = ctypes.c_int
        lib.XFree.argtypes = [ctypes.c_void_p]
        lib.XFree.restype = ctypes.c_int
        lib.XGetWindowAttributes.argtypes = [
            ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(XWindowAttributes),
        ]
        lib.XGetWindowAttributes.restype = ctypes.c_int
        lib.XGetGeometry.argtypes = [
            ctypes.c_void_p, ctypes.c_ulong,
            ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_int),
            ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_uint),
            ctypes.POINTER(ctypes.c_uint), ctypes.POINTER(ctypes.c_uint),
            ctypes.POINTER(ctypes.c_uint),
        ]
        lib.XGetGeometry.restype = ctypes.c_int
        lib.XWarpPointer.argtypes = [
            ctypes.c_void_p, ctypes.c_ulong, ctypes.c_ulong,
            ctypes.c_int, ctypes.c_int, ctypes.c_uint, ctypes.c_uint, ctypes.c_int, ctypes.c_int,
        ]
        lib.XWarpPointer.restype = ctypes.c_int
        lib.XCloseDisplay.argtypes = [ctypes.c_void_p]
        lib.XCloseDisplay.restype = ctypes.c_int
        lib.XFlush.argtypes = [ctypes.c_void_p]
        lib.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
        lib.XInternAtom.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
        lib.XInternAtom.restype = ctypes.c_ulong
        lib.XSendEvent.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_long, ctypes.c_void_p]
        lib.XSendEvent.restype = ctypes.c_int
        err_handler = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p)
        self._xerr_cb = err_handler(lambda _d, _e: 0)
        lib.XSetErrorHandler.argtypes = [err_handler]
        lib.XSetErrorHandler.restype = ctypes.c_void_p
        self.x11 = lib
        lib.XSetErrorHandler(self._xerr_cb)

    def write_fixture(self):
        cfg = self.work / "config" / "blooddock"
        data_apps = self.work / "data" / "applications"
        home = self.work / "home"
        for d in (cfg, data_apps, home):
            d.mkdir(parents=True, exist_ok=True)
        closed = data_apps / "closed.desktop"
        closed.write_text(
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=Closed Probe\n"
            "Exec=/bin/true\n"
            "Icon=closed-probe\n"
            "StartupWMClass=ClosedProbe\n"
            "Terminal=false\n"
        )
        probe = data_apps / "probe.desktop"
        probe.write_text(
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=Running Probe\n"
            "Exec=/usr/bin/xterm\n"
            "Icon=running-probe\n"
            "StartupWMClass=ProbeClass\n"
            "Terminal=false\n"
        )
        (cfg / "apps.conf").write_text(f"{closed}\n{probe}\n")
        (cfg / "settings.conf").write_text(
            "icon_size=48\n"
            "zoom_pct=0\n"
            "spacing=4\n"
            "radius=28\n"
            "edge_margin=4\n"
            "position=0\n"
            "align=1\n"
            "theme_id=2\n"
            "style_id=3\n"
            "show_indicators=true\n"
            "minimize_on_click=true\n"
            "auto_hide=false\n"
            "smart_hide=true\n"
            "anim_style=3\n"
            "anim_ms=0\n"
            "hide_delay_ms=0\n"
            "edge_trigger=3\n"
            "workspace_only=false\n"
            "dock_size=0\n"
            "auto_adjust=false\n"
            "update_auto_check=false\n"
        )
        self.cfg_dir = cfg
        self.data_apps = data_apps
        self.home = home

    def start(self):
        if shutil.which("Xvfb") is None:
            self.fail("Xvfb not found")
        if shutil.which("xterm") is None:
            self.fail("xterm not found")
        self.write_fixture()
        self.debug(f"work={self.work} apps={self.cfg_dir / 'apps.conf'}")
        self.debug((self.cfg_dir / "apps.conf").read_text())
        dnum = 90 + (os.getpid() % 40)
        display = f":{dnum}"
        self.display = display
        self.xvfb = subprocess.Popen(
            ["Xvfb", display, "-screen", "0", f"{SCREEN_W}x{SCREEN_H}x24", "-nolisten", "tcp"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        self.procs.append(self.xvfb)
        sock = Path(f"/tmp/.X11-unix/X{dnum}")
        deadline = time.time() + 6.0
        while not sock.exists():
            if self.xvfb.poll() is not None:
                self.fail("Xvfb exited early")
            if time.time() > deadline:
                self.fail("Xvfb display socket did not appear")
            time.sleep(0.05)

        wm = shutil.which("xfwm4")
        if wm is None:
            self.fail("xfwm4 window manager not found")
        env = os.environ.copy()
        env["DISPLAY"] = display
        env["XDG_CONFIG_HOME"] = str(self.work / "config")
        env["XDG_DATA_HOME"] = str(self.work / "data")
        env["XDG_DATA_DIRS"] = str(self.work / "data")
        env["HOME"] = str(self.home)
        env.setdefault("XDG_SESSION_TYPE", "x11")
        env.pop("WAYLAND_DISPLAY", None)
        for icd in (
            "/usr/share/vulkan/icd.d/lvp_icd.json",
            "/usr/share/vulkan/icd.d/lvp_icd.x86_64.json",
        ):
            if os.path.exists(icd):
                env.setdefault("VK_ICD_FILENAMES", icd)
                env.setdefault("VK_DRIVER_FILES", icd)
                break
        self.env = env

        self.xfwm = subprocess.Popen(
            [wm, "--compositor=off"], env=env,
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        self.procs.append(self.xfwm)
        time.sleep(0.5)

        self.load_x11()
        self.dpy = self.x11.XOpenDisplay(display.encode())
        if not self.dpy:
            self.fail("XOpenDisplay failed")
        self.root = self.x11.XDefaultRootWindow(self.dpy)
        self.set_background()
        time.sleep(0.1)

        log = open(self.work / "dock.log", "wb")
        self.dock = subprocess.Popen(
            [self.binary], env=env, stdout=log, stderr=subprocess.STDOUT,
            cwd=str(Path(self.binary).parent),
        )
        self.procs.append(self.dock)
        self.dock_win = self.wait_window("BloodDock", 8.0)
        if not self.dock_win:
            self.fail("BloodDock window did not appear")
        # The first frame may compile WGSL shaders on software Vulkan; wait for placement.
        deadline = time.time() + 60.0
        last_g = None
        while time.time() < deadline:
            if self.dock.poll() is not None:
                self.fail(f"BloodDock exited early: {self.dock.returncode}")
            last_g = self.geometry(self.dock_win)
            if last_g and 0 <= last_g.x < SCREEN_W and 0 <= last_g.y < SCREEN_H:
                break
            time.sleep(0.25)
        self.debug(f"placed geometry={last_g and (last_g.x, last_g.y, last_g.w, last_g.h)}")
        if not last_g or not (0 <= last_g.x < SCREEN_W and 0 <= last_g.y < SCREEN_H):
            self.fail(f"BloodDock did not move on-screen: {last_g and (last_g.x, last_g.y, last_g.w, last_g.h)}")
        if os.environ.get("SMOKE_DEBUG"):
            for w in self.list_windows():
                g = self.geometry(w[0])
                self.debug(f"win 0x{w[0]:x} name={w[1]!r} viewable={w[2]} geom={g and (g.x, g.y, g.w, g.h)}")

    def set_background(self):
        x = self.x11
        screen = x.XDefaultScreen(self.dpy)
        cmap = x.XDefaultColormap(self.dpy, screen)
        c = XColor()
        exact = XColor()
        if not x.XAllocNamedColor(self.dpy, cmap, b"#d3d4d9", ctypes.byref(c), ctypes.byref(exact)):
            self.fail("XAllocNamedColor failed")
        x.XSetWindowBackground(self.dpy, self.root, c.pixel)
        x.XClearWindow(self.dpy, self.root)
        x.XSync(self.dpy, 0)

    def window_name(self, win):
        p = ctypes.c_char_p()
        if not self.x11.XFetchName(self.dpy, win, ctypes.byref(p)) or not p.value:
            return ""
        try:
            return p.value.decode("utf-8", "replace")
        finally:
            self.x11.XFree(p)

    def is_viewable(self, win):
        attrs = XWindowAttributes()
        if not self.x11.XGetWindowAttributes(self.dpy, win, ctypes.byref(attrs)):
            return False
        return attrs.map_state == 2

    def geometry(self, win):
        x = self.x11
        root_r = ctypes.c_ulong()
        gx = ctypes.c_int()
        gy = ctypes.c_int()
        gw = ctypes.c_uint()
        gh = ctypes.c_uint()
        border = ctypes.c_uint()
        depth = ctypes.c_uint()
        if not x.XGetGeometry(
            self.dpy, win, ctypes.byref(root_r), ctypes.byref(gx), ctypes.byref(gy),
            ctypes.byref(gw), ctypes.byref(gh), ctypes.byref(border), ctypes.byref(depth),
        ):
            return None
        return Geometry(gx.value, gy.value, gw.value, gh.value)

    def list_windows(self):
        x = self.x11
        out = []

        def walk(parent, depth):
            if depth > 4:
                return
            root_r = ctypes.c_ulong()
            parent_r = ctypes.c_ulong()
            children = ctypes.POINTER(ctypes.c_ulong)()
            count = ctypes.c_uint()
            if not x.XQueryTree(
                self.dpy, parent, ctypes.byref(root_r), ctypes.byref(parent_r),
                ctypes.byref(children), ctypes.byref(count),
            ):
                return
            kids = [children[i] for i in range(count.value)] if children else []
            if children:
                x.XFree(children)
            for w in kids:
                out.append((w, self.window_name(w), self.is_viewable(w)))
                walk(w, depth + 1)

        walk(self.root, 0)
        return out

    def find_window(self, title):
        for w, name, viewable in self.list_windows():
            if name == title and viewable:
                return w
        return None

    def wait_window(self, title, timeout):
        deadline = time.time() + timeout
        while time.time() < deadline:
            w = self.find_window(title)
            if w:
                return w
            time.sleep(0.1)
        return None

    def warp(self, x, y):
        self.x11.XWarpPointer(
            self.dpy, 0, self.root, 0, 0, 0, 0, int(x), int(y),
        )
        self.x11.XFlush(self.dpy)
        self.x11.XSync(self.dpy, 0)

    def move_window(self, win, x, y, w, h):
        atom = self.x11.XInternAtom(self.dpy, b"_NET_MOVERESIZE_WINDOW", 0)
        ev = XClientMessageEvent()
        ev.type = 33
        ev.display = self.dpy
        ev.window = win
        ev.message_type = atom
        ev.format = 32
        # gravity=0, source=pager (2), x/y/width/height present.
        ev.data[0] = (2 << 12) | (1 << 8) | (1 << 9) | (1 << 10) | (1 << 11)
        ev.data[1] = int(x)
        ev.data[2] = int(y)
        ev.data[3] = int(w)
        ev.data[4] = int(h)
        self.x11.XSendEvent(
            self.dpy, self.root, 0, (1 << 20), ctypes.byref(ev),
        )
        self.x11.XSync(self.dpy, 0)

    def poll_dock(self, predicate, timeout):
        start = time.time()
        while time.time() - start < timeout:
            dg = self.geometry(self.dock_win)
            if dg and predicate(dg):
                return (time.time() - start) * 1000.0, dg
            time.sleep(0.005)
        return -1.0, self.geometry(self.dock_win)

    def pixel(self, px, py):
        import struct
        if shutil.which("xwd") is None:
            self.fail("xwd not found")
        raw = subprocess.check_output(
            ["xwd", "-silent", "-root", "-display", self.display],
            stderr=subprocess.DEVNULL,
        )
        if len(raw) < 100:
            self.fail("short xwd header")
        vals = struct.unpack(">25I", raw[:100])
        hdr_size = vals[0]
        if vals[1] != 7 or vals[2] != 2 or not (100 <= hdr_size <= 4096):
            vals = struct.unpack("<25I", raw[:100])
            hdr_size = vals[0]
        if vals[1] != 7 or vals[2] != 2:
            self.fail("unsupported xwd format")
        depth = vals[3]
        width = vals[4]
        height = vals[5]
        byte_order = vals[7]
        bpp = vals[11]
        bpl = vals[12]
        red_mask, green_mask, blue_mask = vals[14], vals[15], vals[16]
        ncolors = vals[19]
        if depth < 16 or bpp not in (24, 32):
            self.fail(f"unsupported xwd depth={depth} bpp={bpp}")
        off = hdr_size + ncolors * 12 + int(py) * bpl + int(px) * (bpp // 8)
        if off + 4 > len(raw):
            self.fail(f"pixel outside xwd image at {px},{py}")
        pix = int.from_bytes(raw[off:off + 4], "little" if byte_order == 0 else "big")
        def extract(mask):
            if mask == 0:
                return 0
            shift = (mask & -mask).bit_length() - 1
            top = mask >> shift
            return ((pix & mask) >> shift) * 255 // top
        return (extract(red_mask), extract(green_mask), extract(blue_mask))

    def close(self):
        if self.dpy:
            try:
                self.x11.XSync(self.dpy, 0)
                self.x11.XCloseDisplay(self.dpy)
            except Exception:
                pass
            self.dpy = None
        for proc in reversed(self.procs):
            try:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=2.0)
                    except Exception:
                        proc.kill()
            except Exception:
                pass
        if not os.environ.get("SMOKE_KEEP"):
            shutil.rmtree(self.work, ignore_errors=True)

    def debug(self, msg):
        if os.environ.get("SMOKE_DEBUG"):
            print(f"SMOKE_DEBUG: {msg}", file=sys.stderr)

    def run(self):
        self.start()
        self.debug(f"dock_win=0x{self.dock_win:x}")
        g = self.geometry(self.dock_win)
        self.debug(f"dock_geom={g and (g.x, g.y, g.w, g.h)}")
        if not g or g.w < 100 or g.h < 30:
            self.fail(f"bad dock geometry: {g}")
        if abs((g.x + g.w // 2) - SCREEN_W // 2) > 12:
            self.fail(f"dock not centered: x={g.x} w={g.w}")
        if g.y < SCREEN_H - 160 or g.y + g.h > SCREEN_H:
            self.fail(f"dock not at bottom edge: y={g.y} h={g.h}")
        corner = self.pixel(g.x + 1, g.y + 1)
        if max(abs(corner[i] - BG[i]) for i in range(3)) > 24:
            self.fail(f"dock corner is not transparent: {corner} (expected ~{BG})")
        center = self.pixel(g.x + g.w // 2, g.y + g.h // 2)
        if max(abs(center[i] - BG[i]) for i in range(3)) <= 20:
            self.fail(f"dock center looks empty/background: {center}")

        # Two pinned apps at icon_size=48, spacing=4: cell=58, center0=45, center1=107.
        cx0 = g.x + 45
        cx1 = g.x + 107
        cy = g.y + g.h // 2

        self.debug("hover closed icon")
        self.warp(cx0, cy)
        time.sleep(0.8)
        if self.find_window("BloodDock Preview"):
            self.fail("preview appeared for closed pinned app")

        # Launch a real X11 running app matching the pinned probe entry.
        self.debug("launch xterm probe")
        self.xterm = subprocess.Popen(
            ["xterm", "-name", "probe", "-class", "ProbeClass",
             "-T", "BloodDock Smoke Probe", "-geometry", "50x16+100+100",
             "-e", "sleep", "20"],
            env=self.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        self.procs.append(self.xterm)
        self.probe_win = self.wait_window("BloodDock Smoke Probe", 5.0)
        self.debug(f"xterm pid={self.xterm.pid} poll={self.xterm.poll()} probe_win={self.probe_win}")
        if not self.probe_win:
            self.fail("xterm probe window did not appear")
        time.sleep(1.4)

        self.debug("hover running icon")
        self.warp(cx1, cy)
        prev = self.wait_window("BloodDock Preview", 2.0)
        self.debug(f"preview_win={prev}")
        if not prev:
            self.fail("preview did not appear for running app")
        pg = self.geometry(prev)
        if not pg or pg.w < 250 or pg.h < 180:
            self.fail(f"bad preview geometry: {pg}")

        self.warp(20, 20)
        deadline = time.time() + 2.0
        while time.time() < deadline:
            if not self.find_window("BloodDock Preview"):
                break
            time.sleep(0.08)
        if self.find_window("BloodDock Preview"):
            self.fail("preview did not hide on hover-out")

        self.debug("smart auto-hide")
        probe_x = max(0, g.x - 80)
        probe_y = max(0, g.y - 120)
        max_hide = 0.0
        max_show = 0.0
        for pause_ms in (0, 350, 700):
            if pause_ms:
                time.sleep(pause_ms / 1000.0)
            self.move_window(self.probe_win, probe_x, probe_y, 400, 240)
            hide_ms, dg = self.poll_dock(lambda q: q.y >= SCREEN_H, 1.5)
            if hide_ms < 0 or hide_ms > 500.0:
                self.fail(f"smart auto-hide did not hide promptly: ms={hide_ms:.0f} dock={dg and (dg.x, dg.y, dg.w, dg.h)}")
            max_hide = max(max_hide, hide_ms)
            self.move_window(self.probe_win, 100, 100, 400, 240)
            show_ms, dg = self.poll_dock(lambda q: abs(q.y - g.y) <= 1 and q.x == g.x, 1.5)
            if show_ms < 0 or show_ms > 500.0:
                self.fail(f"smart auto-hide did not reveal promptly: ms={show_ms:.0f} dock={dg and (dg.x, dg.y, dg.w, dg.h)}")
            max_show = max(max_show, show_ms)

        # Informational native-CPU sample with smart_hide active after settling.
        time.sleep(0.8)
        def dock_cpu_ms():
            raw = Path(f"/proc/{self.dock.pid}/stat").read_text()
            rest = raw[raw.rfind(")") + 2:].split()
            ticks = int(rest[11]) + int(rest[12])
            return ticks * 1000.0 / os.sysconf("SC_CLK_TCK")
        cpu0 = dock_cpu_ms()
        cpu_t0 = time.monotonic()
        time.sleep(2.0)
        cpu1 = dock_cpu_ms()
        cpu_elapsed_ms = (time.monotonic() - cpu_t0) * 1000.0
        idle_cpu_pct = max(0.0, cpu1 - cpu0) / cpu_elapsed_ms * 100.0

        print(
            f"LINUX_SMOKE_OK dock={g.x},{g.y},{g.w}x{g.h} "
            f"corner={corner} center={center} preview={pg.w}x{pg.h} "
            f"autohide={max_hide:.0f}ms/{max_show:.0f}ms idle_cpu={idle_cpu_pct:.2f}%"
        )


def main():
    if len(sys.argv) < 2:
        print("usage: linux_smoke.py <BloodDock-binary>", file=sys.stderr)
        return 2
    binary = sys.argv[1]
    if not os.access(binary, os.X_OK):
        print(f"binary not executable: {binary}", file=sys.stderr)
        return 2
    smoke = Smoke(binary)
    try:
        smoke.run()
        return 0
    except Exception as exc:
        if "LINUX_SMOKE_FAIL" not in str(exc):
            if os.environ.get("SMOKE_DEBUG"):
                import traceback
                traceback.print_exc()
            print(f"LINUX_SMOKE_FAIL: {exc}", file=sys.stderr)
        return 1
    finally:
        smoke.close()


if __name__ == "__main__":
    sys.exit(main())
