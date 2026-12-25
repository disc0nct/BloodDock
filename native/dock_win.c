// BloodDock native Windows 11 backend (Win32).
//
// Implements the same `bd_*` FFI service as native/dock_x11.c using Win32 APIs:
// topmost floating panel placement, rounded window region, pointer polling, window/process
// snapshots, Start Menu shortcut discovery with PNG icon extraction, and app launching.
#define _WIN32_WINNT 0x0A00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <commoncontrols.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <objbase.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <dwmapi.h>
#include <strsafe.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

// Launch as a Windows GUI app so double-clicking BloodDock.exe never opens a console.
#if defined(_WIN32)
#pragma comment(linker, "/SUBSYSTEM:WINDOWS")
#pragma comment(linker, "/ENTRY:mainCRTStartup")
#endif

#ifndef DWMWA_CLOAKED
#define DWMWA_CLOAKED 14
#endif
#ifndef DWMWA_EXTENDED_FRAME_BOUNDS
#define DWMWA_EXTENDED_FRAME_BOUNDS 9
#endif
#ifndef SHIL_JUMBO
#define SHIL_JUMBO 0x4
#endif
#ifndef ILD_TRANSPARENT
#define ILD_TRANSPARENT 0x00000001
#endif

#define BD_TITLE L"BloodDock"
#define BD_SETTINGS_TITLE L"BloodDock Settings"
#define BD_PREVIEW_TITLE L"BloodDock Preview"
#define BD_MAX_APPS 256

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002u
#endif

typedef struct {
    wchar_t stem[96];
    wchar_t name[192];
    wchar_t exe[1024];
    wchar_t icon_exe[1024];
    wchar_t args[1024];
    char class_key[96];
    char icon_png[1024];
} WinApp;

/* -------------------------------------------------------------------------- */
/* UTF-8 / paths                                                              */
/* -------------------------------------------------------------------------- */

static void w_copy(wchar_t *dst, size_t cap, const wchar_t *src) {
    if (!dst || cap == 0u) return;
    size_t i = 0u;
    if (src) {
        while (i + 1u < cap && src[i]) { dst[i] = src[i]; i++; }
    }
    dst[i] = L'\0';
}

static void w_cat(wchar_t *dst, size_t cap, const wchar_t *src) {
    if (!dst || cap == 0u || !src) return;
    size_t n = wcslen(dst);
    size_t i = 0u;
    while (n + i + 1u < cap && src[i]) { dst[n + i] = src[i]; i++; }
    dst[n + i] = L'\0';
}

static int w_ends_with_ci(const wchar_t *s, const wchar_t *suffix) {
    if (!s || !suffix) return 0;
    size_t a = wcslen(s), b = wcslen(suffix);
    if (b > a) return 0;
    return _wcsicmp(s + (a - b), suffix) == 0;
}

static int w_contains_ci(const wchar_t *s, const wchar_t *needle) {
    if (!s || !needle) return 0;
    size_t b = wcslen(needle);
    if (b == 0u) return 1;
    for (const wchar_t *p = s; *p; p++) {
        if (_wcsnicmp(p, needle, b) == 0) return 1;
    }
    return 0;
}

static void w_to_u8(const wchar_t *w, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    if (!w) return;
    int n = WideCharToMultiByte(CP_UTF8, 0u, w, -1, out, (int)cap, NULL, NULL);
    if (n <= 0) out[0] = '\0';
    out[cap - 1u] = '\0';
}

static void u8_to_w(const char *s, wchar_t *out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = L'\0';
    if (!s) return;
    int n = MultiByteToWideChar(CP_UTF8, 0u, s, -1, out, (int)cap);
    if (n <= 0) out[0] = L'\0';
    out[cap - 1u] = L'\0';
}

static void sanitize_utf8(char *s) {
    if (!s) return;
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c < 0x20u || c == 0x7fu) *s = ' ';
    }
}

static int config_dir_w(wchar_t *out, size_t cap) {
    wchar_t base[1024];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", base, 1024u);
    if (n > 0u && n < 1024u) {
        StringCchPrintfW(out, cap, L"%ls\\blooddock", base);
        return 1;
    }
    n = GetEnvironmentVariableW(L"USERPROFILE", base, 1024u);
    if (n > 0u && n < 1024u) {
        StringCchPrintfW(out, cap, L"%ls\\.config\\blooddock", base);
        return 1;
    }
    StringCchCopyW(out, cap, L"C:\\BloodDock");
    return 0;
}

// Finds an executable inside an installed Appx/MSIX package (for example the real
// WindowsTerminal.exe behind the wt.exe execution alias) so its icon can be extracted.
static int resolve_package_exe_w(const wchar_t *package_prefix, const wchar_t *rel_exe,
                                 wchar_t *out, size_t cap) {
    if (!package_prefix || !rel_exe || !out || cap == 0u) return 0;
    out[0] = L'\0';
    const wchar_t *sub = L"Software\\Classes\\Local Settings\\Software\\Microsoft\\"
                         L"Windows\\CurrentVersion\\AppModel\\Repository\\Packages";
    HKEY h = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, sub, 0u, KEY_READ, &h) != ERROR_SUCCESS) return 0;
    size_t prefix_len = wcslen(package_prefix);
    int found = 0;
    for (DWORD i = 0u; ; i++) {
        wchar_t name[512];
        DWORD nlen = (DWORD)(sizeof(name) / sizeof(name[0]));
        if (RegEnumKeyExW(h, i, name, &nlen, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
        if (_wcsnicmp(name, package_prefix, prefix_len) != 0) continue;
        wchar_t root[1024];
        DWORD rsize = (DWORD)sizeof(root);
        if (RegGetValueW(h, name, L"PackageRootFolder", RRF_RT_REG_SZ, NULL, root, &rsize) != ERROR_SUCCESS) continue;
        wchar_t exe[1400];
        StringCchPrintfW(exe, 1400u, L"%ls\\%ls", root, rel_exe);
        if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) continue;
        w_copy(out, cap, exe);
        found = 1;
        break;
    }
    RegCloseKey(h);
    return found;
}

static float win_scale(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return 1.0f;
    UINT dpi = GetDpiForWindow(hwnd);
    if (dpi < 48u) dpi = 96u;
    return (float)dpi / 96.0f;
}

/* -------------------------------------------------------------------------- */
/* Platform / basic dock window                                               */
/* -------------------------------------------------------------------------- */

int bd_platform(void) { return 2; }
int bd_force_x11(void) { return 1; }

uint64_t bd_find_window(void) {
    HWND h = FindWindowW(L"BloodUiWindowClass", BD_TITLE);
    if (!h) h = FindWindowW(NULL, BD_TITLE);
    return (uint64_t)(uintptr_t)h;
}

int bd_move_raise(uint64_t win, int x, int y) {
    HWND h = (HWND)(uintptr_t)win;
    if (!h || !IsWindow(h)) return 0;
    float s = win_scale(h);
    int px = (int)lroundf((float)x * s);
    int py = (int)lroundf((float)y * s);
    BOOL ok = SetWindowPos(h, HWND_TOPMOST, px, py, 0, 0,
                           SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return ok ? 1 : 0;
}

int bd_raise(uint64_t win) {
    HWND h = (HWND)(uintptr_t)win;
    if (!h || !IsWindow(h)) return 0;
    BOOL ok = SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0,
                           SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return ok ? 1 : 0;
}

int bd_lower(uint64_t win) {
    HWND h = (HWND)(uintptr_t)win;
    if (!h || !IsWindow(h)) return 0;
    BOOL ok = SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0,
                           SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    return ok ? 1 : 0;
}

int bd_place_settings(int x, int y) {
    HWND h = FindWindowW(L"BloodUiWindowClass", BD_SETTINGS_TITLE);
    if (!h) h = FindWindowW(NULL, BD_SETTINGS_TITLE);
    if (!h) return 0;
    float s = win_scale(h);
    int px = (int)lroundf((float)x * s);
    int py = (int)lroundf((float)y * s);
    BOOL ok = SetWindowPos(h, HWND_TOPMOST, px, py, 0, 0,
                           SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return ok ? 1 : 0;
}

int bd_shape(uint64_t win, int w, int h, int r) {
    HWND hw = (HWND)(uintptr_t)win;
    if (!hw || !IsWindow(hw) || w <= 0 || h <= 0) return 0;
    if (r <= 0) {
        SetWindowRgn(hw, NULL, TRUE);
        return 1;
    }
    float s = win_scale(hw);
    int pw = (int)lroundf((float)w * s) + 1;
    int ph = (int)lroundf((float)h * s) + 1;
    int d = (int)lroundf((float)r * 2.0f * s);
    if (d < 2) d = 2;
    HRGN rgn = CreateRoundRectRgn(0, 0, pw, ph, d, d);
    if (!rgn) return 0;
    if (!SetWindowRgn(hw, rgn, TRUE)) {
        DeleteObject(rgn);
        return 0;
    }
    return 1;
}

int bd_set_workspace_only(int on) {
    (void)on;
    return 0;
}

int bd_watch_pointer(uint64_t win, int on) {
    (void)win;
    (void)on;
    return -1;
}

int bd_pointer_inside(uint64_t win, int kx, int ky, int kw, int kh) {
    HWND h = (HWND)(uintptr_t)win;
    POINT p;
    if (!GetCursorPos(&p)) return 0;
    float s = (h && IsWindow(h)) ? win_scale(h) : 1.0f;
    float lx = (float)p.x / s;
    float ly = (float)p.y / s;
    if (kw > 0 && kh > 0 && lx >= (float)kx && lx < (float)(kx + kw)
        && ly >= (float)ky && ly < (float)(ky + kh)) {
        return 1;
    }
    if (!h || !IsWindow(h)) return 0;
    RECT rc;
    if (!GetWindowRect(h, &rc)) return 0;
    float rx = (float)rc.left / s;
    float ry = (float)rc.top / s;
    float rw = (float)(rc.right - rc.left) / s;
    float rh = (float)(rc.bottom - rc.top) / s;
    return (lx >= rx && lx < rx + rw && ly >= ry && ly < ry + rh) ? 1 : 0;
}

/* -------------------------------------------------------------------------- */
/* Window snapshots / overlap / actions                                       */
/* -------------------------------------------------------------------------- */

static const wchar_t *const g_shell_classes[] = {
    L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd",
    L"Windows.UI.Core.CoreWindow", L"ApplicationManager_DesktopShellWindow",
    L"DV2ControlHost", L"SysShadow", L"IME", L"MSCTFIME UI", NULL
};

static int is_shell_class_w(const wchar_t *cls) {
    if (!cls) return 0;
    for (int i = 0; g_shell_classes[i]; i++) {
        if (_wcsicmp(cls, g_shell_classes[i]) == 0) return 1;
    }
    return 0;
}

static int window_is_cloaked(HWND hwnd) {
    DWORD cloaked = 0u;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof cloaked))) {
        return cloaked != 0u;
    }
    return 0;
}

static int process_exe_key(DWORD pid, char *out, size_t cap, wchar_t *exe_w, size_t exe_cap) {
    if (!out || cap == 0u) return 0;
    out[0] = '\0';
    if (exe_w && exe_cap > 0u) exe_w[0] = L'\0';
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc) return 0;
    wchar_t path[2048];
    DWORD sz = (DWORD)(sizeof(path) / sizeof(path[0]));
    int ok = 0;
    if (QueryFullProcessImageNameW(proc, 0u, path, &sz)) {
        if (exe_w && exe_cap > 0u) w_copy(exe_w, exe_cap, path);
        const wchar_t *base = path;
        for (const wchar_t *p = path; *p; p++) {
            if (*p == L'\\' || *p == L'/') base = p + 1;
        }
        wchar_t stem[256];
        w_copy(stem, 256u, base);
        size_t n = wcslen(stem);
        if (n > 4u && _wcsicmp(stem + n - 4u, L".exe") == 0) stem[n - 4u] = L'\0';
        for (wchar_t *p = stem; *p; p++) {
            if (*p >= L'A' && *p <= L'Z') *p = (wchar_t)(*p - L'A' + L'a');
        }
        w_to_u8(stem, out, cap);
        sanitize_utf8(out);
        ok = out[0] != '\0';
    }
    CloseHandle(proc);
    return ok;
}

static int window_looks_normal(HWND hwnd, wchar_t *cls_out, size_t cls_cap) {
    if (!IsWindowVisible(hwnd)) return 0;
    if (GetWindow(hwnd, GW_OWNER) != NULL) {
        LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (!(ex & WS_EX_APPWINDOW)) return 0;
    }
    LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW) return 0;
    if (window_is_cloaked(hwnd)) return 0;
    if (GetWindowTextLengthW(hwnd) == 0u) return 0;
    wchar_t cls[128];
    cls[0] = L'\0';
    GetClassNameW(hwnd, cls, 128);
    if (is_shell_class_w(cls)) return 0;
    if (cls_out && cls_cap > 0u) w_copy(cls_out, cls_cap, cls);
    return 1;
}

typedef struct {
    HWND active;
    char *out;
    size_t cap;
    size_t used;
    int count;
    DWORD self_pid;
} QueryCtx;

static BOOL CALLBACK query_proc(HWND hwnd, LPARAM lp) {
    QueryCtx *ctx = (QueryCtx *)lp;
    if (!ctx || !ctx->out) return TRUE;
    DWORD pid = 0u;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0u || pid == ctx->self_pid) return TRUE;
    if (!window_looks_normal(hwnd, NULL, 0u)) return TRUE;
    char key[128];
    if (!process_exe_key(pid, key, sizeof key, NULL, 0u)) return TRUE;
    if (strcmp(key, "blooddock") == 0) return TRUE;
    if (ctx->used + 160u >= ctx->cap) return FALSE;
    int wrote = snprintf(ctx->out + ctx->used, ctx->cap - ctx->used,
                         "W %llx %s\n",
                         (unsigned long long)(uintptr_t)hwnd, key);
    if (wrote <= 0) return FALSE;
    if ((size_t)wrote >= ctx->cap - ctx->used) return FALSE;
    ctx->used += (size_t)wrote;
    ctx->count++;
    return TRUE;
}

int bd_query(unsigned char *out, size_t cap) {
    if (!out || cap < 64u) return 0;
    QueryCtx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.out = (char *)out;
    ctx.cap = cap;
    ctx.self_pid = GetCurrentProcessId();
    ctx.active = GetForegroundWindow();
    char head[64];
    int hn = snprintf(head, sizeof head, "A %llx\n",
                      (unsigned long long)(uintptr_t)ctx.active);
    if (hn <= 0 || (size_t)hn >= cap) return 0;
    memcpy(ctx.out, head, (size_t)hn);
    ctx.used = (size_t)hn;
    EnumWindows(query_proc, (LPARAM)&ctx);
    if (ctx.used < cap) ctx.out[ctx.used] = '\0';
    return (int)ctx.used;
}

int bd_query_procs(unsigned char *out, size_t cap) {
    if (!out || cap < 32u) return 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0u);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe;
    memset(&pe, 0, sizeof pe);
    pe.dwSize = sizeof pe;
    size_t used = 0u;
    if (Process32FirstW(snap, &pe)) {
        do {
            wchar_t name[260];
            w_copy(name, 260u, pe.szExeFile);
            size_t n = wcslen(name);
            if (n > 4u && _wcsicmp(name + n - 4u, L".exe") == 0) name[n - 4u] = L'\0';
            for (wchar_t *p = name; *p; p++) {
                if (*p >= L'A' && *p <= L'Z') *p = (wchar_t)(*p - L'A' + L'a');
            }
            char u[260];
            w_to_u8(name, u, sizeof u);
            sanitize_utf8(u);
            size_t l = strlen(u);
            if (l > 0u && used + l + 2u < cap) {
                memcpy(out + used, u, l);
                used += l;
                out[used++] = '\n';
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    if (used < cap) out[used] = '\0';
    return (int)used;
}

typedef struct {
    int x, y, w, h;
    int hit;
    DWORD self_pid;
} OverlapCtx;

static BOOL CALLBACK overlap_proc(HWND hwnd, LPARAM lp) {
    OverlapCtx *ctx = (OverlapCtx *)lp;
    if (!ctx || ctx->hit) return TRUE;
    DWORD pid = 0u;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0u || pid == ctx->self_pid) return TRUE;
    if (IsIconic(hwnd)) return TRUE;
    if (!window_looks_normal(hwnd, NULL, 0u)) return TRUE;
    RECT r;
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) {
        if (!GetWindowRect(hwnd, &r)) return TRUE;
    }
    float s = win_scale(hwnd);
    float lx = (float)r.left / s;
    float ly = (float)r.top / s;
    float lw = (float)(r.right - r.left) / s;
    float lh = (float)(r.bottom - r.top) / s;
    if (lx < (float)(ctx->x + ctx->w) && lx + lw > (float)ctx->x
        && ly < (float)(ctx->y + ctx->h) && ly + lh > (float)ctx->y) {
        ctx->hit = 1;
    }
    return TRUE;
}

int bd_window_overlaps(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return 0;
    OverlapCtx ctx;
    ctx.x = x; ctx.y = y; ctx.w = w; ctx.h = h; ctx.hit = 0;
    ctx.self_pid = GetCurrentProcessId();
    EnumWindows(overlap_proc, (LPARAM)&ctx);
    return ctx.hit;
}

int bd_focus(uint64_t win) {
    HWND h = (HWND)(uintptr_t)win;
    if (!h || !IsWindow(h)) return 0;
    if (IsIconic(h)) ShowWindow(h, SW_RESTORE);
    BringWindowToTop(h);
    SetForegroundWindow(h);
    return 1;
}

int bd_minimize(uint64_t win) {
    HWND h = (HWND)(uintptr_t)win;
    if (!h || !IsWindow(h)) return 0;
    ShowWindow(h, SW_MINIMIZE);
    return 1;
}

int bd_close(uint64_t win) {
    HWND h = (HWND)(uintptr_t)win;
    if (!h || !IsWindow(h)) return 0;
    return PostMessageW(h, WM_CLOSE, 0u, 0u) ? 1 : 0;
}

/* -------------------------------------------------------------------------- */
/* Minimal PNG writer (stored deflate) + HICON extraction                     */
/* -------------------------------------------------------------------------- */

typedef struct {
    unsigned char *data;
    size_t len;
    size_t cap;
} ByteBuf;

static int bb_reserve(ByteBuf *b, size_t extra) {
    if (!b) return 0;
    if (b->len + extra <= b->cap) return 1;
    size_t nc = b->cap ? b->cap * 2u : 1024u;
    while (nc < b->len + extra) nc *= 2u;
    unsigned char *nd = (unsigned char *)realloc(b->data, nc);
    if (!nd) return 0;
    b->data = nd;
    b->cap = nc;
    return 1;
}

static int bb_put(ByteBuf *b, const void *p, size_t n) {
    if (n == 0u) return 1;
    if (!bb_reserve(b, n)) return 0;
    if (p) memcpy(b->data + b->len, p, n);
    b->len += n;
    return 1;
}

static int bb_u8(ByteBuf *b, unsigned char v) { return bb_put(b, &v, 1u); }

static int bb_be32(ByteBuf *b, uint32_t v) {
    unsigned char t[4] = {
        (unsigned char)((v >> 24) & 0xFFu),
        (unsigned char)((v >> 16) & 0xFFu),
        (unsigned char)((v >> 8) & 0xFFu),
        (unsigned char)(v & 0xFFu),
    };
    return bb_put(b, t, 4u);
}

static int bb_le16(ByteBuf *b, uint16_t v) {
    unsigned char t[2] = { (unsigned char)(v & 0xFFu), (unsigned char)((v >> 8) & 0xFFu) };
    return bb_put(b, t, 2u);
}

static uint32_t crc32_bytes(uint32_t crc, const unsigned char *p, size_t n) {
    crc = ~crc;
    for (size_t i = 0u; i < n; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
        }
    }
    return ~crc;
}

static uint32_t adler32_bytes(const unsigned char *p, size_t n) {
    uint32_t a = 1u, b = 0u;
    for (size_t i = 0u; i < n; i++) {
        a = (a + p[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

static int png_chunk(ByteBuf *out, const char type[4], const unsigned char *data, size_t n) {
    if (!bb_be32(out, (uint32_t)n)) return 0;
    size_t start = out->len;
    if (!bb_put(out, type, 4u)) return 0;
    if (n && !bb_put(out, data, n)) return 0;
    uint32_t crc = crc32_bytes(0u, out->data + start, 4u + n);
    return bb_be32(out, crc);
}

static int write_png_rgba_w(const wchar_t *path, int w, int h, const unsigned char *rgba) {
    if (!path || w <= 0 || h <= 0 || !rgba) return 0;
    size_t stride = 1u + (size_t)w * 4u;
    size_t raw_len = stride * (size_t)h;
    unsigned char *raw = (unsigned char *)malloc(raw_len);
    if (!raw) return 0;
    for (int y = 0; y < h; y++) {
        unsigned char *row = raw + (size_t)y * stride;
        row[0] = 0u;
        memcpy(row + 1u, rgba + (size_t)y * (size_t)w * 4u, (size_t)w * 4u);
    }
    ByteBuf z = {0};
    int ok = bb_u8(&z, 0x78u) && bb_u8(&z, 0x01u);
    size_t off = 0u;
    while (ok && off < raw_len) {
        size_t n = raw_len - off;
        if (n > 65535u) n = 65535u;
        int last = (off + n >= raw_len);
        ok = bb_u8(&z, last ? 0x01u : 0x00u)
             && bb_le16(&z, (uint16_t)n)
             && bb_le16(&z, (uint16_t)(~n))
             && bb_put(&z, raw + off, n);
        off += n;
    }
    uint32_t ad = adler32_bytes(raw, raw_len);
    ok = ok && bb_be32(&z, ad);

    ByteBuf png = {0};
    static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    ok = ok && bb_put(&png, sig, 8u);
    unsigned char ihdr[13];
    ihdr[0] = (unsigned char)((w >> 24) & 0xFF);
    ihdr[1] = (unsigned char)((w >> 16) & 0xFF);
    ihdr[2] = (unsigned char)((w >> 8) & 0xFF);
    ihdr[3] = (unsigned char)(w & 0xFF);
    ihdr[4] = (unsigned char)((h >> 24) & 0xFF);
    ihdr[5] = (unsigned char)((h >> 16) & 0xFF);
    ihdr[6] = (unsigned char)((h >> 8) & 0xFF);
    ihdr[7] = (unsigned char)(h & 0xFF);
    ihdr[8] = 8u;  /* bit depth */
    ihdr[9] = 6u;  /* RGBA */
    ihdr[10] = 0u;
    ihdr[11] = 0u;
    ihdr[12] = 0u;
    ok = ok && png_chunk(&png, "IHDR", ihdr, 13u)
            && png_chunk(&png, "IDAT", z.data, z.len)
            && png_chunk(&png, "IEND", NULL, 0u);
    if (ok) {
        HANDLE f = CreateFileW(path, GENERIC_WRITE, 0u, NULL, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD written = 0u;
            ok = WriteFile(f, png.data, (DWORD)png.len, &written, NULL)
                 && written == (DWORD)png.len;
            CloseHandle(f);
        } else {
            ok = 0;
        }
    }
    free(raw);
    free(z.data);
    free(png.data);
    return ok;
}

static int save_hicon_png(HICON icon, const wchar_t *path) {
    if (!icon || !path) return 0;
    ICONINFO ii;
    if (!GetIconInfo(icon, &ii)) return 0;
    int ok = 0;
    if (ii.hbmColor) {
        BITMAP bm;
        if (GetObjectW(ii.hbmColor, sizeof bm, &bm)) {
            int w = bm.bmWidth, h = bm.bmHeight;
            if (w > 0 && h > 0) {
                BITMAPINFO bmi;
                memset(&bmi, 0, sizeof bmi);
                bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bmi.bmiHeader.biWidth = w;
                bmi.bmiHeader.biHeight = -h;
                bmi.bmiHeader.biPlanes = 1;
                bmi.bmiHeader.biBitCount = 32;
                bmi.bmiHeader.biCompression = BI_RGB;
                unsigned char *bgra = (unsigned char *)malloc((size_t)w * (size_t)h * 4u);
                if (bgra) {
                    HDC dc = GetDC(NULL);
                    int lines = dc ? GetDIBits(dc, ii.hbmColor, 0u, (UINT)h, bgra, &bmi, DIB_RGB_COLORS) : 0;
                    if (dc) ReleaseDC(NULL, dc);
                    if (lines > 0) {
                        unsigned char *rgba = (unsigned char *)malloc((size_t)w * (size_t)h * 4u);
                        if (rgba) {
                            int any_alpha = 0;
                            for (int i = 0; i < w * h; i++) {
                                if (bgra[i * 4 + 3] != 0u) any_alpha = 1;
                            }
                            for (int i = 0; i < w * h; i++) {
                                unsigned char b = bgra[i * 4 + 0];
                                unsigned char g = bgra[i * 4 + 1];
                                unsigned char r = bgra[i * 4 + 2];
                                unsigned char a = any_alpha ? bgra[i * 4 + 3] : 255u;
                                rgba[i * 4 + 0] = r;
                                rgba[i * 4 + 1] = g;
                                rgba[i * 4 + 2] = b;
                                rgba[i * 4 + 3] = a;
                            }
                            ok = write_png_rgba_w(path, w, h, rgba);
                            free(rgba);
                        }
                    }
                    free(bgra);
                }
            }
        }
    }
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    if (ii.hbmMask) DeleteObject(ii.hbmMask);
    return ok;
}

static int png_width_w(const wchar_t *path) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    unsigned char hdr[24];
    DWORD n = 0u;
    BOOL ok = ReadFile(f, hdr, (DWORD)sizeof hdr, &n, NULL);
    CloseHandle(f);
    if (!ok || n < 24u) return 0;
    static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    if (memcmp(hdr, sig, 8u) != 0) return 0;
    return (hdr[16] << 24) | (hdr[17] << 16) | (hdr[18] << 8) | hdr[19];
}

// Saves a high-resolution shell icon when available. The UI uploads 128x128 textures,
// so older 32x32 caches are regenerated rather than reused.
static int extract_icon_png_w(const wchar_t *source, const wchar_t *icon_dir,
                              const char *stem, char *out_utf8, size_t out_cap) {
    if (out_utf8 && out_cap > 0u) out_utf8[0] = '\0';
    if (!source || !source[0] || !icon_dir || !stem || !stem[0]) return 0;
    char stem_s[96];
    size_t sl = strlen(stem);
    if (sl >= sizeof stem_s) sl = sizeof stem_s - 1u;
    memcpy(stem_s, stem, sl);
    stem_s[sl] = '\0';
    sanitize_utf8(stem_s);
    for (char *p = stem_s; *p; p++) {
        if (*p == '/' || *p == '\\' || *p == ':') *p = '_';
    }
    wchar_t dir_w[1024];
    u8_to_w(stem_s, dir_w, 1024u);
    wchar_t png_path[1200];
    StringCchPrintfW(png_path, 1200u, L"%ls\\%ls.png", icon_dir, dir_w);
    if (png_width_w(png_path) < 128) {
        int saved = 0;
        SHFILEINFOW sfi;
        memset(&sfi, 0, sizeof sfi);
        if (SHGetFileInfoW(source, 0u, &sfi, sizeof sfi, SHGFI_SYSICONINDEX)) {
            IImageList *iml = NULL;
            if (SUCCEEDED(SHGetImageList(SHIL_JUMBO, &IID_IImageList, (void **)&iml)) && iml) {
                HICON jicon = NULL;
                if (SUCCEEDED(iml->lpVtbl->GetIcon(iml, sfi.iIcon, ILD_TRANSPARENT, &jicon)) && jicon) {
                    saved = save_hicon_png(jicon, png_path);
                    DestroyIcon(jicon);
                }
                iml->lpVtbl->Release(iml);
            }
        }
        if (!saved) {
            memset(&sfi, 0, sizeof sfi);
            DWORD_PTR r = SHGetFileInfoW(source, 0u, &sfi, sizeof sfi,
                                         SHGFI_ICON | SHGFI_LARGEICON);
            if (r && sfi.hIcon) {
                save_hicon_png(sfi.hIcon, png_path);
                DestroyIcon(sfi.hIcon);
            }
        }
    }
    if (GetFileAttributesW(png_path) == INVALID_FILE_ATTRIBUTES) return 0;
    if (out_utf8 && out_cap > 0u) w_to_u8(png_path, out_utf8, out_cap);
    return 1;
}

/* -------------------------------------------------------------------------- */
/* Start Menu app discovery                                                   */
/* -------------------------------------------------------------------------- */

static int g_com_ready = 0;

static void ensure_com(void) {
    if (!g_com_ready) {
        HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
        if (SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE) g_com_ready = 1;
    }
}

static void make_class_key(const wchar_t *exe, char *out, size_t cap) {
    const wchar_t *base = exe;
    for (const wchar_t *p = exe; *p; p++) {
        if (*p == L'\\' || *p == L'/') base = p + 1;
    }
    wchar_t stem[256];
    w_copy(stem, 256u, base);
    size_t n = wcslen(stem);
    if (n > 4u && _wcsicmp(stem + n - 4u, L".exe") == 0) stem[n - 4u] = L'\0';
    for (wchar_t *p = stem; *p; p++) {
        if (*p >= L'A' && *p <= L'Z') *p = (wchar_t)(*p - L'A' + L'a');
    }
    w_to_u8(stem, out, cap);
    sanitize_utf8(out);
}

static void make_stem(const wchar_t *exe, const wchar_t *fallback_name, char *out, size_t cap) {
    make_class_key(exe, out, cap);
    if (out[0] == '\0') {
        char nb[192];
        w_to_u8(fallback_name ? fallback_name : L"app", nb, sizeof nb);
        size_t j = 0u;
        for (size_t i = 0u; nb[i] && j + 1u < cap; i++) {
            unsigned char c = (unsigned char)nb[i];
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out[j++] = (char)c;
            else if (c >= 'A' && c <= 'Z') out[j++] = (char)(c - 'A' + 'a');
            else if (c == ' ' || c == '-' || c == '_') out[j++] = '_';
        }
        out[j] = '\0';
    }
    if (out[0] == '\0') StringCchCopyA(out, cap, "app");
}

static int find_app_by_exe(const WinApp *apps, int count, const wchar_t *exe) {
    for (int i = 0; i < count; i++) {
        if (_wcsicmp(apps[i].exe, exe) == 0) return i;
    }
    return -1;
}

static int find_app_by_stem(const WinApp *apps, int count, const char *stem) {
    for (int i = 0; i < count; i++) {
        char s[128];
        w_to_u8(apps[i].stem, s, sizeof s);
        if (strcmp(s, stem) == 0) return i;
    }
    return -1;
}

static int add_win_app(WinApp *apps, int *count, const wchar_t *exe, const wchar_t *args,
                       const wchar_t *name) {
    if (!apps || !count || *count >= BD_MAX_APPS || !exe || !exe[0]) return 0;
    if (find_app_by_exe(apps, *count, exe) >= 0) return 0;
    WinApp *a = &apps[*count];
    memset(a, 0, sizeof *a);
    w_copy(a->exe, 1024u, exe);
    w_copy(a->icon_exe, 1024u, exe);
    w_copy(a->args, 1024u, args ? args : L"");
    w_copy(a->name, 192u, name && name[0] ? name : L"Application");
    if (!a->name[0]) {
        const wchar_t *base = exe;
        for (const wchar_t *p = exe; *p; p++) if (*p == L'\\' || *p == L'/') base = p + 1;
        w_copy(a->name, 192u, base);
    }
    char stem[96];
    make_stem(exe, a->name, stem, sizeof stem);
    int suffix = 2;
    while (find_app_by_stem(apps, *count, stem) >= 0) {
        char tmp[96];
        snprintf(tmp, sizeof tmp, "%.70s_%d", stem, suffix++);
        StringCchCopyA(stem, sizeof stem, tmp);
    }
    wchar_t stem_w[96];
    u8_to_w(stem, stem_w, 96u);
    w_copy(a->stem, 96u, stem_w);
    char key[96];
    make_class_key(exe, key, sizeof key);
    StringCchCopyA(a->class_key, sizeof a->class_key, key);
    (*count)++;
    return 1;
}

static int resolve_lnk(const wchar_t *lnk_path, wchar_t *target, size_t tcap,
                       wchar_t *args, size_t acap) {
    if (!lnk_path || !target || tcap == 0u) return 0;
    target[0] = L'\0';
    if (args && acap > 0u) args[0] = L'\0';
    ensure_com();
    IShellLinkW *sl = NULL;
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IShellLinkW, (void **)&sl)) || !sl) {
        return 0;
    }
    int ok = 0;
    IPersistFile *pf = NULL;
    if (SUCCEEDED(sl->lpVtbl->QueryInterface(sl, &IID_IPersistFile, (void **)&pf)) && pf) {
        if (SUCCEEDED(pf->lpVtbl->Load(pf, lnk_path, STGM_READ))) {
            wchar_t raw[1024];
            raw[0] = L'\0';
            if (SUCCEEDED(sl->lpVtbl->GetPath(sl, raw, 1024, NULL, 0)) && raw[0]) {
                wchar_t expanded[1024];
                DWORD n = ExpandEnvironmentStringsW(raw, expanded, 1024u);
                if (n > 0u && n < 1024u) w_copy(target, tcap, expanded);
                else w_copy(target, tcap, raw);
                if (args && acap > 0u) {
                    wchar_t a[1024];
                    a[0] = L'\0';
                    if (SUCCEEDED(sl->lpVtbl->GetArguments(sl, a, 1024))) {
                        w_copy(args, acap, a);
                    }
                }
                ok = target[0] != L'\0';
            }
        }
    }
    if (pf) pf->lpVtbl->Release(pf);
    sl->lpVtbl->Release(sl);
    return ok;
}

static void scan_start_dir(const wchar_t *dir, WinApp *apps, int *count, int depth) {
    if (!dir || depth > 4 || *count >= BD_MAX_APPS) return;
    wchar_t pat[2048];
    StringCchPrintfW(pat, 2048u, L"%ls\\*", dir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        wchar_t full[2048];
        StringCchPrintfW(full, 2048u, L"%ls\\%ls", dir, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            scan_start_dir(full, apps, count, depth + 1);
            continue;
        }
        if (!w_ends_with_ci(fd.cFileName, L".lnk")) continue;
        if (*count >= BD_MAX_APPS) break;
        wchar_t target[1024], args[1024];
        if (!resolve_lnk(full, target, 1024u, args, 1024u)) continue;
        if (!w_ends_with_ci(target, L".exe")) continue;
        if (w_contains_ci(target, L"uninstall") || w_contains_ci(fd.cFileName, L"uninstall")
            || w_contains_ci(fd.cFileName, L"help") || w_contains_ci(fd.cFileName, L"website")
            || w_contains_ci(fd.cFileName, L"readme") || w_contains_ci(fd.cFileName, L"documentation")
            || w_contains_ci(fd.cFileName, L"release notes")) continue;
        wchar_t name[192];
        w_copy(name, 192u, fd.cFileName);
        size_t n = wcslen(name);
        if (n > 4u && _wcsicmp(name + n - 4u, L".lnk") == 0) name[n - 4u] = L'\0';
        add_win_app(apps, count, target, args, name);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void add_known_app(WinApp *apps, int *count, const wchar_t *path, const wchar_t *args,
                          const wchar_t *name) {
    if (path && path[0] && GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
        add_win_app(apps, count, path, args, name);
    }
}

static void ensure_icon_dir_w(wchar_t *icon_dir, size_t cap) {
    wchar_t cfg[1024];
    config_dir_w(cfg, 1024u);
    CreateDirectoryW(cfg, NULL);
    StringCchPrintfW(icon_dir, cap, L"%ls\\icons", cfg);
    CreateDirectoryW(icon_dir, NULL);
}

static void builtin_env_path(const wchar_t *env_name, const wchar_t *suffix,
                             wchar_t *out, size_t cap) {
    wchar_t base[1024];
    DWORD n = GetEnvironmentVariableW(env_name, base, 1024u);
    if (n > 0u && n < 1024u) StringCchPrintfW(out, cap, L"%ls%ls", base, suffix);
    else out[0] = L'\0';
}

static void discover_win_apps(WinApp *apps, int *count, const wchar_t *icon_dir) {
    *count = 0;
    wchar_t win_dir[1024];
    DWORD wn = GetEnvironmentVariableW(L"WINDIR", win_dir, 1024u);
    if (wn == 0u || wn >= 1024u) w_copy(win_dir, 1024u, L"C:\\Windows");

    wchar_t explorer[1200];
    StringCchPrintfW(explorer, 1200u, L"%ls\\explorer.exe", win_dir);
    add_known_app(apps, count, explorer, L"", L"File Explorer");

    wchar_t pfx86[1024], pfx[1024], local[1024];
    builtin_env_path(L"ProgramFiles(x86)", L"", pfx86, 1024u);
    builtin_env_path(L"ProgramFiles", L"", pfx, 1024u);
    builtin_env_path(L"LOCALAPPDATA", L"", local, 1024u);
    wchar_t br[8][1200];
    int bn = 0;
    if (pfx86[0]) { StringCchPrintfW(br[bn++], 1200u, L"%ls\\Microsoft\\Edge\\Application\\msedge.exe", pfx86); }
    if (pfx[0]) { StringCchPrintfW(br[bn++], 1200u, L"%ls\\Microsoft\\Edge\\Application\\msedge.exe", pfx); }
    if (pfx[0]) { StringCchPrintfW(br[bn++], 1200u, L"%ls\\Mozilla Firefox\\firefox.exe", pfx); }
    if (pfx86[0]) { StringCchPrintfW(br[bn++], 1200u, L"%ls\\Mozilla Firefox\\firefox.exe", pfx86); }
    if (pfx[0]) { StringCchPrintfW(br[bn++], 1200u, L"%ls\\Google\\Chrome\\Application\\chrome.exe", pfx); }
    if (pfx86[0]) { StringCchPrintfW(br[bn++], 1200u, L"%ls\\Google\\Chrome\\Application\\chrome.exe", pfx86); }
    if (local[0]) { StringCchPrintfW(br[bn++], 1200u, L"%ls\\Google\\Chrome\\Application\\chrome.exe", local); }
    for (int i = 0; i < bn; i++) {
        const wchar_t *nm = w_contains_ci(br[i], L"msedge") ? L"Microsoft Edge"
                          : w_contains_ci(br[i], L"firefox") ? L"Firefox"
                          : w_contains_ci(br[i], L"chrome") ? L"Google Chrome" : L"Browser";
        add_known_app(apps, count, br[i], L"", nm);
    }

    wchar_t wt[1200];
    if (local[0]) StringCchPrintfW(wt, 1200u, L"%ls\\Microsoft\\WindowsApps\\wt.exe", local);
    else wt[0] = L'\0';
    if (wt[0] && GetFileAttributesW(wt) != INVALID_FILE_ATTRIBUTES) {
        int before = *count;
        if (add_win_app(apps, count, wt, L"", L"Windows Terminal")) {
            WinApp *a = &apps[before];
            wchar_t real_exe[1400];
            if (resolve_package_exe_w(L"Microsoft.WindowsTerminal_", L"WindowsTerminal.exe",
                                      real_exe, 1400u)) {
                w_copy(a->icon_exe, 1024u, real_exe);
                make_class_key(real_exe, a->class_key, sizeof a->class_key);
            } else {
                StringCchCopyA(a->class_key, sizeof a->class_key, "windowsterminal");
            }
        }
    } else {
        wchar_t cmd[1200];
        StringCchPrintfW(cmd, 1200u, L"%ls\\System32\\cmd.exe", win_dir);
        add_known_app(apps, count, cmd, L"", L"Command Prompt");
    }

    wchar_t notepad[1200];
    StringCchPrintfW(notepad, 1200u, L"%ls\\System32\\notepad.exe", win_dir);
    add_known_app(apps, count, notepad, L"", L"Notepad");
    {
        wchar_t notepad_pkg[1400];
        if (resolve_package_exe_w(L"Microsoft.WindowsNotepad_", L"Notepad\\Notepad.exe",
                                  notepad_pkg, 1400u)) {
            int ni = find_app_by_exe(apps, *count, notepad);
            if (ni >= 0) w_copy(apps[ni].icon_exe, 1024u, notepad_pkg);
        }
    }

    wchar_t ud[1024], cd[1024];
    DWORD un = GetEnvironmentVariableW(L"APPDATA", ud, 1024u);
    DWORD cn = GetEnvironmentVariableW(L"PROGRAMDATA", cd, 1024u);
    if (un > 0u && un < 1024u) {
        wchar_t p[2048];
        StringCchPrintfW(p, 2048u, L"%ls\\Microsoft\\Windows\\Start Menu\\Programs", ud);
        scan_start_dir(p, apps, count, 0);
    }
    if (cn > 0u && cn < 1024u) {
        wchar_t p[2048];
        StringCchPrintfW(p, 2048u, L"%ls\\Microsoft\\Windows\\Start Menu\\Programs", cd);
        scan_start_dir(p, apps, count, 0);
    }
    (void)icon_dir;
}

static int bb_append_utf8(ByteBuf *b, const char *s) {
    return bb_put(b, s, strlen(s));
}

int bd_win_apps(unsigned char *out, size_t cap) {
    if (!out || cap < 256u) return 0;
    wchar_t icon_dir[1024];
    ensure_icon_dir_w(icon_dir, 1024u);
    WinApp *apps = (WinApp *)calloc(BD_MAX_APPS, sizeof(WinApp));
    if (!apps) return 0;
    int count = 0;
    discover_win_apps(apps, &count, icon_dir);

    ByteBuf bb = {0};
    for (int i = 0; i < count && bb.len + 1600u < cap; i++) {
        char stem[96], name[192], cls[96], exe[3072], args[3072], icon[1024];
        w_to_u8(apps[i].stem, stem, sizeof stem);
        w_to_u8(apps[i].name, name, sizeof name);
        StringCchCopyA(cls, sizeof cls, apps[i].class_key);
        w_to_u8(apps[i].exe, exe, sizeof exe);
        w_to_u8(apps[i].args, args, sizeof args);
        sanitize_utf8(stem);
        sanitize_utf8(name);
        sanitize_utf8(cls);
        sanitize_utf8(exe);
        sanitize_utf8(args);
        if (args[0] == '\0') StringCchCopyA(args, sizeof args, "-");
        const wchar_t *icon_source = apps[i].icon_exe[0] ? apps[i].icon_exe : apps[i].exe;
        extract_icon_png_w(icon_source, icon_dir, stem, icon, sizeof icon);
        sanitize_utf8(icon);
        if (icon[0] == '\0') StringCchCopyA(icon, sizeof icon, "-");
        bb_append_utf8(&bb, stem);
        bb_u8(&bb, '\t');
        bb_append_utf8(&bb, name);
        bb_u8(&bb, '\t');
        bb_append_utf8(&bb, cls);
        bb_u8(&bb, '\t');
        bb_append_utf8(&bb, exe);
        bb_u8(&bb, '\t');
        bb_append_utf8(&bb, args);
        bb_u8(&bb, '\t');
        bb_append_utf8(&bb, icon);
        bb_u8(&bb, '\n');
    }
    size_t n = bb.len;
    if (n > cap) n = cap - 1u;
    memcpy(out, bb.data ? bb.data : (const unsigned char *)"", n);
    out[n] = '\0';
    free(bb.data);
    free(apps);
    return (int)n;
}

/* -------------------------------------------------------------------------- */
/* Launch from <config>/launch.txt                                            */
/* -------------------------------------------------------------------------- */

int bd_win_launch_file(void) {
    wchar_t cfg[1024], path[1200];
    config_dir_w(cfg, 1024u);
    StringCchPrintfW(path, 1200u, L"%ls\\launch.txt", cfg);
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    char buf[8192];
    DWORD n = 0u;
    BOOL ok = ReadFile(f, buf, (DWORD)(sizeof buf - 1u), &n, NULL);
    CloseHandle(f);
    if (!ok || n == 0u) return 0;
    buf[n] = '\0';
    char *nl1 = strchr(buf, '\n');
    if (!nl1) return 0;
    *nl1 = '\0';
    char *exe_u8 = buf;
    char *args_u8 = nl1 + 1;
    char *nl2 = strchr(args_u8, '\n');
    if (nl2) *nl2 = '\0';
    if (!exe_u8[0]) return 0;
    wchar_t exe_w[2048], args_w[2048];
    u8_to_w(exe_u8, exe_w, 2048u);
    u8_to_w(args_u8, args_w, 2048u);
    HINSTANCE r = ShellExecuteW(NULL, L"open", exe_w, args_w[0] ? args_w : NULL, NULL, SW_SHOWNORMAL);
    return ((INT_PTR)r > 32) ? 1 : 0;
}

/* -------------------------------------------------------------------------- */
/* Hover window preview                                                       */
/* -------------------------------------------------------------------------- */

int bd_place_preview(int x, int y, int w, int h, int r) {
    HWND hw = FindWindowW(L"BloodUiWindowClass", BD_PREVIEW_TITLE);
    if (!hw) hw = FindWindowW(NULL, BD_PREVIEW_TITLE);
    if (!hw) return 0;
    float s = win_scale(hw);
    int px = (int)lroundf((float)x * s);
    int py = (int)lroundf((float)y * s);
    BOOL ok = SetWindowPos(hw, HWND_TOPMOST, px, py, 0, 0,
                           SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    if (w > 0 && h > 0) (void)bd_shape((uint64_t)(uintptr_t)hw, w, h, r);
    return ok ? 1 : 0;
}

int bd_preview_title(uint64_t win, char *out, size_t cap) {
    if (!out || cap == 0u) return 0;
    out[0] = '\0';
    HWND h = (HWND)(uintptr_t)win;
    if (!h || !IsWindow(h)) return 0;
    wchar_t wbuf[512];
    int wn = GetWindowTextW(h, wbuf, 512);
    if (wn <= 0) return 0;
    char u8[2048];
    w_to_u8(wbuf, u8, sizeof u8);
    sanitize_utf8(u8);
    char *s = u8;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    size_t len = strlen(s);
    while (len > 0u && (s[len - 1u] == ' ' || s[len - 1u] == '\t' || s[len - 1u] == '\r' || s[len - 1u] == '\n')) len--;
    if (len >= cap) len = cap - 1u;
    memcpy(out, s, len);
    out[len] = '\0';
    return (int)len;
}

int bd_preview_capture(uint64_t win, unsigned char *out, size_t cap, uint64_t w64, uint64_t h64) {
    if (!out || win == 0u || w64 == 0u || h64 == 0u || w64 > 1024u || h64 > 1024u) return 0;
    int tw = (int)w64;
    int th = (int)h64;
    size_t need = (size_t)tw * (size_t)th * 4u;
    if (cap < need) return 0;
    HWND h = (HWND)(uintptr_t)win;
    if (!h || !IsWindow(h) || !IsWindowVisible(h) || IsIconic(h) || window_is_cloaked(h)) return 0;
    RECT wr;
    if (!GetWindowRect(h, &wr)) return 0;
    int ww = wr.right - wr.left;
    int wh = wr.bottom - wr.top;
    if (ww <= 0 || wh <= 0) return 0;
    for (size_t i = 0u; i < (size_t)tw * (size_t)th; i++) {
        out[i * 4u] = 10u;
        out[i * 4u + 1u] = 12u;
        out[i * 4u + 2u] = 18u;
        out[i * 4u + 3u] = 255u;
    }
    BITMAPINFO bi;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = tw;
    bi.bmiHeader.biHeight = -th;
    bi.bmiHeader.biPlanes = 1u;
    bi.bmiHeader.biBitCount = 32u;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC screen = GetDC(NULL);
    if (!screen) return 0;
    HDC tdc = CreateCompatibleDC(screen);
    void *bits = NULL;
    HBITMAP tbmp = tdc ? CreateDIBSection(tdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0u) : NULL;
    if (!tdc || !tbmp || !bits) {
        if (tbmp) DeleteObject(tbmp);
        if (tdc) DeleteDC(tdc);
        ReleaseDC(NULL, screen);
        return 0;
    }
    HGDIOBJ oldt = SelectObject(tdc, tbmp);
    RECT dest = {0, 0, tw, th};
    HBRUSH bgbr = CreateSolidBrush(RGB(10, 11, 18));
    if (bgbr) { FillRect(tdc, &dest, bgbr); DeleteObject(bgbr); }
    double sxf = (double)tw / (double)ww;
    double syf = (double)th / (double)wh;
    double fits = sxf < syf ? sxf : syf;
    int fw = (int)lround((double)ww * fits);
    int fh = (int)lround((double)wh * fits);
    if (fw < 1) fw = 1;
    if (fh < 1) fh = 1;
    if (fw > tw) fw = tw;
    if (fh > th) fh = th;
    int ox = (tw - fw) / 2;
    int oy = (th - fh) / 2;
    int got = 0;
    HDC sdc = CreateCompatibleDC(screen);
    HBITMAP sbmp = sdc ? CreateCompatibleBitmap(screen, ww, wh) : NULL;
    if (sdc && sbmp) {
        HGDIOBJ olds = SelectObject(sdc, sbmp);
        RECT sr = {0, 0, ww, wh};
        HBRUSH sbg = CreateSolidBrush(RGB(10, 11, 18));
        if (sbg) { FillRect(sdc, &sr, sbg); DeleteObject(sbg); }
        BOOL pw = PrintWindow(h, sdc, PW_RENDERFULLCONTENT);
        if (!pw) pw = PrintWindow(h, sdc, 0u);
        if (pw) {
            SetStretchBltMode(tdc, HALFTONE);
            SetBrushOrgEx(tdc, 0, 0, NULL);
            if (StretchBlt(tdc, ox, oy, fw, fh, sdc, 0, 0, ww, wh, SRCCOPY)) got = 1;
        }
        SelectObject(sdc, olds);
        DeleteObject(sbmp);
    }
    if (sdc) DeleteDC(sdc);
    if (!got) {
        HDC wdc = GetWindowDC(h);
        if (wdc) {
            SetStretchBltMode(tdc, HALFTONE);
            SetBrushOrgEx(tdc, 0, 0, NULL);
            if (StretchBlt(tdc, ox, oy, fw, fh, wdc, 0, 0, ww, wh, SRCCOPY)) got = 1;
            ReleaseDC(h, wdc);
        }
    }
    if (got) {
        const unsigned char *p = (const unsigned char *)bits;
        for (size_t i = 0u; i < (size_t)tw * (size_t)th; i++) {
            size_t di = i * 4u;
            out[di] = p[di + 2u];
            out[di + 1u] = p[di + 1u];
            out[di + 2u] = p[di];
            out[di + 3u] = 255u;
        }
    }
    SelectObject(tdc, oldt);
    DeleteObject(tbmp);
    DeleteDC(tdc);
    ReleaseDC(NULL, screen);
    return got ? 1 : 0;
}

/* Updater workers are implemented in phase 2 for native Windows packaging. */
int bd_update_check_start(void) { return 0; }
int bd_update_install_start(void) { return 0; }
