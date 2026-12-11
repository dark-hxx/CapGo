/* Always-on edge ruler: tick bars along the top and left of the monitor under
 * the mouse. They are layered, take no focus or clicks, and stay out of
 * captures so screenshots do not include them. */
#include "ruler_win.h"
#include "ruler.h"
#include <dwmapi.h>
#include <math.h>
#include <xmmintrin.h>

extern const uint32_t *ui_pal;
extern const uint32_t kPalDark[];

#define BAR_CLASS L"CapGo.edge-ruler"
#ifndef BAR_CAPTURE_EXCLUDE /* 0 in a test build, so a screenshot can show the bars */
#define BAR_CAPTURE_EXCLUDE 0x11 /* WDA_EXCLUDEFROMCAPTURE */
#endif
#define CROSS_TIMER 1
#define CROSS_MS 16
#define LABEL_DELAY_MS 260
#define LOUPE_PIXELS 15
#define LOUPE_REFRESH_MS 150

enum { BAR_TOP = 1, BAR_LEFT = 2, BAR_CROSS_H = 3, BAR_CROSS_V = 4, BAR_LABEL = 5, BAR_LOUPE = 6 };

typedef struct {
    COLORREF bar_bg;
    COLORREF bar_border;
    COLORREF tick_minor;
    COLORREF tick_major;
    COLORREF numeral;
} RulerPal;

static HWND g_top, g_left, g_cross_h, g_cross_v, g_label, g_loupe;
static RECT g_monitor;
static float g_scale = 1.0f;
static int g_bar = 28;
static int g_left_w = 40;
static int g_font_h;
static int g_hud_font_h;
static HFONT g_font;
static HFONT g_hud_font;
static bool g_cross_shown;
static bool g_want_bars;  /* the tick bars are on */
static bool g_want_cross; /* the crosshair is on, whether or not the bars are */
static LONG g_cross_x = -1000000, g_cross_y = -1000000;
static uint32_t g_cross_color = 0x2563EB;
static int g_label_w, g_label_h, g_label_x, g_label_y;
static WCHAR g_label_text[48];
static uint32_t g_label_rgb;
static bool g_label_has_rgb;
static bool g_label_shown;
static bool g_loupe_shown;
static int g_loupe_zoom = 7;
static int g_loupe_size, g_loupe_x, g_loupe_y;
static POINT g_loupe_at = {-1000000, -1000000};
static DWORD g_loupe_refresh;
static DWORD g_still_at;
static Img g_label_buf;
static Img g_loupe_buf;

static void cross_track(void);

static int iround(float v)
{
    return (int)lroundf(v);
}

static float rw_sqrtf(float x)
{
    return x > 0.f ? _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))) : 0.f;
}

static uint32_t rw_blend_premul(uint32_t rgb, int alpha)
{
    if (alpha <= 0)
        return 0;
    if (alpha >= 255)
        return 0xFF000000u | (rgb & 0x00FFFFFFu);
    int r = (((rgb >> 16) & 255) * alpha + 127) / 255;
    int g = (((rgb >> 8) & 255) * alpha + 127) / 255;
    int b = ((rgb & 255) * alpha + 127) / 255;
    return ((uint32_t)alpha << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static uint32_t rw_mix_rgb(uint32_t a, uint32_t b, int t255)
{
    int it = 255 - t255;
    int r = (((a >> 16) & 255) * it + ((b >> 16) & 255) * t255 + 127) / 255;
    int g = (((a >> 8) & 255) * it + ((b >> 8) & 255) * t255 + 127) / 255;
    int bl = ((a & 255) * it + (b & 255) * t255 + 127) / 255;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

static float rw_sdf_rrect(float px, float py, float w, float h, float rad)
{
    float hx = w * 0.5f, hy = h * 0.5f;
    float ax = px - hx, ay = py - hy;
    if (ax < 0.f) ax = -ax;
    if (ay < 0.f) ay = -ay;
    float qx = ax - (hx - rad), qy = ay - (hy - rad);
    float mx = qx > 0.f ? qx : 0.f, my = qy > 0.f ? qy : 0.f;
    float mxy = qx > qy ? qx : qy;
    if (mxy > 0.f) mxy = 0.f;
    return rw_sqrtf(mx * mx + my * my) + mxy - rad;
}

/* Finalize an ARGB DIB rendered with GDI into premultiplied rounded-rect alpha for ULW_ALPHA. */
static void sdf_finish_ulw(Img *img, float rad, uint32_t border_rgb, int inner_alpha)
{
    if (!img || !img->px || img->w <= 0 || img->h <= 0)
        return;
    GdiFlush();
    float w = (float)img->w, h = (float)img->h;
    float maxr = (w < h ? w : h) * 0.5f;
    if (rad > maxr) rad = maxr;
    for (int y = 0; y < img->h; y++) {
        uint32_t *row = img->px + (size_t)y * img->w;
        float py = (float)y + 0.5f;
        for (int x = 0; x < img->w; x++) {
            float d = rw_sdf_rrect((float)x + 0.5f, py, w, h, rad);
            if (d >= 0.5f) {
                row[x] = 0;
            } else if (d <= -1.5f) {
                row[x] = rw_blend_premul(row[x], inner_alpha);
            } else if (d <= -0.5f) {
                int bt = (int)lroundf((d + 1.5f) * 255.f);
                bt = CLAMPI(bt, 0, 255);
                uint32_t rgb = rw_mix_rgb(row[x] & 0x00FFFFFFu, border_rgb, bt);
                int a = inner_alpha + ((255 - inner_alpha) * bt + 127) / 255;
                row[x] = rw_blend_premul(rgb, a);
            } else {
                int a = (int)lroundf((0.5f - d) * 255.f);
                a = CLAMPI(a, 0, 255);
                row[x] = rw_blend_premul(border_rgb, a);
            }
        }
    }
}

static void ulw_commit(HWND hwnd, const Img *img, int x, int y)
{
    if (!hwnd || !img || !img->dc)
        return;
    HDC screen = GetDC(NULL);
    POINT dst = {x, y};
    POINT src = {0, 0};
    SIZE sz = {img->w, img->h};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd, screen, &dst, &sz, img->dc, &src, 0, &bf, ULW_ALPHA);
    if (screen)
        ReleaseDC(NULL, screen);
}

static RulerPal ruler_pal(void)
{
    if (ui_pal == kPalDark) {
        return (RulerPal){
            .bar_bg = RGB(15, 23, 42),       /* #0F172A */
            .bar_border = RGB(51, 65, 85),   /* #334155 */
            .tick_minor = RGB(100, 116, 139),/* #64748B */
            .tick_major = RGB(96, 165, 250), /* #60A5FA */
            .numeral = RGB(203, 213, 225),   /* #CBD5E1 */
        };
    }
    return (RulerPal){
        .bar_bg = RGB(248, 250, 252),        /* #F8FAFC */
        .bar_border = RGB(203, 213, 225),    /* #CBD5E1 */
        .tick_minor = RGB(148, 163, 184),    /* #94A3B8 */
        .tick_major = RGB(37, 99, 235),      /* #2563EB */
        .numeral = RGB(71, 85, 105),         /* #475569 */
    };
}

static COLORREF cref(uint32_t c)
{
    return RGB((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

static void paint_top(HDC dc, int w, int h)
{
    RulerPal pal = ruler_pal();
    RECT all = {0, 0, w, h};
    HBRUSH bg = CreateSolidBrush(pal.bar_bg);
    FillRect(dc, &all, bg);
    DeleteObject(bg);

    int screen_w = g_monitor.right - g_monitor.left;
    int step = ruler_tick_step(1000, iround(90.0f * g_scale));
    int minor = step / 10;
    if (minor < 1)
        minor = 1;
    int major_len = iround(9.0f * g_scale);
    int minor_len = iround(5.0f * g_scale);
    if (major_len < 4)
        major_len = 4;
    if (minor_len < 2)
        minor_len = 2;
    if (major_len > h - 3)
        major_len = h - 3;
    if (minor_len > h - 3)
        minor_len = h - 3;

    /* Ticks anchor along the bottom screen-facing inner edge (above the y = h - 1 border). */
    int base_y = h - 2;
    HPEN tick = CreatePen(PS_SOLID, 1, pal.tick_minor);
    HPEN hot = CreatePen(PS_SOLID, 1, pal.tick_major);
    HGDIOBJ old = SelectObject(dc, tick);
    for (int v = 0; v < screen_w; v += minor) {
        MoveToEx(dc, v, base_y, NULL);
        LineTo(dc, v, base_y - minor_len);
    }
    SelectObject(dc, hot);
    for (int v = 0; v < screen_w; v += step) {
        MoveToEx(dc, v, base_y, NULL);
        LineTo(dc, v, base_y - major_len);
    }
    SelectObject(dc, old);
    DeleteObject(tick);
    DeleteObject(hot);

    HPEN edge = CreatePen(PS_SOLID, 1, pal.bar_border);
    HGDIOBJ oe = SelectObject(dc, edge);
    MoveToEx(dc, 0, h - 1, NULL);
    LineTo(dc, w, h - 1);
    SelectObject(dc, oe);
    DeleteObject(edge);

    HFONT font = g_font ? g_font : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HGDIOBJ of = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, pal.numeral);
    int box = iround(58.0f * g_scale);
    int txt_top = iround(2.0f * g_scale);
    int txt_bot = h - 1 - major_len;
    for (int v = 0; v < screen_w; v += step) {
        WCHAR t[16];
        wsprintfW(t, L"%d", v);
        int l = v - box / 2, r = l + box;
        UINT align = DT_CENTER;
        if (l < 2) {
            r = box + 2;
            l = 2;
            align = DT_LEFT;
        }
        if (r > w - 2) {
            l -= r - (w - 2);
            r = w - 2;
            align = DT_RIGHT;
        }
        if (l < 0)
            l = 0;
        RECT tr = {l, txt_top, r, txt_bot};
        DrawTextW(dc, t, -1, &tr, align | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
    }
    SelectObject(dc, of);
}

static void paint_left(HDC dc, int w, int h)
{
    RulerPal pal = ruler_pal();
    RECT all = {0, 0, w, h};
    HBRUSH bg = CreateSolidBrush(pal.bar_bg);
    FillRect(dc, &all, bg);
    DeleteObject(bg);

    int screen_h = g_monitor.bottom - g_monitor.top;
    int step = ruler_tick_step(1000, iround(90.0f * g_scale));
    int minor = step / 10;
    if (minor < 1)
        minor = 1;
    int major_len = iround(9.0f * g_scale);
    int minor_len = iround(5.0f * g_scale);
    if (major_len < 4)
        major_len = 4;
    if (minor_len < 2)
        minor_len = 2;
    if (major_len > w - 3)
        major_len = w - 3;
    if (minor_len > w - 3)
        minor_len = w - 3;

    /* Ticks anchor along the right screen-facing inner edge (left of the x = w - 1 border). */
    int base_x = w - 2;
    HPEN tick = CreatePen(PS_SOLID, 1, pal.tick_minor);
    HPEN hot = CreatePen(PS_SOLID, 1, pal.tick_major);
    HGDIOBJ old = SelectObject(dc, tick);
    for (int v = ((g_bar + minor - 1) / minor) * minor; v < screen_h; v += minor) {
        int y = v - g_bar;
        if (y < 0)
            continue;
        MoveToEx(dc, base_x, y, NULL);
        LineTo(dc, base_x - minor_len, y);
    }
    SelectObject(dc, hot);
    for (int v = ((g_bar + step - 1) / step) * step; v < screen_h; v += step) {
        int y = v - g_bar;
        if (y < 0)
            continue;
        MoveToEx(dc, base_x, y, NULL);
        LineTo(dc, base_x - major_len, y);
    }
    SelectObject(dc, old);
    DeleteObject(tick);
    DeleteObject(hot);

    HPEN edge = CreatePen(PS_SOLID, 1, pal.bar_border);
    HGDIOBJ oe = SelectObject(dc, edge);
    MoveToEx(dc, w - 1, 0, NULL);
    LineTo(dc, w - 1, h);
    SelectObject(dc, oe);
    DeleteObject(edge);

    HFONT font = g_font ? g_font : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HGDIOBJ of = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, pal.numeral);
    int pad = iround(3.0f * g_scale);
    int fh = g_font_h > 0 ? g_font_h : 11;
    int txt_r = w - 1 - major_len - pad;
    if (txt_r < pad + 4)
        txt_r = w - 1 - pad;
    for (int v = ((g_bar + step - 1) / step) * step; v < screen_h; v += step) {
        int y = v - g_bar;
        if (y < 0)
            continue;
        WCHAR t[16];
        wsprintfW(t, L"%d", v);
        RECT tr = {pad, y - fh / 2 - 1, txt_r, y + (fh + 1) / 2 + 1};
        DrawTextW(dc, t, -1, &tr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
    }
    SelectObject(dc, of);
}

static void paint_cross(HDC dc, int w, int h)
{
    HBRUSH b = CreateSolidBrush(cref(g_cross_color));
    RECT r = {0, 0, w, h};
    FillRect(dc, &r, b);
    DeleteObject(b);
}

static void label_update(void)
{
    if (!g_label || g_label_w <= 0 || g_label_h <= 0)
        return;
    if (g_label_buf.w != g_label_w || g_label_buf.h != g_label_h) {
        img_destroy(&g_label_buf);
        if (!img_create(&g_label_buf, g_label_w, g_label_h))
            return;
    }
    Surf s = surf_img(&g_label_buf, 0, 0);
    d_fill(&s, (RECT){0, 0, g_label_w, g_label_h}, 0x0F172Au);

    int pad_x = iround(10.0f * g_scale);
    int tx = pad_x;
    if (g_label_has_rgb) {
        int sw = iround(10.0f * g_scale);
        int sx = pad_x;
        int sy = (g_label_h - sw) / 2;
        d_fill(&s, (RECT){sx - 1, sy - 1, sx + sw + 1, sy + sw + 1}, 0x475569u);
        d_fill(&s, (RECT){sx, sy, sx + sw, sy + sw}, g_label_rgb);
        tx = sx + sw + iround(7.0f * g_scale);
    }

    HFONT font = g_hud_font ? g_hud_font : (g_font ? g_font : (HFONT)GetStockObject(DEFAULT_GUI_FONT));
    HGDIOBJ of = SelectObject(g_label_buf.dc, font);
    SetBkMode(g_label_buf.dc, TRANSPARENT);
    SetTextColor(g_label_buf.dc, RGB(248, 250, 252)); /* #F8FAFC */
    RECT tr = {tx, 0, g_label_w - pad_x, g_label_h};
    DrawTextW(g_label_buf.dc, g_label_text, -1, &tr,
              (g_label_has_rgb ? DT_LEFT : DT_CENTER) | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_NOCLIP);
    SelectObject(g_label_buf.dc, of);

    sdf_finish_ulw(&g_label_buf, 8.0f * g_scale, 0x334155u, 248);
    ulw_commit(g_label, &g_label_buf, g_label_x, g_label_y);
}

static void loupe_update(void)
{
    if (!g_loupe || g_loupe_size <= 0)
        return;
    int w = g_loupe_size, h = g_loupe_size;
    if (g_loupe_buf.w != w || g_loupe_buf.h != h) {
        img_destroy(&g_loupe_buf);
        if (!img_create(&g_loupe_buf, w, h))
            return;
    }
    Surf s = surf_img(&g_loupe_buf, 0, 0);
    d_fill(&s, (RECT){0, 0, w, h}, 0x0F172Au);

    int pad = iround(3.0f * g_scale);
    int zoom = g_loupe_zoom > 0 ? g_loupe_zoom : 1;
    int inner = w - pad * 2;
    int src_w = inner / zoom, src_h = inner / zoom;
    if (src_w < 1) src_w = 1;
    if (src_h < 1) src_h = 1;
    int gw = src_w * zoom, gh = src_h * zoom;
    int gx = (w - gw) / 2, gy = (h - gh) / 2;

    int sx = g_loupe_at.x - src_w / 2;
    int sy = g_loupe_at.y - src_h / 2;
    int dx = 0, dy = 0, cw = src_w, ch = src_h;
    if (sx < g_monitor.left) { dx = g_monitor.left - sx; sx = g_monitor.left; cw -= dx; }
    if (sy < g_monitor.top) { dy = g_monitor.top - sy; sy = g_monitor.top; ch -= dy; }
    if (sx + cw > g_monitor.right) cw = g_monitor.right - sx;
    if (sy + ch > g_monitor.bottom) ch = g_monitor.bottom - sy;
    if (cw > 0 && ch > 0) {
        HDC screen = GetDC(NULL);
        if (screen) {
            SetStretchBltMode(g_loupe_buf.dc, COLORONCOLOR);
            StretchBlt(g_loupe_buf.dc, gx + dx * zoom, gy + dy * zoom, cw * zoom, ch * zoom,
                       screen, sx, sy, cw, ch, SRCCOPY);
            ReleaseDC(NULL, screen);
        }
    }
    GdiFlush();

    if (zoom >= 4) {
        for (int x = 1; x < src_w; x++)
            d_fill_alpha(&s, (RECT){gx + x * zoom, gy, gx + x * zoom + 1, gy + gh}, 0x334155u, 110);
        for (int y = 1; y < src_h; y++)
            d_fill_alpha(&s, (RECT){gx, gy + y * zoom, gx + gw, gy + y * zoom + 1}, 0x334155u, 110);
    }

    int cx = gx + (src_w / 2) * zoom, cy = gy + (src_h / 2) * zoom;
    /* Subtle blue crosshair ticks inside the loupe leading to the inspected pixel. */
    d_fill_alpha(&s, (RECT){gx, cy + zoom / 2, cx - 1, cy + zoom / 2 + 1}, g_cross_color, 180);
    d_fill_alpha(&s, (RECT){cx + zoom + 1, cy + zoom / 2, gx + gw, cy + zoom / 2 + 1}, g_cross_color, 180);
    d_fill_alpha(&s, (RECT){cx + zoom / 2, gy, cx + zoom / 2 + 1, cy - 1}, g_cross_color, 180);
    d_fill_alpha(&s, (RECT){cx + zoom / 2, cy + zoom + 1, cx + zoom / 2 + 1, gy + gh}, g_cross_color, 180);
    /* Crisp outer white + inner accent frame on the target pixel. */
    d_frame(&s, (RECT){cx - 1, cy - 1, cx + zoom + 1, cy + zoom + 1}, 1, 0xFFFFFFu);
    d_frame(&s, (RECT){cx - 2, cy - 2, cx + zoom + 2, cy + zoom + 2}, 1, g_cross_color);

    sdf_finish_ulw(&g_loupe_buf, 12.0f * g_scale, 0x334155u, 255);
    ulw_commit(g_loupe, &g_loupe_buf, g_loupe_x, g_loupe_y);
}

static void paint_bar(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    int kind = (int)(LONG_PTR)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (kind == BAR_LABEL || kind == BAR_LOUPE) {
        EndPaint(hwnd, &ps);
        return;
    }
    RECT cr;
    GetClientRect(hwnd, &cr);
    int w = cr.right, h = cr.bottom;
    if (w > 0 && h > 0) {
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = mem ? CreateCompatibleBitmap(dc, w, h) : NULL;
        HGDIOBJ old = bmp ? SelectObject(mem, bmp) : NULL;
        HDC tgt = bmp ? mem : dc;
        if (kind == BAR_TOP)
            paint_top(tgt, w, h);
        else if (kind == BAR_LEFT)
            paint_left(tgt, w, h);
        else
            paint_cross(tgt, w, h);
        if (bmp) {
            BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteObject(bmp);
        }
        if (mem)
            DeleteDC(mem);
    }
    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK bar_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_TIMER:
        if (h == g_cross_h && wp == CROSS_TIMER) {
            cross_track();
            return 0;
        }
        break;
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paint_bar(h);
        return 0;
    case WM_DESTROY:
        if (h == g_top)
            g_top = NULL;
        else if (h == g_left)
            g_left = NULL;
        else if (h == g_cross_h)
            g_cross_h = NULL;
        else if (h == g_cross_v)
            g_cross_v = NULL;
        else if (h == g_label)
            g_label = NULL;
        else if (h == g_loupe)
            g_loupe = NULL;
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static bool bar_class_ready(void)
{
    static int state;
    if (state)
        return state > 0;
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = bar_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = BAR_CLASS;
    if (RegisterClassExW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS)
        state = 1;
    else
        state = -1;
    return state > 0;
}

static HWND make_bar(int kind, int x, int y, int w, int h, bool show)
{
    DWORD ex = WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT;
    HWND hwnd = CreateWindowExW(ex, BAR_CLASS, L"", WS_POPUP, x, y, w, h, NULL, NULL, GetModuleHandleW(NULL),
                                NULL);
    if (!hwnd)
        return NULL;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)kind);
    if (kind == BAR_LABEL || kind == BAR_LOUPE) {
        DWORD corner = 1; /* DWMWCP_DONOTROUND: rounded border drawn with ULW_ALPHA */
        DwmSetWindowAttribute(hwnd, 33, &corner, sizeof corner);
    } else {
        BYTE alpha = (kind == BAR_CROSS_H || kind == BAR_CROSS_V) ? 245 : 242;
        SetLayeredWindowAttributes(hwnd, 0, alpha, LWA_ALPHA);
    }
    SetWindowDisplayAffinity(hwnd, BAR_CAPTURE_EXCLUDE);
    SetWindowPos(hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | (show ? SWP_SHOWWINDOW : 0));
    return hwnd;
}

static bool sample_cursor_rgb(POINT p, uint32_t *out)
{
    HDC screen = GetDC(NULL);
    if (!screen)
        return false;
    COLORREF c = GetPixel(screen, p.x, p.y);
    ReleaseDC(NULL, screen);
    if (c == CLR_INVALID)
        return false;
    *out = ((uint32_t)GetRValue(c) << 16) | ((uint32_t)GetGValue(c) << 8) | (uint32_t)GetBValue(c);
    return true;
}

static void label_hide(void)
{
    if (g_label && g_label_shown) {
        ShowWindow(g_label, SW_HIDE);
        g_label_shown = false;
    }
    if (g_loupe && g_loupe_shown) {
        ShowWindow(g_loupe, SW_HIDE);
        g_loupe_shown = false;
    }
}

static void label_show(POINT p)
{
    if (!g_label)
        return;
    int rx = p.x - g_monitor.left, ry = p.y - g_monitor.top;
    uint32_t rgb = 0;
    g_label_has_rgb = sample_cursor_rgb(p, &rgb);
    g_label_rgb = rgb;
    if (g_label_has_rgb)
        wsprintfW(g_label_text, L"%d, %d  #%02X%02X%02X", rx, ry, (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
    else
        wsprintfW(g_label_text, L"%d, %d", rx, ry);

    int pad_x = iround(10.0f * g_scale);
    int sw = g_label_has_rgb ? (iround(10.0f * g_scale) + iround(7.0f * g_scale)) : 0;
    int tw = iround(72.0f * g_scale);
    HDC dc = GetDC(NULL);
    if (dc) {
        HFONT font = g_hud_font ? g_hud_font : (g_font ? g_font : (HFONT)GetStockObject(DEFAULT_GUI_FONT));
        HGDIOBJ of = SelectObject(dc, font);
        RECT calc = {0, 0, 0, 0};
        if (DrawTextW(dc, g_label_text, -1, &calc, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX))
            tw = calc.right - calc.left;
        SelectObject(dc, of);
        ReleaseDC(NULL, dc);
    }
    g_label_w = MAXI(iround(76.0f * g_scale), pad_x * 2 + sw + tw + iround(2.0f * g_scale));

    int off = iround(16.0f * g_scale);
    int x = p.x + off, y = p.y + off;
    if (x + g_label_w > g_monitor.right)
        x = p.x - g_label_w - off;
    if (y + g_label_h > g_monitor.bottom)
        y = p.y - g_label_h - off;
    if (x < g_monitor.left)
        x = g_monitor.left;
    if (y < g_monitor.top)
        y = g_monitor.top;
    g_label_x = x;
    g_label_y = y;

    if (g_loupe && g_loupe_size > 0) {
        int gap = iround(6.0f * g_scale);
        int lx = x, ly = y + g_label_h + gap;
        if (ly + g_loupe_size > g_monitor.bottom)
            ly = y - g_loupe_size - gap;
        if (ly < g_monitor.top)
            ly = g_monitor.top;
        if (lx + g_loupe_size > g_monitor.right)
            lx = g_monitor.right - g_loupe_size;
        if (lx < g_monitor.left)
            lx = g_monitor.left;
        g_loupe_at = p;
        g_loupe_x = lx;
        g_loupe_y = ly;
        loupe_update();
        SetWindowPos(g_loupe, HWND_TOPMOST, lx, ly, g_loupe_size, g_loupe_size,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
        g_loupe_shown = true;
        g_loupe_refresh = GetTickCount();
    }
    label_update();
    SetWindowPos(g_label, HWND_TOPMOST, x, y, g_label_w, g_label_h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    g_label_shown = true;
}

static void cross_track(void)
{
    if (!g_want_cross || !g_cross_h || !g_cross_v)
        return;
    POINT p;
    if (!GetCursorPos(&p) || p.x < g_monitor.left || p.x >= g_monitor.right || p.y < g_monitor.top ||
        p.y >= g_monitor.bottom) {
        label_hide();
        if (g_cross_shown) {
            ShowWindow(g_cross_h, SW_HIDE);
            ShowWindow(g_cross_v, SW_HIDE);
            g_cross_shown = false;
        }
        return;
    }
    if (g_cross_shown && p.x == g_cross_x && p.y == g_cross_y) {
        DWORD now = GetTickCount();
        if (!g_label_shown && g_label && now - g_still_at >= LABEL_DELAY_MS)
            label_show(p);
        else if (g_loupe_shown && g_loupe && now - g_loupe_refresh >= LOUPE_REFRESH_MS) {
            g_loupe_refresh = now;
            loupe_update();
            uint32_t rgb = 0;
            if (g_label_shown && sample_cursor_rgb(p, &rgb) && (!g_label_has_rgb || rgb != g_label_rgb)) {
                g_label_has_rgb = true;
                g_label_rgb = rgb;
                wsprintfW(g_label_text, L"%d, %d  #%02X%02X%02X", (int)(p.x - g_monitor.left),
                          (int)(p.y - g_monitor.top), (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
                label_update();
            }
        }
        return;
    }
    label_hide();
    SetWindowPos(g_cross_h, HWND_TOPMOST, g_monitor.left, p.y, 0, 0,
                 SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetWindowPos(g_cross_v, HWND_TOPMOST, p.x, g_monitor.top, 0, 0,
                 SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    g_cross_x = p.x;
    g_cross_y = p.y;
    g_cross_shown = true;
    g_still_at = GetTickCount();
}

/* ---- the bars and the crosshair are separate: each can be shown alone ------------------- */

static void bars_destroy(void)
{
    HWND top = g_top, left = g_left;
    g_top = g_left = NULL;
    if (top)
        DestroyWindow(top);
    if (left)
        DestroyWindow(left);
}

static void cross_destroy(void)
{
    HWND ch = g_cross_h, cv = g_cross_v, label = g_label, loupe = g_loupe;
    g_cross_h = g_cross_v = g_label = g_loupe = NULL;
    g_cross_shown = false;
    g_label_shown = false;
    g_loupe_shown = false;
    g_loupe_at.x = g_loupe_at.y = -1000000;
    g_still_at = 0;
    g_loupe_refresh = 0;
    g_cross_x = g_cross_y = -1000000;
    if (ch)
        KillTimer(ch, CROSS_TIMER);
    if (cv)
        KillTimer(cv, CROSS_TIMER);
    if (ch)
        DestroyWindow(ch);
    if (cv)
        DestroyWindow(cv);
    if (label)
        DestroyWindow(label);
    if (loupe)
        DestroyWindow(loupe);
}

static void all_destroy(void)
{
    bars_destroy();
    cross_destroy();
    img_destroy(&g_label_buf);
    img_destroy(&g_loupe_buf);
    if (g_font) {
        DeleteObject(g_font);
        g_font = NULL;
    }
    if (g_hud_font) {
        DeleteObject(g_hud_font);
        g_hud_font = NULL;
    }
    g_font_h = 0;
    g_hud_font_h = 0;
    g_monitor.left = g_monitor.top = g_monitor.right = g_monitor.bottom = 0;
    g_scale = 1.0f;
}

/* The monitor under the mouse, its scale and the font: shared by both, made once. */
static bool geometry(void)
{
    if (g_monitor.right > g_monitor.left && g_monitor.bottom > g_monitor.top)
        return true;
    POINT pt;
    GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi;
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(mon, &mi))
        return false;
    RECT rc = mi.rcMonitor;
    int sw = rc.right - rc.left, sh = rc.bottom - rc.top;
    if (sw <= 0 || sh <= 0)
        return false;
    float scale = dpi_scale_of(mon);
    if (!(scale > 0.5f))
        scale = 1.0f;
    if (scale > 4.0f)
        scale = 4.0f;
    g_scale = scale;
    g_bar = iround(28.0f * scale);
    if (g_bar < 20)
        g_bar = 20;
    if (g_bar > sh)
        g_bar = sh;
    g_left_w = iround(42.0f * scale);
    if (g_left_w < 30)
        g_left_w = 30;
    if (g_left_w > sw)
        g_left_w = sw;
    g_monitor = rc;
    g_font_h = iround(10.0f * scale);
    if (g_font_h < 9)
        g_font_h = 9;
    g_font = CreateFontW(-g_font_h, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                         CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    if (!g_font)
        g_font_h = 11;
    g_hud_font_h = iround(12.0f * scale);
    if (g_hud_font_h < 10)
        g_hud_font_h = 10;
    g_hud_font = CreateFontW(-g_hud_font_h, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    return true;
}

static bool bars_create(void)
{
    int sw = g_monitor.right - g_monitor.left, sh = g_monitor.bottom - g_monitor.top;
    g_top = make_bar(BAR_TOP, g_monitor.left, g_monitor.top, sw, g_bar, true);
    if (!g_top)
        return false;
    if (sh > g_bar) {
        g_left = make_bar(BAR_LEFT, g_monitor.left, g_monitor.top + g_bar, g_left_w, sh - g_bar, true);
        if (!g_left)
            return false;
    }
    return true;
}

static bool cross_create(void)
{
    int sw = g_monitor.right - g_monitor.left, sh = g_monitor.bottom - g_monitor.top;
    g_cross_h = make_bar(BAR_CROSS_H, g_monitor.left, g_monitor.top, sw, 1, false);
    g_cross_v = make_bar(BAR_CROSS_V, g_monitor.left, g_monitor.top, 1, sh, false);
    g_label_w = iround(140.0f * g_scale);
    g_label_h = iround(26.0f * g_scale);
    if (g_label_w < 84)
        g_label_w = 84;
    if (g_label_h < 22)
        g_label_h = 22;
    g_label = make_bar(BAR_LABEL, g_monitor.left, g_monitor.top, g_label_w, g_label_h, false);
    g_loupe_zoom = iround(7.0f * g_scale);
    if (g_loupe_zoom < 4)
        g_loupe_zoom = 4;
    if (g_loupe_zoom > 14)
        g_loupe_zoom = 14;
    int lpad = iround(3.0f * g_scale);
    g_loupe_size = LOUPE_PIXELS * g_loupe_zoom + lpad * 2;
    if (g_loupe_size > sh)
        g_loupe_size = sh;
    g_loupe = make_bar(BAR_LOUPE, g_monitor.left, g_monitor.top, g_loupe_size, g_loupe_size, false);
    if (!g_cross_h || !g_cross_v || !g_label || !g_loupe)
        return false;
    lstrcpyW(g_label_text, L"0, 0");
    g_label_shown = false;
    g_loupe_shown = false;
    g_still_at = GetTickCount();
    SetTimer(g_cross_h, CROSS_TIMER, CROSS_MS, NULL);
    cross_track();
    return true;
}

/* Make the windows match the two switches; rebuild moves both to the monitor under the mouse. */
static bool apply(bool rebuild)
{
    if (!g_want_bars && !g_want_cross) {
        all_destroy();
        return true;
    }
    if (rebuild)
        all_destroy();
    if (!bar_class_ready()) {
        g_want_bars = g_want_cross = false;
        all_destroy();
        return false;
    }
    if (!geometry()) {
        g_want_bars = g_want_cross = false;
        all_destroy();
        return false;
    }
    if (g_want_bars) {
        if (!g_top && !bars_create()) {
            g_want_bars = false;
            bars_destroy();
            if (!g_want_cross)
                all_destroy();
            return false;
        }
    } else if (g_top) {
        bars_destroy();
    }
    if (g_want_cross) {
        if (!g_cross_h && !cross_create()) {
            g_want_cross = false;
            cross_destroy();
            if (!g_want_bars)
                all_destroy();
            return false;
        }
    } else if (g_cross_h) {
        cross_destroy();
    }
    return true;
}

void edge_ruler_hide(void)
{
    g_want_bars = false;
    apply(false);
}

bool edge_ruler_show(void)
{
    g_want_bars = true;
    return apply(true);
}

void edge_ruler_toggle(void)
{
    if (edge_ruler_visible())
        edge_ruler_hide();
    else
        edge_ruler_show();
}

bool edge_ruler_visible(void)
{
    return g_top != NULL || g_left != NULL;
}

bool edge_ruler_cross_enabled(void)
{
    return g_want_cross;
}

bool edge_ruler_cross_visible(void)
{
    return g_cross_h != NULL;
}

void edge_ruler_cross_set(bool on)
{
    g_want_cross = on;
    apply(false);
}

void edge_ruler_cross_toggle(void)
{
    edge_ruler_cross_set(!g_want_cross);
}

void edge_ruler_refresh(void)
{
    if (g_want_bars || g_want_cross)
        apply(true);
}

void edge_ruler_set_color(uint32_t color)
{
    uint32_t c = color & 0xFFFFFFu;
    /* Map legacy cyan default (config.c) to modern CapGo blue unless customized. */
    g_cross_color = (c == 0x00D6F5u) ? 0x2563EBu : c;
    if (g_top)
        InvalidateRect(g_top, NULL, FALSE);
    if (g_left)
        InvalidateRect(g_left, NULL, FALSE);
    if (g_cross_h)
        InvalidateRect(g_cross_h, NULL, TRUE);
    if (g_cross_v)
        InvalidateRect(g_cross_v, NULL, TRUE);
    if (g_label_shown)
        label_update();
    if (g_loupe_shown)
        loupe_update();
}
