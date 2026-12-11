/* Scrollable annotation window for finished long screenshots.
 * Renders annotations on demand over just the visible slice for display and once
 * over the full canvas on export, without WDA_EXCLUDEFROMCAPTURE so remote desktop sees it. */
#include "common.h"
#include "draw.h"
#include "image.h"
#include "lang.h"
#include "overlay.h"
#include "ov_layout.inc"
#include "resource.h"
#include <dwmapi.h>
#include <math.h>
#include <windowsx.h>
#include <xmmintrin.h>

#define SE_CLASS L"CapGo.scrolledit"
#define SE_VIEW_CLASS L"CapGo.scrolledit.view"
#define SE_PEN_GROW 32

extern const uint32_t *ui_pal;
extern const uint32_t kPalDark[];
extern const uint32_t kColors[];
extern const int kStroke[], kMarker[], kBlock[], kFont[], kNumber[];

enum {
    SE_T_RECT, SE_T_ELLIPSE, SE_T_LINE, SE_T_ARROW,
    SE_T_PEN, SE_T_MARKER, SE_T_MOSAIC, SE_T_TEXT, SE_T_NUMBER,
    SE_T_MOSAIC_BRUSH, SE_TOOL_COUNT
};
enum {
    SE_B_BASE = 100,
    SE_B_UNDO = 100, SE_B_REDO,
    SE_B_PIN, SE_B_SAVE, SE_B_CLOSE, SE_B_OK,
    SE_B_SIZE0 = 200, SE_B_SIZE1, SE_B_SIZE2,
    SE_B_COLOR0 = 300,
    SE_B_ZOOM = 400
};

static const int kToolIcons[SE_TOOL_COUNT] = {
    IC_RECT, IC_ELLIPSE, IC_LINE, IC_ARROW, IC_PEN, IC_MARKER, IC_MOSAIC, IC_TEXT, IC_NUMBER, IC_MOSAIC
};

typedef struct {
    int tool;
    uint32_t color;
    int size_idx;
    POINT a, b;
    POINT *pts;
    int npts, cap;
    WCHAR *text;
    int ntext;
    int num;
} SeAnno;

typedef struct {
    int id;
    RECT rc;
} SeItem;

static struct {
    HWND hwnd, view, daemon;
    HICON icon_big, icon_small;
    uint32_t *orig;
    int w, h;
    float s;
    float zoom;
    int scroll_x, scroll_y;
    int tool, color_idx, size_idx;
    SeAnno *ann;
    int nann, n_all, cap;
    SeAnno live;
    bool drawing;
    bool panning;
    bool space_down;
    POINT pan_start;
    int pan_sx, pan_sy;
    int hover, down;
    int tb_h, pb_h, header_h;
    SeItem items[32];
    int nitems;
    RECT card_left, card_right, card_style, zoom_rc;
    Img slice;
    Img vp_buf;
    Img hdr_buf;
    HWND te_wnd;
    WNDPROC te_orig_proc;
    HFONT te_font;
    POINT te_img_pt;
    bool te_cancel, te_committing;
    bool closing;
    HFONT ui_font, mono_font;
    int ui_font_px, mono_font_px;
} SE;

typedef struct {
    uint32_t rail, paper, card, line, hover, down, pill_bg;
    uint32_t ink, muted, disabled;
    uint32_t accent, accent_hover, accent_down, ok, ok_hover, ok_down, sel_bg, sel_fg, on_accent;
} SeTheme;

static SeTheme se_theme(void)
{
    if (ui_pal == kPalDark) {
        return (SeTheme){
            .rail = 0x0F172Au, .paper = 0x0B1120u, .card = 0x1E293Bu, .line = 0x334155u,
            .hover = 0x334155u, .down = 0x475569u, .pill_bg = 0x334155u,
            .ink = 0xF8FAFCu, .muted = 0x94A3B8u, .disabled = 0x475569u,
            .accent = 0x2563EBu, .accent_hover = 0x3B82F6u, .accent_down = 0x1D4ED8u,
            .ok = 0x16A34Au, .ok_hover = 0x22C55Eu, .ok_down = 0x15803Du,
            .sel_bg = 0x1E3A8Au, .sel_fg = 0x93C5FDu, .on_accent = 0xFFFFFFu,
        };
    }
    return (SeTheme){
        .rail = 0xF1F5F9u, .paper = 0xE2E8F0u, .card = 0xFFFFFFu, .line = 0xCBD5E1u,
        .hover = 0xF1F5F9u, .down = 0xE2E8F0u, .pill_bg = 0xF1F5F9u,
        .ink = 0x0F172Au, .muted = 0x64748Bu, .disabled = 0x94A3B8u,
        .accent = 0x2563EBu, .accent_hover = 0x1D4ED8u, .accent_down = 0x1E40AFu,
        .ok = 0x16A34Au, .ok_hover = 0x15803Du, .ok_down = 0x166534u,
        .sel_bg = 0xDBEAFEu, .sel_fg = 0x2563EBu, .on_accent = 0xFFFFFFu,
    };
}

static float se_sqrtf(float x)
{
    return x > 0.f ? _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))) : 0.f;
}

static uint32_t blend_rgb(uint32_t dst, uint32_t src, int a)
{
    if (a <= 0)
        return dst & 0x00FFFFFFu;
    if (a >= 255)
        return src & 0x00FFFFFFu;
    int ia = 255 - a;
    int r = (((dst >> 16) & 255) * ia + ((src >> 16) & 255) * a + 127) / 255;
    int g = (((dst >> 8) & 255) * ia + ((src >> 8) & 255) * a + 127) / 255;
    int b = ((dst & 255) * ia + (src & 255) * a + 127) / 255;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static float sdf_rr(float px, float py, float cx, float cy, float hx, float hy, float rad)
{
    float ax = px - cx;
    if (ax < 0.f) ax = -ax;
    float ay = py - cy;
    if (ay < 0.f) ay = -ay;
    float qx = ax - (hx - rad), qy = ay - (hy - rad);
    float mx = qx > 0.f ? qx : 0.f, my = qy > 0.f ? qy : 0.f;
    float mxy = qx > qy ? qx : qy;
    if (mxy > 0.f) mxy = 0.f;
    return se_sqrtf(mx * mx + my * my) + mxy - rad;
}

static void fill_rrect(const Surf *s, RECT r, int rad, uint32_t col)
{
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0 || !s || !s->px)
        return;
    if (rad <= 0) {
        d_fill(s, r, col);
        return;
    }
    int maxr = MINI(w, h) / 2;
    if (rad > maxr)
        rad = maxr;
    int x0 = MAXI(r.left, s->clip.left), y0 = MAXI(r.top, s->clip.top);
    int x1 = MINI(r.right, s->clip.right), y1 = MINI(r.bottom, s->clip.bottom);
    if (x0 >= x1 || y0 >= y1)
        return;
    float cx = (float)(r.left + r.right) * 0.5f;
    float cy = (float)(r.top + r.bottom) * 0.5f;
    float hx = (float)w * 0.5f, hy = (float)h * 0.5f;
    float fr = (float)rad;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = s->px + (size_t)(y - s->oy) * s->stride - s->ox;
        float py = (float)y + 0.5f;
        for (int x = x0; x < x1; x++) {
            float d = sdf_rr((float)x + 0.5f, py, cx, cy, hx, hy, fr);
            if (d <= -0.5f) {
                row[x] = col & 0x00FFFFFFu;
            } else if (d < 0.5f) {
                int a = CLAMPI((int)lroundf((0.5f - d) * 255.f), 0, 255);
                row[x] = blend_rgb(row[x], col, a);
            }
        }
    }
}

static void card_rrect(const Surf *s, RECT r, int rad, uint32_t fill, uint32_t border)
{
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0 || !s || !s->px)
        return;
    int maxr = MINI(w, h) / 2;
    if (rad > maxr)
        rad = maxr;
    int x0 = MAXI(r.left, s->clip.left), y0 = MAXI(r.top, s->clip.top);
    int x1 = MINI(r.right, s->clip.right), y1 = MINI(r.bottom, s->clip.bottom);
    if (x0 >= x1 || y0 >= y1)
        return;
    float cx = (float)(r.left + r.right) * 0.5f;
    float cy = (float)(r.top + r.bottom) * 0.5f;
    float hx = (float)w * 0.5f, hy = (float)h * 0.5f;
    float fr = (float)rad;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = s->px + (size_t)(y - s->oy) * s->stride - s->ox;
        float py = (float)y + 0.5f;
        for (int x = x0; x < x1; x++) {
            float d = sdf_rr((float)x + 0.5f, py, cx, cy, hx, hy, fr);
            if (d <= -1.5f) {
                row[x] = fill & 0x00FFFFFFu;
            } else if (d <= -0.5f) {
                int ba = CLAMPI((int)lroundf((d + 1.5f) * 255.f), 0, 255);
                row[x] = blend_rgb(fill, border, ba);
            } else if (d < 0.5f) {
                int a = CLAMPI((int)lroundf((0.5f - d) * 255.f), 0, 255);
                row[x] = blend_rgb(row[x], border, a);
            }
        }
    }
}

static int se_px(float v) { return MAXI(1, (int)lroundf(v * SE.s)); }

static int se_floor(float x) { int i = (int)x; return (float)i > x ? i - 1 : i; }

static int se_ceil(float x) { int i = (int)x; return (float)i < x ? i + 1 : i; }

static float se_absf(float x) { return x < 0.f ? -x : x; }

static bool is_dark_pal(void) { return ui_pal == kPalDark; }

static COLORREF cref(uint32_t c) { return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255); }

static uint32_t contrast_ink(uint32_t bg)
{
    int r = (bg >> 16) & 255, g = (bg >> 8) & 255, b = bg & 255;
    return (r * 299 + g * 587 + b * 114) > 150000 ? 0x000000u : 0xFFFFFFu;
}

static HFONT ensure_ui_font(void)
{
    int sz = se_px(12);
    if (!SE.ui_font || SE.ui_font_px != sz) {
        if (SE.ui_font)
            DeleteObject(SE.ui_font);
        SE.ui_font = CreateFontW(-sz, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, T(FONT));
        SE.ui_font_px = sz;
    }
    return SE.ui_font ? SE.ui_font : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
}

static HFONT ensure_mono_font(void)
{
    int sz = se_px(11);
    if (!SE.mono_font || SE.mono_font_px != sz) {
        if (SE.mono_font)
            DeleteObject(SE.mono_font);
        SE.mono_font = CreateFontW(-sz, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
        SE.mono_font_px = sz;
    }
    return SE.mono_font ? SE.mono_font : ensure_ui_font();
}

static void anno_clear(SeAnno *a)
{
    mem_free(a->pts);
    mem_free(a->text);
    memset(a, 0, sizeof *a);
}

static void clear_redo(void)
{
    for (int i = SE.nann; i < SE.n_all; i++)
        anno_clear(&SE.ann[i]);
    SE.n_all = SE.nann;
}

static bool push_anno(const SeAnno *src)
{
    clear_redo();
    if (SE.nann >= SE.cap) {
        int ncap = SE.cap ? SE.cap * 2 : 32;
        SeAnno *p = mem_grow(SE.ann, (size_t)ncap * sizeof(SeAnno));
        if (!p)
            return false;
        SE.ann = p;
        SE.cap = ncap;
    }
    SE.ann[SE.nann++] = *src;
    SE.n_all = SE.nann;
    return true;
}

static bool push_pt(SeAnno *a, POINT pt)
{
    if (a->npts && a->pts[a->npts - 1].x == pt.x && a->pts[a->npts - 1].y == pt.y)
        return true;
    if (a->npts >= a->cap) {
        int ncap = a->cap ? a->cap * 2 : SE_PEN_GROW;
        POINT *p = mem_grow(a->pts, (size_t)ncap * sizeof(POINT));
        if (!p)
            return false;
        a->pts = p;
        a->cap = ncap;
    }
    a->pts[a->npts++] = pt;
    return true;
}

static int next_number(void)
{
    int max_n = 0;
    for (int i = 0; i < SE.nann; i++)
        if (SE.ann[i].tool == SE_T_NUMBER && SE.ann[i].num > max_n)
            max_n = SE.ann[i].num;
    return max_n + 1;
}

/* ---- geometry, scrollbars, and zoom ------------------------------------------------------ */

static void view_metrics(int *vp_w, int *vp_h, int *disp_w, int *disp_h, int *off_x, int *off_y)
{
    RECT rc = {0};
    if (SE.view)
        GetClientRect(SE.view, &rc);
    int vw = MAXI(1, (int)rc.right);
    int vh = MAXI(1, (int)rc.bottom);
    int dw = MAXI(1, (int)lroundf((float)SE.w * SE.zoom));
    int dh = MAXI(1, (int)lroundf((float)SE.h * SE.zoom));
    int max_sx = MAXI(0, dw - vw);
    int max_sy = MAXI(0, dh - vh);
    SE.scroll_x = CLAMPI(SE.scroll_x, 0, max_sx);
    SE.scroll_y = CLAMPI(SE.scroll_y, 0, max_sy);
    if (vp_w) *vp_w = vw;
    if (vp_h) *vp_h = vh;
    if (disp_w) *disp_w = dw;
    if (disp_h) *disp_h = dh;
    if (off_x) *off_x = dw < vw ? (vw - dw) / 2 : -SE.scroll_x;
    if (off_y) *off_y = dh < vh ? (vh - dh) / 2 : -SE.scroll_y;
}

static void sync_scrollbars(void)
{
    if (!SE.view)
        return;
    int vw, vh, dw, dh;
    view_metrics(&vw, &vh, &dw, &dh, NULL, NULL);
    SCROLLINFO si = {sizeof si, SIF_RANGE | SIF_PAGE | SIF_POS, 0, 0, 0, 0, 0};
    si.nMax = MAXI(0, dw - 1);
    si.nPage = (UINT)vw;
    si.nPos = SE.scroll_x;
    SetScrollInfo(SE.view, SB_HORZ, &si, TRUE);
    si.nMax = MAXI(0, dh - 1);
    si.nPage = (UINT)vh;
    si.nPos = SE.scroll_y;
    SetScrollInfo(SE.view, SB_VERT, &si, TRUE);
}

static POINT view_to_img(POINT pt)
{
    int ox, oy;
    view_metrics(NULL, NULL, NULL, NULL, &ox, &oy);
    int ix = se_floor(((float)pt.x - (float)ox) / SE.zoom);
    int iy = se_floor(((float)pt.y - (float)oy) / SE.zoom);
    return (POINT){CLAMPI(ix, 0, MAXI(0, SE.w - 1)), CLAMPI(iy, 0, MAXI(0, SE.h - 1))};
}

static POINT constrain_pt(int tool, POINT a, POINT b)
{
    if (GetKeyState(VK_SHIFT) >= 0)
        return b;
    int dx = b.x - a.x, dy = b.y - a.y;
    int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    if (tool == SE_T_RECT || tool == SE_T_ELLIPSE || tool == SE_T_MOSAIC) {
        int d = MAXI(ax, ay);
        return (POINT){CLAMPI(a.x + (dx < 0 ? -d : d), 0, SE.w - 1), CLAMPI(a.y + (dy < 0 ? -d : d), 0, SE.h - 1)};
    }
    if (tool == SE_T_LINE || tool == SE_T_ARROW) {
        if (ax * 2 < ay)
            return (POINT){a.x, b.y};
        if (ay * 2 < ax)
            return (POINT){b.x, a.y};
        int d = MAXI(ax, ay);
        return (POINT){CLAMPI(a.x + (dx < 0 ? -d : d), 0, SE.w - 1), CLAMPI(a.y + (dy < 0 ? -d : d), 0, SE.h - 1)};
    }
    return b;
}

/* ---- annotation rendering ---------------------------------------------------------------- */

static bool uses_points(int tool)
{
    return tool == SE_T_PEN || tool == SE_T_MARKER || tool == SE_T_MOSAIC_BRUSH;
}

static void draw_one_anno(const Surf *dst, const Surf *orig_s, HDC dc, const SeAnno *a)
{
    int ox = dst->ox, oy = dst->oy;
    switch (a->tool) {
    case SE_T_RECT: {
        RECT r = rect_corners(a->a, a->b);
        d_frame(dst, r, kStroke[a->size_idx], a->color);
        break;
    }
    case SE_T_ELLIPSE: {
        RECT r = rect_corners(a->a, a->b);
        float w = (float)kStroke[a->size_idx], hw = w * 0.5f;
        float rx = (float)(r.right - r.left) * 0.5f - hw;
        float ry = (float)(r.bottom - r.top) * 0.5f - hw;
        if (rx > 0.f && ry > 0.f)
            d_ellipse(dst, (float)(r.left + r.right) * 0.5f, (float)(r.top + r.bottom) * 0.5f,
                      rx, ry, w, a->color, 255);
        else
            d_frame(dst, r, kStroke[a->size_idx], a->color);
        break;
    }
    case SE_T_LINE:
        d_line(dst, (float)a->a.x + 0.5f, (float)a->a.y + 0.5f, (float)a->b.x + 0.5f, (float)a->b.y + 0.5f,
               (float)kStroke[a->size_idx], a->color, 255);
        break;
    case SE_T_ARROW:
        d_arrow(dst, (float)a->a.x + 0.5f, (float)a->a.y + 0.5f, (float)a->b.x + 0.5f, (float)a->b.y + 0.5f,
                (float)kStroke[a->size_idx], a->color);
        break;
    case SE_T_PEN:
    case SE_T_MARKER: {
        bool marker = a->tool == SE_T_MARKER;
        float w = (float)(marker ? kMarker[a->size_idx] : kStroke[a->size_idx]);
        int alpha = marker ? 110 : 255;
        if (a->npts <= 1) {
            if (a->npts == 1)
                d_disc(dst, (float)a->pts[0].x + 0.5f, (float)a->pts[0].y + 0.5f, w * 0.5f, a->color, alpha);
            break;
        }
        float *xy = mem_alloc((size_t)a->npts * 2 * sizeof(float));
        if (xy) {
            for (int i = 0; i < a->npts; i++) {
                xy[i * 2] = (float)a->pts[i].x + 0.5f;
                xy[i * 2 + 1] = (float)a->pts[i].y + 0.5f;
            }
            d_polyline(dst, xy, a->npts, w, a->color, alpha, marker);
            mem_free(xy);
        }
        break;
    }
    case SE_T_MOSAIC_BRUSH:
        d_mosaic_brush(dst, orig_s, a->pts, a->npts, kBlock[a->size_idx] * 2);
        break;
    case SE_T_MOSAIC: {
        RECT r = rect_corners(a->a, a->b);
        d_mosaic(dst, orig_s, r, kBlock[a->size_idx]);
        if (SE.drawing && a == &SE.live) {
            int thick = MAXI(1, (int)lroundf(1.5f / (SE.zoom > 0.f ? SE.zoom : 1.f)));
            d_frame(dst, r, thick, 0x2563EBu);
        }
        break;
    }
    case SE_T_NUMBER: {
        int rad = kNumber[a->size_idx];
        d_disc(dst, (float)a->a.x + 0.5f, (float)a->a.y + 0.5f, (float)rad, a->color, 255);
        if (dc) {
            WCHAR num[16];
            wsprintfW(num, L"%d", a->num);
            HFONT f = CreateFontW(-(rad * 13 / 10), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                  CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, T(FONT));
            HGDIOBJ old = SelectObject(dc, f ? f : GetStockObject(DEFAULT_GUI_FONT));
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, cref(contrast_ink(a->color)));
            RECT tr = {a->a.x - ox - rad, a->a.y - oy - rad, a->a.x - ox + rad + 1, a->a.y - oy + rad + 1};
            DrawTextW(dc, num, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_NOCLIP);
            SelectObject(dc, old);
            if (f) DeleteObject(f);
        }
        break;
    }
    case SE_T_TEXT:
        if (dc && a->text && a->ntext > 0) {
            int fsz = kFont[a->size_idx];
            HFONT f = CreateFontW(-fsz, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                  CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, T(FONT));
            HGDIOBJ old = SelectObject(dc, f ? f : GetStockObject(DEFAULT_GUI_FONT));
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, cref(a->color));
            RECT tr = {a->a.x - ox, a->a.y - oy, a->a.x - ox + 1, a->a.y - oy + 1};
            DrawTextW(dc, a->text, a->ntext, &tr, DT_LEFT | DT_TOP | DT_NOPREFIX | DT_NOCLIP);
            SelectObject(dc, old);
            if (f) DeleteObject(f);
        }
        break;
    }
}

static void render_slice(const Img *target, int ix0, int iy0, int sw, int sh)
{
    for (int y = 0; y < sh; y++)
        memcpy(target->px + (size_t)y * target->w, SE.orig + (size_t)(iy0 + y) * SE.w + ix0, (size_t)sw * 4);
    Surf dst = {target->px, target->w, ix0, iy0, {ix0, iy0, ix0 + sw, iy0 + sh}};
    Surf orig_s = {SE.orig, SE.w, 0, 0, {0, 0, SE.w, SE.h}};
    for (int i = 0; i < SE.nann; i++)
        draw_one_anno(&dst, &orig_s, target->dc, &SE.ann[i]);
    if (SE.drawing)
        draw_one_anno(&dst, &orig_s, target->dc, &SE.live);
    GdiFlush();
}

/* ---- text editor ------------------------------------------------------------------------- */

static void text_commit(void)
{
    if (!SE.te_wnd || SE.te_committing)
        return;
    SE.te_committing = true;
    if (!SE.te_cancel) {
        int len = GetWindowTextLengthW(SE.te_wnd);
        if (len > 0) {
            WCHAR *buf = mem_alloc(((size_t)len + 1) * sizeof(WCHAR));
            if (buf) {
                GetWindowTextW(SE.te_wnd, buf, len + 1);
                bool any = false;
                for (int i = 0; i < len; i++)
                    if (buf[i] > L' ') { any = true; break; }
                if (any) {
                    SeAnno a = {0};
                    a.tool = SE_T_TEXT;
                    a.color = kColors[SE.color_idx];
                    a.size_idx = SE.size_idx;
                    a.a = SE.te_img_pt;
                    a.text = buf;
                    a.ntext = len;
                    if (!push_anno(&a))
                        mem_free(buf);
                } else {
                    mem_free(buf);
                }
            }
        }
    }
    HWND w = SE.te_wnd;
    SE.te_wnd = NULL;
    if (w && IsWindow(w))
        DestroyWindow(w);
    if (SE.te_font) {
        DeleteObject(SE.te_font);
        SE.te_font = NULL;
    }
    SE.te_cancel = false;
    SE.te_committing = false;
    if (SE.hwnd) InvalidateRect(SE.hwnd, NULL, FALSE);
    if (SE.view) InvalidateRect(SE.view, NULL, FALSE);
}

static LRESULT CALLBACK te_subclass_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    WNDPROC orig = SE.te_orig_proc;
    if (m == WM_KEYDOWN) {
        if (wp == VK_ESCAPE) {
            SE.te_cancel = true;
            SetFocus(SE.view);
            return 0;
        }
        if (wp == VK_RETURN && GetKeyState(VK_CONTROL) < 0) {
            SetFocus(SE.view);
            return 0;
        }
    } else if (m == WM_KILLFOCUS) {
        PostMessageW(SE.view, WM_APP + 20, 0, 0);
    }
    return CallWindowProcW(orig, h, m, wp, lp);
}

static void text_begin(POINT view_pt, POINT img_pt)
{
    text_commit();
    int vw, vh;
    view_metrics(&vw, &vh, NULL, NULL, NULL, NULL);
    int ew = MAXI(se_px(160), MINI(se_px(320), vw - view_pt.x - 4));
    int fpx = MAXI(10, (int)lroundf((float)kFont[SE.size_idx] * SE.zoom));
    int eh = MAXI(se_px(34), fpx * 2 + 12);
    int ex = CLAMPI(view_pt.x, 2, MAXI(2, vw - ew - 2));
    int ey = CLAMPI(view_pt.y, 2, MAXI(2, vh - eh - 2));
    SE.te_cancel = false;
    SE.te_img_pt = img_pt;
    SE.te_wnd = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOHSCROLL | ES_AUTOVSCROLL | ES_WANTRETURN,
                                ex, ey, ew, eh, SE.view, NULL, GetModuleHandleW(NULL), NULL);
    if (!SE.te_wnd)
        return;
    SE.te_font = CreateFontW(-fpx, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, T(FONT));
    SendMessageW(SE.te_wnd, WM_SETFONT, (WPARAM)(SE.te_font ? SE.te_font : GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    SE.te_orig_proc = (WNDPROC)SetWindowLongPtrW(SE.te_wnd, GWLP_WNDPROC, (LONG_PTR)te_subclass_proc);
    SetFocus(SE.te_wnd);
}

/* ---- header toolbar & property bar ------------------------------------------------------- */

static void layout_header(void)
{
    RECT cr = {0};
    if (SE.hwnd)
        GetClientRect(SE.hwnd, &cr);
    int w = MAXI(se_px(640), (int)cr.right);
    SE.tb_h = se_px(46);
    SE.pb_h = se_px(38);
    SE.header_h = SE.tb_h + SE.pb_h;
    SE.nitems = 0;

    int margin = se_px(12), pad = se_px(6), bs = se_px(30), step = se_px(32), sep_w = se_px(10);
    int y1 = (SE.tb_h - bs) / 2;

    /* Row 1 left card: annotation tools + undo/redo */
    int lx = margin + pad;
    int l_start = margin;
    for (int i = 0; i < SE_TOOL_COUNT; i++) {
        SE.items[SE.nitems++] = (SeItem){i, {lx, y1, lx + bs, y1 + bs}};
        lx += step;
    }
    lx += sep_w - (step - bs);
    SE.items[SE.nitems++] = (SeItem){SE_B_UNDO, {lx, y1, lx + bs, y1 + bs}};
    lx += step;
    SE.items[SE.nitems++] = (SeItem){SE_B_REDO, {lx, y1, lx + bs, y1 + bs}};
    lx += bs + pad;
    SE.card_left = (RECT){l_start, y1 - se_px(4), lx, y1 + bs + se_px(4)};

    /* Row 1 right card: Pin, Save, Cancel | primary Copy OK */
    int ok_w = se_px(42);
    int r_w = pad * 2 + step * 3 + (sep_w - (step - bs)) + ok_w;
    int rx0 = MAXI(SE.card_left.right + se_px(12), w - margin - r_w);
    SE.card_right = (RECT){rx0, y1 - se_px(4), rx0 + r_w, y1 + bs + se_px(4)};
    int rx = rx0 + pad;
    SE.items[SE.nitems++] = (SeItem){SE_B_PIN, {rx, y1, rx + bs, y1 + bs}};
    rx += step;
    SE.items[SE.nitems++] = (SeItem){SE_B_SAVE, {rx, y1, rx + bs, y1 + bs}};
    rx += step;
    SE.items[SE.nitems++] = (SeItem){SE_B_CLOSE, {rx, y1, rx + bs, y1 + bs}};
    rx += bs + sep_w;
    SE.items[SE.nitems++] = (SeItem){SE_B_OK, {rx, y1, rx + ok_w, y1 + bs}};

    /* Row 2 left style card: 3 sizes + 8 circular color dots */
    int ph = se_px(26);
    int y2 = SE.tb_h + (SE.pb_h - ph) / 2;
    int sx = margin + pad;
    for (int i = 0; i < 3; i++) {
        int sw = i == 1 ? se_px(30) : se_px(24);
        SE.items[SE.nitems++] = (SeItem){SE_B_SIZE0 + i, {sx, y2, sx + sw, y2 + ph}};
        sx += sw + se_px(2);
    }
    sx += sep_w - se_px(2);
    int cw = se_px(24);
    for (int i = 0; i < 8; i++) {
        SE.items[SE.nitems++] = (SeItem){SE_B_COLOR0 + i, {sx, y2, sx + cw, y2 + ph}};
        sx += cw + se_px(2);
    }
    SE.card_style = (RECT){margin, y2 - se_px(3), sx - se_px(2) + pad, y2 + ph + se_px(3)};

    /* Row 2 right zoom + dimensions pill */
    WCHAR ztxt[64];
    wsprintfW(ztxt, L"%d%% \x00B7 %d \x00D7 %d", (int)lroundf(SE.zoom * 100.f), SE.w, SE.h);
    int zw = se_px(136);
    HDC dc = GetDC(NULL);
    if (dc) {
        HGDIOBJ old = SelectObject(dc, ensure_mono_font());
        SIZE sz = {0};
        if (GetTextExtentPoint32W(dc, ztxt, lstrlenW(ztxt), &sz))
            zw = MAXI(se_px(116), (int)sz.cx + se_px(24));
        SelectObject(dc, old);
        ReleaseDC(NULL, dc);
    }
    int zr = w - margin;
    int zl = MAXI(SE.card_style.right + se_px(12), zr - zw);
    SE.zoom_rc = (RECT){zl, y2 - se_px(2), zr, y2 + ph + se_px(2)};
}

static int hit_header(POINT pt)
{
    for (int i = 0; i < SE.nitems; i++)
        if (PtInRect(&SE.items[i].rc, pt))
            return SE.items[i].id;
    if (PtInRect(&SE.zoom_rc, pt))
        return SE_B_ZOOM;
    return -1;
}

static const WCHAR *header_status_text(void)
{
    int id = SE.hover;
    if (id == SE_T_MOSAIC_BRUSH) return T(MOSAIC_BRUSH_LABEL);
    if (id >= 0 && id < SE_TOOL_COUNT)
        return g_tr[S_TIP_TOOL1 + id];
    switch (id) {
    case SE_B_UNDO: return T(TIP_UNDO);
    case SE_B_REDO: return T(TIP_REDO);
    case SE_B_PIN: return T(TIP_PIN);
    case SE_B_SAVE: return T(TIP_SAVE);
    case SE_B_CLOSE: return T(TIP_QUIT);
    case SE_B_OK: return T(TIP_COPY);
    default: return T(LONG_EDIT_HINT);
    }
}

static void paint_header(HWND h)
{
    PAINTSTRUCT ps;
    HDC win = BeginPaint(h, &ps);
    RECT cr = {0};
    GetClientRect(h, &cr);
    int w = MAXI(1, (int)cr.right), hh = SE.header_h;
    if (SE.hdr_buf.w != w || SE.hdr_buf.h != hh) {
        img_destroy(&SE.hdr_buf);
        img_create(&SE.hdr_buf, w, hh);
    }
    if (!SE.hdr_buf.px) {
        EndPaint(h, &ps);
        return;
    }
    layout_header();
    SeTheme th = se_theme();
    Surf s = surf_img(&SE.hdr_buf, 0, 0);
    d_fill(&s, (RECT){0, 0, w, hh}, th.rail);
    d_fill(&s, (RECT){0, hh - 1, w, hh}, th.line);

    int card_rad = se_px(10), btn_rad = se_px(7);
    card_rrect(&s, SE.card_left, card_rad, th.card, th.line);
    card_rrect(&s, SE.card_right, card_rad, th.card, th.line);
    card_rrect(&s, SE.card_style, card_rad, th.card, th.line);
    card_rrect(&s, SE.zoom_rc, btn_rad, SE.hover == SE_B_ZOOM ? th.hover : th.card,
               SE.hover == SE_B_ZOOM ? th.accent : th.line);

    int isz = se_px(17);
    for (int i = 0; i < SE.nitems; i++) {
        int id = SE.items[i].id;
        RECT r = SE.items[i].rc;
        if (id >= 0 && id < SE_TOOL_COUNT) {
            bool act = SE.tool == id, hov = SE.hover == id, dn = SE.down == id && hov;
            if (act || hov)
                fill_rrect(&s, r, btn_rad, act ? th.sel_bg : dn ? th.down : th.hover);
            float pad = (float)(r.right - r.left - isz) * 0.5f;
            d_icon(&s, kToolIcons[id], (float)r.left + pad, (float)r.top + pad, (float)isz,
                   act ? th.sel_fg : th.ink);
            if (id == SE_T_MOSAIC_BRUSH)
                d_icon(&s, IC_PEN, r.left + pad + isz * .4f, r.top + pad + isz * .4f,
                       isz * .8f, act ? th.sel_fg : th.ink);
        } else if (id >= SE_B_BASE && id <= SE_B_OK) {
            if (id == SE_B_UNDO || id == SE_B_OK)
                d_fill(&s, (RECT){r.left - se_px(5), r.top + se_px(6), r.left - se_px(4), r.bottom - se_px(6)},
                       th.line);
            bool dis = (id == SE_B_UNDO && SE.nann == 0) || (id == SE_B_REDO && SE.nann >= SE.n_all);
            bool hov = !dis && SE.hover == id, dn = hov && SE.down == id;
            if (id == SE_B_OK) {
                fill_rrect(&s, r, btn_rad, dn ? th.ok_down : hov ? th.ok_hover : th.ok);
            } else if (hov) {
                fill_rrect(&s, r, btn_rad, dn ? th.down : th.hover);
            }
            int ic = id == SE_B_UNDO ? IC_UNDO : id == SE_B_REDO ? IC_REDO : id == SE_B_PIN ? IC_PIN
                     : id == SE_B_SAVE ? IC_SAVE : id == SE_B_CLOSE ? IC_CLOSE : IC_OK;
            uint32_t fg = dis ? th.disabled : id == SE_B_OK ? th.on_accent : th.ink;
            float ix = (float)(r.left + r.right - isz) * 0.5f;
            float iy = (float)(r.top + r.bottom - isz) * 0.5f;
            d_icon(&s, ic, ix, iy, (float)isz, fg);
        } else if (id >= SE_B_SIZE0 && id <= SE_B_SIZE2) {
            int si = id - SE_B_SIZE0;
            bool act = SE.size_idx == si, hov = SE.hover == id, dn = hov && SE.down == id;
            if (act || hov)
                fill_rrect(&s, r, se_px(6), act ? th.sel_bg : dn ? th.down : th.hover);
            float cx = (float)(r.left + r.right) * 0.5f, cy = (float)(r.top + r.bottom) * 0.5f;
            float rad = (float)se_px(si == 0 ? 2.6f : si == 1 ? 4.6f : 6.8f);
            d_disc(&s, cx, cy, rad, act ? th.sel_fg : th.ink, 255);
        } else if (id >= SE_B_COLOR0 && id < SE_B_COLOR0 + 8) {
            int ci = id - SE_B_COLOR0;
            if (ci == 0)
                d_fill(&s, (RECT){r.left - se_px(5), r.top + se_px(4), r.left - se_px(4), r.bottom - se_px(4)},
                       th.line);
            float cx = (float)(r.left + r.right) * 0.5f, cy = (float)(r.top + r.bottom) * 0.5f;
            float cr_rad = (float)se_px(7.5f);
            if (SE.color_idx == ci) {
                d_disc(&s, cx, cy, cr_rad + (float)se_px(3.2f), th.accent, 255);
                d_disc(&s, cx, cy, cr_rad + (float)se_px(1.5f), th.card, 255);
            } else {
                d_disc(&s, cx, cy, cr_rad + 1.0f, th.line, 255);
            }
            d_disc(&s, cx, cy, cr_rad, kColors[ci], 255);
        }
    }

    HFONT f = ensure_ui_font();
    HGDIOBJ old = SelectObject(SE.hdr_buf.dc, f);
    SetBkMode(SE.hdr_buf.dc, TRANSPARENT);
    const WCHAR *hint = header_status_text();
    int h_left = SE.card_style.right + se_px(14), h_right = SE.zoom_rc.left - se_px(14);
    if (h_right - h_left >= se_px(80)) {
        RECT hr = {h_left, SE.tb_h, h_right, SE.header_h};
        SetTextColor(SE.hdr_buf.dc, cref(SE.hover >= 0 ? th.ink : th.muted));
        DrawTextW(SE.hdr_buf.dc, hint, -1, &hr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    WCHAR ztxt[64];
    wsprintfW(ztxt, L"%d%% \x00B7 %d \x00D7 %d", (int)lroundf(SE.zoom * 100.f), SE.w, SE.h);
    SelectObject(SE.hdr_buf.dc, ensure_mono_font());
    SetTextColor(SE.hdr_buf.dc, cref(SE.hover == SE_B_ZOOM ? th.sel_fg : th.muted));
    DrawTextW(SE.hdr_buf.dc, ztxt, -1, &SE.zoom_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(SE.hdr_buf.dc, old);
    GdiFlush();

    BitBlt(win, 0, 0, w, hh, SE.hdr_buf.dc, 0, 0, SRCCOPY);
    EndPaint(h, &ps);
}

/* ---- export & commands ------------------------------------------------------------------- */

static bool export_image(Img *out)
{
    text_commit();
    if (!img_create(out, SE.w, SE.h))
        return false;
    render_slice(out, 0, 0, SE.w, SE.h);
    return true;
}

static void se_command(int id)
{
    if (id >= 0 && id < SE_TOOL_COUNT) {
        text_commit();
        SE.tool = id;
        InvalidateRect(SE.hwnd, NULL, FALSE);
        return;
    }
    if (id >= SE_B_SIZE0 && id <= SE_B_SIZE2) {
        SE.size_idx = id - SE_B_SIZE0;
        InvalidateRect(SE.hwnd, NULL, FALSE);
        return;
    }
    if (id >= SE_B_COLOR0 && id < SE_B_COLOR0 + 8) {
        SE.color_idx = id - SE_B_COLOR0;
        InvalidateRect(SE.hwnd, NULL, FALSE);
        return;
    }
    if (id == SE_B_ZOOM) {
        text_commit();
        SE.zoom = 1.0f;
        sync_scrollbars();
        InvalidateRect(SE.hwnd, NULL, FALSE);
        InvalidateRect(SE.view, NULL, FALSE);
        return;
    }
    if (id == SE_B_UNDO) {
        text_commit();
        if (SE.nann > 0) {
            SE.nann--;
            InvalidateRect(SE.hwnd, NULL, FALSE);
            InvalidateRect(SE.view, NULL, FALSE);
        }
        return;
    }
    if (id == SE_B_REDO) {
        text_commit();
        if (SE.nann < SE.n_all) {
            SE.nann++;
            InvalidateRect(SE.hwnd, NULL, FALSE);
            InvalidateRect(SE.view, NULL, FALSE);
        }
        return;
    }
    if (id == SE_B_CLOSE) {
        if (SE.nann > 0 && !leave_ok(SE.hwnd))
            return;
        scroll_edit_close();
        return;
    }
    if (id == SE_B_PIN || id == SE_B_SAVE || id == SE_B_OK) {
        Img out = {0};
        if (!export_image(&out)) {
            MessageBeep(MB_ICONWARNING);
            return;
        }
        RECT wr = {0};
        GetWindowRect(SE.hwnd, &wr);
        POINT at = {(wr.left + wr.right) / 2, (wr.top + wr.bottom) / 2};
        if (id == SE_B_PIN) {
            Img copy = {0};
            bool ok = img_create(&copy, out.w, out.h);
            if (ok) {
                memcpy(copy.px, out.px, (size_t)out.w * out.h * 4);
                ok = capture_pin(&copy, 0, 0, true);
            }
            if (!ok) {
                img_destroy(&copy);
                img_destroy(&out);
                MessageBeep(MB_ICONWARNING);
                return;
            }
            scroll_edit_close();
            also_save(out.px, out.w, out.h, at.x, at.y);
            img_destroy(&out);
            return;
        }
        if (id == SE_B_SAVE) {
            WCHAR path[MAX_PATH * 2];
            ShowWindow(SE.hwnd, SW_HIDE);
            bool picked = save_dialog(path, COUNTOF(path), at.x, at.y);
            if (!SE.hwnd) {
                img_destroy(&out);
                return;
            }
            if (!picked) {
                img_destroy(&out);
                ShowWindow(SE.hwnd, SW_SHOW);
                SetForegroundWindow(SE.hwnd);
                return;
            }
            if (!capture_saved(path, out.px, out.w, out.w, out.h)) {
                img_destroy(&out);
                ShowWindow(SE.hwnd, SW_SHOW);
                SetForegroundWindow(SE.hwnd);
                MessageBoxW(SE.hwnd, T(OV_SAVE_FAILED), L"CapGo", MB_OK | MB_ICONWARNING);
                return;
            }
            img_destroy(&out);
            scroll_edit_close();
            return;
        }
        bool ok = capture_copy(SE.daemon, out.px, out.w, out.w, out.h);
        if (!ok) {
            img_destroy(&out);
            MessageBeep(MB_ICONWARNING);
            return;
        }
        scroll_edit_close();
        also_save(out.px, out.w, out.h, at.x, at.y);
        img_destroy(&out);
    }
}

/* ---- viewport painting & interaction ----------------------------------------------------- */

static void paint_view(HWND h)
{
    PAINTSTRUCT ps;
    HDC win = BeginPaint(h, &ps);
    int vw, vh, dw, dh, ox, oy;
    view_metrics(&vw, &vh, &dw, &dh, &ox, &oy);
    if (SE.vp_buf.w != vw || SE.vp_buf.h != vh) {
        img_destroy(&SE.vp_buf);
        img_create(&SE.vp_buf, vw, vh);
    }
    if (!SE.vp_buf.px) {
        EndPaint(h, &ps);
        return;
    }
    SeTheme th = se_theme();
    Surf vp = surf_img(&SE.vp_buf, 0, 0);
    d_fill(&vp, (RECT){0, 0, vw, vh}, th.paper);
    for (int sh = 3; sh >= 1; sh--) {
        int off = se_px((float)(sh * 2));
        RECT sr = {ox + 1 - sh, oy + off, ox + dw + off, oy + dh + off + sh};
        d_fill_alpha(&vp, sr, 0x000000u, is_dark_pal() ? (28 - sh * 6) : (16 - sh * 3));
    }

    int vis_l = MAXI(0, ox), vis_t = MAXI(0, oy);
    int vis_r = MINI(vw, ox + dw), vis_b = MINI(vh, oy + dh);
    if (vis_r > vis_l && vis_b > vis_t && SE.orig) {
        int ix0 = CLAMPI(se_floor(((float)vis_l - (float)ox) / SE.zoom), 0, SE.w - 1);
        int iy0 = CLAMPI(se_floor(((float)vis_t - (float)oy) / SE.zoom), 0, SE.h - 1);
        int ix1 = CLAMPI(se_ceil(((float)vis_r - (float)ox) / SE.zoom), ix0 + 1, SE.w);
        int iy1 = CLAMPI(se_ceil(((float)vis_b - (float)oy) / SE.zoom), iy0 + 1, SE.h);
        int sw = ix1 - ix0, sh = iy1 - iy0;
        if (SE.slice.w != sw || SE.slice.h != sh) {
            img_destroy(&SE.slice);
            img_create(&SE.slice, sw, sh);
        }
        if (SE.slice.px) {
            render_slice(&SE.slice, ix0, iy0, sw, sh);
            int dx0 = ox + (int)lroundf((float)ix0 * SE.zoom);
            int dy0 = oy + (int)lroundf((float)iy0 * SE.zoom);
            int dx1 = ox + (int)lroundf((float)ix1 * SE.zoom);
            int dy1 = oy + (int)lroundf((float)iy1 * SE.zoom);
            if (se_absf(SE.zoom - 1.0f) < 0.001f) {
                BitBlt(SE.vp_buf.dc, dx0, dy0, sw, sh, SE.slice.dc, 0, 0, SRCCOPY);
            } else {
                SetStretchBltMode(SE.vp_buf.dc, HALFTONE);
                SetBrushOrgEx(SE.vp_buf.dc, 0, 0, NULL);
                StretchBlt(SE.vp_buf.dc, dx0, dy0, MAXI(1, dx1 - dx0), MAXI(1, dy1 - dy0),
                           SE.slice.dc, 0, 0, sw, sh, SRCCOPY);
            }
            GdiFlush();
        }
    }
    d_frame(&vp, (RECT){ox - 1, oy - 1, ox + dw + 1, oy + dh + 1}, 1, SE.drawing ? th.accent : th.line);
    BitBlt(win, 0, 0, vw, vh, SE.vp_buf.dc, 0, 0, SRCCOPY);
    EndPaint(h, &ps);
}

static void scroll_by(int dx, int dy)
{
    int vw, vh, dw, dh;
    view_metrics(&vw, &vh, &dw, &dh, NULL, NULL);
    int nx = CLAMPI(SE.scroll_x + dx, 0, MAXI(0, dw - vw));
    int ny = CLAMPI(SE.scroll_y + dy, 0, MAXI(0, dh - vh));
    if (nx != SE.scroll_x || ny != SE.scroll_y) {
        text_commit();
        SE.scroll_x = nx;
        SE.scroll_y = ny;
        sync_scrollbars();
        InvalidateRect(SE.view, NULL, FALSE);
    }
}

static void zoom_at(float factor, POINT vp_pt)
{
    text_commit();
    int ox, oy;
    view_metrics(NULL, NULL, NULL, NULL, &ox, &oy);
    float img_x = ((float)vp_pt.x - (float)ox) / SE.zoom;
    float img_y = ((float)vp_pt.y - (float)oy) / SE.zoom;
    float nz = CLAMPI(SE.zoom * factor, 0.2f, 4.0f);
    if (se_absf(nz - 1.0f) < 0.03f)
        nz = 1.0f;
    if (se_absf(nz - SE.zoom) < 0.001f)
        return;
    SE.zoom = nz;
    int vw, vh, dw, dh;
    view_metrics(&vw, &vh, &dw, &dh, NULL, NULL);
    if (dw > vw)
        SE.scroll_x = CLAMPI((int)lroundf(img_x * nz - (float)vp_pt.x), 0, dw - vw);
    if (dh > vh)
        SE.scroll_y = CLAMPI((int)lroundf(img_y * nz - (float)vp_pt.y), 0, dh - vh);
    sync_scrollbars();
    InvalidateRect(SE.hwnd, NULL, FALSE);
    InvalidateRect(SE.view, NULL, FALSE);
}

static int scroll_bar_cmd(int cur, int page, int max_val, UINT code, HWND sb, int bar)
{
    int step = se_px(40);
    switch (code) {
    case SB_LINEUP: return CLAMPI(cur - step, 0, max_val);
    case SB_LINEDOWN: return CLAMPI(cur + step, 0, max_val);
    case SB_PAGEUP: return CLAMPI(cur - MAXI(step, page - step), 0, max_val);
    case SB_PAGEDOWN: return CLAMPI(cur + MAXI(step, page - step), 0, max_val);
    case SB_TOP: return 0;
    case SB_BOTTOM: return max_val;
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION: {
        SCROLLINFO si = {sizeof si, SIF_TRACKPOS, 0, 0, 0, 0, 0};
        GetScrollInfo(sb, bar, &si);
        return CLAMPI(si.nTrackPos, 0, max_val);
    }
    default: return cur;
    }
}

static LRESULT CALLBACK view_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paint_view(h);
        return 0;
    case WM_SIZE:
        sync_scrollbars();
        return 0;
    case WM_APP + 20:
        text_commit();
        return 0;
    case WM_VSCROLL: {
        int vw, vh, dw, dh;
        view_metrics(&vw, &vh, &dw, &dh, NULL, NULL);
        int ny = scroll_bar_cmd(SE.scroll_y, vh, MAXI(0, dh - vh), LOWORD(wp), h, SB_VERT);
        scroll_by(0, ny - SE.scroll_y);
        return 0;
    }
    case WM_HSCROLL: {
        int vw, vh, dw, dh;
        view_metrics(&vw, &vh, &dw, &dh, NULL, NULL);
        int nx = scroll_bar_cmd(SE.scroll_x, vw, MAXI(0, dw - vw), LOWORD(wp), h, SB_HORZ);
        scroll_by(nx - SE.scroll_x, 0);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        if (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) {
            POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(h, &pt);
            zoom_at(delta > 0 ? 1.15f : (1.0f / 1.15f), pt);
        } else if (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT) {
            scroll_by(-(delta * se_px(80) / WHEEL_DELTA), 0);
        } else {
            scroll_by(0, -(delta * se_px(80) / WHEEL_DELTA));
        }
        return 0;
    }
    case WM_MBUTTONDOWN:
        SE.panning = true;
        SE.pan_start = (POINT){GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        SE.pan_sx = SE.scroll_x;
        SE.pan_sy = SE.scroll_y;
        SetCapture(h);
        SetCursor(LoadCursorW(NULL, IDC_SIZEALL));
        return 0;
    case WM_MBUTTONUP:
        if (SE.panning) {
            SE.panning = false;
            if (GetCapture() == h) ReleaseCapture();
        }
        return 0;
    case WM_LBUTTONDOWN: {
        SetFocus(h);
        POINT vp = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (SE.space_down) {
            SE.panning = true;
            SE.pan_start = vp;
            SE.pan_sx = SE.scroll_x;
            SE.pan_sy = SE.scroll_y;
            SetCapture(h);
            SetCursor(LoadCursorW(NULL, IDC_SIZEALL));
            return 0;
        }
        POINT ip = view_to_img(vp);
        if (SE.tool == SE_T_TEXT) {
            text_begin(vp, ip);
            return 0;
        }
        text_commit();
        if (SE.tool == SE_T_NUMBER) {
            SeAnno a = {0};
            a.tool = SE_T_NUMBER;
            a.color = kColors[SE.color_idx];
            a.size_idx = SE.size_idx;
            a.a = ip;
            a.num = next_number();
            push_anno(&a);
            InvalidateRect(SE.hwnd, NULL, FALSE);
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        memset(&SE.live, 0, sizeof SE.live);
        SE.live.tool = SE.tool;
        SE.live.color = kColors[SE.color_idx];
        SE.live.size_idx = SE.size_idx;
        SE.live.a = SE.live.b = ip;
        if (uses_points(SE.tool))
            push_pt(&SE.live, ip);
        SE.drawing = true;
        SetCapture(h);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT vp = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (SE.panning) {
            int vw, vh, dw, dh;
            view_metrics(&vw, &vh, &dw, &dh, NULL, NULL);
            SE.scroll_x = CLAMPI(SE.pan_sx - (vp.x - SE.pan_start.x), 0, MAXI(0, dw - vw));
            SE.scroll_y = CLAMPI(SE.pan_sy - (vp.y - SE.pan_start.y), 0, MAXI(0, dh - vh));
            sync_scrollbars();
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        if (!SE.drawing)
            return 0;
        POINT ip = view_to_img(vp);
        if (uses_points(SE.live.tool))
            push_pt(&SE.live, ip);
        else
            SE.live.b = constrain_pt(SE.live.tool, SE.live.a, ip);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_LBUTTONUP:
        if (SE.panning) {
            SE.panning = false;
            if (GetCapture() == h) ReleaseCapture();
            return 0;
        }
        if (SE.drawing) {
            POINT ip = view_to_img((POINT){GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
            if (uses_points(SE.live.tool))
                push_pt(&SE.live, ip);
            else
                SE.live.b = constrain_pt(SE.live.tool, SE.live.a, ip);
            SE.drawing = false;
            if (GetCapture() == h) ReleaseCapture();
            bool valid = (uses_points(SE.live.tool))
                         ? SE.live.npts >= 1
                         : (SE.live.a.x != SE.live.b.x || SE.live.a.y != SE.live.b.y);
            if (!valid || !push_anno(&SE.live))
                anno_clear(&SE.live);
            else
                memset(&SE.live, 0, sizeof SE.live);
            InvalidateRect(SE.hwnd, NULL, FALSE);
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (SE.panning)
            SE.panning = false;
        if (SE.drawing) {
            SE.drawing = false;
            anno_clear(&SE.live);
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorW(NULL, SE.panning || SE.space_down ? IDC_SIZEALL
                                        : SE.tool == SE_T_TEXT      ? IDC_IBEAM
                                                                    : IDC_CROSS));
            return TRUE;
        }
        break;
    case WM_KEYDOWN:
    case WM_KEYUP:
        return SendMessageW(SE.hwnd, m, wp, lp);
    }
    return DefWindowProcW(h, m, wp, lp);
}

/* ---- main window procedure & lifecycle --------------------------------------------------- */

static LRESULT CALLBACK se_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paint_header(h);
        return 0;
    case WM_SIZE: {
        layout_header();
        if (SE.view)
            SetWindowPos(SE.view, NULL, 0, SE.header_h, LOWORD(lp), MAXI(1, (int)HIWORD(lp) - SE.header_h),
                         SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = se_px(660);
        mm->ptMinTrackSize.y = se_px(380);
        return 0;
    }
    case WM_DPICHANGED: {
        SE.s = (float)HIWORD(wp) / 96.0f;
        const RECT *sug = (const RECT *)lp;
        SetWindowPos(h, NULL, sug->left, sug->top, sug->right - sug->left, sug->bottom - sug->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int at = hit_header(pt);
        if (at != SE.hover) {
            SE.hover = at;
            InvalidateRect(h, NULL, FALSE);
        }
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (SE.hover != -1) {
            SE.hover = -1;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        SE.down = hit_header(pt);
        if (SE.down >= 0)
            SetCapture(h);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int was = SE.down, at = hit_header(pt);
        SE.down = -1;
        if (GetCapture() == h)
            ReleaseCapture();
        if (was >= 0 && was == at)
            se_command(at);
        else
            InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_KEYDOWN: {
        bool ctrl = GetKeyState(VK_CONTROL) < 0;
        bool shift = GetKeyState(VK_SHIFT) < 0;
        if (wp == VK_SPACE) {
            SE.space_down = true;
            return 0;
        }
        if (wp == VK_ESCAPE) {
            if (SE.te_wnd) {
                SE.te_cancel = true;
                SetFocus(SE.view);
            } else {
                se_command(SE_B_CLOSE);
            }
            return 0;
        }
        if (wp == VK_RETURN && !SE.te_wnd) {
            se_command(SE_B_OK);
            return 0;
        }
        if (ctrl && wp == 'Z') {
            se_command(shift ? SE_B_REDO : SE_B_UNDO);
            return 0;
        }
        if (ctrl && wp == 'Y') {
            se_command(SE_B_REDO);
            return 0;
        }
        if (ctrl && wp == 'C' && !SE.te_wnd) {
            se_command(SE_B_OK);
            return 0;
        }
        if (ctrl && wp == 'S') {
            se_command(SE_B_SAVE);
            return 0;
        }
        if (ctrl && wp == 'T') {
            se_command(SE_B_PIN);
            return 0;
        }
        if (ctrl && wp == '0') {
            se_command(SE_B_ZOOM);
            return 0;
        }
        if (!SE.te_wnd && wp >= '1' && wp <= '9') {
            se_command((int)(wp - '1'));
            return 0;
        }
        return 0;
    }
    case WM_KEYUP:
        if (wp == VK_SPACE) {
            SE.space_down = false;
            return 0;
        }
        return 0;
    case WM_CLOSE:
        se_command(SE_B_CLOSE);
        return 0;
    case WM_DESTROY: {
        bool notify = !SE.closing;
        SE.closing = true;
        text_commit();
        for (int i = 0; i < SE.n_all; i++)
            anno_clear(&SE.ann[i]);
        mem_free(SE.ann);
        anno_clear(&SE.live);
        if (SE.orig)
            VirtualFree(SE.orig, 0, MEM_RELEASE);
        img_destroy(&SE.slice);
        img_destroy(&SE.vp_buf);
        img_destroy(&SE.hdr_buf);
        if (SE.ui_font)
            DeleteObject(SE.ui_font);
        if (SE.mono_font)
            DeleteObject(SE.mono_font);
        if (SE.icon_big)
            DestroyIcon(SE.icon_big);
        if (SE.icon_small)
            DestroyIcon(SE.icon_small);
        memset(&SE, 0, sizeof SE);
        (void)notify;
        capture_note(END_LONG_DONE, NULL, true);
        return 0;
    }
    }
    return DefWindowProcW(h, m, wp, lp);
}

bool scroll_edit_active(void) { return SE.hwnd != NULL; }

void scroll_edit_close(void)
{
    if (SE.hwnd)
        DestroyWindow(SE.hwnd);
}

bool scroll_edit_open(uint32_t *canvas, int w, int h, POINT center, HWND daemon)
{
    if (!canvas || w <= 0 || h <= 0)
        return false;
    scroll_edit_close();

    HINSTANCE inst = GetModuleHandleW(NULL);
    HICON icon_big = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                       GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
    HICON icon_small = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                         GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = se_proc;
    wc.hInstance = inst;
    wc.hIcon = icon_big;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = SE_CLASS;
    RegisterClassW(&wc);

    WNDCLASSW vwc = {0};
    vwc.lpfnWndProc = view_proc;
    vwc.hInstance = inst;
    vwc.hCursor = LoadCursorW(NULL, IDC_CROSS);
    vwc.lpszClassName = SE_VIEW_CLASS;
    RegisterClassW(&vwc);

    memset(&SE, 0, sizeof SE);
    SE.icon_big = icon_big;
    SE.icon_small = icon_small;
    SE.orig = canvas;
    SE.w = w;
    SE.h = h;
    SE.daemon = daemon;
    SE.s = dpi_scale_at(center);
    SE.zoom = 1.0f;
    SE.tool = SE_T_RECT;
    SE.color_idx = 0;
    SE.size_idx = 1;
    SE.hover = SE.down = -1;

    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromPoint(center, MONITOR_DEFAULTTONEAREST), &mi);
    RECT work = mi.rcWork;
    int ww = work.right - work.left, wh = work.bottom - work.top;
    int hdr = se_px(84);
    int win_w = CLAMPI(w + se_px(56), se_px(680), ww * 88 / 100);
    int win_h = CLAMPI(h + hdr + se_px(64), se_px(480), wh * 90 / 100);
    int x = CLAMPI(center.x - win_w / 2, work.left, MAXI(work.left, work.right - win_w));
    int y = CLAMPI(center.y - win_h / 2, work.top, MAXI(work.top, work.bottom - win_h));

    SE.hwnd = CreateWindowExW(0, SE_CLASS, T(LONG_EDIT_TITLE), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                              x, y, win_w, win_h, NULL, NULL, inst, NULL);
    if (!SE.hwnd) {
        if (icon_big) DestroyIcon(icon_big);
        if (icon_small) DestroyIcon(icon_small);
        SE.orig = NULL;
        memset(&SE, 0, sizeof SE);
        return false;
    }
    if (icon_big)
        SendMessageW(SE.hwnd, WM_SETICON, ICON_BIG, (LPARAM)icon_big);
    if (icon_small)
        SendMessageW(SE.hwnd, WM_SETICON, ICON_SMALL, (LPARAM)icon_small);
    BOOL dark = is_dark_pal();
    DwmSetWindowAttribute(SE.hwnd, 20, &dark, sizeof dark);
    COLORREF caption = cref(se_theme().rail);
    DwmSetWindowAttribute(SE.hwnd, 35, &caption, sizeof caption);

    RECT cr = {0};
    GetClientRect(SE.hwnd, &cr);
    layout_header();
    SE.view = CreateWindowExW(0, SE_VIEW_CLASS, NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL,
                              0, SE.header_h, cr.right, MAXI(1, (int)cr.bottom - SE.header_h),
                              SE.hwnd, NULL, inst, NULL);
    if (!SE.view) {
        SE.orig = NULL;
        DestroyWindow(SE.hwnd);
        return false;
    }
    sync_scrollbars();
    ShowWindow(SE.hwnd, SW_SHOW);
    SetForegroundWindow(SE.hwnd);
    SetFocus(SE.view);
    LOGF("scroll", "edit open w=%d h=%d win=(%d,%d,%d,%d)", w, h, x, y, win_w, win_h);
    return true;
}
