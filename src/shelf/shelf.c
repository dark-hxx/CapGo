/* Pin Shelf helper process (--shelf) and daemon-side IPC/lifecycle helpers. */
#include "shelf/shelf_internal.h"
#include "config.h"
#include "image.h"
#include "lang.h"
#include "ocr.h"
#include "pin.h"
#include <dwmapi.h>
#include <math.h>
#include <windowsx.h>

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x11
#endif

enum {
    TIMER_ANIM = 1,
    TIMER_HIDE = 2,
    TIMER_PEEK = 3,
    TIMER_PREVIEW = 4,
    TIMER_TOAST = 5,
    TIMER_IDLE = 6,
    TIMER_EDGE_HOVER = 10
};

enum { CM_UNPIN = 1, CM_COPY, CM_SAVE, CM_OCR, CM_OPEN_DIR, CM_REMOVE, CM_CLEAR_ALL };

Shelf g_shelf;

static void shelf_sync_edges_visibility(void);
static void shelf_open_on(HMONITOR mon, bool peek, bool pinned);
static void shelf_close(void);
static void shelf_position_window(bool repaint);

static void shelf_set_hotkey_hint(const Config *cfg)
{
    g_shelf.hotkey_hint[0] = 0;
    if (cfg && cfg->vk[HK_SHELF_TOGGLE]) {
        hotkey_format(cfg->mod[HK_SHELF_TOGGLE], cfg->vk[HK_SHELF_TOGGLE], g_shelf.hotkey_hint);
        if (!lstrcmpiW(g_shelf.hotkey_hint, L"none"))
            g_shelf.hotkey_hint[0] = 0;
    }
}

/* ---- cache directory & file helpers -------------------------------------- */

static bool shelf_cache_dir(WCHAR *out, int cap)
{
    WCHAR base[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, COUNTOF(base));
    if (!n || n >= COUNTOF(base))
        n = GetTempPathW(COUNTOF(base), base);
    if (!n || n >= COUNTOF(base))
        return false;
    while (n > 0 && base[n - 1] == L'\\')
        base[--n] = 0;
    if ((int)n + 16 >= cap)
        return false;
    wsprintfW(out, L"%s\\CapGo", base);
    CreateDirectoryW(out, NULL);
    lstrcatW(out, L"\\Shelf");
    CreateDirectoryW(out, NULL);
    return GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES;
}

static bool shelf_make_png_path(WCHAR *out, int cap)
{
    if (!g_shelf.cache_dir[0] && !shelf_cache_dir(g_shelf.cache_dir, COUNTOF(g_shelf.cache_dir)))
        return false;
    if (lstrlenW(g_shelf.cache_dir) + 48 >= cap)
        return false;
    SYSTEMTIME st;
    GetLocalTime(&st);
    static LONG seq;
    LONG id = InterlockedIncrement(&seq);
    for (int tries = 0; tries < 64; tries++) {
        wsprintfW(out, L"%s\\shelf_%04u%02u%02u_%02u%02u%02u_%03u_%04X.png", g_shelf.cache_dir,
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                  (unsigned)((GetCurrentProcessId() ^ (DWORD)(id + tries)) & 0xFFFFu));
        if (GetFileAttributesW(out) == INVALID_FILE_ATTRIBUTES)
            return true;
    }
    return false;
}

static void shelf_safe_delete(const ShelfItem *it)
{
    if (!it->path[0])
        return;
    /* Target apps often read CF_HDROP asynchronously after DoDragDrop returns. */
    if (it->drag_tick && GetTickCount() - it->drag_tick < 30000u)
        return;
    DeleteFileW(it->path);
}

static void shelf_free_item(ShelfItem *it)
{
    img_destroy(&it->thumb);
    it->thumb_ready = false;
}

static void shelf_remove_at(int idx, bool delete_file)
{
    if (idx < 0 || idx >= g_shelf.count)
        return;
    if (g_shelf.preview_idx == idx)
        shelf_preview_hide(&g_shelf);
    else if (g_shelf.preview_idx > idx)
        g_shelf.preview_idx--;
    if (delete_file)
        shelf_safe_delete(&g_shelf.items[idx]);
    shelf_free_item(&g_shelf.items[idx]);
    if (idx + 1 < g_shelf.count)
        memmove(&g_shelf.items[idx], &g_shelf.items[idx + 1],
                (size_t)(g_shelf.count - idx - 1) * sizeof(ShelfItem));
    g_shelf.count--;
    g_shelf.hover_del = false;
    if (g_shelf.hover_idx >= g_shelf.count) {
        g_shelf.hover_idx = -1;
        g_shelf.hover_clip = false;
    }
    shelf_layout(&g_shelf);
    shelf_sync_edges_visibility();
    if (g_shelf.hwnd && IsWindowVisible(g_shelf.hwnd))
        shelf_position_window(true);
}

static void shelf_prune_limit(void)
{
    while (g_shelf.count > g_shelf.max_items)
        shelf_remove_at(g_shelf.count - 1, true);
}

static bool shelf_build_thumb_from_pixels(ShelfItem *it, const uint32_t *px, int w, int h)
{
    if (!px || w <= 0 || h <= 0)
        return false;
    it->orig_w = w;
    it->orig_h = h;
    int max_dim = 220;
    float sc = fminf(1.f, fminf((float)max_dim / (float)w, (float)max_dim / (float)h));
    int tw = MAXI(1, (int)lroundf((float)w * sc));
    int th = MAXI(1, (int)lroundf((float)h * sc));
    Img src = {0};
    if (!img_create(&src, w, h))
        return false;
    memcpy(src.px, px, (size_t)w * (size_t)h * 4);
    Img dst = {0};
    bool ok = img_create(&dst, tw, th);
    if (ok) {
        SetStretchBltMode(dst.dc, HALFTONE);
        SetBrushOrgEx(dst.dc, 0, 0, NULL);
        ok = StretchBlt(dst.dc, 0, 0, tw, th, src.dc, 0, 0, w, h, SRCCOPY) != 0;
        GdiFlush();
        if (!ok)
            img_destroy(&dst);
    }
    img_destroy(&src);
    if (!ok)
        return false;
    img_destroy(&it->thumb);
    it->thumb = dst;
    it->thumb_w = tw;
    it->thumb_h = th;
    it->thumb_ready = true;
    return true;
}

static bool shelf_ensure_thumb(int idx)
{
    if (idx < 0 || idx >= g_shelf.count)
        return false;
    ShelfItem *it = &g_shelf.items[idx];
    if (it->thumb_ready && it->thumb.px)
        return true;
    Img im = {0};
    if (!image_load(it->path, &im))
        return false;
    bool ok = shelf_build_thumb_from_pixels(it, im.px, im.w, im.h);
    img_destroy(&im);
    return ok;
}

static void shelf_ensure_all_thumbs(void)
{
    for (int i = g_shelf.count - 1; i >= 0; i--) {
        if (!shelf_ensure_thumb(i) && GetFileAttributesW(g_shelf.items[i].path) == INVALID_FILE_ATTRIBUTES)
            shelf_remove_at(i, false);
    }
}

static bool shelf_insert_item(const WCHAR *path, const uint32_t *px, int w, int h)
{
    if (g_shelf.count == g_shelf.cap) {
        int ncap = g_shelf.cap ? g_shelf.cap * 2 : 32;
        ShelfItem *ni = mem_grow(g_shelf.items, (size_t)ncap * sizeof *ni);
        if (!ni)
            return false;
        g_shelf.items = ni;
        g_shelf.cap = ncap;
    }
    if (g_shelf.count > 0)
        memmove(&g_shelf.items[1], &g_shelf.items[0], (size_t)g_shelf.count * sizeof(ShelfItem));
    ShelfItem *it = &g_shelf.items[0];
    memset(it, 0, sizeof *it);
    lstrcpynW(it->path, path, COUNTOF(it->path));
    g_shelf.count++;
    if (px)
        shelf_build_thumb_from_pixels(it, px, w, h);
    shelf_prune_limit();
    shelf_sync_edges_visibility();
    return true;
}

typedef struct {
    WCHAR path[MAX_PATH];
    uint64_t mtime;
} ScanEntry;

static void shelf_scan_cache(void)
{
    if (!g_shelf.cache_dir[0] && !shelf_cache_dir(g_shelf.cache_dir, COUNTOF(g_shelf.cache_dir)))
        return;
    WCHAR pat[MAX_PATH];
    if (lstrlenW(g_shelf.cache_dir) + 16 >= COUNTOF(pat))
        return;
    wsprintfW(pat, L"%s\\shelf_*.png", g_shelf.cache_dir);

    WIN32_FIND_DATAW fd;
    HANDLE fh = FindFirstFileW(pat, &fd);
    if (fh == INVALID_HANDLE_VALUE)
        return;

    int n = 0, cap = 0;
    ScanEntry *list = NULL;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        if (lstrlenW(g_shelf.cache_dir) + 1 + lstrlenW(fd.cFileName) >= MAX_PATH)
            continue;
        if (n == cap) {
            int ncap = cap ? cap * 2 : 32;
            ScanEntry *nl = mem_grow(list, (size_t)ncap * sizeof *nl);
            if (!nl)
                break;
            list = nl;
            cap = ncap;
        }
        wsprintfW(list[n].path, L"%s\\%s", g_shelf.cache_dir, fd.cFileName);
        list[n].mtime = ((uint64_t)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
        n++;
    } while (FindNextFileW(fh, &fd));
    FindClose(fh);

    /* Insertion sort newest-first. */
    for (int i = 1; i < n; i++) {
        ScanEntry key = list[i];
        int j = i - 1;
        while (j >= 0 && list[j].mtime < key.mtime) {
            list[j + 1] = list[j];
            j--;
        }
        list[j + 1] = key;
    }

    int keep = MINI(n, g_shelf.max_items);
    if (keep > 0) {
        g_shelf.items = mem_alloc((size_t)MAXI(32, keep) * sizeof(ShelfItem));
        if (g_shelf.items) {
            g_shelf.cap = MAXI(32, keep);
            for (int i = 0; i < keep; i++) {
                lstrcpynW(g_shelf.items[g_shelf.count].path, list[i].path, COUNTOF(g_shelf.items[0].path));
                g_shelf.count++;
            }
        }
    }
    for (int i = keep; i < n; i++)
        DeleteFileW(list[i].path);
    mem_free(list);
}

/* ---- per-monitor top-edge strips & fullscreen hiding --------------------- */

static bool mon_has_top_neighbor(HMONITOR mon, const RECT *mon_rc, const ShelfEdge *all, int n)
{
    for (int i = 0; i < n; i++) {
        if (all[i].mon == mon)
            continue;
        const RECT *o = &all[i].mon_rc;
        if (o->left < mon_rc->right && o->right > mon_rc->left) {
            int diff = o->bottom - mon_rc->top;
            if (diff >= -2 && diff <= 2)
                return true;
        }
    }
    return false;
}

typedef struct {
    HMONITOR target;
    RECT rc;
    bool has;
} TopNeighborCtx;

static BOOL CALLBACK top_neighbor_cb(HMONITOR m, HDC dc, LPRECT r, LPARAM lp)
{
    (void)dc;
    (void)r;
    TopNeighborCtx *c = (TopNeighborCtx *)lp;
    if (m == c->target)
        return TRUE;
    MONITORINFO mi = {sizeof mi};
    if (GetMonitorInfoW(m, &mi)) {
        if (mi.rcMonitor.left < c->rc.right && mi.rcMonitor.right > c->rc.left) {
            int diff = mi.rcMonitor.bottom - c->rc.top;
            if (diff >= -2 && diff <= 2) {
                c->has = true;
                return FALSE;
            }
        }
    }
    return TRUE;
}

static bool point_has_top_neighbor(HMONITOR target, const RECT *target_rc)
{
    TopNeighborCtx ctx = {target, *target_rc, false};
    EnumDisplayMonitors(NULL, NULL, top_neighbor_cb, (LPARAM)&ctx);
    return ctx.has;
}

static void shelf_sync_edges_visibility(void)
{
    bool expanded = g_shelf.hwnd && IsWindowVisible(g_shelf.hwnd) && g_shelf.target_expand > 0.f;
    for (int i = 0; i < g_shelf.edge_count; i++) {
        ShelfEdge *e = &g_shelf.edges[i];
        if (!e->hwnd)
            continue;
        bool show = !e->fs_hidden && !(expanded && e->mon == g_shelf.active_mon);
        if (show) {
            SetWindowPos(e->hwnd, HWND_TOPMOST, e->edge_rc.left, e->edge_rc.top,
                         e->edge_rc.right - e->edge_rc.left, e->edge_rc.bottom - e->edge_rc.top,
                         SWP_NOACTIVATE | SWP_SHOWWINDOW);
        } else {
            e->hover_armed = false;
            if (IsWindowVisible(e->hwnd)) {
                KillTimer(e->hwnd, TIMER_EDGE_HOVER);
                ShowWindow(e->hwnd, SW_HIDE);
            }
        }
    }
}

static bool fg_is_fullscreen(HWND w, HMONITOR *out_mon)
{
    if (!w || !IsWindowVisible(w))
        return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (!pid || pid == GetCurrentProcessId())
        return false;
    DWORD shell = 0;
    GetWindowThreadProcessId(GetShellWindow(), &shell);
    if (pid == shell)
        return false;
    if ((GetWindowLongW(w, GWL_STYLE) & WS_MAXIMIZE) || (GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW))
        return false;
    WCHAR cls[32];
    if (!GetClassNameW(w, cls, COUNTOF(cls)) || !lstrcmpW(cls, L"Windows.UI.Core.CoreWindow") ||
        !wcsncmp(cls, L"CapGo.", 6))
        return false;
    RECT r;
    MONITORINFO mi = {sizeof mi};
    HMONITOR m = MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST);
    if (!m || !GetClientRect(w, &r) || !GetMonitorInfoW(m, &mi))
        return false;
    MapWindowPoints(w, NULL, (POINT *)&r, 2);
    if (r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top && r.right >= mi.rcMonitor.right &&
        r.bottom >= mi.rcMonitor.bottom) {
        *out_mon = m;
        return true;
    }
    return false;
}

static void shelf_check_fullscreen(void)
{
    HMONITOR fs_mon = NULL;
    bool fs = fg_is_fullscreen(GetForegroundWindow(), &fs_mon);
    bool changed = false;
    for (int i = 0; i < g_shelf.edge_count; i++) {
        bool hide = fs && g_shelf.edges[i].mon == fs_mon;
        if (g_shelf.edges[i].fs_hidden != hide) {
            g_shelf.edges[i].fs_hidden = hide;
            changed = true;
        }
    }
    if (fs && g_shelf.active_mon == fs_mon && g_shelf.target_expand > 0.f && !g_shelf.drop_cue &&
        !g_shelf.pinned_open)
        shelf_close();
    if (changed)
        shelf_sync_edges_visibility();
}

static void CALLBACK shelf_fg_hook(HWINEVENTHOOK hook, DWORD event, HWND w, LONG obj, LONG child, DWORD tid, DWORD t)
{
    (void)hook;
    (void)event;
    (void)w;
    (void)obj;
    (void)child;
    (void)tid;
    (void)t;
    shelf_check_fullscreen();
}

static LRESULT CALLBACK edge_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    ShelfEdge *e = (ShelfEdge *)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (m) {
    case WM_NCCREATE:
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lp)->lpCreateParams);
        return TRUE;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (e && g_shelf.target_expand <= 0.f && !g_shelf.drop_cue) {
            TRACKMOUSEEVENT tme = {sizeof tme, TME_LEAVE, h, 0};
            TrackMouseEvent(&tme);
            if (!e->hover_armed) {
                e->hover_armed = true;
                SetTimer(h, TIMER_EDGE_HOVER, 260, NULL);
            }
        }
        return 0;
    case WM_MOUSELEAVE:
        if (e)
            e->hover_armed = false;
        KillTimer(h, TIMER_EDGE_HOVER);
        return 0;
    case WM_TIMER:
        if (wp == TIMER_EDGE_HOVER) {
            KillTimer(h, TIMER_EDGE_HOVER);
            if (e) {
                e->hover_armed = false;
                if (!e->fs_hidden && !g_shelf.drop_cue) {
                    POINT pt;
                    GetCursorPos(&pt);
                    if (pt.x >= e->edge_rc.left && pt.x < e->edge_rc.right &&
                        pt.y >= e->edge_rc.top && pt.y <= e->edge_rc.bottom + 2)
                        shelf_open_on(e->mon, false, false);
                }
            }
        }
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static BOOL CALLBACK enum_edge_cb(HMONITOR mon, HDC dc, LPRECT rc, LPARAM lp)
{
    (void)dc;
    (void)rc;
    (void)lp;
    if (g_shelf.edge_count >= SHELF_MAX_EDGES)
        return FALSE;
    MONITORINFO mi = {sizeof mi};
    if (!GetMonitorInfoW(mon, &mi))
        return TRUE;
    ShelfEdge *e = &g_shelf.edges[g_shelf.edge_count++];
    memset(e, 0, sizeof *e);
    e->mon = mon;
    e->mon_rc = mi.rcMonitor;
    e->work_rc = mi.rcWork;
    return TRUE;
}

static void shelf_destroy_edges(void)
{
    for (int i = 0; i < g_shelf.edge_count; i++)
        if (g_shelf.edges[i].hwnd) {
            DestroyWindow(g_shelf.edges[i].hwnd);
            g_shelf.edges[i].hwnd = NULL;
        }
    g_shelf.edge_count = 0;
}

static void shelf_rebuild_edges(void)
{
    shelf_destroy_edges();
    EnumDisplayMonitors(NULL, NULL, enum_edge_cb, 0);
    for (int i = 0; i < g_shelf.edge_count; i++) {
        ShelfEdge *e = &g_shelf.edges[i];
        if (mon_has_top_neighbor(e->mon, &e->mon_rc, g_shelf.edges, g_shelf.edge_count))
            continue;
        int w = e->work_rc.right - e->work_rc.left;
        int margin = w * 15 / 100;
        float sc = dpi_scale_of(e->mon);
        if (sc < 1.f)
            sc = 1.f;
        int sh = MAXI(4, (int)lroundf(4.f * sc));
        SetRect(&e->edge_rc, e->work_rc.left + margin, e->work_rc.top,
                e->work_rc.right - margin, e->work_rc.top + sh);
        if (rect_empty(&e->edge_rc))
            continue;
        e->hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED,
                                  SHELF_EDGE_CLASS, L"", WS_POPUP,
                                  e->edge_rc.left, e->edge_rc.top,
                                  e->edge_rc.right - e->edge_rc.left, sh,
                                  NULL, NULL, g_shelf.inst, e);
        if (e->hwnd) {
            SetLayeredWindowAttributes(e->hwnd, 0, 1, LWA_ALPHA);
            SetWindowDisplayAffinity(e->hwnd, WDA_EXCLUDEFROMCAPTURE);
        }
    }
    shelf_check_fullscreen();
    shelf_sync_edges_visibility();
}

/* ---- shelf window show / hide / animation / interaction ------------------ */

static float ease_out_cubic(float t)
{
    float u = 1.f - CLAMPI(t, 0.f, 1.f);
    return 1.f - u * u * u;
}

static void shelf_position_window(bool repaint)
{
    float e = ease_out_cubic(g_shelf.expand);
    int x = g_shelf.work_rc.left + ((g_shelf.work_rc.right - g_shelf.work_rc.left) - g_shelf.bar_w) / 2;
    int y = g_shelf.work_rc.top + (int)lroundf((e - 1.f) * (float)g_shelf.bar_h);
    g_shelf.win_x = x;
    g_shelf.win_y = y;
    if (repaint || g_shelf.buf.w != g_shelf.bar_w || g_shelf.buf.h != g_shelf.bar_h)
        shelf_present(&g_shelf);
    SetWindowPos(g_shelf.hwnd, HWND_TOPMOST, x, y, g_shelf.bar_w, g_shelf.bar_h,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

static void shelf_open_on(HMONITOR mon, bool peek, bool pinned)
{
    if (!g_shelf.hwnd)
        return;
    MONITORINFO mi = {sizeof mi};
    if (!mon) {
        POINT pt = {0, 0};
        GetCursorPos(&pt);
        mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    }
    if (!GetMonitorInfoW(mon, &mi))
        return;

    KillTimer(g_shelf.hwnd, TIMER_IDLE);
    KillTimer(g_shelf.hwnd, TIMER_HIDE);
    KillTimer(g_shelf.hwnd, TIMER_PEEK);

    g_shelf.active_mon = mon;
    g_shelf.work_rc = mi.rcWork;
    g_shelf.pinned_open = pinned;
    shelf_ensure_all_thumbs();
    shelf_layout(&g_shelf);
    g_shelf.target_expand = 1.f;
    g_shelf.animating = true;
    g_shelf.expand = fmaxf(g_shelf.expand, g_shelf.drop_cue ? 0.35f : 0.12f);
    shelf_position_window(true);
    SetTimer(g_shelf.hwnd, TIMER_ANIM, 16, NULL);
    if (peek && !pinned)
        SetTimer(g_shelf.hwnd, TIMER_PEEK, 2500, NULL);
    shelf_sync_edges_visibility();
}

static void shelf_close(void)
{
    if (!g_shelf.hwnd)
        return;
    KillTimer(g_shelf.hwnd, TIMER_HIDE);
    KillTimer(g_shelf.hwnd, TIMER_PEEK);
    KillTimer(g_shelf.hwnd, TIMER_PREVIEW);
    g_shelf.pinned_open = false;
    g_shelf.hover_idx = -1;
    g_shelf.hover_clip = false;
    g_shelf.hover_del = false;
    g_shelf.hover_nav = 0;
    g_shelf.hover_hdr = 0;
    shelf_preview_hide(&g_shelf);
    g_shelf.target_expand = 0.f;
    if (g_shelf.expand <= 0.f) {
        ShowWindow(g_shelf.hwnd, SW_HIDE);
        shelf_sync_edges_visibility();
        SetTimer(g_shelf.hwnd, TIMER_IDLE, 20000, NULL);
        return;
    }
    g_shelf.animating = true;
    SetTimer(g_shelf.hwnd, TIMER_ANIM, 16, NULL);
    shelf_sync_edges_visibility();
}

static void shelf_flash_toast(const WCHAR *msg)
{
    lstrcpynW(g_shelf.toast, msg ? msg : L"", COUNTOF(g_shelf.toast));
    SetTimer(g_shelf.hwnd, TIMER_TOAST, 900, NULL);
    InvalidateRect(g_shelf.hwnd, NULL, FALSE);
}

static bool cursor_in_shelf_area(void)
{
    POINT pt;
    GetCursorPos(&pt);
    RECT r;
    if (g_shelf.hwnd && IsWindowVisible(g_shelf.hwnd) && GetWindowRect(g_shelf.hwnd, &r) && PtInRect(&r, pt))
        return true;
    if (g_shelf.preview_hwnd && IsWindowVisible(g_shelf.preview_hwnd) &&
        GetWindowRect(g_shelf.preview_hwnd, &r) && PtInRect(&r, pt))
        return true;
    return false;
}

static void shelf_view_bounds(int *vl, int *vr)
{
    *vl = g_shelf.max_scroll > 0 ? g_shelf.prev_rc.right + shelf_px(&g_shelf, 8.f) : shelf_px(&g_shelf, 8.f);
    *vr = g_shelf.max_scroll > 0 ? g_shelf.next_rc.left - shelf_px(&g_shelf, 8.f)
                                 : g_shelf.bar_w - shelf_px(&g_shelf, 8.f);
}

static void shelf_update_hover(POINT pt)
{
    int old_idx = g_shelf.hover_idx;
    bool old_clip = g_shelf.hover_clip;
    bool old_del = g_shelf.hover_del;
    int old_nav = g_shelf.hover_nav;
    int old_hdr = g_shelf.hover_hdr;

    g_shelf.hover_idx = -1;
    g_shelf.hover_clip = false;
    g_shelf.hover_del = false;
    g_shelf.hover_nav = 0;
    g_shelf.hover_hdr = 0;

    if (!g_shelf.drop_cue) {
        int hdr_h = shelf_px(&g_shelf, 40.f);
        int view_l, view_r;
        shelf_view_bounds(&view_l, &view_r);
        if (PtInRect(&g_shelf.btn_dir_rc, pt)) {
            g_shelf.hover_hdr = 1;
        } else if (PtInRect(&g_shelf.btn_clear_rc, pt)) {
            g_shelf.hover_hdr = 2;
        } else if (PtInRect(&g_shelf.btn_close_rc, pt)) {
            g_shelf.hover_hdr = 3;
        } else if (g_shelf.max_scroll > 0 && PtInRect(&g_shelf.prev_rc, pt)) {
            g_shelf.hover_nav = -1;
        } else if (g_shelf.max_scroll > 0 && PtInRect(&g_shelf.next_rc, pt)) {
            g_shelf.hover_nav = 1;
        } else if (pt.y >= hdr_h && pt.x >= view_l && pt.x < view_r) {
            for (int i = 0; i < g_shelf.count; i++) {
                if (PtInRect(&g_shelf.items[i].card_rc, pt)) {
                    g_shelf.hover_idx = i;
                    if (PtInRect(&g_shelf.items[i].clip_rc, pt))
                        g_shelf.hover_clip = true;
                    else if (PtInRect(&g_shelf.items[i].del_rc, pt))
                        g_shelf.hover_del = true;
                    break;
                }
            }
        }
    }

    if (old_idx != g_shelf.hover_idx || old_clip != g_shelf.hover_clip || old_del != g_shelf.hover_del ||
        old_nav != g_shelf.hover_nav || old_hdr != g_shelf.hover_hdr) {
        InvalidateRect(g_shelf.hwnd, NULL, FALSE);
        KillTimer(g_shelf.hwnd, TIMER_PREVIEW);
        if (g_shelf.hover_idx >= 0 && !g_shelf.hover_clip && !g_shelf.hover_del &&
            !g_shelf.hover_hdr && !g_shelf.hover_nav && !g_shelf.dragging && !g_shelf.in_menu) {
            if (g_shelf.preview_hwnd && IsWindowVisible(g_shelf.preview_hwnd))
                shelf_preview_show(&g_shelf, g_shelf.hover_idx);
            else
                SetTimer(g_shelf.hwnd, TIMER_PREVIEW, 280, NULL);
        } else {
            shelf_preview_hide(&g_shelf);
        }
    }
}

static void shelf_unpin_item(int idx)
{
    if (idx < 0 || idx >= g_shelf.count)
        return;
    ShelfItem *it = &g_shelf.items[idx];
    Img im = {0};
    if (!image_load(it->path, &im))
        return;

    RECT wr = {0};
    GetWindowRect(g_shelf.hwnd, &wr);
    int card_cx = wr.left + (it->card_rc.left + it->card_rc.right) / 2;
    int px = CLAMPI(card_cx - im.w / 2, (int)g_shelf.work_rc.left,
                    MAXI((int)g_shelf.work_rc.left, (int)g_shelf.work_rc.right - im.w));
    int py = CLAMPI(g_shelf.work_rc.top + g_shelf.bar_h + shelf_px(&g_shelf, 12.f),
                    (int)g_shelf.work_rc.top,
                    MAXI((int)g_shelf.work_rc.top, (int)g_shelf.work_rc.bottom - im.h));
    POINT at = {px, py};
    bool ok = pin_send(&im, &at);
    img_destroy(&im);
    if (ok) {
        shelf_remove_at(idx, true);
        if (g_shelf.count == 0)
            shelf_close();
    }
}

static void shelf_copy_item(int idx)
{
    if (idx < 0 || idx >= g_shelf.count)
        return;
    Img im = {0};
    if (!image_load(g_shelf.items[idx].path, &im))
        return;
    if (clip_put_image(g_shelf.hwnd, im.px, im.w, im.w, im.h))
        shelf_flash_toast(T(SH_COPIED));
    img_destroy(&im);
}

static void shelf_save_item(int idx)
{
    if (idx < 0 || idx >= g_shelf.count)
        return;
    Img im = {0};
    if (!image_load(g_shelf.items[idx].path, &im))
        return;
    WCHAR path[MAX_PATH * 2];
    RECT wr = {0};
    GetWindowRect(g_shelf.hwnd, &wr);
    RECT cr = g_shelf.items[idx].card_rc;
    int cx = wr.left + (cr.left + cr.right) / 2;
    int cy = wr.top + (cr.top + cr.bottom) / 2;
    g_shelf.in_menu = true;
    bool named = save_dialog(path, COUNTOF(path), cx, cy);
    bool ok = named && image_save(path, im.px, im.w, im.w, im.h);
    g_shelf.in_menu = false;
    img_destroy(&im);
    if (named)
        shelf_flash_toast(ok ? T(SH_SAVED) : T(SH_SAVE_FAILED));
}

static void shelf_ocr_item(int idx)
{
    if (idx < 0 || idx >= g_shelf.count)
        return;
    Img im = {0};
    if (!image_load(g_shelf.items[idx].path, &im))
        return;
    RECT wr = {0};
    GetWindowRect(g_shelf.hwnd, &wr);
    RECT cr = g_shelf.items[idx].card_rc;
    RECT beside = {wr.left + cr.left, wr.top + cr.top, wr.left + cr.right, wr.top + cr.bottom};
    ocr_picture(im.px, im.w, im.h, beside, NULL);
    img_destroy(&im);
}

static void shelf_clear_all(void)
{
    while (g_shelf.count > 0)
        shelf_remove_at(g_shelf.count - 1, true);
    shelf_close();
}

static void shelf_context_menu(POINT screen_pt)
{
    POINT client_pt = screen_pt;
    ScreenToClient(g_shelf.hwnd, &client_pt);
    int idx = -1;
    int view_l, view_r;
    shelf_view_bounds(&view_l, &view_r);
    if (client_pt.x >= view_l && client_pt.x < view_r) {
        for (int i = 0; i < g_shelf.count; i++) {
            if (PtInRect(&g_shelf.items[i].card_rc, client_pt)) {
                idx = i;
                break;
            }
        }
    }

    ocr_refresh(NULL);
    HMENU m = CreatePopupMenu();
    if (!m)
        return;
    if (idx >= 0) {
        AppendMenuW(m, MF_STRING, CM_UNPIN, T(SH_UNPIN));
        AppendMenuW(m, MF_STRING, CM_COPY, T(SH_COPY));
        AppendMenuW(m, MF_STRING, CM_SAVE, T(SH_SAVE));
        if (ocr_there)
            AppendMenuW(m, MF_STRING, CM_OCR, T(SH_OCR));
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        AppendMenuW(m, MF_STRING, CM_OPEN_DIR, T(SH_OPEN_DIR));
        AppendMenuW(m, MF_STRING, CM_REMOVE, T(SH_REMOVE));
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        AppendMenuW(m, MF_STRING, CM_CLEAR_ALL, T(SH_CLEAR_ALL));
    } else {
        AppendMenuW(m, MF_STRING, CM_OPEN_DIR, T(SH_OPEN_DIR));
        if (g_shelf.count > 0)
            AppendMenuW(m, MF_STRING, CM_CLEAR_ALL, T(SH_CLEAR_ALL));
    }

    g_shelf.in_menu = true;
    KillTimer(g_shelf.hwnd, TIMER_HIDE);
    KillTimer(g_shelf.hwnd, TIMER_PREVIEW);
    shelf_preview_hide(&g_shelf);
    SetForegroundWindow(g_shelf.hwnd);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, screen_pt.x, screen_pt.y,
                             0, g_shelf.hwnd, NULL);
    DestroyMenu(m);
    PostMessageW(g_shelf.hwnd, WM_NULL, 0, 0);
    g_shelf.in_menu = false;

    switch (cmd) {
    case CM_UNPIN:
        shelf_unpin_item(idx);
        break;
    case CM_COPY:
        shelf_copy_item(idx);
        break;
    case CM_SAVE:
        shelf_save_item(idx);
        break;
    case CM_OCR:
        shelf_ocr_item(idx);
        break;
    case CM_OPEN_DIR:
        if (idx >= 0)
            shell_reveal_file(g_shelf.items[idx].path);
        else if (g_shelf.cache_dir[0])
            shell_open(g_shelf.cache_dir, NULL);
        break;
    case CM_REMOVE:
        shelf_remove_at(idx, true);
        if (g_shelf.count == 0)
            shelf_close();
        break;
    case CM_CLEAR_ALL:
        shelf_clear_all();
        break;
    }

    if (!g_shelf.pinned_open && !g_shelf.drop_cue && !cursor_in_shelf_area())
        SetTimer(g_shelf.hwnd, TIMER_HIDE, 400, NULL);
}

static LRESULT shelf_handle_copydata(const COPYDATASTRUCT *cd)
{
    if (!cd)
        return 0;
    if (cd->dwData == IPC_SHELF_ADD_PIXELS) {
        if (!cd->lpData || cd->cbData < sizeof(ShelfPixWire) || cd->cbData > SHELF_WIRE_LIMIT)
            return 0;
        const ShelfPixWire *w = cd->lpData;
        if (w->w <= 0 || w->h <= 0 || sizeof *w + (uint64_t)w->w * (uint64_t)w->h * 4 != cd->cbData)
            return 0;
        WCHAR path[MAX_PATH];
        if (!shelf_make_png_path(path, COUNTOF(path)))
            return 0;
        if (!image_save(path, w->pixels, w->w, w->w, w->h))
            return 0;
        if (!shelf_insert_item(path, w->pixels, w->w, w->h))
            return 0;
        g_shelf.drop_cue = false;
        if (w->auto_peek) {
            POINT pt = {0, 0};
            GetCursorPos(&pt);
            bool keep_pinned = IsWindowVisible(g_shelf.hwnd) && g_shelf.target_expand > 0.f && g_shelf.pinned_open;
            shelf_open_on(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), !keep_pinned, keep_pinned);
        } else if (IsWindowVisible(g_shelf.hwnd)) {
            shelf_layout(&g_shelf);
            shelf_position_window(true);
        }
        return 1;
    }
    if (cd->dwData == IPC_SHELF_CONFIG && cd->lpData && cd->cbData == sizeof(ShelfConfigWire)) {
        const ShelfConfigWire *cfg = cd->lpData;
        int nmax = CLAMPI(cfg->max_items, 5, 100);
        bool theme_changed = g_shelf.theme != cfg->theme;
        g_shelf.max_items = nmax;
        g_shelf.theme = cfg->theme;
        Config latest;
        config_load(&latest);
        shelf_set_hotkey_hint(&latest);
        shelf_prune_limit();
        if (theme_changed || IsWindowVisible(g_shelf.hwnd)) {
            shelf_layout(&g_shelf);
            if (IsWindowVisible(g_shelf.hwnd))
                shelf_position_window(true);
        }
        return 1;
    }
    if (cd->dwData == IPC_SHELF_TOGGLE) {
        if (IsWindowVisible(g_shelf.hwnd) && g_shelf.target_expand > 0.f) {
            shelf_close();
        } else {
            POINT pt = {0, 0};
            GetCursorPos(&pt);
            shelf_open_on(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), false, true);
        }
        return 1;
    }
    if (cd->dwData == IPC_SHELF_PIN_DRAG && cd->lpData && cd->cbData == sizeof(ShelfDragWire)) {
        const ShelfDragWire *dw = cd->lpData;
        if (dw->active) {
            g_shelf.drop_cue = true;
            POINT pt = {dw->x, dw->y};
            shelf_open_on(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), false, false);
        } else if (g_shelf.drop_cue) {
            g_shelf.drop_cue = false;
            shelf_close();
        }
        return 1;
    }
    return 0;
}

static int g_down_nav = 0;
static int g_down_hdr = 0;
static int g_down_clip = -1;
static int g_down_del = -1;

static LRESULT CALLBACK shelf_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        EndPaint(h, &ps);
        if (IsWindowVisible(h))
            shelf_present(&g_shelf);
        return 0;
    }
    case WM_PRINTCLIENT:
        shelf_paint(&g_shelf, (HDC)wp);
        return 0;
    case WM_SETTINGCHANGE:
        if (lp && !lstrcmpW((const WCHAR *)lp, L"ImmersiveColorSet")) {
            shelf_layout(&g_shelf);
            InvalidateRect(h, NULL, FALSE);
            if (g_shelf.preview_hwnd && IsWindowVisible(g_shelf.preview_hwnd))
                InvalidateRect(g_shelf.preview_hwnd, NULL, FALSE);
        }
        return 0;
    case WM_DISPLAYCHANGE:
        shelf_rebuild_edges();
        if (IsWindowVisible(h) && g_shelf.target_expand > 0.f)
            shelf_open_on(g_shelf.active_mon, false, g_shelf.pinned_open);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorW(NULL, (g_shelf.hover_idx >= 0 || g_shelf.hover_nav || g_shelf.hover_hdr) ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE: {
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (GetCapture() == h && g_shelf.drag_idx >= 0 && g_shelf.drag_idx < g_shelf.count) {
            int dx = pt.x - g_shelf.drag_start.x;
            int dy = pt.y - g_shelf.drag_start.y;
            if (dx < 0)
                dx = -dx;
            if (dy > shelf_px(&g_shelf, 12.f) && dy >= dx) {
                int idx = g_shelf.drag_idx;
                g_shelf.drag_idx = -1;
                ReleaseCapture();
                shelf_preview_hide(&g_shelf);
                KillTimer(h, TIMER_HIDE);
                KillTimer(h, TIMER_PEEK);
                KillTimer(h, TIMER_PREVIEW);
                g_shelf.dragging = true;
                shelf_ole_drag_file(g_shelf.items[idx].path);
                g_shelf.items[idx].drag_tick = GetTickCount();
                g_shelf.dragging = false;
                if (!g_shelf.pinned_open && !cursor_in_shelf_area())
                    SetTimer(h, TIMER_HIDE, 450, NULL);
                return 0;
            }
            return 0;
        }
        TRACKMOUSEEVENT tme = {sizeof tme, TME_LEAVE, h, 0};
        TrackMouseEvent(&tme);
        KillTimer(h, TIMER_HIDE);
        KillTimer(h, TIMER_PEEK);
        shelf_update_hover(pt);
        return 0;
    }
    case WM_MOUSELEAVE:
        g_shelf.hover_idx = -1;
        g_shelf.hover_clip = false;
        g_shelf.hover_del = false;
        g_shelf.hover_nav = 0;
        g_shelf.hover_hdr = 0;
        KillTimer(h, TIMER_PREVIEW);
        InvalidateRect(h, NULL, FALSE);
        if (!g_shelf.pinned_open && !g_shelf.drop_cue && !g_shelf.dragging && !g_shelf.in_menu)
            SetTimer(h, TIMER_HIDE, 480, NULL);
        return 0;
    case WM_LBUTTONDOWN: {
        if (g_shelf.drop_cue)
            return 0;
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        shelf_update_hover(pt);
        g_shelf.drag_idx = -1;
        g_down_nav = 0;
        g_down_hdr = 0;
        g_down_clip = -1;
        g_down_del = -1;
        if (g_shelf.hover_hdr) {
            g_down_hdr = g_shelf.hover_hdr;
        } else if (g_shelf.hover_nav) {
            g_down_nav = g_shelf.hover_nav;
        } else if (g_shelf.hover_idx >= 0) {
            if (g_shelf.hover_clip)
                g_down_clip = g_shelf.hover_idx;
            else if (g_shelf.hover_del)
                g_down_del = g_shelf.hover_idx;
            else
                g_shelf.drag_idx = g_shelf.hover_idx;
        }
        g_shelf.drag_start = pt;
        SetCapture(h);
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int drag_idx = g_shelf.drag_idx;
        int down_nav = g_down_nav;
        int down_hdr = g_down_hdr;
        int down_clip = g_down_clip;
        int down_del = g_down_del;
        g_shelf.drag_idx = -1;
        g_down_nav = 0;
        g_down_hdr = 0;
        g_down_clip = -1;
        g_down_del = -1;
        if (GetCapture() == h)
            ReleaseCapture();
        if (g_shelf.drop_cue)
            return 0;
        if (down_hdr == 1 && PtInRect(&g_shelf.btn_dir_rc, pt)) {
            if (g_shelf.cache_dir[0])
                shell_open(g_shelf.cache_dir, NULL);
        } else if (down_hdr == 2 && PtInRect(&g_shelf.btn_clear_rc, pt)) {
            shelf_clear_all();
        } else if (down_hdr == 3 && PtInRect(&g_shelf.btn_close_rc, pt)) {
            shelf_close();
        } else if (down_nav && ((down_nav < 0 && PtInRect(&g_shelf.prev_rc, pt)) ||
                                (down_nav > 0 && PtInRect(&g_shelf.next_rc, pt)))) {
            int step = shelf_px(&g_shelf, 220.f);
            g_shelf.scroll_x = CLAMPI(g_shelf.scroll_x + down_nav * step, 0, g_shelf.max_scroll);
            shelf_layout(&g_shelf);
            shelf_update_hover(pt);
            InvalidateRect(h, NULL, FALSE);
        } else if (down_clip >= 0 && down_clip < g_shelf.count &&
                   PtInRect(&g_shelf.items[down_clip].clip_rc, pt)) {
            shelf_unpin_item(down_clip);
        } else if (down_del >= 0 && down_del < g_shelf.count &&
                   PtInRect(&g_shelf.items[down_del].del_rc, pt)) {
            shelf_remove_at(down_del, true);
            if (g_shelf.count == 0)
                shelf_close();
            else
                shelf_update_hover(pt);
        } else if (drag_idx >= 0 && drag_idx < g_shelf.count &&
                   PtInRect(&g_shelf.items[drag_idx].card_rc, pt)) {
            shelf_copy_item(drag_idx);
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        g_shelf.drag_idx = -1;
        g_down_nav = 0;
        g_down_hdr = 0;
        g_down_clip = -1;
        g_down_del = -1;
        return 0;
    case WM_MOUSEWHEEL: {
        if (g_shelf.max_scroll <= 0)
            return 0;
        int d = GET_WHEEL_DELTA_WPARAM(wp);
        int step = shelf_px(&g_shelf, 90.f);
        g_shelf.scroll_x = CLAMPI(g_shelf.scroll_x - (d > 0 ? step : -step), 0, g_shelf.max_scroll);
        shelf_layout(&g_shelf);
        shelf_preview_hide(&g_shelf);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_CONTEXTMENU: {
        if (g_shelf.drop_cue)
            return 0;
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (pt.x == -1 && pt.y == -1) {
            RECT wr;
            GetWindowRect(h, &wr);
            pt.x = (wr.left + wr.right) / 2;
            pt.y = wr.bottom;
        }
        shelf_context_menu(pt);
        return 0;
    }
    case WM_TIMER:
        if (wp == TIMER_ANIM) {
            float dt = 16.f / 160.f;
            if (g_shelf.target_expand > g_shelf.expand) {
                g_shelf.expand = fminf(1.f, g_shelf.expand + dt);
                shelf_position_window(false);
                if (g_shelf.expand >= 1.f) {
                    g_shelf.animating = false;
                    KillTimer(h, TIMER_ANIM);
                }
            } else {
                g_shelf.expand = fmaxf(0.f, g_shelf.expand - dt);
                if (g_shelf.expand <= 0.f) {
                    g_shelf.animating = false;
                    KillTimer(h, TIMER_ANIM);
                    ShowWindow(h, SW_HIDE);
                    shelf_sync_edges_visibility();
                    SetTimer(h, TIMER_IDLE, 20000, NULL);
                } else {
                    shelf_position_window(false);
                }
            }
            return 0;
        }
        if (wp == TIMER_HIDE) {
            KillTimer(h, TIMER_HIDE);
            if (!g_shelf.pinned_open && !g_shelf.drop_cue && !g_shelf.dragging && !g_shelf.in_menu &&
                !cursor_in_shelf_area())
                shelf_close();
            return 0;
        }
        if (wp == TIMER_PEEK) {
            KillTimer(h, TIMER_PEEK);
            if (!g_shelf.pinned_open && !g_shelf.drop_cue && !g_shelf.dragging && !g_shelf.in_menu &&
                !cursor_in_shelf_area())
                shelf_close();
            return 0;
        }
        if (wp == TIMER_PREVIEW) {
            KillTimer(h, TIMER_PREVIEW);
            if (g_shelf.hover_idx >= 0 && !g_shelf.hover_clip && !g_shelf.hover_del &&
                !g_shelf.hover_hdr && !g_shelf.hover_nav)
                shelf_preview_show(&g_shelf, g_shelf.hover_idx);
            return 0;
        }
        if (wp == TIMER_TOAST) {
            KillTimer(h, TIMER_TOAST);
            g_shelf.toast[0] = 0;
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        if (wp == TIMER_IDLE) {
            KillTimer(h, TIMER_IDLE);
            if (!IsWindowVisible(h) && g_shelf.expand <= 0.f) {
                for (int i = 0; i < g_shelf.count; i++)
                    shelf_free_item(&g_shelf.items[i]);
                img_destroy(&g_shelf.buf);
                img_destroy(&g_shelf.preview_img);
                img_destroy(&g_shelf.preview_buf);
                SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
            }
            return 0;
        }
        return 0;
    case WM_COPYDATA:
        return shelf_handle_copydata((const COPYDATASTRUCT *)lp);
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        if (g_shelf.fg_hook) {
            UnhookWinEvent(g_shelf.fg_hook);
            g_shelf.fg_hook = NULL;
        }
        shelf_destroy_edges();
        if (g_shelf.preview_hwnd) {
            DestroyWindow(g_shelf.preview_hwnd);
            g_shelf.preview_hwnd = NULL;
        }
        shelf_preview_hide(&g_shelf);
        for (int i = 0; i < g_shelf.count; i++)
            shelf_free_item(&g_shelf.items[i]);
        mem_free(g_shelf.items);
        g_shelf.items = NULL;
        g_shelf.count = g_shelf.cap = 0;
        img_destroy(&g_shelf.buf);
        if (g_shelf.ready_ev) {
            CloseHandle(g_shelf.ready_ev);
            g_shelf.ready_ev = NULL;
        }
        if (g_shelf.mutex) {
            CloseHandle(g_shelf.mutex);
            g_shelf.mutex = NULL;
        }
        shelf_ole_uninit();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static LRESULT CALLBACK preview_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        EndPaint(h, &ps);
        if (IsWindowVisible(h))
            shelf_preview_present(&g_shelf);
        return 0;
    }
    case WM_PRINTCLIENT:
        shelf_preview_paint(&g_shelf, (HDC)wp);
        return 0;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT tme = {sizeof tme, TME_LEAVE, h, 0};
        TrackMouseEvent(&tme);
        if (g_shelf.hwnd)
            KillTimer(g_shelf.hwnd, TIMER_HIDE);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_shelf.hwnd && !g_shelf.pinned_open && !g_shelf.drop_cue && !g_shelf.dragging && !g_shelf.in_menu)
            SetTimer(g_shelf.hwnd, TIMER_HIDE, 480, NULL);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

int shelf_main(HINSTANCE inst, int argc, WCHAR **argv)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_shelf.mutex = CreateMutexW(NULL, TRUE, SHELF_MUTEX);
    bool dup = g_shelf.mutex && GetLastError() == ERROR_ALREADY_EXISTS;

    bool start_toggle = argc > 2 && arg_eq(argv[2], L"--toggle");
    bool start_drop = argc > 2 && arg_eq(argv[2], L"--drop");
    if (dup) {
        HWND w = FindWindowW(SHELF_CLASS, NULL);
        if (w && start_toggle) {
            COPYDATASTRUCT cd = {IPC_SHELF_TOGGLE, 0, NULL};
            SendMessageTimeoutW(w, WM_COPYDATA, 0, (LPARAM)&cd, SMTO_ABORTIFHUNG, 500, NULL);
        }
        if (g_shelf.mutex)
            CloseHandle(g_shelf.mutex);
        return 0;
    }

    shelf_ole_init();
    Config cfg;
    config_load(&cfg);
    if (!cfg.shelf_enabled) {
        if (g_shelf.mutex)
            CloseHandle(g_shelf.mutex);
        shelf_ole_uninit();
        return 0;
    }

    g_shelf.inst = inst;
    g_shelf.max_items = CLAMPI(cfg.shelf_max_items, 5, 100);
    g_shelf.theme = cfg.theme;
    shelf_set_hotkey_hint(&cfg);
    g_shelf.hover_idx = -1;
    g_shelf.drag_idx = -1;
    g_shelf.preview_idx = -1;
    g_shelf.dwm_dark = -1;
    g_shelf.preview_dwm_dark = -1;
    ocr_refresh(NULL);
    shelf_cache_dir(g_shelf.cache_dir, COUNTOF(g_shelf.cache_dir));
    shelf_scan_cache();

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = shelf_proc;
    wc.hInstance = inst;
    wc.lpszClassName = SHELF_CLASS;
    if (!RegisterClassW(&wc))
        return 1;

    wc.lpfnWndProc = edge_proc;
    wc.lpszClassName = SHELF_EDGE_CLASS;
    RegisterClassW(&wc);

    wc.lpfnWndProc = preview_proc;
    wc.lpszClassName = SHELF_PREVIEW_CLASS;
    RegisterClassW(&wc);

    g_shelf.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED,
                                   SHELF_CLASS, L"CapGo", WS_POPUP, 0, 0, 1, 1, NULL, NULL, inst, NULL);
    if (!g_shelf.hwnd)
        return 1;
    int corner_off = 1; /* DWMWCP_DONOTROUND: SDF layer supplies custom 0 0 18px 18px corners */
    DwmSetWindowAttribute(g_shelf.hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner_off, sizeof corner_off);

    g_shelf.preview_hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED,
                                           SHELF_PREVIEW_CLASS, L"", WS_POPUP, 0, 0, 1, 1,
                                           NULL, NULL, inst, NULL);
    if (g_shelf.preview_hwnd)
        DwmSetWindowAttribute(g_shelf.preview_hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner_off, sizeof corner_off);
    shelf_sync_dwm(&g_shelf);

    g_shelf.fg_hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL,
                                      shelf_fg_hook, 0, 0, WINEVENT_OUTOFCONTEXT);
    shelf_rebuild_edges();

    g_shelf.ready_ev = CreateEventW(NULL, TRUE, TRUE, SHELF_READY_EVENT);
    if (g_shelf.ready_ev)
        SetEvent(g_shelf.ready_ev);

    if (start_toggle) {
        POINT pt = {0, 0};
        GetCursorPos(&pt);
        shelf_open_on(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), false, true);
    } else if (start_drop && (GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
        POINT pt = {0, 0};
        GetCursorPos(&pt);
        g_shelf.drop_cue = true;
        shelf_open_on(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), false, false);
    }

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

/* ---- daemon-side helpers ------------------------------------------------- */

static bool shelf_spawn_helper(const WCHAR *arg)
{
    WCHAR exe[MAX_PATH];
    if (!GetModuleFileNameW(NULL, exe, COUNTOF(exe)))
        return false;
    Str cmd = {0};
    str_add_quoted(&cmd, exe);
    str_add(&cmd, L" --shelf");
    if (arg && arg[0]) {
        str_add(&cmd, L" ");
        str_add(&cmd, arg);
    }
    STARTUPINFOW si = {sizeof si};
    si.dwFlags = STARTF_FORCEOFFFEEDBACK;
    PROCESS_INFORMATION pi;
    bool ok = cmd.p && CreateProcessW(exe, cmd.p, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
    str_free(&cmd);
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    return ok;
}

void shelf_sync_config(bool enabled, int max_items, int theme, bool once)
{
    HWND hw = FindWindowW(SHELF_CLASS, NULL);
    if (!enabled || once) {
        if (hw)
            PostMessageW(hw, WM_CLOSE, 0, 0);
        return;
    }
    if (hw) {
        ShelfConfigWire cfg = {CLAMPI(max_items, 5, 100), theme};
        COPYDATASTRUCT cd = {IPC_SHELF_CONFIG, sizeof cfg, &cfg};
        DWORD_PTR res = 0;
        SendMessageTimeoutW(hw, WM_COPYDATA, 0, (LPARAM)&cd, SMTO_ABORTIFHUNG, 300, &res);
    } else {
        shelf_spawn_helper(NULL);
    }
}

void shelf_shutdown(void)
{
    HWND hw = FindWindowW(SHELF_CLASS, NULL);
    if (hw)
        PostMessageW(hw, WM_CLOSE, 0, 0);
}

void shelf_toggle(bool enabled, int max_items, int theme)
{
    (void)max_items;
    (void)theme;
    if (!enabled)
        return;
    HWND hw = FindWindowW(SHELF_CLASS, NULL);
    if (hw) {
        COPYDATASTRUCT cd = {IPC_SHELF_TOGGLE, 0, NULL};
        DWORD_PTR res = 0;
        SendMessageTimeoutW(hw, WM_COPYDATA, 0, (LPARAM)&cd, SMTO_ABORTIFHUNG, 500, &res);
    } else {
        shelf_spawn_helper(L"--toggle");
    }
}

typedef struct {
    DWORD size;
    int max_items;
    int theme;
    ShelfPixWire *wire;
} ShelfAddJob;

static SRWLOCK g_add_lock = SRWLOCK_INIT;

static DWORD WINAPI shelf_add_thread(void *param)
{
    ShelfAddJob *job = param;
    AcquireSRWLockExclusive(&g_add_lock);

    HWND hw = FindWindowW(SHELF_CLASS, NULL);
    if (!hw) {
        HANDLE ev = CreateEventW(NULL, TRUE, FALSE, SHELF_READY_EVENT);
        if (shelf_spawn_helper(NULL) && ev) {
            for (int i = 0; i < 40 && !(hw = FindWindowW(SHELF_CLASS, NULL)); i++)
                WaitForSingleObject(ev, 50);
        }
        if (ev)
            CloseHandle(ev);
    }
    if (hw) {
        ShelfConfigWire cfg = {CLAMPI(job->max_items, 5, 100), job->theme};
        COPYDATASTRUCT ccd = {IPC_SHELF_CONFIG, sizeof cfg, &cfg};
        DWORD_PTR res = 0;
        SendMessageTimeoutW(hw, WM_COPYDATA, 0, (LPARAM)&ccd, SMTO_ABORTIFHUNG, 500, &res);

        COPYDATASTRUCT pcd = {IPC_SHELF_ADD_PIXELS, job->size, job->wire};
        SendMessageTimeoutW(hw, WM_COPYDATA, 0, (LPARAM)&pcd, SMTO_ABORTIFHUNG, 5000, &res);
    }

    ReleaseSRWLockExclusive(&g_add_lock);
    mem_free(job->wire);
    mem_free(job);
    return 0;
}

bool shelf_add_pixels(const uint32_t *px, int stride, int w, int h, bool auto_peek,
                      bool enabled, int max_items, int theme)
{
    if (!enabled || !px || w <= 0 || h <= 0 || stride < w)
        return false;
    uint64_t bytes = sizeof(ShelfPixWire) + (uint64_t)w * (uint64_t)h * 4;
    if (bytes > SHELF_WIRE_LIMIT)
        return false;
    ShelfAddJob *job = mem_alloc(sizeof *job);
    ShelfPixWire *wire = mem_alloc((size_t)bytes);
    if (!job || !wire) {
        mem_free(wire);
        mem_free(job);
        return false;
    }
    wire->w = w;
    wire->h = h;
    wire->auto_peek = auto_peek ? 1 : 0;
    for (int y = 0; y < h; y++)
        memcpy(wire->pixels + (size_t)y * (size_t)w, px + (size_t)y * (size_t)stride, (size_t)w * 4);
    job->size = (DWORD)bytes;
    job->max_items = max_items;
    job->theme = theme;
    job->wire = wire;

    HANDLE th = CreateThread(NULL, 0, shelf_add_thread, job, 0, NULL);
    if (!th) {
        mem_free(wire);
        mem_free(job);
        return false;
    }
    CloseHandle(th);
    return true;
}

bool shelf_pin_drag_check(POINT screen_pt, const RECT *pin_rc, bool dragging, bool enabled)
{
    static bool was_in;
    static HMONITOR last_mon;
    static bool drop_spawned;

    if (!dragging || !enabled) {
        drop_spawned = false;
        if (was_in) {
            was_in = false;
            last_mon = NULL;
            HWND hw = FindWindowW(SHELF_CLASS, NULL);
            if (hw) {
                ShelfDragWire dw = {0, 0, 0};
                COPYDATASTRUCT cd = {IPC_SHELF_PIN_DRAG, sizeof dw, &dw};
                DWORD_PTR res = 0;
                SendMessageTimeoutW(hw, WM_COPYDATA, 0, (LPARAM)&cd, SMTO_ABORTIFHUNG, 80, &res);
            }
        }
        return false;
    }

    HMONITOR mon = MonitorFromPoint(screen_pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof mi};
    bool in_zone = false;
    if (mon && GetMonitorInfoW(mon, &mi) && !point_has_top_neighbor(mon, &mi.rcMonitor)) {
        float sc = dpi_scale_of(mon);
        if (sc < 1.f)
            sc = 1.f;
        int w = mi.rcWork.right - mi.rcWork.left;
        int margin = w * 10 / 100;
        int check_x = pin_rc ? (pin_rc->left + pin_rc->right) / 2 : screen_pt.x;
        bool in_x = check_x >= mi.rcWork.left + margin && check_x < mi.rcWork.right - margin;
        bool by_cursor = screen_pt.y <= mi.rcWork.top + (int)lroundf(48.f * sc);
        bool by_pin = pin_rc && pin_rc->top <= mi.rcWork.top + 8 &&
                      screen_pt.y <= mi.rcWork.top + (int)lroundf(200.f * sc);
        in_zone = in_x && (by_cursor || by_pin);
    }

    if (in_zone != was_in || (in_zone && mon != last_mon)) {
        was_in = in_zone;
        last_mon = mon;
        HWND hw = FindWindowW(SHELF_CLASS, NULL);
        if (hw) {
            ShelfDragWire dw = {in_zone ? 1 : 0, screen_pt.x, screen_pt.y};
            COPYDATASTRUCT cd = {IPC_SHELF_PIN_DRAG, sizeof dw, &dw};
            DWORD_PTR res = 0;
            SendMessageTimeoutW(hw, WM_COPYDATA, 0, (LPARAM)&cd, SMTO_ABORTIFHUNG, 80, &res);
        } else if (in_zone && !drop_spawned) {
            drop_spawned = true;
            shelf_spawn_helper(L"--drop");
        }
    }
    return in_zone;
}
