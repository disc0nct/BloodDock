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
#include <shlwapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <objbase.h>
#include <propkey.h>
#include <propsys.h>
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

static void uwp_title_key(const wchar_t *text, char *out, size_t cap);
static void preview_cache_remove(HWND h);
static void preview_seed_before_minimize(HWND h);

typedef struct {
    wchar_t stem[96];
    wchar_t name[192];
    wchar_t exe[1024];
    wchar_t icon_exe[1024];
    wchar_t icon_source[2048];
    wchar_t args[1024];
    char class_key[96];
    char aliases[384];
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

static void ensure_com(void);

static float win_scale(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return 1.0f;
    UINT dpi = GetDpiForWindow(hwnd);
    if (dpi < 48u) dpi = 96u;
    return (float)dpi / 96.0f;
}

static float dock_monitor_scale(void) {
    static HWND dock = NULL;
    if (!dock || !IsWindow(dock)) {
        dock = FindWindowW(L"BloodUiWindowClass", BD_TITLE);
        if (!dock) dock = FindWindowW(NULL, BD_TITLE);
    }
    return win_scale(dock);
}

/* -------------------------------------------------------------------------- */
/* Platform / basic dock window                                               */
/* -------------------------------------------------------------------------- */

int bd_platform(void) { return 2; }
int bd_force_x11(void) { return 1; }

int bd_win_message_box(const unsigned char *title, size_t title_len,
                       const unsigned char *msg, size_t msg_len) {
    char t[256], m[2048];
    size_t tl = title ? title_len : 0u;
    size_t ml = msg ? msg_len : 0u;
    if (tl > sizeof t - 1u) tl = sizeof t - 1u;
    if (ml > sizeof m - 1u) ml = sizeof m - 1u;
    if (tl > 0u) memcpy(t, title, tl);
    t[tl] = '\0';
    if (ml > 0u) memcpy(m, msg, ml);
    m[ml] = '\0';
    wchar_t wtitle[256], wmsg[2048];
    u8_to_w(t[0] ? t : "BloodDock", wtitle, 256u);
    u8_to_w(m, wmsg, 2048u);
    int r = MessageBoxW(NULL, wmsg, wtitle, MB_OK | MB_ICONERROR | MB_SETFOREGROUND | MB_TOPMOST);
    return r ? 1 : 0;
}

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
    float s = dock_monitor_scale();
    int px = (int)lroundf((float)x * s);
    int py = (int)lroundf((float)y * s);
    BOOL ok = SetWindowPos(h, HWND_TOPMOST, px, py, 0, 0,
                           SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return ok ? 1 : 0;
}

int bd_shape(uint64_t win, int w, int h, int r) {
    HWND hw = (HWND)(uintptr_t)win;
    if (!hw || !IsWindow(hw) || w <= 0 || h <= 0) return 0;
    float s = win_scale(hw);
    if (GetPropW(hw, L"BloodUiDComp") != NULL) {
        // The DirectComposition swapchain already carries premultiplied alpha, so clipping the
        // window with a 1-bit GDI region would make the antialiased rounded edge jagged.
        int rad_px = r > 0 ? (int)lroundf((float)r * s) : 0;
        if (rad_px < 0) rad_px = 0;
        SetPropW(hw, L"BloodUiRoundRadius", (HANDLE)(uintptr_t)rad_px);
        SetWindowRgn(hw, NULL, TRUE);
        return 1;
    }
    SetPropW(hw, L"BloodUiRoundRadius", NULL);
    if (r <= 0) {
        SetWindowRgn(hw, NULL, TRUE);
        return 1;
    }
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

static int g_workspace_only = 0;
static int g_vdm_tried = 0;
static IVirtualDesktopManager *g_vdm = NULL;

static void ensure_vdm(void) {
    if (g_vdm_tried) return;
    g_vdm_tried = 1;
    ensure_com();
    if (FAILED(CoCreateInstance(&CLSID_VirtualDesktopManager, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IVirtualDesktopManager, (void **)&g_vdm))) g_vdm = NULL;
}

static int window_on_current_desktop(HWND hwnd) {
    if (!g_workspace_only) return 1;
    ensure_vdm();
    if (!g_vdm) return 1;
    BOOL on = TRUE;
    if (SUCCEEDED(g_vdm->lpVtbl->IsWindowOnCurrentVirtualDesktop(g_vdm, hwnd, &on))) return on ? 1 : 0;
    return 1;
}

int bd_set_workspace_only(int on) {
    g_workspace_only = on ? 1 : 0;
    return g_workspace_only;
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

int bd_pointer_over_rect(uint64_t win, int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return 0;
    HWND hw = (HWND)(uintptr_t)win;
    POINT p;
    if (!GetCursorPos(&p)) return 0;
    float s = (hw && IsWindow(hw)) ? win_scale(hw) : 1.0f;
    float lx = (float)p.x / s;
    float ly = (float)p.y / s;
    return (lx >= (float)x && lx < (float)(x + w) && ly >= (float)y && ly < (float)(y + h)) ? 1 : 0;
}

int bd_pointer_down(void) {
    return ((GetAsyncKeyState(VK_LBUTTON) & 0x8000)
            || (GetAsyncKeyState(VK_RBUTTON) & 0x8000)
            || (GetAsyncKeyState(VK_MBUTTON) & 0x8000)) ? 1 : 0;
}

/* -------------------------------------------------------------------------- */
/* Window snapshots / overlap / actions                                       */
/* -------------------------------------------------------------------------- */

static const wchar_t *const g_shell_classes[] = {
    L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd",
    L"ApplicationManager_DesktopShellWindow",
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
        uwp_title_key(stem, out, cap);
        if (out[0] == '\0') {
            w_to_u8(stem, out, cap);
            sanitize_utf8(out);
        }
        ok = out[0] != '\0';
    }
    CloseHandle(proc);
    return ok;
}

static int process_is_shell_host(DWORD pid) {
    char key[128];
    if (!process_exe_key(pid, key, sizeof key, NULL, 0u)) return 0;
    return strcmp(key, "startmenuexperiencehost") == 0
        || strcmp(key, "searchexperiencehost") == 0
        || strcmp(key, "searchhost") == 0
        || strcmp(key, "shellexperiencehost") == 0
        || strcmp(key, "textinputhost") == 0
        || strcmp(key, "lockapp") == 0
        || strcmp(key, "cortana") == 0;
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
    if (!window_on_current_desktop(hwnd)) return 0;
    if (GetWindowTextLengthW(hwnd) == 0u) return 0;
    DWORD win_pid = 0u;
    GetWindowThreadProcessId(hwnd, &win_pid);
    if (win_pid != 0u && process_is_shell_host(win_pid)) return 0;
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

#define BD_MAX_ATTENTION 64
static HWND g_shell_hook = NULL;
static UINT g_shell_hook_msg = 0;
static HWND g_attention[BD_MAX_ATTENTION];
static int g_attention_count = 0;

static int attention_has(HWND h) {
    for (int i = 0; i < g_attention_count; i++) {
        if (g_attention[i] == h) return 1;
    }
    return 0;
}

static void attention_remove(HWND h) {
    for (int i = 0; i < g_attention_count; i++) {
        if (g_attention[i] == h) {
            g_attention[i] = g_attention[--g_attention_count];
            return;
        }
    }
}

static void attention_add(HWND h) {
    if (!h || attention_has(h)) return;
    if (g_attention_count < BD_MAX_ATTENTION) {
        g_attention[g_attention_count++] = h;
    }
}

// Process-exe keys are stable for a top-level window's lifetime; cache them so the 1 s
// running-app poll does not reopen every process on the desktop each time.
#define BD_MAX_WIN_KEYS 128
typedef struct {
    HWND hwnd;
    DWORD pid;
    char key[128];
} WinKeyEntry;
static WinKeyEntry g_win_keys[BD_MAX_WIN_KEYS];
static int g_win_next = 0;

static const char *winkey_get(HWND h, DWORD pid) {
    if (!h) return NULL;
    for (int i = 0; i < BD_MAX_WIN_KEYS; i++) {
        if (g_win_keys[i].hwnd == h && g_win_keys[i].pid == pid && g_win_keys[i].key[0]) {
            return g_win_keys[i].key;
        }
    }
    return NULL;
}

static void winkey_put(HWND h, DWORD pid, const char *key) {
    if (!h || !key || !key[0]) return;
    int slot = -1;
    for (int i = 0; i < BD_MAX_WIN_KEYS; i++) {
        if (g_win_keys[i].hwnd == h) { slot = i; break; }
        if (slot < 0 && !g_win_keys[i].hwnd) slot = i;
    }
    if (slot < 0) {
        slot = g_win_next % BD_MAX_WIN_KEYS;
        g_win_next++;
    }
    g_win_keys[slot].hwnd = h;
    g_win_keys[slot].pid = pid;
    snprintf(g_win_keys[slot].key, sizeof g_win_keys[slot].key, "%s", key);
}

static void winkey_remove(HWND h) {
    if (!h) return;
    for (int i = 0; i < BD_MAX_WIN_KEYS; i++) {
        if (g_win_keys[i].hwnd == h) {
            g_win_keys[i].hwnd = NULL;
            g_win_keys[i].pid = 0u;
            g_win_keys[i].key[0] = '\0';
            return;
        }
    }
}

static LRESULT CALLBACK shell_hook_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_shell_hook_msg != 0u && msg == g_shell_hook_msg) {
        HWND target = (HWND)lp;
        if (wp == HSHELL_FLASH) {
            attention_add(target);
        } else if (wp == HSHELL_WINDOWACTIVATED
                   || wp == (HSHELL_WINDOWACTIVATED | HSHELL_HIGHBIT)
                   || wp == HSHELL_WINDOWDESTROYED) {
            attention_remove(target);
            if (wp == HSHELL_WINDOWDESTROYED) {
                winkey_remove(target);
                preview_cache_remove(target);
            }
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void ensure_shell_hook(void) {
    if (g_shell_hook) return;
    if (g_shell_hook_msg == 0u) {
        g_shell_hook_msg = RegisterWindowMessageW(L"SHELLHOOK");
        if (g_shell_hook_msg == 0u) return;
    }
    WNDCLASSW wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = shell_hook_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"BloodDockShellHookWindow";
    RegisterClassW(&wc);
    g_shell_hook = CreateWindowExW(0u, L"BloodDockShellHookWindow", L"BloodDockShellHook",
                                   0u, 0, 0, 0, 0, NULL, NULL, wc.hInstance, NULL);
    if (!g_shell_hook) return;
    typedef BOOL (WINAPI *RegisterShellHookWindowFn)(HWND);
    RegisterShellHookWindowFn reg = (RegisterShellHookWindowFn)(void *)GetProcAddress(
        GetModuleHandleW(L"user32.dll"), "RegisterShellHookWindow");
    if (reg) (void)reg(g_shell_hook);
}

static BOOL CALLBACK query_proc(HWND hwnd, LPARAM lp) {
    QueryCtx *ctx = (QueryCtx *)lp;
    if (!ctx || !ctx->out) return TRUE;
    DWORD pid = 0u;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0u || pid == ctx->self_pid) return TRUE;
    if (!window_looks_normal(hwnd, NULL, 0u)) return TRUE;
    char key[128];
    wchar_t wcls[128];
    wcls[0] = L'\0';
    GetClassNameW(hwnd, wcls, 128);
    int key_ok = 0;
    if (_wcsicmp(wcls, L"ApplicationFrameWindow") == 0
        || _wcsicmp(wcls, L"Windows.UI.Core.CoreWindow") == 0) {
        wchar_t title[256];
        title[0] = L'\0';
        GetWindowTextW(hwnd, title, 256);
        uwp_title_key(title, key, sizeof key);
        key_ok = key[0] != '\0';
    }
    if (!key_ok) {
        const char *cached = winkey_get(hwnd, pid);
        if (cached) {
            snprintf(key, sizeof key, "%s", cached);
            key_ok = key[0] != '\0';
        } else if (process_exe_key(pid, key, sizeof key, NULL, 0u)) {
            winkey_put(hwnd, pid, key);
            key_ok = 1;
        }
    }
    if (!key_ok) return TRUE;
    if (strcmp(key, "blooddock") == 0) return TRUE;
    if (ctx->used + 160u >= ctx->cap) return FALSE;
    int urgent = attention_has(hwnd) ? 1 : 0;
    int wrote = snprintf(ctx->out + ctx->used, ctx->cap - ctx->used,
                         "W %llx %s %d\n",
                         (unsigned long long)(uintptr_t)hwnd, key, urgent);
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
    ensure_shell_hook();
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
    float scale;
} OverlapCtx;

// Window movement/resize/show/hide events invalidate the overlap cache immediately; the
// cached value also expires after 1 s as a fallback for events WinEvent does not deliver.
#ifndef EVENT_OBJECT_CLOAKED
#define EVENT_OBJECT_CLOAKED 0x8017
#endif
#ifndef EVENT_OBJECT_UNCLOAKED
#define EVENT_OBJECT_UNCLOAKED 0x8018
#endif
#ifndef EVENT_SYSTEM_DESKTOPSWITCH
#define EVENT_SYSTEM_DESKTOPSWITCH 0x0020
#endif

#define BD_OVERLAP_HOOKS 11
static LONG g_overlap_dirty = 1;
static int g_overlap_hook_tried = 0;
static int g_overlap_hooks_installed = 0;
static int g_overlap_cache_valid = 0;
static int g_oc_x = 0, g_oc_y = 0, g_oc_w = 0, g_oc_h = 0;
static int g_oc_hit = 0, g_oc_ws = 0;
static float g_oc_scale = 0.0f;
static ULONGLONG g_oc_tick = 0u;

static void overlap_mark_dirty(void) {
    InterlockedExchange(&g_overlap_dirty, 1);
}

static void CALLBACK overlap_event_proc(HWINEVENTHOOK hook, DWORD event, HWND hwnd,
                                         LONG id_object, LONG id_child,
                                         DWORD event_thread, DWORD event_time) {
    (void)hook; (void)hwnd; (void)event_thread; (void)event_time;
    if (event == EVENT_OBJECT_LOCATIONCHANGE
        || event == EVENT_OBJECT_CREATE || event == EVENT_OBJECT_DESTROY
        || event == EVENT_OBJECT_SHOW || event == EVENT_OBJECT_HIDE
        || event == EVENT_OBJECT_CLOAKED || event == EVENT_OBJECT_UNCLOAKED) {
        if (id_object == OBJID_WINDOW && id_child == 0) overlap_mark_dirty();
        return;
    }
    overlap_mark_dirty();
}

static void ensure_overlap_hook(void) {
    if (g_overlap_hook_tried) return;
    g_overlap_hook_tried = 1;
    DWORD flags = WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS;
    DWORD events[BD_OVERLAP_HOOKS] = {
        EVENT_SYSTEM_FOREGROUND,
        EVENT_SYSTEM_DESKTOPSWITCH,
        EVENT_SYSTEM_MINIMIZESTART,
        EVENT_SYSTEM_MINIMIZEEND,
        EVENT_OBJECT_CREATE,
        EVENT_OBJECT_DESTROY,
        EVENT_OBJECT_SHOW,
        EVENT_OBJECT_HIDE,
        EVENT_OBJECT_LOCATIONCHANGE,
        EVENT_OBJECT_CLOAKED,
        EVENT_OBJECT_UNCLOAKED,
    };
    for (int i = 0; i < BD_OVERLAP_HOOKS; i++) {
        HWINEVENTHOOK h = SetWinEventHook(events[i], events[i], NULL, overlap_event_proc,
                                          0u, 0u, flags);
        if (h) g_overlap_hooks_installed++;
    }
}

static BOOL CALLBACK overlap_proc(HWND hwnd, LPARAM lp) {
    OverlapCtx *ctx = (OverlapCtx *)lp;
    if (!ctx || ctx->hit) return TRUE;
    RECT wr;
    if (!GetWindowRect(hwnd, &wr)) return TRUE;
    float s = ctx->scale > 0.0f ? ctx->scale : 1.0f;
    // Reject non-intersecting windows from the outer rect before the expensive shell/DWM checks.
    float qx = (float)wr.left / s;
    float qy = (float)wr.top / s;
    float qw = (float)(wr.right - wr.left) / s;
    float qh = (float)(wr.bottom - wr.top) / s;
    if (!(qx < (float)(ctx->x + ctx->w) && qx + qw > (float)ctx->x
          && qy < (float)(ctx->y + ctx->h) && qy + qh > (float)ctx->y)) {
        return TRUE;
    }
    DWORD pid = 0u;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0u || pid == ctx->self_pid) return TRUE;
    if (IsIconic(hwnd)) return TRUE;
    if (!window_looks_normal(hwnd, NULL, 0u)) return TRUE;
    RECT r = wr;
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) {
        r = wr;
    }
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
    ensure_overlap_hook();
    float scale = dock_monitor_scale();
    ULONGLONG now = GetTickCount64();
    if (g_overlap_hooks_installed > 0 && g_overlap_cache_valid
        && g_oc_x == x && g_oc_y == y && g_oc_w == w && g_oc_h == h
        && g_oc_ws == g_workspace_only && g_oc_scale == scale
        && InterlockedCompareExchange(&g_overlap_dirty, 0, 0) == 0
        && now - g_oc_tick < 1000u) {
        return g_oc_hit;
    }
    InterlockedExchange(&g_overlap_dirty, 0);
    OverlapCtx ctx;
    ctx.x = x; ctx.y = y; ctx.w = w; ctx.h = h; ctx.hit = 0;
    ctx.self_pid = GetCurrentProcessId();
    ctx.scale = scale;
    EnumWindows(overlap_proc, (LPARAM)&ctx);
    if (g_overlap_hooks_installed > 0) {
        g_oc_x = x; g_oc_y = y; g_oc_w = w; g_oc_h = h;
        g_oc_ws = g_workspace_only;
        g_oc_scale = scale;
        g_oc_hit = ctx.hit;
        g_oc_tick = GetTickCount64();
        g_overlap_cache_valid = 1;
    }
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
    if (IsWindowVisible(h) && !IsIconic(h) && !window_is_cloaked(h)) preview_seed_before_minimize(h);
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

static int save_hbitmap_png(HBITMAP hbm, const wchar_t *path) {
    if (!hbm || !path) return 0;
    int ok = 0;
    BITMAP bm;
    if (GetObjectW(hbm, sizeof bm, &bm)) {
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
                int lines = dc ? GetDIBits(dc, hbm, 0u, (UINT)h, bgra, &bmi, DIB_RGB_COLORS) : 0;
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
    return ok;
}

static int save_hicon_png(HICON icon, const wchar_t *path) {
    if (!icon || !path) return 0;
    ICONINFO ii;
    if (!GetIconInfo(icon, &ii)) return 0;
    int ok = ii.hbmColor ? save_hbitmap_png(ii.hbmColor, path) : 0;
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
    StringCchPrintfW(png_path, 1200u, L"%ls\\icon-%ls.png", icon_dir, dir_w);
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

static int extract_pidl_icon_png_w(PIDLIST_ABSOLUTE root_pidl, PCUITEMID_CHILD pidl,
                                   const wchar_t *icon_dir, const char *stem,
                                   char *out_utf8, size_t out_cap) {
    if (out_utf8 && out_cap > 0u) out_utf8[0] = '\0';
    if (!pidl || !icon_dir || !stem || !stem[0]) return 0;
    char stem_s[96];
    size_t sl = strlen(stem);
    if (sl >= sizeof stem_s) sl = sizeof stem_s - 1u;
    memcpy(stem_s, stem, sl);
    stem_s[sl] = '\0';
    sanitize_utf8(stem_s);
    for (char *p = stem_s; *p; p++) {
        if (*p == '/' || *p == '\\' || *p == ':') *p = '_';
    }
    wchar_t stem_w[96];
    u8_to_w(stem_s, stem_w, 96u);
    wchar_t png_path[1200];
    StringCchPrintfW(png_path, 1200u, L"%ls\\icon-%ls.png", icon_dir, stem_w);
    if (png_width_w(png_path) < 128) {
        int saved = 0;
        // SHGetFileInfo requires an absolute PIDL; child PIDLs enumerate relative to AppsFolder.
        PIDLIST_ABSOLUTE abs_pidl = root_pidl ? ILCombine(root_pidl, pidl) : NULL;
        LPCWSTR pidl_key = (LPCWSTR)(abs_pidl ? abs_pidl : pidl);
        SHFILEINFOW sfi;
        memset(&sfi, 0, sizeof sfi);
        if (SHGetFileInfoW(pidl_key, 0u, &sfi, sizeof sfi, SHGFI_PIDL | SHGFI_SYSICONINDEX)) {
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
            DWORD_PTR r = SHGetFileInfoW(pidl_key, 0u, &sfi, sizeof sfi,
                                         SHGFI_PIDL | SHGFI_ICON | SHGFI_LARGEICON);
            if (r && sfi.hIcon) {
                save_hicon_png(sfi.hIcon, png_path);
                DestroyIcon(sfi.hIcon);
            }
        }
        if (abs_pidl) CoTaskMemFree(abs_pidl);
    }
    if (GetFileAttributesW(png_path) == INVALID_FILE_ATTRIBUTES) return 0;
    if (out_utf8 && out_cap > 0u) w_to_u8(png_path, out_utf8, out_cap);
    return 1;
}

static int extract_aumid_icon_png_w(const wchar_t *aumid, const wchar_t *icon_dir,
                                    const char *stem, char *out_utf8, size_t out_cap) {
    if (out_utf8 && out_cap > 0u) out_utf8[0] = '\0';
    if (!aumid || !aumid[0] || !icon_dir || !stem || !stem[0]) return 0;
    char stem_s[96];
    size_t sl = strlen(stem);
    if (sl >= sizeof stem_s) sl = sizeof stem_s - 1u;
    memcpy(stem_s, stem, sl);
    stem_s[sl] = '\0';
    sanitize_utf8(stem_s);
    for (char *p = stem_s; *p; p++) {
        if (*p == '/' || *p == '\\' || *p == ':') *p = '_';
    }
    wchar_t stem_w[96];
    u8_to_w(stem_s, stem_w, 96u);
    wchar_t png_path[1200];
    StringCchPrintfW(png_path, 1200u, L"%ls\\icon-%ls.png", icon_dir, stem_w);
    if (png_width_w(png_path) < 128) {
        wchar_t parsing[1024];
        StringCchPrintfW(parsing, 1024u, L"shell:AppsFolder\\%ls", aumid);
        ensure_com();
        IShellItem *item = NULL;
        if (SUCCEEDED(SHCreateItemFromParsingName(parsing, NULL, &IID_IShellItem, (void **)&item)) && item) {
            IShellItemImageFactory *fac = NULL;
            if (SUCCEEDED(item->lpVtbl->QueryInterface(item, &IID_IShellItemImageFactory, (void **)&fac)) && fac) {
                SIZE sz = { 256, 256 };
                HBITMAP hb = NULL;
                if (SUCCEEDED(fac->lpVtbl->GetImage(fac, sz, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &hb)) && hb) {
                    save_hbitmap_png(hb, png_path);
                    DeleteObject(hb);
                }
                fac->lpVtbl->Release(fac);
            }
            item->lpVtbl->Release(item);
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
    uwp_title_key(stem, out, cap);
    if (out[0] == '\0') {
        w_to_u8(stem, out, cap);
        sanitize_utf8(out);
    }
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

static int find_app_by_launch(const WinApp *apps, int count, const wchar_t *exe, const wchar_t *args) {
    const wchar_t *a = args ? args : L"";
    for (int i = 0; i < count; i++) {
        if (_wcsicmp(apps[i].exe, exe) == 0 && _wcsicmp(apps[i].args, a) == 0) return i;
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

static int win_has_alias(const WinApp *a, const char *alias) {
    if (!a || !alias || !alias[0] || !a->aliases[0]) return 0;
    size_t want = strlen(alias);
    const char *p = a->aliases;
    while (*p) {
        const char *comma = strchr(p, ',');
        size_t len = comma ? (size_t)(comma - p) : strlen(p);
        if (len == want && memcmp(p, alias, len) == 0) return 1;
        if (!comma) break;
        p = comma + 1;
    }
    return 0;
}

static void add_win_alias(WinApp *a, const char *alias) {
    if (!a || !alias || !alias[0] || win_has_alias(a, alias)) return;
    size_t cur = strlen(a->aliases);
    size_t len = strlen(alias);
    if (cur + (cur ? 1u : 0u) + len >= sizeof a->aliases) return;
    if (cur) a->aliases[cur++] = ',';
    memcpy(a->aliases + cur, alias, len);
    a->aliases[cur + len] = '\0';
}

static void add_arg_exe_aliases(WinApp *a, const wchar_t *args) {
    if (!a || !args || !args[0]) return;
    const wchar_t *p = args;
    while (*p) {
        while (*p == L' ' || *p == L'\t' || *p == L',' || *p == L'=') p++;
        if (!*p) break;
        int quoted = (*p == L'"' || *p == L'\'');
        if (quoted) p++;
        const wchar_t *start = p;
        if (quoted) {
            while (*p && *p != L'"' && *p != L'\'') p++;
        } else {
            while (*p && *p != L' ' && *p != L'\t' && *p != L',' && *p != L'"' && *p != L'\'') p++;
        }
        const wchar_t *end = p;
        if (quoted && *p) p++;
        size_t len = (size_t)(end - start);
        if (len > 4u && len < 512u && _wcsnicmp(end - 4, L".exe", 4) == 0) {
            const wchar_t *base = start;
            for (const wchar_t *q = start; q < end; q++) {
                if (*q == L'\\' || *q == L'/') base = q + 1;
            }
            wchar_t stem[256];
            size_t blen = (size_t)(end - base);
            if (blen > 4u && blen < 250u) {
                blen -= 4u;
                memcpy(stem, base, blen * sizeof(wchar_t));
                stem[blen] = L'\0';
                char key[96];
                uwp_title_key(stem, key, sizeof key);
                if (key[0]) add_win_alias(a, key);
            }
        }
        while (*p == L' ' || *p == L'\t' || *p == L',' || *p == L'"' || *p == L'\'') p++;
    }
}

static int add_win_app_named(WinApp *apps, int *count, const wchar_t *exe, const wchar_t *args,
                             const wchar_t *name, const char *stem_hint) {
    if (!apps || !count || *count >= BD_MAX_APPS || !exe || !exe[0]) return 0;
    int duplicate = (stem_hint && stem_hint[0])
        ? find_app_by_launch(apps, *count, exe, args) >= 0
        : find_app_by_exe(apps, *count, exe) >= 0;
    if (duplicate) return 0;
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
    if (stem_hint && stem_hint[0]) {
        size_t sl = strlen(stem_hint);
        if (sl > 70u) sl = 70u;
        memcpy(stem, stem_hint, sl);
        stem[sl] = '\0';
    } else {
        make_stem(exe, a->name, stem, sizeof stem);
    }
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
    StringCchCopyA(a->aliases, sizeof a->aliases, key);
    (*count)++;
    return 1;
}

static int add_win_app(WinApp *apps, int *count, const wchar_t *exe, const wchar_t *args,
                       const wchar_t *name) {
    return add_win_app_named(apps, count, exe, args, name, NULL);
}

static int startup_shortcut_dir(wchar_t *out, size_t cap) {
    if (!out || cap == 0u) return 0;
    out[0] = L'\0';
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_STARTUP, NULL, SHGFP_TYPE_CURRENT, out))) return 1;
    wchar_t appdata[1024];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, 1024u);
    if (n == 0u || n >= 1024u) return 0;
    StringCchPrintfW(out, cap, L"%ls\\Microsoft\\Windows\\Start Menu\\Programs\\Startup", appdata);
    return 1;
}

static int file_contains_ascii(const wchar_t *path, const char *needle) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    char buf[2048];
    DWORD n = 0u;
    BOOL ok = ReadFile(f, buf, (DWORD)(sizeof buf - 1u), &n, NULL);
    CloseHandle(f);
    if (!ok || n == 0u) return 0;
    buf[n] = '\0';
    return strstr(buf, needle) != NULL;
}

int bd_win_autostart_enabled(void) {
    wchar_t dir[1024], lnk[1200], cmd[1200];
    if (!startup_shortcut_dir(dir, 1024u)) return 0;
    StringCchPrintfW(lnk, 1200u, L"%ls\\BloodDock.lnk", dir);
    if (GetFileAttributesW(lnk) != INVALID_FILE_ATTRIBUTES) return 1;
    StringCchPrintfW(cmd, 1200u, L"%ls\\BloodDock.cmd", dir);
    return file_contains_ascii(cmd, "BloodDock-Startup-Enabled") ? 1 : 0;
}

int bd_win_autostart_set(int enabled) {
    wchar_t dir[1024], lnk[1200], cmd[1200];
    if (!startup_shortcut_dir(dir, 1024u)) return 0;
    StringCchPrintfW(lnk, 1200u, L"%ls\\BloodDock.lnk", dir);
    StringCchPrintfW(cmd, 1200u, L"%ls\\BloodDock.cmd", dir);
    DeleteFileW(cmd);
    if (!enabled) {
        DeleteFileW(lnk);
        return 1;
    }
    wchar_t exe[1024];
    DWORD n = GetModuleFileNameW(NULL, exe, 1024u);
    if (n == 0u || n >= 1024u) return 0;
    wchar_t workdir[1024];
    w_copy(workdir, 1024u, exe);
    for (wchar_t *p = workdir + wcslen(workdir); p > workdir; p--) {
        if (*(p - 1) == L'\\' || *(p - 1) == L'/') {
            *(p - 1) = L'\0';
            break;
        }
    }
    ensure_com();
    IShellLinkW *sl = NULL;
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IShellLinkW, (void **)&sl)) || !sl) {
        return 0;
    }
    int ok = 0;
    IPersistFile *pf = NULL;
    if (SUCCEEDED(sl->lpVtbl->QueryInterface(sl, &IID_IPersistFile, (void **)&pf)) && pf) {
        if (SUCCEEDED(sl->lpVtbl->SetPath(sl, exe))
            && SUCCEEDED(sl->lpVtbl->SetWorkingDirectory(sl, workdir))
            && SUCCEEDED(sl->lpVtbl->SetDescription(sl, L"BloodDock application dock"))
            && SUCCEEDED(sl->lpVtbl->SetIconLocation(sl, exe, 0))) {
            if (SUCCEEDED(pf->lpVtbl->Save(pf, lnk, TRUE))) ok = 1;
        }
    }
    if (pf) pf->lpVtbl->Release(pf);
    sl->lpVtbl->Release(sl);
    return ok;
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

static void uwp_title_key(const wchar_t *text, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    if (!text) return;
    char nb[192];
    w_to_u8(text, nb, sizeof nb);
    size_t j = 0u;
    for (size_t i = 0u; nb[i] && j + 1u < cap; i++) {
        unsigned char c = (unsigned char)nb[i];
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out[j++] = (char)c;
        else if (c >= 'A' && c <= 'Z') out[j++] = (char)(c - 'A' + 'a');
        else if (c == ' ' || c == '-' || c == '_') out[j++] = '_';
    }
    out[j] = '\0';
}

static void scan_apps_folder(const wchar_t *explorer, const wchar_t *icon_dir,
                             WinApp *apps, int *count) {
    PIDLIST_ABSOLUTE root_pidl = NULL;
    if (FAILED(SHGetKnownFolderIDList(&FOLDERID_AppsFolder, 0u, NULL, &root_pidl)) || !root_pidl) return;
    IShellFolder *desktop = NULL;
    IShellFolder *apps_sf = NULL;
    if (SUCCEEDED(SHGetDesktopFolder(&desktop)) && desktop) {
        if (SUCCEEDED(desktop->lpVtbl->BindToObject(desktop, root_pidl, NULL,
                                                    &IID_IShellFolder, (void **)&apps_sf)) && apps_sf) {
            IEnumIDList *en = NULL;
            if (SUCCEEDED(apps_sf->lpVtbl->EnumObjects(apps_sf, NULL,
                                                       SHCONTF_FOLDERS | SHCONTF_NONFOLDERS, &en)) && en) {
                LPITEMIDLIST child = NULL;
                while (*count < BD_MAX_APPS && en->lpVtbl->Next(en, 1u, &child, NULL) == S_OK) {
                    wchar_t name[192];
                    name[0] = L'\0';
                    STRRET sr;
                    memset(&sr, 0, sizeof sr);
                    if (SUCCEEDED(apps_sf->lpVtbl->GetDisplayNameOf(apps_sf, child, SHGDN_NORMAL, &sr))) {
                        StrRetToBufW(&sr, child, name, 192u);
                    }
                    IShellItem2 *item = NULL;
                    wchar_t aumid[512];
                    aumid[0] = L'\0';
                    if (SUCCEEDED(SHCreateItemWithParent(NULL, apps_sf, child,
                                                         &IID_IShellItem2, (void **)&item)) && item) {
                        PWSTR id = NULL;
                        if (SUCCEEDED(item->lpVtbl->GetString(item, &PKEY_AppUserModel_ID, &id)) && id && id[0]) {
                            w_copy(aumid, 512u, id);
                            CoTaskMemFree(id);
                        }
                        item->lpVtbl->Release(item);
                    }
                    // Only packaged/UWP entries carry a "PackageFamilyName!AppId" AUMID.
                    // Plain AppsFolder entries duplicate Start Menu shortcuts and would fill
                    // BD_MAX_APPS before the packaged apps at the end of the namespace.
                    if (aumid[0] && name[0] && wcschr(aumid, L'!') != NULL) {
                        wchar_t args[1024];
                        StringCchPrintfW(args, 1024u, L"shell:AppsFolder\\%ls", aumid);
                        char key[96];
                        uwp_title_key(name, key, sizeof key);
                        if (!key[0]) uwp_title_key(aumid, key, sizeof key);
                        int before = *count;
                        if (add_win_app_named(apps, count, explorer, args, name, key[0] ? key : NULL)) {
                            WinApp *a = &apps[before];
                            if (key[0]) StringCchCopyA(a->class_key, sizeof a->class_key, key);
                            char icon[1024];
                            if (extract_pidl_icon_png_w(root_pidl, child, icon_dir,
                                                        key[0] ? key : "uwp",
                                                        icon, sizeof icon)) {
                                StringCchCopyA(a->icon_png, sizeof a->icon_png, icon);
                            }
                        }
                    }
                    CoTaskMemFree((void *)child);
                    child = NULL;
                }
                en->lpVtbl->Release(en);
            }
            apps_sf->lpVtbl->Release(apps_sf);
        }
        desktop->lpVtbl->Release(desktop);
    }
    CoTaskMemFree((void *)root_pidl);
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
        if (add_win_app(apps, count, target, args, name)) {
            WinApp *a = &apps[*count - 1];
            w_copy(a->icon_source, 2048u, full);
            char name_key[96];
            uwp_title_key(name, name_key, sizeof name_key);
            if (name_key[0]) add_win_alias(a, name_key);
            add_arg_exe_aliases(a, args);
        }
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
                add_win_alias(a, a->class_key);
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
    if (explorer[0]) scan_apps_folder(explorer, icon_dir, apps, count);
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
        char stem[96], name[192], cls[96], exe[3072], args[3072], icon[1024], aliases[384];
        w_to_u8(apps[i].stem, stem, sizeof stem);
        w_to_u8(apps[i].name, name, sizeof name);
        StringCchCopyA(cls, sizeof cls, apps[i].class_key);
        w_to_u8(apps[i].exe, exe, sizeof exe);
        w_to_u8(apps[i].args, args, sizeof args);
        StringCchCopyA(aliases, sizeof aliases, apps[i].aliases[0] ? apps[i].aliases : apps[i].class_key);
        sanitize_utf8(stem);
        sanitize_utf8(name);
        sanitize_utf8(cls);
        sanitize_utf8(exe);
        sanitize_utf8(args);
        sanitize_utf8(aliases);
        if (args[0] == '\0') StringCchCopyA(args, sizeof args, "-");
        if (apps[i].icon_png[0]) {
            StringCchCopyA(icon, sizeof icon, apps[i].icon_png);
        } else {
            const wchar_t *icon_source = apps[i].icon_source[0] ? apps[i].icon_source
                : (apps[i].icon_exe[0] ? apps[i].icon_exe : apps[i].exe);
            extract_icon_png_w(icon_source, icon_dir, stem, icon, sizeof icon);
        }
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
        bb_u8(&bb, '\t');
        bb_append_utf8(&bb, aliases);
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

static int process_aumid_w(DWORD pid, wchar_t *out, size_t cap) {
    if (!out || cap < 2u) return 0;
    out[0] = L'\0';
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc) return 0;
    typedef LONG (WINAPI *GetAumidFn)(HANDLE, UINT32 *, PWSTR);
    GetAumidFn fn = (GetAumidFn)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),
                                                       "GetApplicationUserModelId");
    int ok = 0;
    wchar_t buf[512];
    buf[0] = L'\0';
    if (fn) {
        UINT32 len = (UINT32)(sizeof(buf) / sizeof(buf[0]));
        if (fn(proc, &len, buf) == 0 && buf[0]) {
            w_copy(out, cap, buf);
            ok = 1;
        }
    }
    CloseHandle(proc);
    return ok;
}

typedef struct {
    DWORD self_pid;
    DWORD child_pid;
} UwpChildSearch;

static BOOL CALLBACK find_uwp_core_child(HWND child, LPARAM lp) {
    UwpChildSearch *search = (UwpChildSearch *)lp;
    if (!search) return TRUE;
    wchar_t cls[128];
    cls[0] = L'\0';
    if (!GetClassNameW(child, cls, 128)) return TRUE;
    if (_wcsicmp(cls, L"Windows.UI.Core.CoreWindow") != 0) return TRUE;
    DWORD pid = 0u;
    GetWindowThreadProcessId(child, &pid);
    if (pid != 0u && pid != search->self_pid) {
        search->child_pid = pid;
        return FALSE;
    }
    return TRUE;
}

// Resolves the cached icon PNG for a running window. Regular windows use the actual process
// executable; UWP frames resolve the hosted package AUMID (or host process executable) so
// running-only apps get their correct icon even when no Start Menu row matches their class key.
int bd_win_window_icon(uint64_t win, unsigned char *out, size_t cap) {
    if (!out || cap < 2u) return 0;
    out[0] = '\0';
    HWND h = (HWND)(uintptr_t)win;
    if (!h || !IsWindow(h)) return 0;
    wchar_t icon_dir[1024];
    ensure_icon_dir_w(icon_dir, 1024u);
    DWORD pid = 0u;
    GetWindowThreadProcessId(h, &pid);
    if (pid == 0u) return 0;
    wchar_t wcls[128];
    wcls[0] = L'\0';
    GetClassNameW(h, wcls, 128);
    if (_wcsicmp(wcls, L"ApplicationFrameWindow") == 0
        || _wcsicmp(wcls, L"Windows.UI.Core.CoreWindow") == 0) {
        DWORD child_pid = pid;
        if (_wcsicmp(wcls, L"ApplicationFrameWindow") == 0) {
            UwpChildSearch search = { .self_pid = GetCurrentProcessId(), .child_pid = 0u };
            EnumChildWindows(h, find_uwp_core_child, (LPARAM)&search);
            child_pid = search.child_pid;
        }
        if (child_pid == 0u) return 0;
        wchar_t aumid[512];
        if (process_aumid_w(child_pid, aumid, 512u)) {
            char akey[96];
            uwp_title_key(aumid, akey, sizeof akey);
            char icon_path[1024];
            if (extract_aumid_icon_png_w(aumid, icon_dir, akey[0] ? akey : "uwp",
                                         icon_path, sizeof icon_path)) {
                size_t len = strlen(icon_path);
                if (len + 1u <= cap) {
                    memcpy(out, icon_path, len + 1u);
                    return (int)len;
                }
            }
        }
        wchar_t child_exe[2048];
        char child_key[96];
        if (process_exe_key(child_pid, child_key, sizeof child_key, child_exe, 2048u)
            && child_key[0] && child_exe[0]) {
            char icon_path[1024];
            if (extract_icon_png_w(child_exe, icon_dir, child_key, icon_path, sizeof icon_path)) {
                size_t len = strlen(icon_path);
                if (len + 1u <= cap) {
                    memcpy(out, icon_path, len + 1u);
                    return (int)len;
                }
            }
        }
        return 0;
    }
    char key[96];
    wchar_t exe[2048];
    if (!process_exe_key(pid, key, sizeof key, exe, 2048u) || !key[0] || !exe[0]) return 0;
    char icon_path[1024];
    if (!extract_icon_png_w(exe, icon_dir, key, icon_path, sizeof icon_path)) return 0;
    size_t len = strlen(icon_path);
    if (len + 1u > cap) return 0;
    memcpy(out, icon_path, len + 1u);
    return (int)len;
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
    float s = dock_monitor_scale();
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

typedef struct {
    HDC screen;
    HDC tdc;
    HDC sdc;
    HBITMAP tbmp;
    HBITMAP sbmp;
    HGDIOBJ oldt;
    HGDIOBJ olds;
    void *bits;
    HBRUSH bgbr;
    int tw, th, ww, wh;
} PreviewGdiCache;

static PreviewGdiCache g_pgdi;

static int preview_gdi_ensure(void) {
    if (!g_pgdi.screen) g_pgdi.screen = GetDC(NULL);
    if (!g_pgdi.screen) return 0;
    if (!g_pgdi.tdc) g_pgdi.tdc = CreateCompatibleDC(g_pgdi.screen);
    if (!g_pgdi.sdc) g_pgdi.sdc = CreateCompatibleDC(g_pgdi.screen);
    if (!g_pgdi.bgbr) g_pgdi.bgbr = CreateSolidBrush(RGB(10, 11, 18));
    return g_pgdi.tdc && g_pgdi.sdc && g_pgdi.bgbr;
}

static int preview_gdi_prepare_target(int tw, int th) {
    if (g_pgdi.tbmp && g_pgdi.bits && g_pgdi.tw == tw && g_pgdi.th == th) return 1;
    if (g_pgdi.tdc && g_pgdi.oldt) { SelectObject(g_pgdi.tdc, g_pgdi.oldt); g_pgdi.oldt = NULL; }
    if (g_pgdi.tbmp) { DeleteObject(g_pgdi.tbmp); g_pgdi.tbmp = NULL; }
    g_pgdi.bits = NULL;
    g_pgdi.tw = 0;
    g_pgdi.th = 0;
    BITMAPINFO bi;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = tw;
    bi.bmiHeader.biHeight = -th;
    bi.bmiHeader.biPlanes = 1u;
    bi.bmiHeader.biBitCount = 32u;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HBITMAP tbmp = CreateDIBSection(g_pgdi.tdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0u);
    if (!tbmp || !bits) {
        if (tbmp) DeleteObject(tbmp);
        return 0;
    }
    HGDIOBJ oldt = SelectObject(g_pgdi.tdc, tbmp);
    if (!oldt) {
        DeleteObject(tbmp);
        return 0;
    }
    g_pgdi.tbmp = tbmp;
    g_pgdi.bits = bits;
    g_pgdi.oldt = oldt;
    g_pgdi.tw = tw;
    g_pgdi.th = th;
    return 1;
}

static int preview_gdi_prepare_source(int ww, int wh) {
    if (g_pgdi.sbmp && g_pgdi.ww == ww && g_pgdi.wh == wh) return 1;
    if (g_pgdi.sdc && g_pgdi.olds) { SelectObject(g_pgdi.sdc, g_pgdi.olds); g_pgdi.olds = NULL; }
    if (g_pgdi.sbmp) { DeleteObject(g_pgdi.sbmp); g_pgdi.sbmp = NULL; }
    g_pgdi.ww = 0;
    g_pgdi.wh = 0;
    HBITMAP sbmp = CreateCompatibleBitmap(g_pgdi.screen, ww, wh);
    if (!sbmp) return 0;
    HGDIOBJ olds = SelectObject(g_pgdi.sdc, sbmp);
    if (!olds) {
        DeleteObject(sbmp);
        return 0;
    }
    g_pgdi.sbmp = sbmp;
    g_pgdi.olds = olds;
    g_pgdi.ww = ww;
    g_pgdi.wh = wh;
    return 1;
}

/* -------------------------------------------------------------------------- */
/* Preview frame cache (minimized/hidden windows keep their last visible frame) */
/* -------------------------------------------------------------------------- */

#define BD_PREVIEW_CACHE_MAX 16
#define BD_PRIME_TW 296
#define BD_PRIME_TH 166
#define BD_PRIME_BUDGET 2

typedef struct {
    HWND hwnd;
    int tw;
    int th;
    unsigned char *rgba;
    ULONGLONG tick;
} PreviewCacheEntry;

static PreviewCacheEntry g_pcache[BD_PREVIEW_CACHE_MAX];
static int g_pcache_next = 0;
static unsigned char *g_prime_buf = NULL;
static int g_prime_next = 0;
static ULONGLONG g_prime_last = 0u;

static void preview_cache_remove(HWND h) {
    if (!h) return;
    for (int i = 0; i < BD_PREVIEW_CACHE_MAX; i++) {
        if (g_pcache[i].hwnd == h) {
            free(g_pcache[i].rgba);
            memset(&g_pcache[i], 0, sizeof g_pcache[i]);
            return;
        }
    }
}

static ULONGLONG preview_cache_age(HWND h) {
    if (!h) return UINT64_MAX;
    for (int i = 0; i < BD_PREVIEW_CACHE_MAX; i++) {
        if (g_pcache[i].hwnd == h && g_pcache[i].rgba) {
            return GetTickCount64() - g_pcache[i].tick;
        }
    }
    return UINT64_MAX;
}

static void preview_cache_store(HWND h, const unsigned char *rgba, int tw, int th) {
    if (!h || !rgba || tw <= 0 || th <= 0) return;
    size_t need = (size_t)tw * (size_t)th * 4u;
    int slot = -1;
    for (int i = 0; i < BD_PREVIEW_CACHE_MAX; i++) {
        if (g_pcache[i].hwnd == h) { slot = i; break; }
    }
    if (slot < 0) {
        for (int i = 0; i < BD_PREVIEW_CACHE_MAX; i++) {
            if (!g_pcache[i].hwnd) { slot = i; break; }
        }
    }
    if (slot < 0) {
        slot = g_pcache_next;
        g_pcache_next = (g_pcache_next + 1) % BD_PREVIEW_CACHE_MAX;
    }
    if (g_pcache[slot].hwnd == h && g_pcache[slot].tw == tw && g_pcache[slot].th == th && g_pcache[slot].rgba) {
        memcpy(g_pcache[slot].rgba, rgba, need);
        g_pcache[slot].tick = GetTickCount64();
        return;
    }
    unsigned char *copy = (unsigned char *)malloc(need);
    if (!copy) return;
    memcpy(copy, rgba, need);
    free(g_pcache[slot].rgba);
    g_pcache[slot].hwnd = h;
    g_pcache[slot].tw = tw;
    g_pcache[slot].th = th;
    g_pcache[slot].rgba = copy;
    g_pcache[slot].tick = GetTickCount64();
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

static int preview_cache_serve(HWND h, unsigned char *out, int tw, int th) {
    if (!h || !out) return 0;
    for (int i = 0; i < BD_PREVIEW_CACHE_MAX; i++) {
        if (g_pcache[i].hwnd == h && g_pcache[i].rgba) {
            return preview_resample(g_pcache[i].rgba, g_pcache[i].tw, g_pcache[i].th, out, tw, th);
        }
    }
    return 0;
}

static int preview_capture_visible(HWND h, unsigned char *out, int tw, int th) {
    if (!h || !IsWindow(h) || !IsWindowVisible(h) || IsIconic(h) || window_is_cloaked(h)) return 0;
    RECT wr;
    if (!GetWindowRect(h, &wr)) return 0;
    int ww = wr.right - wr.left;
    int wh = wr.bottom - wr.top;
    if (ww <= 0 || wh <= 0) return 0;
    // The target bitmap is filled below; the output buffer is only read after a successful
    // capture, so it does not need an extra background pass here.
    if (!preview_gdi_ensure() || !preview_gdi_prepare_target(tw, th)
        || !preview_gdi_prepare_source(ww, wh)) return 0;
    RECT dest = {0, 0, tw, th};
    FillRect(g_pgdi.tdc, &dest, g_pgdi.bgbr);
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
    RECT sr = {0, 0, ww, wh};
    FillRect(g_pgdi.sdc, &sr, g_pgdi.bgbr);
    BOOL pw = PrintWindow(h, g_pgdi.sdc, PW_RENDERFULLCONTENT);
    if (!pw) pw = PrintWindow(h, g_pgdi.sdc, 0u);
    if (pw) {
        SetStretchBltMode(g_pgdi.tdc, HALFTONE);
        SetBrushOrgEx(g_pgdi.tdc, 0, 0, NULL);
        if (StretchBlt(g_pgdi.tdc, ox, oy, fw, fh, g_pgdi.sdc, 0, 0, ww, wh, SRCCOPY)) got = 1;
    }
    if (!got) {
        HDC wdc = GetWindowDC(h);
        if (wdc) {
            SetStretchBltMode(g_pgdi.tdc, HALFTONE);
            SetBrushOrgEx(g_pgdi.tdc, 0, 0, NULL);
            if (StretchBlt(g_pgdi.tdc, ox, oy, fw, fh, wdc, 0, 0, ww, wh, SRCCOPY)) got = 1;
            ReleaseDC(h, wdc);
        }
    }
    if (got) {
        const unsigned char *p = (const unsigned char *)g_pgdi.bits;
        for (size_t i = 0u; i < (size_t)tw * (size_t)th; i++) {
            size_t di = i * 4u;
            out[di] = p[di + 2u];
            out[di + 1u] = p[di + 1u];
            out[di + 2u] = p[di];
            out[di + 3u] = 255u;
        }
    }
    return got ? 1 : 0;
}

static void preview_seed_before_minimize(HWND h) {
    if (!h) return;
    if (!g_prime_buf) {
        g_prime_buf = (unsigned char *)malloc((size_t)BD_PRIME_TW * (size_t)BD_PRIME_TH * 4u);
        if (!g_prime_buf) return;
    }
    if (preview_capture_visible(h, g_prime_buf, BD_PRIME_TW, BD_PRIME_TH)) {
        preview_cache_store(h, g_prime_buf, BD_PRIME_TW, BD_PRIME_TH);
    }
}

int bd_preview_capture(uint64_t win, unsigned char *out, size_t cap, uint64_t w64, uint64_t h64) {
    if (!out || win == 0u || w64 == 0u || h64 == 0u || w64 > 1024u || h64 > 1024u) return 0;
    int tw = (int)w64;
    int th = (int)h64;
    size_t need = (size_t)tw * (size_t)th * 4u;
    if (cap < need) return 0;
    HWND h = (HWND)(uintptr_t)win;
    if (!h || !IsWindow(h)) return 0;
    if (IsWindowVisible(h) && !IsIconic(h) && !window_is_cloaked(h)) {
        if (preview_capture_visible(h, out, tw, th)) {
            preview_cache_store(h, out, tw, th);
            return 1;
        }
    }
    if (IsIconic(h) || window_is_cloaked(h) || !IsWindowVisible(h)) {
        if (preview_cache_serve(h, out, tw, th)) return 2;
    }
    return 0;
}

typedef struct {
    HWND items[32];
    int n;
    DWORD self_pid;
} PrimeCtx;

static int preview_window_responds(HWND h) {
    DWORD_PTR result = 0u;
    return SendMessageTimeoutW(h, WM_NULL, 0u, 0u,
                               SMTO_ABORTIFHUNG | SMTO_BLOCK, 25u, &result) != 0u;
}

static BOOL CALLBACK preview_prime_collect(HWND h, LPARAM lp) {
    PrimeCtx *ctx = (PrimeCtx *)lp;
    if (!ctx || ctx->n >= 32) return FALSE;
    DWORD pid = 0u;
    GetWindowThreadProcessId(h, &pid);
    if (pid == 0u || pid == ctx->self_pid) return TRUE;
    if (!window_looks_normal(h, NULL, 0u)) return TRUE;
    if (IsIconic(h) || window_is_cloaked(h) || IsHungAppWindow(h)) return TRUE;
    ctx->items[ctx->n++] = h;
    return TRUE;
}

#define BD_PRIME_PROBES 4

static int preview_prime_take(HWND h, int *probes) {
    if (!h || !probes) return 0;
    if (*probes >= BD_PRIME_PROBES) return 0;
    (*probes)++;
    if (!preview_window_responds(h)) return 0;
    if (!g_prime_buf) {
        g_prime_buf = (unsigned char *)malloc((size_t)BD_PRIME_TW * (size_t)BD_PRIME_TH * 4u);
        if (!g_prime_buf) return 0;
    }
    if (!preview_capture_visible(h, g_prime_buf, BD_PRIME_TW, BD_PRIME_TH)) return 0;
    preview_cache_store(h, g_prime_buf, BD_PRIME_TW, BD_PRIME_TH);
    return 1;
}

/// Captures visible normal windows into the preview cache at a small fixed size so minimized
/// windows can still show their last visible frame. Prioritizes the foreground window, then
/// uncached windows and finally one rotating cached window.
int bd_preview_prime(void) {
    ULONGLONG now = GetTickCount64();
    if (g_prime_last != 0u && now - g_prime_last < 500u) return 0;
    g_prime_last = now;
    PrimeCtx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.self_pid = GetCurrentProcessId();
    EnumWindows(preview_prime_collect, (LPARAM)&ctx);
    if (ctx.n == 0 || !g_prime_buf) {
        if (!g_prime_buf) g_prime_buf = (unsigned char *)malloc((size_t)BD_PRIME_TW * (size_t)BD_PRIME_TH * 4u);
        if (!g_prime_buf || ctx.n == 0) return 0;
    }
    int captured = 0;
    int probes = 0;
    HWND fore = GetForegroundWindow();
    int fore_idx = -1;
    for (int i = 0; i < ctx.n; i++) {
        if (ctx.items[i] == fore) { fore_idx = i; break; }
    }
    if (fore_idx >= 0) {
        ULONGLONG age = preview_cache_age(ctx.items[fore_idx]);
        if (age == UINT64_MAX || age > 800u) captured += preview_prime_take(ctx.items[fore_idx], &probes);
    }
    for (int i = 0; i < ctx.n && captured < BD_PRIME_BUDGET && probes < BD_PRIME_PROBES; i++) {
        if (i == fore_idx) continue;
        if (preview_cache_age(ctx.items[i]) == UINT64_MAX) captured += preview_prime_take(ctx.items[i], &probes);
    }
    if (captured == 0) {
        for (int k = 0; k < ctx.n && probes < BD_PRIME_PROBES; k++) {
            int idx = (g_prime_next + k) % ctx.n;
            if (preview_cache_age(ctx.items[idx]) != UINT64_MAX) {
                captured += preview_prime_take(ctx.items[idx], &probes);
                g_prime_next = (idx + 1) % ctx.n;
                break;
            }
        }
    }
    return captured;
}

/* Updater workers: hidden PowerShell helpers update config-dir status files. */
static int write_utf8_file_w(const wchar_t *path, const char *text) {
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0u, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    size_t len = text ? strlen(text) : 0u;
    DWORD written = 0u;
    BOOL ok = len == 0u || (WriteFile(f, text, (DWORD)len, &written, NULL) && written == (DWORD)len);
    CloseHandle(f);
    return ok ? 1 : 0;
}

static int spawn_hidden_powershell(const wchar_t *script, const wchar_t *arg1, const wchar_t *arg2) {
    wchar_t windir[1024], cwd[1024], cmd[8192];
    if (GetEnvironmentVariableW(L"WINDIR", windir, 1024u) == 0u) w_copy(windir, 1024u, L"C:\\Windows");
    config_dir_w(cwd, 1024u);
    if (arg1 && arg2) {
        StringCchPrintfW(cmd, 8192u,
            L"\"%ls\\System32\\WindowsPowerShell\\v1.0\\powershell.exe\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File \"%ls\" \"%ls\" \"%ls\"",
            windir, script, arg1, arg2);
    } else {
        StringCchPrintfW(cmd, 8192u,
            L"\"%ls\\System32\\WindowsPowerShell\\v1.0\\powershell.exe\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File \"%ls\"",
            windir, script);
    }
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    memset(&pi, 0, sizeof pi);
    si.cb = sizeof si;
    BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, FALSE,
                             CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP, NULL, cwd, &si, &pi);
    if (!ok) return 0;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
}

static const char *WIN_UPDATE_CHECK_SCRIPT =
    "$ErrorActionPreference = 'Stop'\n"
    "$dir = Join-Path $env:APPDATA 'blooddock'\n"
    "[void][System.IO.Directory]::CreateDirectory($dir)\n"
    "$rc = Join-Path $dir 'update-check.rc'\n"
    "$errf = Join-Path $dir 'update-check.error'\n"
    "try {\n"
    "  [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12\n"
    "  $url = $env:BLOODDOCK_UPDATE_API_URL\n"
    "  if (-not $url) { $url = 'https://api.github.com/repos/disc0nct/BloodDock/releases/latest' }\n"
    "  $r = Invoke-WebRequest -UseBasicParsing -Uri $url -Headers @{ 'User-Agent' = 'BloodDock' } -TimeoutSec 30\n"
    "  [IO.File]::WriteAllText((Join-Path $dir 'update-check.json'), $r.Content)\n"
    "  [IO.File]::WriteAllText($rc, '0')\n"
    "} catch {\n"
    "  [IO.File]::WriteAllText($errf, $_.Exception.Message)\n"
    "  [IO.File]::WriteAllText($rc, '1')\n"
    "}\n";

static const char *WIN_UPDATE_INSTALL_SCRIPT =
    "$ErrorActionPreference = 'Stop'\n"
    "$dir = Join-Path $env:APPDATA 'blooddock'\n"
    "$rc = Join-Path $dir 'update-install.rc'\n"
    "$errf = Join-Path $dir 'update-install.error'\n"
    "$logf = Join-Path $dir 'update-install.log'\n"
    "$prog = Join-Path $dir 'update-progress'\n"
    "$parentPid = [int]$args[0]\n"
    "$exePath = [string]$args[1]\n"
    "$utf8 = New-Object System.Text.UTF8Encoding($false)\n"
    "function Set-UpdateProgress([string]$phase, [int]$percent, [string]$detail) {\n"
    "  try {\n"
    "    $tmp = \"$prog.tmp\"\n"
    "    [IO.File]::WriteAllText($tmp, (\"phase=$phase`npercent=$percent`ndetail=$detail`n\"), $utf8)\n"
    "    Move-Item -LiteralPath $tmp -Destination $prog -Force\n"
    "  } catch {}\n"
    "}\n"
    "function Fail([string]$m) {\n"
    "  Set-UpdateProgress 'failed' 0 $m\n"
    "  [IO.File]::WriteAllText($errf, $m, $utf8)\n"
    "  [IO.File]::WriteAllText($rc, '1', $utf8)\n"
    "  exit 1\n"
    "}\n"
    "function Download-File([string]$url, [string]$dest, [int]$pctFrom, [int]$pctTo) {\n"
    "  $req = [Net.HttpWebRequest]::Create($url)\n"
    "  $req.UserAgent = 'BloodDock'\n"
    "  $req.Timeout = 30000\n"
    "  $req.ReadWriteTimeout = 60000\n"
    "  $req.AllowAutoRedirect = $true\n"
    "  $resp = $req.GetResponse()\n"
    "  try {\n"
    "    $total = $resp.ContentLength\n"
    "    $in = $resp.GetResponseStream()\n"
    "    $out = [IO.File]::Create($dest)\n"
    "    try {\n"
    "      $buf = New-Object byte[] 65536\n"
    "      $done = [long]0\n"
    "      $last = [DateTime]::MinValue\n"
    "      while (($n = $in.Read($buf, 0, $buf.Length)) -gt 0) {\n"
    "        $out.Write($buf, 0, $n)\n"
    "        $done += $n\n"
    "        $now = [DateTime]::UtcNow\n"
    "        if ((($now - $last).TotalMilliseconds -ge 180) -or ($total -gt 0 -and $done -ge $total)) {\n"
    "          $last = $now\n"
    "          if ($total -gt 0) {\n"
    "            $raw = [Math]::Floor(($done / [double]$total) * ($pctTo - $pctFrom)) + $pctFrom\n"
    "            $pct = [int][Math]::Max($pctFrom, [Math]::Min($pctTo, $raw))\n"
    "            $detail = [string]::Format([Globalization.CultureInfo]::InvariantCulture, '{0:F1} of {1:F1} MB', ($done / 1048576.0), ($total / 1048576.0))\n"
    "          } else {\n"
    "            $pct = -1\n"
    "            $detail = [string]::Format([Globalization.CultureInfo]::InvariantCulture, '{0:F1} MB downloaded', ($done / 1048576.0))\n"
    "          }\n"
    "          Set-UpdateProgress 'downloading' $pct $detail\n"
    "        }\n"
    "      }\n"
    "    } finally {\n"
    "      $out.Close()\n"
    "      $in.Close()\n"
    "    }\n"
    "  } finally {\n"
    "    $resp.Close()\n"
    "  }\n"
    "}\n"
    "try {\n"
    "  [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12\n"
    "  Set-UpdateProgress 'preparing' 2 'Preparing update download'\n"
    "  $pkgUrl = ([IO.File]::ReadAllText((Join-Path $dir 'update-package.url'))).Trim()\n"
    "  $sumsUrl = ([IO.File]::ReadAllText((Join-Path $dir 'update-sums.url'))).Trim()\n"
    "  $kind = ([IO.File]::ReadAllText((Join-Path $dir 'update-kind'))).Trim()\n"
    "  if ($kind -ne 'zip') { Fail ('unsupported update kind ' + $kind) }\n"
    "  if (-not $pkgUrl -or -not $sumsUrl) { Fail 'missing package URL' }\n"
    "  $name = [IO.Path]::GetFileName(([Uri]$pkgUrl).AbsolutePath)\n"
    "  if (-not $name) { Fail 'missing package name' }\n"
    "  $work = Join-Path $env:TEMP ('BloodDock-update-' + [Guid]::NewGuid().ToString('N'))\n"
    "  [void][IO.Directory]::CreateDirectory($work)\n"
    "  $pkg = Join-Path $work $name\n"
    "  $sums = Join-Path $work 'SHA256SUMS'\n"
    "  Set-UpdateProgress 'downloading' 3 'Starting download'\n"
    "  Download-File $pkgUrl $pkg 4 78\n"
    "  Set-UpdateProgress 'verifying' 82 'Download complete - fetching SHA-256 checksum'\n"
    "  Invoke-WebRequest -UseBasicParsing -Uri $sumsUrl -OutFile $sums -TimeoutSec 30\n"
    "  Set-UpdateProgress 'verifying' 86 'Checking SHA-256 checksum'\n"
    "  Start-Sleep -Milliseconds 300\n"
    "  $expected = ''\n"
    "  foreach ($line in (Get-Content -LiteralPath $sums)) {\n"
    "    $parts = $line.Trim() -split '\\s+', 2\n"
    "    if ($parts.Count -ge 2 -and $parts[1].Trim().TrimStart('*') -eq $name) { $expected = $parts[0].Trim().ToLowerInvariant(); break }\n"
    "  }\n"
    "  if (-not $expected) { Fail 'checksum entry missing' }\n"
    "  $actual = (Get-FileHash -LiteralPath $pkg -Algorithm SHA256).Hash.ToLowerInvariant()\n"
    "  if ($expected -ne $actual) { Fail 'checksum mismatch' }\n"
    "  Set-UpdateProgress 'installing' 88 'Checksum verified - extracting update'\n"
    "  $extract = Join-Path $work 'extract'\n"
    "  Expand-Archive -LiteralPath $pkg -DestinationPath $extract -Force\n"
    "  $newExe = Get-ChildItem -LiteralPath $extract -Recurse -Filter 'BloodDock.exe' -File | Select-Object -First 1\n"
    "  if (-not $newExe) { Fail 'BloodDock.exe missing from archive' }\n"
    "  $stage = Split-Path -Parent $newExe.FullName\n"
    "  $destDir = Split-Path -Parent $exePath\n"
    "  if (-not $destDir) { Fail 'missing install directory' }\n"
    "  Set-UpdateProgress 'ready' 100 'Update installed and verified'\n"
    "  [IO.File]::WriteAllText($rc, '0', $utf8)\n"
    "  while (Get-Process -Id $parentPid -ErrorAction SilentlyContinue) { Start-Sleep -Milliseconds 150 }\n"
    "  foreach ($item in (Get-ChildItem -LiteralPath $stage -Force)) {\n"
    "    $target = Join-Path $destDir $item.Name\n"
    "    if ($item.PSIsContainer) { if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Recurse -Force }; Copy-Item -LiteralPath $item.FullName -Destination $destDir -Recurse -Force }\n"
    "    else { Copy-Item -LiteralPath $item.FullName -Destination $target -Force }\n"
    "  }\n"
    "  $destExe = Join-Path $destDir 'BloodDock.exe'\n"
    "  if (-not (Test-Path -LiteralPath $destExe)) { throw 'installed BloodDock.exe missing' }\n"
    "  Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue\n"
    "  Start-Process -FilePath $destExe -WorkingDirectory $destDir\n"
    "} catch {\n"
    "  Set-UpdateProgress 'failed' 0 $_.Exception.Message\n"
    "  [IO.File]::WriteAllText($logf, $_.Exception.ToString(), $utf8)\n"
    "  [IO.File]::WriteAllText($errf, $_.Exception.Message, $utf8)\n"
    "  [IO.File]::WriteAllText($rc, '1', $utf8)\n"
    "  if (-not (Get-Process -Id $parentPid -ErrorAction SilentlyContinue) -and $exePath -and (Test-Path -LiteralPath $exePath)) { try { Start-Process -FilePath $exePath -WorkingDirectory (Split-Path -Parent $exePath) } catch {} }\n"
    "  exit 1\n"
    "}\n";

int bd_update_check_start(void) {
    wchar_t dir[1024], script[1200], rc[1200], errf[1200], jsonf[1200];
    config_dir_w(dir, 1024u);
    CreateDirectoryW(dir, NULL);
    StringCchPrintfW(script, 1200u, L"%ls\\update-check.ps1", dir);
    StringCchPrintfW(rc, 1200u, L"%ls\\update-check.rc", dir);
    StringCchPrintfW(errf, 1200u, L"%ls\\update-check.error", dir);
    StringCchPrintfW(jsonf, 1200u, L"%ls\\update-check.json", dir);
    DeleteFileW(rc);
    DeleteFileW(errf);
    DeleteFileW(jsonf);
    if (!write_utf8_file_w(script, WIN_UPDATE_CHECK_SCRIPT)) return 0;
    return spawn_hidden_powershell(script, NULL, NULL);
}

int bd_update_install_start(void) {
    wchar_t dir[1024], script[1200], rc[1200], errf[1200], logf[1200], prog[1200], exe[1024], pid[32];
    config_dir_w(dir, 1024u);
    CreateDirectoryW(dir, NULL);
    StringCchPrintfW(script, 1200u, L"%ls\\update-install.ps1", dir);
    StringCchPrintfW(rc, 1200u, L"%ls\\update-install.rc", dir);
    StringCchPrintfW(errf, 1200u, L"%ls\\update-install.error", dir);
    StringCchPrintfW(logf, 1200u, L"%ls\\update-install.log", dir);
    StringCchPrintfW(prog, 1200u, L"%ls\\update-progress", dir);
    DeleteFileW(rc);
    DeleteFileW(errf);
    DeleteFileW(logf);
    DeleteFileW(prog);
    StringCchPrintfW(prog, 1200u, L"%ls\\update-progress.tmp", dir);
    DeleteFileW(prog);
    DWORD n = GetModuleFileNameW(NULL, exe, 1024u);
    if (n == 0u || n >= 1024u) return 0;
    StringCchPrintfW(pid, 32u, L"%lu", (unsigned long)GetCurrentProcessId());
    if (!write_utf8_file_w(script, WIN_UPDATE_INSTALL_SCRIPT)) return 0;
    return spawn_hidden_powershell(script, pid, exe);
}
