/* Small helpers shared by every module (and by the console client). */
#include "common.h"
#include <stdarg.h>
#ifndef SETUP
#include <dwmapi.h>
#endif

void *mem_alloc(size_t n)
{
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, n ? n : 1);
}

void *mem_grow(void *p, size_t n)
{
    if (!p)
        return mem_alloc(n);
    return HeapReAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, p, n ? n : 1);
}

void mem_free(void *p)
{
    if (p)
        HeapFree(GetProcessHeap(), 0, p);
}

WCHAR *wcs_dup(const WCHAR *s, int n)
{
    if (n < 0)
        n = (int)wcslen(s);
    WCHAR *d = mem_alloc(((size_t)n + 1) * sizeof(WCHAR));
    if (d)
        memcpy(d, s, (size_t)n * sizeof(WCHAR));
    return d;
}

double now_ms(void)
{
    static LARGE_INTEGER freq;
    LARGE_INTEGER c;
    if (!freq.QuadPart)
        QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)freq.QuadPart;
}

RECT rect_isect(RECT a, RECT b)
{
    RECT r = {MAXI(a.left, b.left), MAXI(a.top, b.top), MINI(a.right, b.right), MINI(a.bottom, b.bottom)};
    if (rect_empty(&r))
        r.left = r.top = r.right = r.bottom = 0;
    return r;
}

RECT rect_union(RECT a, RECT b)
{
    if (rect_empty(&a))
        return b;
    if (rect_empty(&b))
        return a;
    RECT r = {MINI(a.left, b.left), MINI(a.top, b.top), MAXI(a.right, b.right), MAXI(a.bottom, b.bottom)};
    return r;
}

RECT rect_inflate(RECT r, int d)
{
    if (rect_empty(&r))
        return r;
    RECT o = {r.left - d, r.top - d, r.right + d, r.bottom + d};
    return o;
}

RECT rect_corners(POINT a, POINT b)
{
    RECT r = {MINI(a.x, b.x), MINI(a.y, b.y), MAXI(a.x, b.x) + 1, MAXI(a.y, b.y) + 1};
    return r;
}

/* ---- Str ---------------------------------------------------------------- */

static bool str_reserve(Str *s, int extra)
{
    if (s->n + extra + 1 <= s->cap)
        return true;
    int cap = MAXI(64, s->cap * 2);
    while (cap < s->n + extra + 1)
        cap *= 2;
    WCHAR *p = mem_grow(s->p, (size_t)cap * sizeof(WCHAR));
    if (!p)
        return false;
    s->p = p;
    s->cap = cap;
    return true;
}

void str_addn(Str *s, const WCHAR *t, int n)
{
    if (n <= 0 || !str_reserve(s, n))
        return;
    memcpy(s->p + s->n, t, (size_t)n * sizeof(WCHAR));
    s->n += n;
    s->p[s->n] = 0;
}

void str_add(Str *s, const WCHAR *t)
{
    str_addn(s, t, (int)wcslen(t));
}

void str_addf(Str *s, const WCHAR *fmt, ...)
{
    WCHAR buf[1025];
    va_list ap;
    va_start(ap, fmt);
    int n = wvsprintfW(buf, fmt, ap);
    va_end(ap);
    if (n > 0)
        str_addn(s, buf, n);
}

void str_add_ms(Str *s, double ms)
{
    int t = (int)(ms * 10.0 + 0.5);
    if (t < 0)
        t = 0;
    str_addf(s, L"%d.%d", t / 10, t % 10);
}

void str_add_json(Str *s, const WCHAR *t)
{
    str_add(s, L"\"");
    for (; *t; t++) {
        WCHAR c = *t;
        if (c == L'"' || c == L'\\') {
            WCHAR e[3] = {L'\\', c, 0};
            str_add(s, e);
        } else if (c == L'\n') {
            str_add(s, L"\\n");
        } else if (c == L'\r') {
            str_add(s, L"\\r");
        } else if (c == L'\t') {
            str_add(s, L"\\t");
        } else if (c < 0x20 || c > 0x7E) {
            str_addf(s, L"\\u%04x", (unsigned)c);
        } else {
            str_addn(s, &c, 1);
        }
    }
    str_add(s, L"\"");
}

void str_add_quoted(Str *s, const WCHAR *a)
{
    str_add(s, L"\"");
    int bs = 0;
    for (const WCHAR *p = a; *p; p++) {
        if (*p == L'\\') {
            bs++;
            continue;
        }
        for (int i = 0; i < (*p == L'"' ? bs * 2 + 1 : bs); i++)
            str_add(s, L"\\");
        bs = 0;
        str_addn(s, p, 1);
    }
    for (int i = 0; i < bs * 2; i++) /* backslashes before the closing quote must be doubled */
        str_add(s, L"\\");
    str_add(s, L"\"");
}

/* A child that inherits the n handles h and no other: an inheritable handle that another thread has open
 * meanwhile, for a child of its own, would otherwise stay open as long as this one lives. */
bool spawn_inheriting(const WCHAR *exe, WCHAR *cmd, const STARTUPINFOW *si, const HANDLE *h, int n,
                      PROCESS_INFORMATION *pi)
{
    SIZE_T list[16], size = sizeof list; /* room for a list of one attribute */
    STARTUPINFOEXW x = {*si, (LPPROC_THREAD_ATTRIBUTE_LIST)list};
    x.StartupInfo.cb = sizeof x;
    if (!InitializeProcThreadAttributeList(x.lpAttributeList, 1, 0, &size))
        return false;
    bool ok = UpdateProcThreadAttribute(x.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, (void *)h,
                                        n * sizeof *h, NULL, NULL) &&
              CreateProcessW(exe, cmd, NULL, NULL, TRUE, EXTENDED_STARTUPINFO_PRESENT, NULL, NULL, &x.StartupInfo, pi);
    DeleteProcThreadAttributeList(x.lpAttributeList);
    return ok;
}

void str_free(Str *s)
{
    mem_free(s->p);
    s->p = NULL;
    s->n = s->cap = 0;
}

/* ---- command line ----------------------------------------------------- */

WCHAR **cmdline_split(const WCHAR *cmd, int *argc)
{
    size_t len = wcslen(cmd);
    int maxargs = (int)len / 2 + 2;
    WCHAR **argv = mem_alloc((size_t)maxargs * sizeof(WCHAR *) + (len + (size_t)maxargs) * sizeof(WCHAR));
    if (!argv) {
        *argc = 0;
        return NULL;
    }
    WCHAR *out = (WCHAR *)(argv + maxargs);
    const WCHAR *p = cmd;
    int n = 0;

    /* argv[0]: quotes delimit, backslashes are literal */
    while (*p == L' ' || *p == L'\t')
        p++;
    if (*p) {
        argv[n++] = out;
        if (*p == L'"') {
            for (p++; *p && *p != L'"'; p++)
                *out++ = *p;
            if (*p)
                p++;
        } else {
            while (*p && *p != L' ' && *p != L'\t')
                *out++ = *p++;
        }
        *out++ = 0;
    }

    for (;;) {
        while (*p == L' ' || *p == L'\t')
            p++;
        if (!*p)
            break;
        argv[n++] = out;
        bool quoted = false;
        while (*p) {
            if (!quoted && (*p == L' ' || *p == L'\t'))
                break;
            if (*p == L'\\') {
                int bs = 0;
                while (*p == L'\\') {
                    bs++;
                    p++;
                }
                if (*p == L'"') {
                    for (int i = 0; i < bs / 2; i++)
                        *out++ = L'\\';
                    if (bs & 1) {
                        *out++ = L'"';
                        p++;
                    }
                } else {
                    for (int i = 0; i < bs; i++)
                        *out++ = L'\\';
                }
            } else if (*p == L'"') {
                if (quoted && p[1] == L'"') {
                    *out++ = L'"';
                    p += 2;
                } else {
                    quoted = !quoted;
                    p++;
                }
            } else {
                *out++ = *p++;
            }
        }
        *out++ = 0;
    }
    *argc = n;
    return argv;
}

bool arg_eq(const WCHAR *a, const WCHAR *b)
{
    return CompareStringOrdinal(a, -1, b, -1, TRUE) == CSTR_EQUAL;
}

#ifndef SETUP
bool wcs_icontains(const WCHAR *haystack, const WCHAR *needle)
{
    if (!needle || !*needle)
        return true;
    if (!haystack)
        return false;
    int hlen = (int)wcslen(haystack);
    int nlen = (int)wcslen(needle);
    for (int i = 0; i <= hlen - nlen; i++)
        if (CompareStringOrdinal(haystack + i, nlen, needle, nlen, TRUE) == CSTR_EQUAL)
            return true;
    return false;
}

typedef HRESULT(WINAPI *PFN_DwmGetWindowAttribute)(HWND, DWORD, PVOID, DWORD);

static PFN_DwmGetWindowAttribute dwm_attr_fn(void)
{
    static PFN_DwmGetWindowAttribute fn;
    static bool tried;
    if (!tried) {
        tried = true;
        HMODULE h = LoadLibraryW(L"dwmapi.dll");
        if (h)
            fn = (PFN_DwmGetWindowAttribute)(void *)GetProcAddress(h, "DwmGetWindowAttribute");
    }
    return fn;
}

bool win_rect(HWND w, RECT *rc)
{
    PFN_DwmGetWindowAttribute dwm = dwm_attr_fn();
    if (dwm && SUCCEEDED(dwm(w, DWMWA_EXTENDED_FRAME_BOUNDS, rc, sizeof *rc)))
        return true;
    return GetWindowRect(w, rc) != 0;
}

int win_enum(WinInfo **out)
{
    static const WCHAR *const shell[] = {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"};
    *out = NULL;
    PFN_DwmGetWindowAttribute dwm = dwm_attr_fn();
    HWND fg = GetForegroundWindow();
    DWORD self = GetCurrentProcessId();
    int count = 0, cap = 0;
    WinInfo *list = NULL;
    for (HWND w = GetTopWindow(NULL); w; w = GetWindow(w, GW_HWNDNEXT)) {
        LONG ex = GetWindowLongW(w, GWL_EXSTYLE);
        if (!IsWindowVisible(w) || (ex & (WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT)))
            continue;
        DWORD cloaked = 0;
        if (dwm && SUCCEEDED(dwm(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked)
            continue;
        BYTE alpha = 255;
        DWORD how = 0;
        if ((ex & WS_EX_LAYERED) && GetLayeredWindowAttributes(w, NULL, &alpha, &how) && (how & LWA_ALPHA) && !alpha)
            continue;
        WCHAR cls[32] = L"";
        GetClassNameW(w, cls, COUNTOF(cls));
        bool is_shell = false;
        for (int i = 0; i < COUNTOF(shell); i++)
            if (!lstrcmpW(cls, shell[i]))
                is_shell = true;
        if (is_shell)
            continue;
        WCHAR title[256] = L"";
        if (!GetWindowTextW(w, title, COUNTOF(title)) || !title[0])
            continue;
        bool minimized = IsIconic(w) != 0;
        RECT r = {0};
        if (!minimized && (!win_rect(w, &r) || rect_empty(&r)))
            continue;
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        if (pid == self)
            continue;
        if (!lstrcmpW(cls, L"ApplicationFrameWindow")) {
            HWND core = FindWindowExW(w, NULL, L"Windows.UI.Core.CoreWindow", NULL);
            if (core)
                GetWindowThreadProcessId(core, &pid);
        }
        WCHAR proc_path[MAX_PATH] = L"";
        DWORD pn = MAX_PATH;
        HANDLE hp = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : NULL;
        bool known = hp && QueryFullProcessImageNameW(hp, 0, proc_path, &pn);
        if (hp)
            CloseHandle(hp);
        const WCHAR *base = known ? wcsrchr(proc_path, L'\\') : NULL;
        const WCHAR *proc_name = !known ? L"" : base ? base + 1 : proc_path;
        if (count == cap) {
            int ncap = cap ? cap * 2 : 64;
            WinInfo *nl = mem_grow(list, (size_t)ncap * sizeof *nl);
            if (!nl) {
                mem_free(list);
                return 0;
            }
            list = nl;
            cap = ncap;
        }
        WinInfo *wi = &list[count++];
        memset(wi, 0, sizeof *wi);
        wi->hwnd = w;
        wi->pid = pid;
        wi->rc = r;
        wi->active = w == fg;
        wi->minimized = minimized;
        lstrcpynW(wi->title, title, COUNTOF(wi->title));
        lstrcpynW(wi->process, proc_name, COUNTOF(wi->process));
    }
    *out = list;
    return count;
}
#endif

/* ---- DPI ----------------------------------------------------------------- */

typedef HRESULT(WINAPI *PFN_GetDpiForMonitor)(HMONITOR, int, UINT *, UINT *);

float dpi_scale_of(HMONITOR mon)
{
    static PFN_GetDpiForMonitor get_dpi;
    static bool tried;
    if (!tried) {
        tried = true;
        HMODULE h = LoadLibraryW(L"shcore.dll");
        if (h)
            get_dpi = (PFN_GetDpiForMonitor)(void *)GetProcAddress(h, "GetDpiForMonitor");
    }
    UINT x = 0, y = 0;
    if (!get_dpi || !mon || FAILED(get_dpi(mon, 0 /* MDT_EFFECTIVE_DPI */, &x, &y)) || !x)
        x = GetDpiForSystem();
    return (float)x / 96.0f;
}

float dpi_scale_at(POINT pt)
{
    return dpi_scale_of(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST));
}

/* ---- Advanced color ------------------------------------------------------ */
#if !defined(CONSOLE) && !defined(SETUP)

/* DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 (Windows 11 24H2), which older MinGW headers
 * lack. Checked against the Windows headers by tests/shot_check.c. */
#define GET_ADVANCED_COLOR_INFO_2 15 /* DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO_2 */
typedef struct {
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    UINT32 flags, encoding, bits;
    UINT32 mode; /* activeColorMode: 0 SDR, 1 WCG (color management), 2 HDR */
} ColorInfo2;
_Static_assert(sizeof(ColorInfo2) == 36, "DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2");

/* With advanced color the desktop is composed in a wide color space, and DXGI's legacy
 * duplication hands out that composition made for the display, not the programs' sRGB
 * pixels (#36). */
bool advanced_color_on(const WCHAR *device)
{
    UINT32 np, nm;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) != ERROR_SUCCESS || !np)
        return false;
    DISPLAYCONFIG_PATH_INFO *path = mem_alloc(np * sizeof *path + nm * sizeof(DISPLAYCONFIG_MODE_INFO));
    if (!path)
        return false;
    bool on = false;
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, path, &nm, (DISPLAYCONFIG_MODE_INFO *)(path + np), NULL) ==
        ERROR_SUCCESS) {
        int n = 0;
        while (n < 32 && device[n])
            n++;
        for (UINT32 i = 0; i < np; i++) { /* a cloned source has several targets */
            const DISPLAYCONFIG_PATH_INFO *p = &path[i];
            DISPLAYCONFIG_SOURCE_DEVICE_NAME src = {
                {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof src, p->sourceInfo.adapterId, p->sourceInfo.id}};
            if (DisplayConfigGetDeviceInfo(&src.header) != ERROR_SUCCESS ||
                CompareStringOrdinal(src.viewGdiDeviceName, -1, device, n, TRUE) != CSTR_EQUAL)
                continue;
            ColorInfo2 c2 = {{GET_ADVANCED_COLOR_INFO_2, sizeof c2, p->targetInfo.adapterId, p->targetInfo.id}};
            DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO c = {{DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO, sizeof c,
                                                        p->targetInfo.adapterId, p->targetInfo.id}};
            if (DisplayConfigGetDeviceInfo(&c2.header) == ERROR_SUCCESS)
                on |= c2.mode != 0;
            else if (DisplayConfigGetDeviceInfo(&c.header) == ERROR_SUCCESS) /* before 24H2 */
                on |= c.advancedColorEnabled; /* (wideColorEnforced: set for SDR displays too) */
        }
    }
    mem_free(path);
    return on;
}
#endif

/* ---- Img ----------------------------------------------------------------- */

bool img_create(Img *im, int w, int h)
{
    memset(im, 0, sizeof *im);
    if (w <= 0 || h <= 0 || (int64_t)w * h > ((int64_t)1 << 28))
        return false;
    BITMAPINFO bi = {0};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h; /* top-down */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    im->bmp = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!im->bmp)
        return false;
    im->dc = CreateCompatibleDC(NULL);
    if (!im->dc) {
        DeleteObject(im->bmp);
        im->bmp = NULL;
        return false;
    }
    im->old = SelectObject(im->dc, im->bmp);
    im->px = bits;
    im->w = w;
    im->h = h;
    return true;
}

void img_destroy(Img *im)
{
    if (im->dc) {
        SelectObject(im->dc, im->old);
        DeleteDC(im->dc);
    }
    if (im->bmp)
        DeleteObject(im->bmp);
    memset(im, 0, sizeof *im);
}

#if !defined(CONSOLE) && !defined(SETUP)
void win_set_hollow_rgn(HWND hwnd, int w, int h, int t)
{
    if (!hwnd || w <= 0 || h <= 0 || t <= 0)
        return;
    HRGN ring = CreateRectRgn(0, 0, w + 2 * t, h + 2 * t);
    HRGN hole = CreateRectRgn(t, t, t + w, t + h);
    if (ring && hole) {
        CombineRgn(ring, ring, hole, RGN_DIFF);
        DeleteObject(hole);
        SetWindowRgn(hwnd, ring, TRUE);
    } else {
        if (ring)
            DeleteObject(ring);
        if (hole)
            DeleteObject(hole);
    }
}

HWND win_make_frame(const WCHAR *cls, RECT rc, int t, DWORD extra_ex)
{
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0 || t <= 0)
        return NULL;
    HWND wnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | extra_ex, cls, L"CapGo",
                               WS_POPUP, rc.left - t, rc.top - t, w + 2 * t, h + 2 * t, NULL, NULL,
                               GetModuleHandleW(NULL), NULL);
    if (!wnd)
        return NULL;
    if (extra_ex & WS_EX_LAYERED)
        SetLayeredWindowAttributes(wnd, 0, 255, LWA_ALPHA);
    win_set_hollow_rgn(wnd, w, h, t);
    return wnd;
}

void win_move_frame(HWND hwnd, RECT rc, int t)
{
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (!hwnd || w <= 0 || h <= 0 || t <= 0)
        return;
    SetWindowPos(hwnd, HWND_TOPMOST, rc.left - t, rc.top - t, w + 2 * t, h + 2 * t,
                 SWP_NOACTIVATE | SWP_NOZORDER);
    win_set_hollow_rgn(hwnd, w, h, t);
}

bool theme_is_dark(int theme_setting)
{
    if (theme_setting == 2) /* THEME_DARK */
        return true;
    if (theme_setting == 1) /* THEME_LIGHT */
        return false;
    typedef LSTATUS(WINAPI *PFN_RegGetValueW)(HKEY, LPCWSTR, LPCWSTR, DWORD, LPDWORD, PVOID, LPDWORD);
    static PFN_RegGetValueW get;
    if (!get) {
        HMODULE k = GetModuleHandleW(L"kernelbase.dll");
        if (k)
            get = (PFN_RegGetValueW)(void *)GetProcAddress(k, "RegGetValueW");
    }
    DWORD light = 1, n = sizeof light;
    if (get && get(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                   L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &light, &n) == ERROR_SUCCESS)
        return !light;
    return false;
}

bool clip_put_file(HWND owner, const WCHAR *path)
{
    if (!path || !path[0])
        return false;
    typedef struct {
        DWORD pFiles;
        POINT pt;
        BOOL fNC;
        BOOL fWide;
    } DropFiles;
    size_t nch = wcslen(path);
    size_t bytes = sizeof(DropFiles) + (nch + 2) * sizeof(WCHAR);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bytes);
    if (!h)
        return false;
    DropFiles *df = GlobalLock(h);
    if (!df) {
        GlobalFree(h);
        return false;
    }
    df->pFiles = sizeof(DropFiles);
    df->fWide = TRUE;
    memcpy((uint8_t *)df + sizeof(DropFiles), path, nch * sizeof(WCHAR));
    GlobalUnlock(h);
    bool ok = false;
    for (int i = 0; i < 10; i++) {
        if (OpenClipboard(owner)) {
            EmptyClipboard();
            ok = SetClipboardData(15 /* CF_HDROP */, h) != NULL;
            CloseClipboard();
            break;
        }
        Sleep(10);
    }
    if (!ok)
        GlobalFree(h);
    return ok;
}

bool shell_open(const WCHAR *file, const WCHAR *params)
{
    typedef HINSTANCE(WINAPI *PFN_ShellExecuteW)(HWND, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, INT);
    HMODULE sh = LoadLibraryW(L"shell32.dll");
    if (!sh)
        return false;
    PFN_ShellExecuteW exec = (PFN_ShellExecuteW)(void *)GetProcAddress(sh, "ShellExecuteW");
    bool ok = exec && (INT_PTR)exec(NULL, NULL, file, params, NULL, SW_SHOWNORMAL) > 32;
    FreeLibrary(sh);
    return ok;
}

bool shell_reveal_file(const WCHAR *path)
{
    if (!path || !path[0])
        return false;
    WCHAR explorer[MAX_PATH + 16];
    UINT n = GetSystemWindowsDirectoryW(explorer, MAX_PATH);
    if (!n || n >= MAX_PATH)
        return false;
    lstrcatW(explorer, L"\\explorer.exe");
    WCHAR arg[2 * MAX_PATH + 16];
    wsprintfW(arg, L"/select,\"%s\"", path);
    return shell_open(explorer, arg);
}

volatile LONG g_log_enabled;
static SRWLOCK g_log_lock = SRWLOCK_INIT;
static WCHAR g_log_path[MAX_PATH];
static bool g_log_crash_hooked;

static void log_write_raw(const char *line, int len)
{
    if (!g_log_path[0] || len <= 0)
        return;
    AcquireSRWLockExclusive(&g_log_lock);
    HANDLE h = CreateFileW(g_log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER sz;
        if (GetFileSizeEx(h, &sz) && sz.QuadPart >= 2 * 1024 * 1024) {
            CloseHandle(h);
            WCHAR old[MAX_PATH + 8];
            lstrcpynW(old, g_log_path, MAX_PATH);
            lstrcatW(old, L".old");
            MoveFileExW(g_log_path, old, MOVEFILE_REPLACE_EXISTING);
            h = CreateFileW(g_log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, NULL);
        }
        if (h != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(h, line, (DWORD)len, &written, NULL);
            CloseHandle(h);
        }
    }
    ReleaseSRWLockExclusive(&g_log_lock);
}

static LONG WINAPI log_crash_filter(EXCEPTION_POINTERS *ep)
{
    if (g_log_enabled && ep && ep->ExceptionRecord) {
        uintptr_t base = (uintptr_t)GetModuleHandleW(NULL);
        uintptr_t addr = (uintptr_t)ep->ExceptionRecord->ExceptionAddress;
        unsigned rva = (addr >= base && addr - base < 0x10000000u) ? (unsigned)(addr - base) : 0u;
        log_writef("crash", "code=0x%08lX rva=0x%08X", (unsigned long)ep->ExceptionRecord->ExceptionCode, rva);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

void log_configure(const WCHAR *path, bool enabled)
{
    AcquireSRWLockExclusive(&g_log_lock);
    if (path && path[0])
        lstrcpynW(g_log_path, path, COUNTOF(g_log_path));
    ReleaseSRWLockExclusive(&g_log_lock);
    InterlockedExchange(&g_log_enabled, enabled ? 1 : 0);
    if (enabled && !g_log_crash_hooked) {
        g_log_crash_hooked = true;
        SetUnhandledExceptionFilter(log_crash_filter);
    }
}

void log_writef(const char *tag, const char *fmt, ...)
{
    if (!g_log_enabled || !g_log_path[0])
        return;
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    wvsprintfA(msg, fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    DWORD pid = GetCurrentProcessId();
    char buf[1200];
    int head = wsprintfA(buf, "%04u-%02u-%02u %02u:%02u:%02u.%03u [%lu] [%s] ",
                         st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                         (unsigned long)pid, tag ? tag : "");
    int mlen = lstrlenA(msg);
    int cap = COUNTOF(buf) - head - 3;
    if (mlen > cap)
        mlen = cap;
    if (mlen > 0)
        memcpy(buf + head, msg, (size_t)mlen);
    int n = head + mlen;
    buf[n++] = '\r';
    buf[n++] = '\n';
    buf[n] = 0;
    log_write_raw(buf, n);
}

void log_ov_key(int vk, int ctrl, int shift, int phase_te)
{
    LOGF("ov", "key vk=0x%02X ctrl=%d shift=%d phase=%d te=%d", vk, ctrl, shift, phase_te & 0xFF, (phase_te >> 8) & 0xFF);
}

void log_ov_btn(int id, int phase)
{
    LOGF("ov", "btn id=%d phase=%d", id, phase);
}

void log_ov_finish(int act, int phase, int waiting)
{
    LOGF("ov", "finish act=%d phase=%d privacy_waiting=%d", act, phase, waiting);
}

void log_ov_cancel(int phase)
{
    LOGF("ov", "cancel phase=%d", phase);
}
#endif
