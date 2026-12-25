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
        lib.XGetWindowProperty.argtypes = [
            ctypes.c_void_p, ctypes.c_ulong, ctypes.c_ulong,
            ctypes.c_long, ctypes.c_long, ctypes.c_int, ctypes.c_ulong,
            ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_int),
            ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_ulong),
            ctypes.POINTER(ctypes.c_void_p),
        ]
        lib.XGetWindowProperty.restype = ctypes.c_int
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
        lib.XIconifyWindow.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int]
        lib.XIconifyWindow.restype = ctypes.c_int
        err_handler = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p)
        self._xerr_cb = err_handler(lambda _d, _e: 0)
        lib.XSetErrorHandler.argtypes = [err_handler]
        lib.XSetErrorHandler.restype = ctypes.c_void_p
        self.x11 = lib
        lib.XSetErrorHandler(self._xerr_cb)
        xtst_name = ctypes.util.find_library("Xtst") or "libXtst.so.6"
        try:
            xtst = ctypes.CDLL(xtst_name)
            xtst.XTestFakeButtonEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]
            xtst.XTestFakeButtonEvent.restype = ctypes.c_int
            self.xtst = xtst
        except OSError:
            self.fail("libXtst not found; install libxtst6 for preview click smoke coverage")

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
        self.cfg_dir = cfg
        self.data_apps = data_apps
        self.home = home
        self.write_settings(False, True)

    def write_settings(self, auto_hide, smart_hide, position=0, show_unpinned=True):
        (self.cfg_dir / "settings.conf").write_text(
            "icon_size=48\n"
            "zoom_pct=0\n"
            "spacing=4\n"
            "radius=28\n"
            "edge_margin=4\n"
            f"position={position}\n"
            "align=1\n"
            "theme_id=2\n"
            "style_id=3\n"
            "show_indicators=true\n"
            "minimize_on_click=true\n"
            f"auto_hide={'true' if auto_hide else 'false'}\n"
            f"smart_hide={'true' if smart_hide else 'false'}\n"
            "anim_style=3\n"
            "anim_ms=0\n"
            "hide_delay_ms=0\n"
            "edge_trigger=3\n"
            "workspace_only=false\n"
            f"show_unpinned={'true' if show_unpinned else 'false'}\n"
            "dock_size=0\n"
            "auto_adjust=false\n"
            "update_auto_check=false\n"
        )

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

        self.launch_dock()
        self.wait_dock_on_screen("BloodDock did not move on-screen")
        if os.environ.get("SMOKE_DEBUG"):
            for w in self.list_windows():
                g = self.geometry(w[0])
                self.debug(f"win 0x{w[0]:x} name={w[1]!r} viewable={w[2]} geom={g and (g.x, g.y, g.w, g.h)}")

    def launch_dock(self):
        log = open(self.work / "dock.log", "ab")
        self.dock = subprocess.Popen(
            [self.binary], env=self.env, stdout=log, stderr=subprocess.STDOUT,
            cwd=str(Path(self.binary).parent),
        )
        self.procs.append(self.dock)
        self.dock_win = self.wait_window("BloodDock", 8.0)
        if not self.dock_win:
            self.fail("BloodDock window did not appear")

    def wait_dock_on_screen(self, fail_msg):
        # The first frame may compile WGSL shaders on software Vulkan; wait for placement.
        deadline = time.time() + 60.0
        last_g = None
        while time.time() < deadline:
            if self.dock.poll() is not None:
                self.fail(f"BloodDock exited early: {self.dock.returncode}")
            last_g = self.geometry(self.dock_win)
            if last_g and 0 <= last_g.x < SCREEN_W and 0 <= last_g.y < SCREEN_H \
                    and last_g.x + last_g.w <= SCREEN_W and last_g.y + last_g.h <= SCREEN_H:
                break
            time.sleep(0.25)
        self.debug(f"placed geometry={last_g and (last_g.x, last_g.y, last_g.w, last_g.h)}")
        if not last_g or not (0 <= last_g.x < SCREEN_W and 0 <= last_g.y < SCREEN_H
                              and last_g.x + last_g.w <= SCREEN_W and last_g.y + last_g.h <= SCREEN_H):
            self.fail(f"{fail_msg}: {last_g and (last_g.x, last_g.y, last_g.w, last_g.h)}")

    def stop_dock(self):
        if self.dock and self.dock.poll() is None:
            self.dock.terminate()
            try:
                self.dock.wait(timeout=2.0)
            except Exception:
                self.dock.kill()
                try:
                    self.dock.wait(timeout=1.0)
                except Exception:
                    pass
        self.dock = None
        deadline = time.time() + 2.0
        while time.time() < deadline and self.find_window("BloodDock"):
            time.sleep(0.05)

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

    def active_window(self):
        atom = self.x11.XInternAtom(self.dpy, b"_NET_ACTIVE_WINDOW", 0)
        actual_type = ctypes.c_ulong()
        actual_format = ctypes.c_int()
        nitems = ctypes.c_ulong()
        bytes_after = ctypes.c_ulong()
        prop = ctypes.c_void_p()
        rc = self.x11.XGetWindowProperty(
            self.dpy, self.root, atom, 0, 1, 0, 33,
            ctypes.byref(actual_type), ctypes.byref(actual_format),
            ctypes.byref(nitems), ctypes.byref(bytes_after), ctypes.byref(prop),
        )
        if rc != 0 or not prop.value or nitems.value < 1:
            if prop.value:
                self.x11.XFree(prop)
            return None
        val = int(ctypes.cast(prop, ctypes.POINTER(ctypes.c_ulong))[0])
        self.x11.XFree(prop)
        return val or None

    def wait_active(self, win, timeout=2.0):
        deadline = time.time() + timeout
        while time.time() < deadline:
            if self.active_window() == win:
                return True
            time.sleep(0.05)
        return False

    def wait_not_viewable(self, win, timeout=2.0):
        deadline = time.time() + timeout
        while time.time() < deadline:
            if not self.is_viewable(win):
                return True
            time.sleep(0.05)
        return False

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

    def wait_preview(self, timeout):
        # Windows are mapped at the host's off-screen origin before BloodDock places them.
        deadline = time.time() + timeout
        while time.time() < deadline:
            w = self.find_window("BloodDock Preview")
            if w:
                g = self.geometry(w)
                if g and g.w >= 250 and g.h >= 180 and g.x >= 0 and g.y >= 0 \
                        and g.x + g.w <= SCREEN_W and g.y + g.h <= SCREEN_H:
                    return w, g
            time.sleep(0.05)
        return None, None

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

    def root_image(self):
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
        return (raw, hdr_size, ncolors, width, height, byte_order, bpp, bpl,
                red_mask, green_mask, blue_mask)

    def rgb_at(self, img, px, py):
        raw, hdr_size, ncolors, width, height, byte_order, bpp, bpl, rm, gm, bm = img
        if not (0 <= px < width and 0 <= py < height):
            self.fail(f"pixel outside xwd image at {px},{py}")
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
        return (extract(rm), extract(gm), extract(bm))

    def pixel(self, px, py):
        return self.rgb_at(self.root_image(), px, py)

    def region_stats(self, x, y, w, h, step=4):
        img = self.root_image()
        width, height = img[3], img[4]
        bright = 0
        total = 0
        colors = set()
        for py in range(max(0, int(y)), min(height, int(y + h)), step):
            for px in range(max(0, int(x)), min(width, int(x + w)), step):
                rgb = self.rgb_at(img, px, py)
                total += 1
                if sum(rgb) > 480:
                    bright += 1
                colors.add(rgb)
        return bright, total, len(colors)

    def minimize_window(self, win):
        self.x11.XIconifyWindow(self.dpy, win, self.x11.XDefaultScreen(self.dpy))
        self.x11.XSync(self.dpy, 0)

    def click_at(self, x, y):
        self.warp(x, y)
        time.sleep(0.08)
        self.xtst.XTestFakeButtonEvent(self.dpy, 1, 1, 0)
        self.xtst.XTestFakeButtonEvent(self.dpy, 1, 0, 0)
        self.x11.XSync(self.dpy, 0)

    def preview_bright_fraction(self, pg, label):
        # Sample the tile thumbnail area inside a single-window preview card (320x270).
        bx, by, bw, bh = pg.x + 16, pg.y + 60, pg.w - 32, pg.h - 100
        bright, total, distinct = self.region_stats(bx, by, bw, bh, step=4)
        frac = bright / total if total else 0.0
        self.debug(f"{label} preview bright={bright}/{total} ({frac:.2f}) distinct={distinct}")
        if frac < 0.10 or distinct < 16:
            self.fail(f"{label} preview tile looks like a placeholder: bright={frac:.2f} distinct={distinct}")
        return frac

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
             "-bg", "white", "-fg", "black",
             "-e", "sleep", "90"],
            env=self.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        self.procs.append(self.xterm)
        self.probe_win = self.wait_window("BloodDock Smoke Probe", 5.0)
        self.debug(f"xterm pid={self.xterm.pid} poll={self.xterm.poll()} probe_win={self.probe_win}")
        if not self.probe_win:
            self.fail("xterm probe window did not appear")
        time.sleep(1.4)

        # Minimize the probe before hovering so this exercises the poll-time preview cache.
        self.debug("minimize xterm probe")
        self.minimize_window(self.probe_win)
        if not self.wait_not_viewable(self.probe_win):
            self.fail("xterm probe did not minimize")
        time.sleep(0.2)
        self.debug("hover running icon for minimized preview")
        self.warp(cx1, cy)
        prev, pg = self.wait_preview(2.5)
        self.debug(f"preview_win={prev} geom={pg and (pg.x, pg.y, pg.w, pg.h)}")
        if not prev:
            self.fail("preview did not appear on-screen for minimized running app")
        time.sleep(0.5)
        self.preview_bright_fraction(pg, "minimized")

        self.warp(20, 20)
        deadline = time.time() + 2.0
        while time.time() < deadline:
            if not self.find_window("BloodDock Preview"):
                break
            time.sleep(0.08)
        if self.find_window("BloodDock Preview"):
            self.fail("preview did not hide on hover-out")

        self.debug("hover preview and click tile to restore minimized window")
        self.warp(cx1, cy)
        prev, pg = self.wait_preview(2.5)
        if not prev:
            self.fail("preview did not reappear on-screen for minimized running app")
        px = pg.x + pg.w // 2
        py = pg.y + pg.h * 55 // 100
        for s in range(1, 7):
            self.warp(cx1 + (px - cx1) * s / 6, cy + (py - cy) * s / 6)
            time.sleep(0.022)
        time.sleep(0.35)
        if not self.find_window("BloodDock Preview"):
            self.fail("preview closed while hovering the card")
        self.click_at(px, py)
        deadline = time.time() + 2.0
        while time.time() < deadline:
            if not self.find_window("BloodDock Preview") and self.is_viewable(self.probe_win):
                break
            time.sleep(0.08)
        if self.find_window("BloodDock Preview"):
            self.fail("preview did not close after clicking tile")
        if not self.is_viewable(self.probe_win):
            self.fail("clicking minimized preview tile did not restore xterm")
        if not self.wait_active(self.probe_win):
            self.fail(f"clicking minimized preview tile did not focus xterm (active=0x{(self.active_window() or 0):x})")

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

        # Right-edge classic auto-hide: previews stay interactive and keep the dock visible.
        self.debug("right-edge auto-hide preview")
        self.stop_dock()
        self.write_settings(True, False, position=3, show_unpinned=False)
        self.unpinned = subprocess.Popen(
            ["xterm", "-name", "unpinned-probe", "-class", "UnpinnedProbeClass",
             "-T", "BloodDock Unpinned Probe", "-geometry", "40x8+700+500",
             "-bg", "black", "-fg", "white",
             "-e", "sleep", "90"],
            env=self.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        self.procs.append(self.unpinned)
        self.unpinned_win = self.wait_window("BloodDock Unpinned Probe", 5.0)
        if not self.unpinned_win:
            self.fail("unpinned xterm probe window did not appear")
        self.launch_dock()
        self.warp(SCREEN_W - 1, SCREEN_H // 2)
        self.wait_dock_on_screen("right-edge auto-hide dock did not reveal")
        time.sleep(1.4)
        g2 = self.geometry(self.dock_win)
        if not g2 or abs(g2.w - 80) > 1 or abs(g2.h - 152) > 1:
            self.fail(f"right-edge dock geometry unexpected (show_unpinned=false): {g2 and (g2.x, g2.y, g2.w, g2.h)}")
        # Re-minimize the probe so the right-edge click proves restore + focus, not just preview close.
        self.minimize_window(self.probe_win)
        if not self.wait_not_viewable(self.probe_win):
            self.fail("xterm probe did not re-minimize before right-edge preview")
        time.sleep(0.25)
        cx2 = g2.x + 45
        cy2 = g2.y + 107
        self.warp(cx2, cy2)
        prev2, pg2 = self.wait_preview(2.5)
        if not prev2:
            self.fail("right-edge auto-hide preview did not appear on-screen")
        px2 = pg2.x + pg2.w // 2
        py2 = pg2.y + pg2.h * 55 // 100
        for s in range(1, 7):
            self.warp(cx2 + (px2 - cx2) * s / 6, cy2 + (py2 - cy2) * s / 6)
            time.sleep(0.022)
        time.sleep(0.4)
        dg2 = self.geometry(self.dock_win)
        if not dg2 or dg2.x < 0 or dg2.x + dg2.w > SCREEN_W:
            self.fail(f"right-edge dock hid while hovering preview: {dg2 and (dg2.x, dg2.y, dg2.w, dg2.h)}")
        if not self.find_window("BloodDock Preview"):
            self.fail("right-edge preview closed while hovering it with auto-hide active")
        self.preview_bright_fraction(pg2, "right-edge auto-hide")
        self.click_at(px2, py2)
        deadline = time.time() + 2.0
        while time.time() < deadline:
            if not self.find_window("BloodDock Preview") and self.is_viewable(self.probe_win):
                break
            time.sleep(0.08)
        if self.find_window("BloodDock Preview"):
            self.fail("right-edge preview did not close after clicking tile")
        if not self.is_viewable(self.probe_win):
            self.fail("clicking right-edge preview tile did not restore xterm")
        if not self.wait_active(self.probe_win):
            self.fail(f"clicking right-edge preview tile did not focus xterm (active=0x{(self.active_window() or 0):x})")

        self.debug("show_unpinned=true includes unpinned running app")
        self.stop_dock()
        self.write_settings(True, False, position=3, show_unpinned=True)
        self.launch_dock()
        self.warp(SCREEN_W - 1, SCREEN_H // 2)
        self.wait_dock_on_screen("right-edge show_unpinned dock did not reveal")
        deadline = time.time() + 3.0
        g3 = None
        while time.time() < deadline:
            g3 = self.geometry(self.dock_win)
            if g3 and g3.h > g2.h + 30:
                break
            time.sleep(0.1)
        if not g3 or abs(g3.w - 80) > 1 or g3.h <= g2.h + 30:
            self.fail(f"show_unpinned=true did not add the unpinned app: compact={g2 and (g2.w, g2.h)} full={g3 and (g3.w, g3.h)}")

        print(
            f"LINUX_SMOKE_OK dock={g.x},{g.y},{g.w}x{g.h} "
            f"corner={corner} center={center} preview={pg.w}x{pg.h} "
            f"autohide={max_hide:.0f}ms/{max_show:.0f}ms idle_cpu={idle_cpu_pct:.2f}% "
            f"preview_right=auto-hide+minimized unpinned=excluded+included"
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
