// BloodDock native X11/EWMH helper.
//
// One small in-process companion for the Blood UI host: it places/shapes the override-redirect
// dock window, snapshots client windows through EWMH (works on GNOME, MATE, XFCE, KDE, Cinnamon,
// LXQt, ... X11 window managers), and sends standard focus/minimize/close requests.
// A single persistent Display connection is reused from the UI thread.
#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/extensions/shape.h>
#include <dirent.h>
#include <ctype.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define BD_TITLE "BloodDock"
#define BD_PREVIEW_TITLE "BloodDock Preview"

static Display *g_dpy = NULL;
static int g_workspace_only = 0;
static int g_watch_armed = 0;
static int g_overlap_dirty = 1;
static int g_overlap_cache_valid = 0;
static int g_oc_x = 0, g_oc_y = 0, g_oc_w = 0, g_oc_h = 0;
static int g_oc_hit = 0, g_oc_ws = 0;
static uint64_t g_oc_ms = 0u;

static uint64_t bd_mono_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0u;
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000u);
}

/// Enables/disables filtering bd_query clients to the current EWMH desktop.
int bd_set_workspace_only(int on) {
    g_workspace_only = on ? 1 : 0;
    return g_workspace_only;
}

int bd_platform(void) { return 1; }
int bd_win_apps(unsigned char *out, size_t cap) { (void)out; (void)cap; return 0; }
int bd_win_launch_file(void) { return 0; }
int bd_win_message_box(const unsigned char *title, size_t title_len,
                       const unsigned char *msg, size_t msg_len) {
    (void)title; (void)title_len; (void)msg; (void)msg_len;
    return 0;
}
int bd_win_autostart_set(int enabled) { (void)enabled; return 0; }
int bd_win_autostart_enabled(void) { return 0; }
int bd_win_window_icon(uint64_t win, unsigned char *out, size_t cap) {
    (void)win; (void)out; (void)cap;
    return 0;
}

static Display *bd_display(void);
static void preview_cache_remove(Window w);

/// True when the pointer is inside the given logical root-coordinate rectangle.
int bd_pointer_over_rect(uint64_t win, int x, int y, int w, int h) {
    (void)win;
    Display *d = bd_display();
    if (!d || w <= 0 || h <= 0) return 0;
    Window root = DefaultRootWindow(d), rr, cr;
    int rx = 0, ry = 0, wx = 0, wy = 0;
    unsigned int mask = 0;
    if (!XQueryPointer(d, root, &rr, &cr, &rx, &ry, &wx, &wy, &mask)) return 0;
    return (rx >= x && rx < x + w && ry >= y && ry < y + h) ? 1 : 0;
}

int bd_pointer_down(void) {
    Display *d = bd_display();
    if (!d) return 0;
    Window root = DefaultRootWindow(d), rr, cr;
    int rx = 0, ry = 0, wx = 0, wy = 0;
    unsigned int mask = 0;
    if (!XQueryPointer(d, root, &rr, &cr, &rx, &ry, &wx, &wy, &mask)) return 0;
    return (mask & (Button1Mask | Button2Mask | Button3Mask)) ? 1 : 0;
}

static int bd_ignore_xerror(Display *d, XErrorEvent *ev) {
    (void)d;
    (void)ev;
    return 0;
}

static Display *bd_display(void) {
    if (!g_dpy) {
        g_dpy = XOpenDisplay(NULL);
        if (g_dpy) XSetErrorHandler(bd_ignore_xerror);
    }
    return g_dpy;
}

/// Unset Wayland client selection variables when X11/XWayland is available, so the UI host opens
/// its XCB window. Returns 1 when DISPLAY is usable.
int bd_force_x11(void) {
    const char *d = getenv("DISPLAY");
    if (d && d[0]) {
        unsetenv("WAYLAND_DISPLAY");
        unsetenv("WAYLAND_SOCKET");
        return 1;
    }
    return 0;
}

/// Finds the top-level override-redirect window named "BloodDock" (0 when none).
unsigned long bd_find_window(void) {
    Display *d = bd_display();
    if (!d) return 0;
    XSync(d, False);
    Window root = DefaultRootWindow(d), r, parent, *kids = NULL;
    unsigned int n = 0;
    unsigned long found = 0;
    if (XQueryTree(d, root, &r, &parent, &kids, &n)) {
        for (unsigned int i = n; i-- > 0;) {
            char *name = NULL;
            if (XFetchName(d, kids[i], &name) && name) {
                int match = strcmp(name, BD_TITLE) == 0;
                XFree(name);
                if (match) { found = (unsigned long)kids[i]; break; }
            }
        }
        if (kids) XFree(kids);
    }
    return found;
}

/// Moves and raises the dock window in one round trip.
int bd_move_raise(unsigned long win, int x, int y) {
    Display *d = bd_display();
    if (!d || !win) return 0;
    XMoveWindow(d, (Window)win, x, y);
    XRaiseWindow(d, (Window)win);
    XFlush(d);
    return 1;
}

/// Raises the dock window (cheap same-connection request).
int bd_raise(unsigned long win) {
    Display *d = bd_display();
    if (!d || !win) return 0;
    XRaiseWindow(d, (Window)win);
    XFlush(d);
    return 1;
}

/// Lowers the dock (used while Preferences is open so the dock stays out of its way).
int bd_lower(unsigned long win) {
    Display *d = bd_display();
    if (!d || !win) return 0;
    XLowerWindow(d, (Window)win);
    XFlush(d);
    return 1;
}

/// Drains queued helper-connection events, marking the overlap cache dirty when a top-level
/// window changes geometry/visibility or the EWMH client list/desktop changes.
static void bd_drain_events(Display *d) {
    Window root = DefaultRootWindow(d);
    XEvent ev;
    while (XPending(d) > 0) {
        XNextEvent(d, &ev);
        switch (ev.type) {
            case DestroyNotify:
                preview_cache_remove((Window)ev.xdestroywindow.window);
                g_overlap_dirty = 1;
                break;
            case ConfigureNotify:
            case MapNotify:
            case UnmapNotify:
            case CreateNotify:
            case ReparentNotify:
                g_overlap_dirty = 1;
                break;
            case PropertyNotify:
                if (ev.xproperty.window == root) g_overlap_dirty = 1;
                break;
            default:
                break;
        }
    }
}

/// Arms/disarms pointer enter/leave delivery on the helper connection for auto-hide.
/// Also subscribes to root geometry/visibility changes so intelligent auto-hide overlap
/// checks react immediately instead of waiting for the 1 s running-app poll.
/// Returns the X11 connection fd (or -1).
int bd_watch_pointer(unsigned long win, int on) {
    Display *d = bd_display();
    if (!d || !win) return -1;
    Window root = DefaultRootWindow(d);
    if (on) {
        XSelectInput(d, (Window)win, EnterWindowMask | LeaveWindowMask);
        XSelectInput(d, root, SubstructureNotifyMask | PropertyChangeMask);
        g_watch_armed = 1;
        g_overlap_dirty = 1;
    } else {
        XSelectInput(d, (Window)win, NoEventMask);
        XSelectInput(d, root, NoEventMask);
        g_watch_armed = 0;
        g_overlap_cache_valid = 0;
    }
    XSync(d, False);
    return ConnectionNumber(d);
}

/// Drains pointer enter/leave events from the helper connection and reports whether the
/// pointer is inside the window (or inside the optional root-coordinate keep rectangle).
/// Returns 1 when inside, 0 when outside.
int bd_pointer_inside(unsigned long win, int kx, int ky, int kw, int kh) {
    Display *d = bd_display();
    if (!d || !win) return 0;
    if (g_watch_armed) bd_drain_events(d);
    else {
        XEvent ev;
        while (XPending(d) > 0) XNextEvent(d, &ev);
    }
    Window root = DefaultRootWindow(d), rr, cr;
    int rx = 0, ry = 0, wx = 0, wy = 0;
    unsigned int mask = 0;
    if (!XQueryPointer(d, root, &rr, &cr, &rx, &ry, &wx, &wy, &mask)) return 0;
    if (kw > 0 && kh > 0 && rx >= kx && rx < kx + kw && ry >= ky && ry < ky + kh) return 1;
    Window gr;
    int gx = 0, gy = 0, tx = 0, ty = 0;
    unsigned int w = 0, h = 0, bw = 0, depth = 0;
    if (!XGetGeometry(d, (Window)win, &gr, &gx, &gy, &w, &h, &bw, &depth)) return 0;
    Window ch;
    if (!XTranslateCoordinates(d, (Window)win, root, 0, 0, &tx, &ty, &ch)) return 0;
    return (rx >= tx && rx < tx + (int)w && ry >= ty && ry < ty + (int)h) ? 1 : 0;
}

/// Clips the window to a rounded rectangle using the XShape extension (no compositor needed).
int bd_shape(unsigned long win, int w, int h, int r) {
    Display *d = bd_display();
    if (!d || !win || w <= 0 || h <= 0) return 0;
    int rr = r;
    if (rr < 0) rr = 0;
    if (rr > 120) rr = 120;
    if (rr > w / 2) rr = w / 2;
    if (rr > h / 2) rr = h / 2;
    XRectangle rects[264];
    int n = 0;
    if (rr == 0) {
        rects[n++] = (XRectangle){0, 0, (unsigned short)w, (unsigned short)h};
    } else if (h > 2 * rr) {
        rects[n++] = (XRectangle){0, (short)rr, (unsigned short)w, (unsigned short)(h - 2 * rr)};
    }
    for (int y = 0; y < rr && n < 260; y++) {
        double cy = (double)(rr - y) - 0.5;
        double dx2 = (double)rr * (double)rr - cy * cy;
        if (dx2 < 0.0) dx2 = 0.0;
        int inset = (int)floor((double)rr - sqrt(dx2) + 0.5);
        if (inset < 0) inset = 0;
        if (inset > rr) inset = rr;
        int rw = w - 2 * inset;
        if (rw <= 0) continue;
        rects[n++] = (XRectangle){(short)inset, (short)y, (unsigned short)rw, 1};
        if (y != h - 1 - y) {
            rects[n++] = (XRectangle){(short)inset, (short)(h - 1 - y), (unsigned short)rw, 1};
        }
    }
    XShapeCombineRectangles(d, (Window)win, ShapeBounding, 0, 0, rects, n, ShapeSet, Unsorted);
    XFlush(d);
    return n;
}

static unsigned char *bd_prop(Display *d, Window w, Atom prop, Atom req_type, int *fmt_out, unsigned long *n_out) {
    if (prop == None) return NULL;
    Atom type = None;
    int fmt = 0;
    unsigned long n = 0, after = 0;
    unsigned char *data = NULL;
    if (XGetWindowProperty(d, w, prop, 0, 4096, False, req_type, &type, &fmt, &n, &after, &data) != Success) return NULL;
    if (!data || type == None) {
        if (data) XFree(data);
        return NULL;
    }
    *fmt_out = fmt;
    *n_out = n;
    return data;
}

static size_t bd_append(char *out, size_t cap, size_t used, const char *s) {
    if (used >= cap) return used;
    int k = snprintf(out + used, cap - used, "%s", s);
    if (k < 0) return used;
    if ((size_t)k >= cap - used) return cap;
    return used + (size_t)k;
}

static int bd_has_atom(Display *d, Window w, Atom prop, const char *name) {
    if (prop == None) return 0;
    Atom want = XInternAtom(d, name, True);
    if (want == None) return 0;
    int f = 0;
    unsigned long n = 0;
    unsigned char *data = bd_prop(d, w, prop, XA_ATOM, &f, &n);
    if (!data) return 0;
    int found = 0;
    if (f == 32 && n > 0 && n <= 256) {
        for (unsigned long i = 0; i < n; i++) {
            if ((unsigned long)((long *)data)[i] == (unsigned long)want) { found = 1; break; }
        }
    }
    XFree(data);
    return found;
}

static unsigned long bd_cardinal_one(Display *d, Window w, Atom prop);

/// Writes an EWMH snapshot to `out`:
///   A <active-window-hex>
///   W <window-hex> <instance.class>
/// Returns bytes written (0 on failure).
int bd_query(char *out, size_t cap) {
    if (!out || cap < 64) return 0;
    Display *d = bd_display();
    if (!d) return 0;
    Window root = DefaultRootWindow(d);
    Atom a_client = XInternAtom(d, "_NET_CLIENT_LIST", True);
    Atom a_active = XInternAtom(d, "_NET_ACTIVE_WINDOW", True);
    unsigned long active = 0;
    if (a_active != None) {
        int f = 0;
        unsigned long n = 0;
        unsigned char *data = bd_prop(d, root, a_active, XA_WINDOW, &f, &n);
        if (data) {
            if (f == 32 && n >= 1) active = (unsigned long)((long *)data)[0];
            XFree(data);
        }
    }
    size_t used = 0;
    char tmp[320];
    snprintf(tmp, sizeof tmp, "A %lx\n", active);
    used = bd_append(out, cap, used, tmp);
    Atom type_atom = XInternAtom(d, "_NET_WM_WINDOW_TYPE", True);
    Atom state_atom = XInternAtom(d, "_NET_WM_STATE", True);
    Atom demands_atom = XInternAtom(d, "_NET_WM_STATE_DEMANDS_ATTENTION", True);

    unsigned long *ids = NULL;
    unsigned long count = 0;
    if (a_client != None) {
        int f = 0;
        unsigned long n = 0;
        unsigned char *data = bd_prop(d, root, a_client, XA_WINDOW, &f, &n);
        if (data) {
            if (f == 32 && n > 0 && n <= 4096) {
                ids = (unsigned long *)malloc((size_t)n * sizeof(unsigned long));
                if (ids) {
                    count = n;
                    for (unsigned long i = 0; i < n; i++) ids[i] = (unsigned long)((long *)data)[i];
                }
            }
            XFree(data);
        }
    }
    if (!ids) {
        // ICCCM fallback for WMs without _NET_CLIENT_LIST.
        Window r, p, *kids = NULL;
        unsigned int n = 0;
        Atom wm_state = XInternAtom(d, "WM_STATE", True);
        if (XQueryTree(d, root, &r, &p, &kids, &n) && n > 0) {
            ids = (unsigned long *)malloc((size_t)n * sizeof(unsigned long));
            if (ids) {
                for (unsigned int i = 0; i < n; i++) {
                    XWindowAttributes wa;
                    if (!XGetWindowAttributes(d, kids[i], &wa) || wa.override_redirect) continue;
                    int f = 0;
                    unsigned long nn = 0;
                    unsigned char *cls = bd_prop(d, kids[i], XA_WM_CLASS, XA_STRING, &f, &nn);
                    if (cls) {
                        XFree(cls);
                        // ICCCM-managed clients carry WM_STATE; this excludes unmanaged WM helper windows.
                        int sf = 0;
                        unsigned long sn = 0;
                        unsigned char *st = bd_prop(d, kids[i], wm_state, wm_state, &sf, &sn);
                        if (!st) continue;
                        XFree(st);
                        ids[count++] = (unsigned long)kids[i];
                    }
                }
            }
            if (kids) XFree(kids);
        }
    }
    Atom cur_desktop_atom = g_workspace_only ? XInternAtom(d, "_NET_CURRENT_DESKTOP", True) : None;
    Atom win_desktop_atom = g_workspace_only ? XInternAtom(d, "_NET_WM_DESKTOP", True) : None;
    unsigned long current_desktop = 0xFFFFFFFFul;
    if (g_workspace_only && cur_desktop_atom != None) {
        current_desktop = bd_cardinal_one(d, root, cur_desktop_atom);
    }
    for (unsigned long i = 0; i < count && used + sizeof tmp < cap; i++) {
        unsigned long wid = ids[i];
        if (g_workspace_only && win_desktop_atom != None && current_desktop != 0xFFFFFFFFul) {
            unsigned long wd = bd_cardinal_one(d, (Window)wid, win_desktop_atom);
            if (wd != 0xFFFFFFFFul && wd != current_desktop
                && !bd_has_atom(d, (Window)wid, state_atom, "_NET_WM_STATE_STICKY")) continue;
        }
        // Taskbars/docks/desktops and skip-taskbar helper windows are not running apps.
        if (bd_has_atom(d, (Window)wid, type_atom, "_NET_WM_WINDOW_TYPE_DOCK")
            || bd_has_atom(d, (Window)wid, type_atom, "_NET_WM_WINDOW_TYPE_DESKTOP")
            || bd_has_atom(d, (Window)wid, type_atom, "_NET_WM_WINDOW_TYPE_TOOLBAR")
            || bd_has_atom(d, (Window)wid, type_atom, "_NET_WM_WINDOW_TYPE_POPUP_MENU")
            || bd_has_atom(d, (Window)wid, type_atom, "_NET_WM_WINDOW_TYPE_DROPDOWN_MENU")
            || bd_has_atom(d, (Window)wid, type_atom, "_NET_WM_WINDOW_TYPE_TOOLTIP")
            || bd_has_atom(d, (Window)wid, type_atom, "_NET_WM_WINDOW_TYPE_NOTIFICATION")
            || bd_has_atom(d, (Window)wid, type_atom, "_NET_WM_WINDOW_TYPE_COMBO")
            || bd_has_atom(d, (Window)wid, type_atom, "_NET_WM_WINDOW_TYPE_DND")
            || bd_has_atom(d, (Window)wid, state_atom, "_NET_WM_STATE_SKIP_TASKBAR")) {
            continue;
        }
        int f = 0;
        unsigned long n = 0;
        unsigned char *data = bd_prop(d, (Window)wid, XA_WM_CLASS, XA_STRING, &f, &n);
        if (!data) continue;
        char cls[256];
        size_t cl = 0;
        if (f == 8 && n >= 2) {
            const unsigned char *b = data;
            size_t len = (size_t)n;
            size_t e1 = 0;
            while (e1 < len && b[e1] != 0) e1++;
            size_t s2 = e1 + 1, e2 = s2;
            while (e2 < len && b[e2] != 0) e2++;
            int any = 0;
            for (size_t k = 0; k < e1 && cl + 2 < sizeof cls; k++) {
                unsigned char c = b[k];
                if (c <= 32) c = '_';
                cls[cl++] = (char)c;
                any = 1;
            }
            if (s2 < len && e2 > s2) {
                if (cl + 1 < sizeof cls) cls[cl++] = '.';
                for (size_t k = s2; k < e2 && cl + 1 < sizeof cls; k++) {
                    unsigned char c = b[k];
                    if (c <= 32) c = '_';
                    cls[cl++] = (char)c;
                }
                any = 1;
            }
            if (!any) {
                cls[0] = '-';
                cls[1] = 0;
                cl = 1;
            }
        } else {
            cls[0] = '-';
            cls[1] = 0;
            cl = 1;
        }
        cls[cl] = 0;
        XFree(data);
        char lower[256];
        for (size_t k = 0; k <= cl && k < sizeof lower; k++) lower[k] = (char)tolower((unsigned char)cls[k]);
        if (strstr(lower, "blooddock")) continue;
        int urgent = 0;
        if (demands_atom != None && bd_has_atom(d, (Window)wid, state_atom, "_NET_WM_STATE_DEMANDS_ATTENTION")) {
            urgent = 1;
        } else {
            XWMHints *hints = XGetWMHints(d, (Window)wid);
            if (hints) {
                if ((hints->flags & XUrgencyHint) != 0) urgent = 1;
                XFree(hints);
            }
        }
        snprintf(tmp, sizeof tmp, "W %lx %s %d\n", wid, cls, urgent);
        used = bd_append(out, cap, used, tmp);
    }
    if (ids) free(ids);
    return (int)used;
}

static void bd_send_root_msg(Display *d, Window target, Atom type, long a, long b, long c) {
    XEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.xclient.type = ClientMessage;
    ev.xclient.window = target;
    ev.xclient.message_type = type;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = a;
    ev.xclient.data.l[1] = b;
    ev.xclient.data.l[2] = c;
    XSendEvent(d, DefaultRootWindow(d), False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
}

static Window bd_search_named(Display *d, Window w, const char *want, int depth) {
    char *name = NULL;
    if (XFetchName(d, w, &name) && name) {
        int match = strcmp(name, want) == 0;
        XFree(name);
        if (match) return w;
    }
    if (depth <= 0) return None;
    Window r, p, *kids = NULL;
    unsigned int n = 0;
    if (!XQueryTree(d, w, &r, &p, &kids, &n)) return None;
    Window found = None;
    for (unsigned int i = 0; i < n && found == None; i++) found = bd_search_named(d, kids[i], want, depth - 1);
    if (kids) XFree(kids);
    return found;
}

static Window bd_find_client_named(Display *d, Window root, const char *want) {
    Atom a = XInternAtom(d, "_NET_CLIENT_LIST", True);
    if (a != None) {
        int f = 0;
        unsigned long n = 0;
        unsigned char *data = bd_prop(d, root, a, XA_WINDOW, &f, &n);
        if (data) {
            if (f == 32 && n > 0 && n <= 4096) {
                unsigned long *ids = (unsigned long *)data;
                for (unsigned long i = 0; i < n; i++) {
                    char *name = NULL;
                    if (XFetchName(d, (Window)ids[i], &name) && name) {
                        int match = strcmp(name, want) == 0;
                        XFree(name);
                        if (match) {
                            Window found = (Window)ids[i];
                            XFree(data);
                            return found;
                        }
                    }
                }
            }
            XFree(data);
        }
    }
    return bd_search_named(d, root, want, 4);
}

/// Moves the Preferences window via EWMH (_NET_MOVERESIZE_WINDOW) without raising it above the dock.
int bd_place_settings(int x, int y) {
    Display *d = bd_display();
    if (!d) return 0;
    Window root = DefaultRootWindow(d);
    Window w = bd_find_client_named(d, root, "BloodDock Settings");
    if (!w) return 0;
    Atom a = XInternAtom(d, "_NET_MOVERESIZE_WINDOW", False);
    long flags = 1 | (1 << 8) | (1 << 9) | (1 << 12); // NorthWest gravity, X and Y, source=app
    bd_send_root_msg(d, w, a, flags, x, y);
    XSync(d, False);
    return 1;
}

/// Moves and raises the borderless hover-preview window without taking focus.
int bd_place_preview(int x, int y, int w, int h, int r) {
    Display *d = bd_display();
    if (!d) return 0;
    Window root = DefaultRootWindow(d);
    Window win = bd_search_named(d, root, BD_PREVIEW_TITLE, 4);
    if (!win) return 0;
    if (w > 0 && h > 0) {
        bd_shape((unsigned long)win, w, h, r);
    }
    XMoveWindow(d, win, x, y);
    XRaiseWindow(d, win);
    XFlush(d);
    return 1;
}

static int bd_preview_sanitize(char *dst, size_t cap, const unsigned char *src, size_t n) {
    if (!dst || cap == 0u) return 0;
    dst[0] = '\0';
    if (!src || n == 0u) return 0;
    size_t start = 0u;
    while (start < n && (src[start] == ' ' || src[start] == '\t' || src[start] == '\r' || src[start] == '\n')) start++;
    size_t end = n;
    while (end > start && (src[end - 1u] == ' ' || src[end - 1u] == '\t' || src[end - 1u] == '\r' || src[end - 1u] == '\n')) end--;
    size_t w = 0u;
    for (size_t i = start; i < end && w + 1u < cap; i++) {
        unsigned char c = src[i];
        if (c == 0u) break;
        if (c < 0x20u || c == 0x7Fu) c = ' ';
        dst[w++] = (char)c;
    }
    while (w > 0u && dst[w - 1u] == ' ') w--;
    dst[w] = '\0';
    return (int)w;
}

/// Writes the UTF-8 window title (preferring _NET_WM_NAME, falling back to WM_NAME).
int bd_preview_title(uint64_t win, char *out, size_t cap) {
    if (!out || cap == 0u) return 0;
    out[0] = '\0';
    if (win == 0u) return 0;
    Display *d = bd_display();
    if (!d) return 0;
    Window w = (Window)win;
    Atom a_name = XInternAtom(d, "_NET_WM_NAME", True);
    Atom a_utf8 = XInternAtom(d, "UTF8_STRING", True);
    if (a_name != None) {
        int f = 0;
        unsigned long n = 0;
        unsigned char *data = bd_prop(d, w, a_name, a_utf8 != None ? a_utf8 : AnyPropertyType, &f, &n);
        if (data) {
            int wrote = 0;
            if (f == 8 && n > 0u) wrote = bd_preview_sanitize(out, cap, data, (size_t)n);
            XFree(data);
            if (wrote > 0) return wrote;
        }
    }
    char *name = NULL;
    if (XFetchName(d, w, &name) && name) {
        int wrote = bd_preview_sanitize(out, cap, (const unsigned char *)name, strlen(name));
        XFree(name);
        if (wrote > 0) return wrote;
    }
    out[0] = '\0';
    return 0;
}

static int bd_preview_chan(unsigned long pixel, unsigned long mask) {
    if (mask == 0u) return 0;
    unsigned long m = mask;
    unsigned shift = 0u;
    while ((m & 1u) == 0u && m != 0u) { m >>= 1; shift++; }
    if (m == 0u) return 0;
    unsigned long v = (pixel & mask) >> shift;
    if (v > m) v = m;
    return (int)((v * 255u) / m);
}

static void bd_preview_rgb(XImage *im, unsigned long pixel, int *r, int *g, int *b) {
    *r = bd_preview_chan(pixel, im->red_mask);
    *g = bd_preview_chan(pixel, im->green_mask);
    *b = bd_preview_chan(pixel, im->blue_mask);
}

/// Direct pixel fetch for the common 32-bpp LSB XImage path; XGetPixel is a cross-library
/// call and dominates thumbnail scaling CPU on Xvfb/modern 24/32-bit displays.
static unsigned long bd_preview_pixel(XImage *im, int x, int y) {
    if (im->bits_per_pixel == 32 && im->byte_order == LSBFirst) {
        uint32_t v = 0u;
        memcpy(&v, im->data + (size_t)y * (size_t)im->bytes_per_line + (size_t)x * 4u, sizeof v);
        return (unsigned long)v;
    }
    return XGetPixel(im, x, y);
}

static unsigned char *g_preview_prev = NULL;
static size_t g_preview_prev_cap = 0u;
static uint64_t g_preview_prev_win = 0u;
static int g_preview_prev_tw = 0;
static int g_preview_prev_th = 0;
static int g_preview_prev_cw = 0;
static int g_preview_prev_ch = 0;

/* -------------------------------------------------------------------------- */
/* Preview frame cache (minimized/hidden windows keep their last visible frame) */
/* -------------------------------------------------------------------------- */

#define BD_PREVIEW_CACHE_MAX 16
#define BD_PRIME_TW 296
#define BD_PRIME_TH 166
#define BD_PRIME_BUDGET 2

typedef struct {
    Window win;
    int tw;
    int th;
    unsigned char *rgba;
    uint64_t tick;
} PreviewCacheEntry;

static PreviewCacheEntry g_pcache[BD_PREVIEW_CACHE_MAX];
static int g_pcache_next = 0;
static unsigned char *g_prime_buf = NULL;
static int g_prime_next = 0;
static uint64_t g_prime_last_ms = 0u;

static void preview_cache_remove(Window w) {
    if (!w) return;
    for (int i = 0; i < BD_PREVIEW_CACHE_MAX; i++) {
        if (g_pcache[i].win == w) {
            free(g_pcache[i].rgba);
            memset(&g_pcache[i], 0, sizeof g_pcache[i]);
            return;
        }
    }
}

static void preview_cache_prune(Display *d, const long *ids, unsigned long count) {
    for (int i = 0; i < BD_PREVIEW_CACHE_MAX; i++) {
        Window w = g_pcache[i].win;
        if (!w) continue;
        int listed = 0;
        for (unsigned long j = 0; j < count; j++) {
            if ((Window)ids[j] == w) { listed = 1; break; }
        }
        XWindowAttributes wa;
        if (!listed || !XGetWindowAttributes(d, w, &wa)) preview_cache_remove(w);
    }
}

static uint64_t preview_cache_age(Window w) {
    if (!w) return UINT64_MAX;
    for (int i = 0; i < BD_PREVIEW_CACHE_MAX; i++) {
        if (g_pcache[i].win == w && g_pcache[i].rgba) {
            uint64_t now = bd_mono_ms();
            return now >= g_pcache[i].tick ? now - g_pcache[i].tick : 0u;
        }
    }
    return UINT64_MAX;
}

static void preview_cache_store(Window w, const unsigned char *rgba, int tw, int th) {
    if (!w || !rgba || tw <= 0 || th <= 0) return;
    size_t need = (size_t)tw * (size_t)th * 4u;
    int slot = -1;
    for (int i = 0; i < BD_PREVIEW_CACHE_MAX; i++) {
        if (g_pcache[i].win == w) { slot = i; break; }
    }
    if (slot < 0) {
        for (int i = 0; i < BD_PREVIEW_CACHE_MAX; i++) {
            if (!g_pcache[i].win) { slot = i; break; }
        }
    }
    if (slot < 0) {
        slot = g_pcache_next;
        g_pcache_next = (g_pcache_next + 1) % BD_PREVIEW_CACHE_MAX;
    }
    if (g_pcache[slot].win == w && g_pcache[slot].tw == tw && g_pcache[slot].th == th && g_pcache[slot].rgba) {
        memcpy(g_pcache[slot].rgba, rgba, need);
        g_pcache[slot].tick = bd_mono_ms();
        return;
    }
    unsigned char *copy = (unsigned char *)malloc(need);
    if (!copy) return;
    memcpy(copy, rgba, need);
    free(g_pcache[slot].rgba);
    g_pcache[slot].win = w;
    g_pcache[slot].tw = tw;
    g_pcache[slot].th = th;
    g_pcache[slot].rgba = copy;
    g_pcache[slot].tick = bd_mono_ms();
}

static int preview_resample(const unsigned char *src, int sw, int sh, unsigned char *dst, int dw, int dh) {
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return 0;
    if (sw == dw && sh == dh) {
        memcpy(dst, src, (size_t)dw * (size_t)dh * 4u);
        return 1;
    }
    for (int y = 0; y < dh; y++) {
        double fy = dh > 1 ? (double)y * (double)(sh - 1) / (double)(dh - 1) : 0.0;
        int y0 = (int)floor(fy);
        int y1 = y0 + 1 < sh ? y0 + 1 : y0;
        double ty = fy - (double)y0;
        for (int x = 0; x < dw; x++) {
            double fx = dw > 1 ? (double)x * (double)(sw - 1) / (double)(dw - 1) : 0.0;
            int x0 = (int)floor(fx);
            int x1 = x0 + 1 < sw ? x0 + 1 : x0;
            double tx = fx - (double)x0;
            size_t i00 = ((size_t)y0 * (size_t)sw + (size_t)x0) * 4u;
            size_t i10 = ((size_t)y0 * (size_t)sw + (size_t)x1) * 4u;
            size_t i01 = ((size_t)y1 * (size_t)sw + (size_t)x0) * 4u;
            size_t i11 = ((size_t)y1 * (size_t)sw + (size_t)x1) * 4u;
            size_t di = ((size_t)y * (size_t)dw + (size_t)x) * 4u;
            for (int c = 0; c < 3; c++) {
                double top = src[i00 + (size_t)c] * (1.0 - tx) + src[i10 + (size_t)c] * tx;
                double bot = src[i01 + (size_t)c] * (1.0 - tx) + src[i11 + (size_t)c] * tx;
                dst[di + (size_t)c] = (unsigned char)(top * (1.0 - ty) + bot * ty + 0.5);
            }
            dst[di + 3u] = 255u;
        }
    }
    return 1;
}

static int preview_cache_serve(Window w, unsigned char *out, int tw, int th) {
    if (!w || !out) return 0;
    for (int i = 0; i < BD_PREVIEW_CACHE_MAX; i++) {
        if (g_pcache[i].win == w && g_pcache[i].rgba) {
            return preview_resample(g_pcache[i].rgba, g_pcache[i].tw, g_pcache[i].th, out, tw, th);
        }
    }
    return 0;
}

static int bd_window_is_iconic(Display *d, Window w) {
    Atom a_state = XInternAtom(d, "_NET_WM_STATE", True);
    if (a_state != None && bd_has_atom(d, w, a_state, "_NET_WM_STATE_HIDDEN")) return 1;
    Atom a_wmstate = XInternAtom(d, "WM_STATE", True);
    if (a_wmstate != None) {
        int f = 0;
        unsigned long n = 0;
        unsigned char *data = bd_prop(d, w, a_wmstate, a_wmstate, &f, &n);
        if (data) {
            int iconic = 0;
            if (f == 32 && n >= 1u && ((long *)data)[0] == IconicState) iconic = 1;
            XFree(data);
            if (iconic) return 1;
        }
    }
    return 0;
}

/// Fills `out` (RGBA8, w*h*4) with an aspect-fit thumbnail of a viewable window drawable.
static int preview_capture_viewable(Display *d, Window w, XWindowAttributes wa,
                                    unsigned char *out, size_t cap, int tw, int th) {
    size_t need = (size_t)tw * (size_t)th * 4u;
    if (!out || cap < need) return 0;
    Window root = DefaultRootWindow(d);
    for (size_t i = 0u; i < (size_t)tw * (size_t)th; i++) {
        out[i * 4u] = 10u;
        out[i * 4u + 1u] = 12u;
        out[i * 4u + 2u] = 18u;
        out[i * 4u + 3u] = 255u;
    }
    int sw = wa.width;
    int sh = wa.height;
    int cx = 0;
    int cy = 0;
    int cw = sw;
    int ch = sh;
    uint64_t pixels = (uint64_t)sw * (uint64_t)sh;
    const uint64_t max_pixels = 12000000u;
    if (pixels > max_pixels) {
        double factor = sqrt((double)max_pixels / (double)pixels);
        cw = (int)(sw * factor);
        ch = (int)(sh * factor);
        if (cw < 16) cw = 16;
        if (ch < 16) ch = 16;
        if (cw > sw) cw = sw;
        if (ch > sh) ch = sh;
        cx = (sw - cw) / 2;
        cy = (sh - ch) / 2;
    }
    XImage *im = XGetImage(d, w, cx, cy, (unsigned int)cw, (unsigned int)ch, AllPlanes, ZPixmap);
    if (!im) return 0;
    double sx = (double)tw / (double)cw;
    double sy = (double)th / (double)ch;
    double fit = sx < sy ? sx : sy;
    int fw = (int)lround((double)cw * fit);
    int fh = (int)lround((double)ch * fit);
    if (fw < 1) fw = 1;
    if (fh < 1) fh = 1;
    if (fw > tw) fw = tw;
    if (fh > th) fh = th;
    int ox = (tw - fw) / 2;
    int oy = (th - fh) / 2;
    for (int y = 0; y < fh; y++) {
        double fy0 = (double)y * (double)ch / (double)fh;
        double fy1 = (double)(y + 1) * (double)ch / (double)fh;
        int y0 = (int)floor(fy0);
        int y1 = (int)ceil(fy1);
        if (y1 <= y0) y1 = y0 + 1;
        if (y0 < 0) y0 = 0;
        if (y1 > ch) y1 = ch;
        int ny = y1 - y0;
        if (ny > 4) ny = 4;
        if (ny < 1) ny = 1;
        for (int x = 0; x < fw; x++) {
            double fx0 = (double)x * (double)cw / (double)fw;
            double fx1 = (double)(x + 1) * (double)cw / (double)fw;
            int x0 = (int)floor(fx0);
            int x1 = (int)ceil(fx1);
            if (x1 <= x0) x1 = x0 + 1;
            if (x0 < 0) x0 = 0;
            if (x1 > cw) x1 = cw;
            int nx = x1 - x0;
            if (nx > 4) nx = 4;
            if (nx < 1) nx = 1;
            long sum_r = 0;
            long sum_g = 0;
            long sum_b = 0;
            long cnt = 0;
            for (int syi = 0; syi < ny; syi++) {
                int py = y0 + (int)(((long)syi * (long)(y1 - y0) + ny / 2) / ny);
                if (py >= ch) py = ch - 1;
                if (py < 0) py = 0;
                for (int sxi = 0; sxi < nx; sxi++) {
                    int px = x0 + (int)(((long)sxi * (long)(x1 - x0) + nx / 2) / nx);
                    if (px >= cw) px = cw - 1;
                    if (px < 0) px = 0;
                    unsigned long pix = bd_preview_pixel(im, px, py);
                    int rr = 0;
                    int gg = 0;
                    int bb = 0;
                    bd_preview_rgb(im, pix, &rr, &gg, &bb);
                    sum_r += rr;
                    sum_g += gg;
                    sum_b += bb;
                    cnt++;
                }
            }
            size_t oi = ((size_t)(oy + y) * (size_t)tw + (size_t)(ox + x)) * 4u;
            out[oi] = (unsigned char)(sum_r / cnt);
            out[oi + 1u] = (unsigned char)(sum_g / cnt);
            out[oi + 2u] = (unsigned char)(sum_b / cnt);
            out[oi + 3u] = 255u;
        }
    }
    // Without a compositor, XGetImage on an obscured window returns undefined pixels where our
    // preview card overlaps it. Keep the previous unobscured frame and reuse that region.
    int tx = 0;
    int ty = 0;
    Window child = None;
    if (XTranslateCoordinates(d, w, root, 0, 0, &tx, &ty, &child)) {
        char cmname[32];
        snprintf(cmname, sizeof cmname, "_NET_WM_CM_S%d", DefaultScreen(d));
        Atom a_cm = XInternAtom(d, cmname, True);
        Window owner = a_cm != None ? XGetSelectionOwner(d, a_cm) : None;
        if (owner == None) {
            Window pwin = bd_search_named(d, root, BD_PREVIEW_TITLE, 4);
            int px = 0;
            int py = 0;
            if (pwin && XTranslateCoordinates(d, pwin, root, 0, 0, &px, &py, &child)) {
                XWindowAttributes pwa;
                if (XGetWindowAttributes(d, pwin, &pwa) && pwa.map_state == IsViewable) {
                    int have_prev = g_preview_prev && g_preview_prev_cap >= need
                        && g_preview_prev_win == (uint64_t)w && g_preview_prev_tw == tw && g_preview_prev_th == th
                        && g_preview_prev_cw == cw && g_preview_prev_ch == ch;
                    int sx0 = tx + cx;
                    int sy0 = ty + cy;
                    int sx1 = sx0 + cw;
                    int sy1 = sy0 + ch;
                    int ix0 = px > sx0 ? px : sx0;
                    int iy0 = py > sy0 ? py : sy0;
                    int px1 = px + pwa.width;
                    int py1 = py + pwa.height;
                    int ix1 = px1 < sx1 ? px1 : sx1;
                    int iy1 = py1 < sy1 ? py1 : sy1;
                    if (have_prev && ix1 > ix0 && iy1 > iy0) {
                        double ddx = (double)fw / (double)cw;
                        double ddy = (double)fh / (double)ch;
                        int xd0 = ox + (int)floor((double)(ix0 - sx0) * ddx);
                        int xd1 = ox + (int)ceil((double)(ix1 - sx0) * ddx);
                        int yd0 = oy + (int)floor((double)(iy0 - sy0) * ddy);
                        int yd1 = oy + (int)ceil((double)(iy1 - sy0) * ddy);
                        if (xd0 < ox) xd0 = ox;
                        if (xd1 > ox + fw) xd1 = ox + fw;
                        if (yd0 < oy) yd0 = oy;
                        if (yd1 > oy + fh) yd1 = oy + fh;
                        for (int y = yd0; y < yd1; y++) {
                            for (int x = xd0; x < xd1; x++) {
                                size_t di = ((size_t)y * (size_t)tw + (size_t)x) * 4u;
                                out[di] = g_preview_prev[di];
                                out[di + 1u] = g_preview_prev[di + 1u];
                                out[di + 2u] = g_preview_prev[di + 2u];
                                out[di + 3u] = 255u;
                            }
                        }
                    }
                }
            }
        }
    }
    if (g_preview_prev_cap < need) {
        unsigned char *grown = (unsigned char *)realloc(g_preview_prev, need);
        if (grown) {
            g_preview_prev = grown;
            g_preview_prev_cap = need;
        }
    }
    if (g_preview_prev && g_preview_prev_cap >= need) {
        memcpy(g_preview_prev, out, need);
        g_preview_prev_win = (uint64_t)w;
        g_preview_prev_tw = tw;
        g_preview_prev_th = th;
        g_preview_prev_cw = cw;
        g_preview_prev_ch = ch;
    } else {
        g_preview_prev_win = 0u;
    }
    XDestroyImage(im);
    return 1;
}

/// Fills `out` with an aspect-fit thumbnail. Returns 1 for a live viewable capture,
/// 2 when serving the minimized/hidden window's cached last frame, 0 when unavailable.
int bd_preview_capture(uint64_t win, unsigned char *out, size_t cap, uint64_t w64, uint64_t h64) {
    if (!out || win == 0u || w64 == 0u || h64 == 0u || w64 > 1024u || h64 > 1024u) return 0;
    int tw = (int)w64;
    int th = (int)h64;
    size_t need = (size_t)tw * (size_t)th * 4u;
    if (cap < need) return 0;
    Display *d = bd_display();
    if (!d) return 0;
    Window w = (Window)win;
    XWindowAttributes wa;
    if (!XGetWindowAttributes(d, w, &wa)) {
        preview_cache_remove(w);
        return 0;
    }
    int viewable = wa.map_state == IsViewable && wa.class == InputOutput && wa.width > 0 && wa.height > 0;
    if (viewable && !bd_window_is_iconic(d, w)) {
        if (preview_capture_viewable(d, w, wa, out, cap, tw, th)) {
            preview_cache_store(w, out, tw, th);
            return 1;
        }
        return 0;
    }
    if (preview_cache_serve(w, out, tw, th)) return 2;
    return 0;
}

static void preview_seed_before_minimize(Display *d, Window w) {
    if (!d || !w) return;
    XWindowAttributes wa;
    if (!XGetWindowAttributes(d, w, &wa)) return;
    if (wa.map_state != IsViewable || wa.class != InputOutput || wa.width <= 0 || wa.height <= 0) return;
    if (bd_window_is_iconic(d, w)) return;
    size_t need = (size_t)BD_PRIME_TW * (size_t)BD_PRIME_TH * 4u;
    if (!g_prime_buf) {
        g_prime_buf = (unsigned char *)malloc(need);
        if (!g_prime_buf) return;
    }
    if (preview_capture_viewable(d, w, wa, g_prime_buf, need, BD_PRIME_TW, BD_PRIME_TH)) {
        preview_cache_store(w, g_prime_buf, BD_PRIME_TW, BD_PRIME_TH);
    }
}

static int bd_class_ignored(Display *d, Window w) {
    int f = 0;
    unsigned long n = 0;
    unsigned char *data = bd_prop(d, w, XA_WM_CLASS, XA_STRING, &f, &n);
    if (!data) return 0;
    char lower[256];
    size_t cl = 0;
    if (f == 8 && n >= 2) {
        const unsigned char *b = data;
        size_t len = (size_t)n;
        size_t e1 = 0;
        while (e1 < len && b[e1] != 0) e1++;
        size_t s2 = e1 + 1, e2 = s2;
        while (e2 < len && b[e2] != 0) e2++;
        for (size_t k = 0; k < e1 && cl < 255; k++) lower[cl++] = (char)tolower(b[k]);
        if (s2 < len && e2 > s2) {
            if (cl < 255) lower[cl++] = '.';
            for (size_t k = s2; k < e2 && cl < 255; k++) lower[cl++] = (char)tolower(b[k]);
        }
    }
    XFree(data);
    lower[cl] = 0;
    if (cl == 0) return 0;
    return strstr(lower, "blooddock") != NULL
        || strstr(lower, "xfce4-panel") != NULL
        || strstr(lower, "xfdesktop") != NULL
        || strstr(lower, "gnome-shell") != NULL
        || strstr(lower, "plasmashell") != NULL;
}

static unsigned long bd_cardinal_one(Display *d, Window w, Atom prop) {
    if (prop == None) return 0xFFFFFFFFul;
    int f = 0;
    unsigned long n = 0;
    unsigned char *data = bd_prop(d, w, prop, XA_CARDINAL, &f, &n);
    if (!data) return 0xFFFFFFFFul;
    unsigned long v = 0xFFFFFFFFul;
    if (f == 32 && n >= 1) v = (unsigned long)((long *)data)[0] & 0xFFFFFFFFul;
    XFree(data);
    return v;
}

static int preview_prime_take(Display *d, Window w, XWindowAttributes wa) {
    size_t need = (size_t)BD_PRIME_TW * (size_t)BD_PRIME_TH * 4u;
    if (!g_prime_buf) {
        g_prime_buf = (unsigned char *)malloc(need);
        if (!g_prime_buf) return 0;
    }
    if (!preview_capture_viewable(d, w, wa, g_prime_buf, need, BD_PRIME_TW, BD_PRIME_TH)) return 0;
    preview_cache_store(w, g_prime_buf, BD_PRIME_TW, BD_PRIME_TH);
    return 1;
}

/// Captures visible normal X11 windows into the preview cache at a small fixed size so
/// minimized windows still show their last visible frame. Mirrors native/dock_win.c:
/// foreground window first, uncached windows next, then one rotating cached window.
int bd_preview_prime(void) {
    Display *d = bd_display();
    if (!d) return 0;
    uint64_t now = bd_mono_ms();
    if (g_prime_last_ms != 0u && now >= g_prime_last_ms && now - g_prime_last_ms < 500u) return 0;
    g_prime_last_ms = now;
    Window root = DefaultRootWindow(d);
    Atom a_client = XInternAtom(d, "_NET_CLIENT_LIST", True);
    if (a_client == None) return 0;
    int f = 0;
    unsigned long count = 0;
    unsigned char *data = bd_prop(d, root, a_client, XA_WINDOW, &f, &count);
    if (!data) return 0;
    if (f != 32 || count > 4096) {
        preview_cache_prune(d, NULL, 0u);
        XFree(data);
        return 0;
    }
    long *ids = (long *)data;
    preview_cache_prune(d, ids, count);
    if (count == 0) { XFree(data); return 0; }
    Atom a_type = XInternAtom(d, "_NET_WM_WINDOW_TYPE", True);
    Atom a_state = XInternAtom(d, "_NET_WM_STATE", True);
    Atom a_cur = XInternAtom(d, "_NET_CURRENT_DESKTOP", True);
    Atom a_win = XInternAtom(d, "_NET_WM_DESKTOP", True);
    unsigned long current = 0xFFFFFFFFul;
    if (g_workspace_only && a_cur != None) current = bd_cardinal_one(d, root, a_cur);
    Window items[32];
    XWindowAttributes attrs[32];
    int n = 0;
    for (unsigned long i = 0; i < count && n < 32; i++) {
        Window win = (Window)ids[i];
        if (!win) continue;
        if (bd_class_ignored(d, win)) continue;
        if (bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_DOCK")
            || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_DESKTOP")
            || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_TOOLBAR")
            || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_POPUP_MENU")
            || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_DROPDOWN_MENU")
            || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_TOOLTIP")
            || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_NOTIFICATION")
            || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_COMBO")
            || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_DND")
            || bd_has_atom(d, win, a_state, "_NET_WM_STATE_SKIP_TASKBAR")
            || bd_has_atom(d, win, a_state, "_NET_WM_STATE_HIDDEN")) continue;
        if (g_workspace_only && a_win != None && current != 0xFFFFFFFFul) {
            unsigned long wd = bd_cardinal_one(d, win, a_win);
            if (wd != 0xFFFFFFFFul && wd != current
                && !bd_has_atom(d, win, a_state, "_NET_WM_STATE_STICKY")) continue;
        }
        XWindowAttributes wa;
        if (!XGetWindowAttributes(d, win, &wa)) continue;
        if (wa.map_state != IsViewable || wa.override_redirect || wa.class != InputOutput
            || wa.width <= 0 || wa.height <= 0) continue;
        if (bd_window_is_iconic(d, win)) continue;
        items[n] = win;
        attrs[n] = wa;
        n++;
    }
    XFree(data);
    if (n == 0) return 0;
    size_t need = (size_t)BD_PRIME_TW * (size_t)BD_PRIME_TH * 4u;
    if (!g_prime_buf) {
        g_prime_buf = (unsigned char *)malloc(need);
        if (!g_prime_buf) return 0;
    }
    Window active = 0;
    Atom a_active = XInternAtom(d, "_NET_ACTIVE_WINDOW", True);
    if (a_active != None) {
        int af = 0;
        unsigned long an = 0;
        unsigned char *ad = bd_prop(d, root, a_active, XA_WINDOW, &af, &an);
        if (ad) {
            if (af == 32 && an >= 1u) active = (Window)((long *)ad)[0];
            XFree(ad);
        }
    }
    int active_idx = -1;
    for (int i = 0; i < n; i++) {
        if (items[i] == active) { active_idx = i; break; }
    }
    int captured = 0;
    if (active_idx >= 0) {
        uint64_t age = preview_cache_age(items[active_idx]);
        if (age == UINT64_MAX || age > 800u) captured += preview_prime_take(d, items[active_idx], attrs[active_idx]);
    }
    for (int i = 0; i < n && captured < BD_PRIME_BUDGET; i++) {
        if (i == active_idx) continue;
        if (preview_cache_age(items[i]) == UINT64_MAX) captured += preview_prime_take(d, items[i], attrs[i]);
    }
    if (captured == 0) {
        for (int k = 0; k < n; k++) {
            int idx = (g_prime_next + k) % n;
            if (preview_cache_age(items[idx]) != UINT64_MAX) {
                captured += preview_prime_take(d, items[idx], attrs[idx]);
                g_prime_next = (idx + 1) % n;
                break;
            }
        }
    }
    return captured;
}

static int bd_window_overlaps_raw(Display *d, int x, int y, int w, int h) {
    Window root = DefaultRootWindow(d);
    Atom a_client = XInternAtom(d, "_NET_CLIENT_LIST", True);
    Atom a_cur = XInternAtom(d, "_NET_CURRENT_DESKTOP", True);
    Atom a_win = XInternAtom(d, "_NET_WM_DESKTOP", True);
    Atom a_type = XInternAtom(d, "_NET_WM_WINDOW_TYPE", True);
    Atom a_state = XInternAtom(d, "_NET_WM_STATE", True);
    Atom a_frame = XInternAtom(d, "_NET_FRAME_EXTENTS", True);
    if (a_client == None) return 0;
    unsigned long current = bd_cardinal_one(d, root, a_cur);
    int f = 0;
    unsigned long n = 0;
    unsigned char *data = bd_prop(d, root, a_client, XA_WINDOW, &f, &n);
    if (!data) return 0;
    int hit = 0;
    if (f == 32 && n > 0 && n <= 4096) {
        long *ids = (long *)data;
        for (unsigned long i = 0; i < n && !hit; i++) {
            Window win = (Window)ids[i];
            if (!win) continue;
            if (bd_class_ignored(d, win)) continue;
            if (bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_DOCK")
                || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_DESKTOP")
                || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_TOOLBAR")
                || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_POPUP_MENU")
                || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_DROPDOWN_MENU")
                || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_TOOLTIP")
                || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_NOTIFICATION")
                || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_COMBO")
                || bd_has_atom(d, win, a_type, "_NET_WM_WINDOW_TYPE_DND")
                || bd_has_atom(d, win, a_state, "_NET_WM_STATE_SKIP_TASKBAR")
                || bd_has_atom(d, win, a_state, "_NET_WM_STATE_HIDDEN")) {
                continue;
            }
            if (g_workspace_only && a_win != None && current != 0xFFFFFFFFul) {
                unsigned long wd = bd_cardinal_one(d, win, a_win);
                if (wd != 0xFFFFFFFFul && wd != current) continue;
            }
            XWindowAttributes wa;
            if (!XGetWindowAttributes(d, win, &wa)) continue;
            if (wa.map_state != IsViewable || wa.override_redirect) continue;
            int tx = 0, ty = 0;
            Window ch;
            if (!XTranslateCoordinates(d, win, root, 0, 0, &tx, &ty, &ch)) continue;
            int ww = wa.width, wh = wa.height;
            if (a_frame != None) {
                int ff = 0;
                unsigned long fn = 0;
                unsigned char *fd = bd_prop(d, win, a_frame, XA_CARDINAL, &ff, &fn);
                if (fd) {
                    if (ff == 32 && fn >= 4) {
                        long *fe = (long *)fd;
                        tx -= (int)fe[0];
                        ww += (int)(fe[0] + fe[1]);
                        ty -= (int)fe[2];
                        wh += (int)(fe[2] + fe[3]);
                    }
                    XFree(fd);
                }
            }
            if (tx < x + w && tx + ww > x && ty < y + h && ty + wh > y) hit = 1;
        }
    }
    XFree(data);
    return hit;
}

/// Returns 1 when a visible normal window on the current workspace overlaps the root rectangle
/// (x, y, w, h). Used by intelligent auto-hide so the dock stays open on a clear desktop.
int bd_window_overlaps(int x, int y, int w, int h) {
    Display *d = bd_display();
    if (!d || w <= 0 || h <= 0) return 0;
    uint64_t now = 0u;
    if (g_watch_armed) {
        bd_drain_events(d);
        now = bd_mono_ms();
        if (g_overlap_cache_valid && !g_overlap_dirty
            && g_oc_x == x && g_oc_y == y && g_oc_w == w && g_oc_h == h
            && g_oc_ws == g_workspace_only
            && now - g_oc_ms < 1000u) {
            return g_oc_hit;
        }
        g_overlap_dirty = 0;
    } else {
        g_overlap_cache_valid = 0;
    }
    int hit = bd_window_overlaps_raw(d, x, y, w, h);
    if (g_watch_armed) {
        g_oc_x = x; g_oc_y = y; g_oc_w = w; g_oc_h = h;
        g_oc_hit = hit;
        g_oc_ws = g_workspace_only;
        g_oc_ms = bd_mono_ms();
        g_overlap_cache_valid = 1;
    }
    return hit;
}

/// EWMH activate/raise (restores iconified windows on compliant window managers).
int bd_focus(unsigned long win) {
    Display *d = bd_display();
    if (!d || !win) return 0;
    XWindowAttributes wa;
    if (!XGetWindowAttributes(d, (Window)win, &wa)) return 0;
    Atom a = XInternAtom(d, "_NET_ACTIVE_WINDOW", False);
    bd_send_root_msg(d, (Window)win, a, 2, CurrentTime, 0);
    XFlush(d);
    return 1;
}

/// ICCCM iconify (works on GNOME/MATE/XFCE/KDE X11 window managers).
int bd_minimize(unsigned long win) {
    Display *d = bd_display();
    if (!d || !win) return 0;
    preview_seed_before_minimize(d, (Window)win);
    XIconifyWindow(d, (Window)win, DefaultScreen(d));
    XFlush(d);
    return 1;
}

/// EWMH close request.
int bd_close(unsigned long win) {
    Display *d = bd_display();
    if (!d || !win) return 0;
    XWindowAttributes wa;
    if (!XGetWindowAttributes(d, (Window)win, &wa)) return 0;
    Atom a = XInternAtom(d, "_NET_CLOSE_WINDOW", False);
    bd_send_root_msg(d, (Window)win, a, CurrentTime, 2, 0);
    XFlush(d);
    return 1;
}

/// Writes lower-cased process names (/proc/<pid>/comm and first cmdline arg basename), one per
/// line. Used only on Wayland/XWayland to light running dots for native Wayland apps.
int bd_query_procs(char *out, size_t cap) {
    if (!out || cap < 128) return 0;
    DIR *dir = opendir("/proc");
    if (!dir) return 0;
    size_t used = 0;
    struct dirent *ent;
    char path[64], buf[512], name[128];
    while ((ent = readdir(dir)) != NULL && used + 160 < cap) {
        const char *nm = ent->d_name;
        int numeric = nm[0] != 0;
        for (const char *p = nm; *p; p++) {
            if (!isdigit((unsigned char)*p)) { numeric = 0; break; }
        }
        if (!numeric) continue;

        snprintf(path, sizeof path, "/proc/%s/comm", nm);
        FILE *f = fopen(path, "r");
        if (f) {
            if (fgets(buf, sizeof buf, f)) {
                size_t l = strlen(buf);
                while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r')) buf[--l] = 0;
                size_t o = 0;
                for (size_t k = 0; k < l && o + 1 < sizeof name; k++) {
                    unsigned char c = (unsigned char)buf[k];
                    if (c <= 32) c = '_'; else c = (unsigned char)tolower(c);
                    name[o++] = (char)c;
                }
                if (o && used + o + 2 < cap) {
                    memcpy(out + used, name, o);
                    used += o;
                    out[used++] = '\n';
                }
            }
            fclose(f);
        }

        snprintf(path, sizeof path, "/proc/%s/cmdline", nm);
        f = fopen(path, "rb");
        if (f) {
            size_t r = fread(buf, 1, sizeof(buf) - 1, f);
            fclose(f);
            buf[r] = 0;
            size_t l = 0;
            while (l < r && buf[l] != 0) l++;
            if (l > 0) {
                size_t st = 0;
                for (size_t k = 0; k < l; k++) {
                    if (buf[k] == '/') st = k + 1;
                }
                size_t o = 0;
                for (size_t k = st; k < l && o + 1 < sizeof name; k++) {
                    unsigned char c = (unsigned char)buf[k];
                    if (c <= 32) c = '_'; else c = (unsigned char)tolower(c);
                    name[o++] = (char)c;
                }
                if (o && used + o + 2 < cap) {
                    memcpy(out + used, name, o);
                    used += o;
                    out[used++] = '\n';
                }
            }
        }
    }
    closedir(dir);
    out[used] = 0;
    return (int)used;
}

static void bd_update_dir(char *out, size_t n) {
    const char *x = getenv("XDG_CONFIG_HOME");
    const char *h = getenv("HOME");
    if (x && x[0]) snprintf(out, n, "%s/blooddock", x);
    else if (h && h[0]) snprintf(out, n, "%s/.config/blooddock", h);
    else snprintf(out, n, "/tmp/blooddock");
}

static int bd_spawn_update_shell(const char *script, const char *dir) {
    pid_t pid = fork();
    if (pid < 0) return 0;
    if (pid == 0) {
        setsid();
        setenv("BD_UPDATE_DIR", dir, 1);
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, 0);
            dup2(devnull, 1);
            dup2(devnull, 2);
            if (devnull > 2) close(devnull);
        }
        execl("/bin/sh", "sh", "-c", script, (char *)0);
        _exit(127);
    }
    return 1;
}

/// Starts a detached background check of the latest GitHub release.
/// Writes JSON to <config>/blooddock/update-check.json and exit code to update-check.rc.
int bd_update_check_start(void) {
    char dir[PATH_MAX], json[PATH_MAX], rc[PATH_MAX];
    bd_update_dir(dir, sizeof dir);
    mkdir(dir, 0700);
    snprintf(json, sizeof json, "%s/update-check.json", dir);
    snprintf(rc, sizeof rc, "%s/update-check.rc", dir);
    unlink(json);
    unlink(rc);
    const char *script =
        "URL=\"${BLOODDOCK_UPDATE_API_URL:-https://api.github.com/repos/disc0nct/BloodDock/releases/latest}\"\n"
        "if command -v curl >/dev/null 2>&1; then\n"
        "  curl -fsSL --max-time 8 -H 'Accept: application/vnd.github+json' -H 'User-Agent: BloodDock' \"$URL\" > \"$BD_UPDATE_DIR/update-check.json\" 2>/dev/null\n"
        "  RC=$?\n"
        "elif command -v wget >/dev/null 2>&1; then\n"
        "  wget -q -T 8 -O \"$BD_UPDATE_DIR/update-check.json\" --header='Accept: application/vnd.github+json' --user-agent=BloodDock \"$URL\" 2>/dev/null\n"
        "  RC=$?\n"
        "else\n"
        "  RC=127\n"
        "fi\n"
        "printf '%s\\n' \"$RC\" > \"$BD_UPDATE_DIR/update-check.rc\"\n";
    return bd_spawn_update_shell(script, dir);
}

/// Starts a detached download + SHA256 verification + pkexec package install.
/// Reads package URL, SUMS URL, and package kind from files in the config dir.
/// Writes status to update-install.rc and details to update-install.log / update-install.error.
int bd_update_install_start(void) {
    char dir[PATH_MAX], rc[PATH_MAX], err[PATH_MAX], logf[PATH_MAX], prog[PATH_MAX];
    bd_update_dir(dir, sizeof dir);
    mkdir(dir, 0700);
    snprintf(rc, sizeof rc, "%s/update-install.rc", dir);
    snprintf(err, sizeof err, "%s/update-install.error", dir);
    snprintf(logf, sizeof logf, "%s/update-install.log", dir);
    snprintf(prog, sizeof prog, "%s/update-progress", dir);
    unlink(rc);
    unlink(err);
    unlink(prog);
    snprintf(prog, sizeof prog, "%s/update-progress.tmp", dir);
    unlink(prog);
    const char *script =
        "exec >> \"$BD_UPDATE_DIR/update-install.log\" 2>&1\n"
        "PROGRESS=\"$BD_UPDATE_DIR/update-progress\"\n"
        "rm -f \"$PROGRESS\" \"$PROGRESS.tmp\"\n"
        "progress() { printf 'phase=%s\\npercent=%s\\ndetail=%s\\n' \"$1\" \"$2\" \"$3\" > \"$PROGRESS.tmp\" 2>/dev/null && mv -f \"$PROGRESS.tmp\" \"$PROGRESS\" 2>/dev/null || :; }\n"
        "fail() { progress failed 0 \"$1\"; printf '%s\\n' \"$1\" > \"$BD_UPDATE_DIR/update-install.error\"; printf '1\\n' > \"$BD_UPDATE_DIR/update-install.rc\"; exit 1; }\n"
        "progress preparing 2 \"Preparing update download\"\n"
        "PKG_URL=$(cat \"$BD_UPDATE_DIR/update-package.url\" 2>/dev/null)\n"
        "SUMS_URL=$(cat \"$BD_UPDATE_DIR/update-sums.url\" 2>/dev/null)\n"
        "KIND=$(cat \"$BD_UPDATE_DIR/update-kind\" 2>/dev/null)\n"
        "[ -n \"$PKG_URL\" ] || fail \"missing package url\"\n"
        "[ -n \"$SUMS_URL\" ] || fail \"missing checksum url\"\n"
        "NAME=${PKG_URL##*/}; NAME=${NAME%%\\?*}\n"
        "[ -n \"$NAME\" ] || fail \"missing package filename\"\n"
        "PKG=\"$BD_UPDATE_DIR/$NAME\"; PART=\"$PKG.part\"; SUMS=\"$BD_UPDATE_DIR/SHA256SUMS\"\n"
        "rm -f \"$PKG\" \"$PART\" \"$SUMS\"\n"
        "TOTAL=0\n"
        "if command -v curl >/dev/null 2>&1; then\n"
        "  TOTAL=$(curl -fsSIL --max-time 20 \"$PKG_URL\" 2>/dev/null | tr -d '\\r' | awk 'tolower($1)==\"content-length:\"{v=$2} END{print v+0}')\n"
        "elif command -v wget >/dev/null 2>&1; then\n"
        "  TOTAL=$(wget --server-response --spider --timeout=20 \"$PKG_URL\" 2>&1 | tr -d '\\r' | awk 'tolower($1)==\"content-length:\"{v=$2} END{print v+0}')\n"
        "fi\n"
        "if command -v curl >/dev/null 2>&1; then\n"
        "  curl -fsSL --max-time 300 -o \"$PART\" \"$PKG_URL\" &\n"
        "  DL=$!\n"
        "elif command -v wget >/dev/null 2>&1; then\n"
        "  wget -q -T 300 -O \"$PART\" \"$PKG_URL\" &\n"
        "  DL=$!\n"
        "else fail \"curl/wget unavailable\"\n"
        "fi\n"
        "progress downloading 3 \"Starting download\"\n"
        "while kill -0 \"$DL\" 2>/dev/null; do\n"
        "  SIZE=$(wc -c < \"$PART\" 2>/dev/null | tr -d ' ')\n"
        "  SIZE=${SIZE:-0}\n"
        "  if [ \"${TOTAL:-0}\" -gt 0 ] 2>/dev/null; then\n"
        "    PCT=$(( 4 + (SIZE * 74) / TOTAL ))\n"
        "    [ \"$PCT\" -gt 78 ] && PCT=78\n"
        "    MB=$(awk -v s=\"$SIZE\" -v t=\"$TOTAL\" 'BEGIN { printf \"%.1f of %.1f MB\", s/1048576, t/1048576 }')\n"
        "    progress downloading \"$PCT\" \"$MB\"\n"
        "  else\n"
        "    MB=$(awk -v s=\"$SIZE\" 'BEGIN { printf \"%.1f MB downloaded\", s/1048576 }')\n"
        "    progress downloading -1 \"$MB\"\n"
        "  fi\n"
        "  sleep 0.2\n"
        "done\n"
        "wait \"$DL\" || fail \"package download failed\"\n"
        "progress verifying 82 \"Download complete - fetching SHA-256 checksum\"\n"
        "if command -v curl >/dev/null 2>&1; then\n"
        "  curl -fsSL --max-time 30 -o \"$SUMS\" \"$SUMS_URL\" || fail \"checksum download failed\"\n"
        "elif command -v wget >/dev/null 2>&1; then\n"
        "  wget -q -T 20 -O \"$SUMS\" \"$SUMS_URL\" || fail \"checksum download failed\"\n"
        "else fail \"curl/wget unavailable\"\n"
        "fi\n"
        "mv -f \"$PART\" \"$PKG\" || fail \"package download failed\"\n"
        "progress verifying 86 \"Checking SHA-256 checksum\"\n"
        "sleep 0.3\n"
        "LINE=$(awk -v n=\"$NAME\" '{ f=$2; sub(/^\\*/, \"\", f); if (f==n) { print $1 \"  \" n; exit } }' \"$SUMS\")\n"
        "[ -n \"$LINE\" ] || fail \"checksum entry missing\"\n"
        "( cd \"$BD_UPDATE_DIR\" && printf '%s\\n' \"$LINE\" | sha256sum -c - ) || fail \"checksum mismatch\"\n"
        "progress installing 88 \"Checksum verified - installing update\"\n"
        "if [ \"$KIND\" = \"rpm\" ]; then\n"
        "  if command -v pkexec >/dev/null 2>&1 && command -v dnf >/dev/null 2>&1; then pkexec dnf install -y \"$PKG\" || fail \"install failed\"\n"
        "  elif command -v pkexec >/dev/null 2>&1 && command -v yum >/dev/null 2>&1; then pkexec yum install -y \"$PKG\" || fail \"install failed\"\n"
        "  elif command -v pkexec >/dev/null 2>&1 && command -v zypper >/dev/null 2>&1; then pkexec zypper --non-interactive install \"$PKG\" || fail \"install failed\"\n"
        "  else fail \"pkexec or rpm package manager unavailable\"\n"
        "  fi\n"
        "else\n"
        "  if command -v pkexec >/dev/null 2>&1 && command -v apt-get >/dev/null 2>&1; then pkexec apt-get install -y \"$PKG\" || fail \"install failed\"\n"
        "  elif command -v pkexec >/dev/null 2>&1 && command -v dpkg >/dev/null 2>&1; then pkexec dpkg -i \"$PKG\" || fail \"install failed\"\n"
        "  else fail \"pkexec or deb package manager unavailable\"\n"
        "  fi\n"
        "fi\n"
        "progress ready 100 \"Update installed and verified\"\n"
        "printf '0\\n' > \"$BD_UPDATE_DIR/update-install.rc\"\n";
    return bd_spawn_update_shell(script, dir);
}
