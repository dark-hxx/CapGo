/* The long screenshot: the selection follows the end of the visible page as the user scrolls.
 *
 * The capture window is gone; a thin frame marks the region, a small bar below it
 * has the buttons, and a strip beside it shows what has been put together so far.
 * The user scrolls the page themselves, with the wheel or the keyboard, at their own
 * speed and in whatever program it is: nothing is sent to that program.
 *
 * Several times a second the region is read from the screen. A frame that differs
 * from the one before is placed on the canvas (the long picture so far) by its rows:
 *
 *   Every row of pixels gets one hash per vertical strip (STRIPS of them, the margins
 *   left out: a scroll bar moves at its own speed). Each row of the frame whose hash
 *   is rare among the canvas rows near the last position votes for the position that
 *   would put it on the canvas row with the same hash. Rows of plain background are
 *   everywhere and vote for nothing. Neither does anything that looks as it did in
 *   the frame before: what stays in place while the page moves (a side bar, a header)
 *   knows nothing about where the page went. The position with the most votes wins
 *   if it is clear of the runner-up; otherwise the frame is left out and the bar says
 *   to scroll back a little, until a frame fits again.
 *
 *   Scrolling forward appends newly visible rows. Scrolling back trims the canvas
 *   to the matched frame's bottom, down to the initial selection. A fixed header appears once, at
 *   the top. Rows at the bottom that did not move with the rest (a fixed footer)
 *   are held back and added once at the very end.
 *
 * Cost: one read of the region per tick, a pass over its pixels for the hashes, and a
 * few thousand table steps when something moved. Ticks slow down while nothing does. */
#pragma GCC optimize("O2")
#include "common.h"
#include "draw.h"
#include "image.h"
#include "lang.h"
#include "ocr.h"
#include "overlay.h"
#include "pin.h"
#include "shot.h"
#include "ui_chrome.h"
#include "ov_layout.inc"
#include <dwmapi.h>
#include <math.h>
#include <windowsx.h>
#include <xmmintrin.h>

#define LONG_CLASS L"CapGo.long"
#define STRIPS 8
#define MAX_ROWS 32000        /* of the long picture */
#define MAX_PIXELS 40000000   /* and of its size: 160 MB */
#define TICK_MS 30
#define TICK_QUIET_MS 120     /* while nothing changes */
#define TIMER_GRAB 1
#define HK_CANCEL 1
#define HK_DONE 2
enum { SC_EDGE_L = 1, SC_EDGE_R = 2, SC_EDGE_T = 4, SC_EDGE_B = 8 };

typedef struct {
    uint32_t key; /* a row's hash; 0: free */
    int32_t n;    /* canvas rows that have it */
    int32_t row[3];
} Slot;

enum { BT_OCR, BT_OCRCOPY, BT_EDIT, BT_PIN, BT_SAVE, BT_CLOSE, BT_OK, BT_COUNT }; /* the bar's buttons, left to right */
static const int kIcon[BT_COUNT] = {IC_OCR, IC_OCRCOPY, IC_PEN, IC_PIN, IC_SAVE, IC_CLOSE, IC_OK};

extern uint8_t O[]; /* the capture's state (ov_layout.inc) */
extern const uint32_t *ui_pal; /* the bars' colors, by P_* (ov_base.S, main.c) */
extern const uint32_t kPalDark[];

static struct {
    bool on, first, lost;
    bool reading; /* the text panel shows the picture's text: nothing is added meanwhile */
    bool locked;  /* true once scrolling produces extra rows: border is locked and click-through */
    bool frame_excluded; /* true when WDA_EXCLUDEFROMCAPTURE succeeded on L.frame */
    bool bar_excluded; /* current WDA_EXCLUDEFROMCAPTURE state of L.bar */
    RECT rc; /* the region on the screen */
    RECT vscr_rc; /* virtual desktop bounds for border resize/move */
    int w, h;
    float s;
    int frame_t;
    int drag_edges;
    POINT drag_pt;
    RECT drag_rc0;
    HWND frame, bar, view;
    Img shot;         /* the frame just read */
    uint32_t *canvas; /* reserved for max_rows, committed as it grows */
    size_t committed; /* bytes */
    int rows, max_rows;
    int pos;          /* the canvas row at the top of the last frame that fitted */
    uint32_t *chash;  /* STRIPS hashes per canvas row */
    uint32_t *fhash, *phash; /* per row of this frame, of the last one that fitted */
    int x0, sw;       /* the strips: first column, width */
    Slot *table;
    int tsize;
    int *vote;
    int quiet;        /* ticks without a change */
    uint32_t *thumb;  /* the canvas, small: tw wide */
    int tw, trows, tcap;
    Img handleimg, barimg, viewimg;
    int hover, down;  /* the bar's button under the mouse, pressed; -1 none */
} L;
static unsigned begun; /* long screenshots so far: one that waited for a dialog can tell whether it is still the one */

static int px(float v) { return (int)lroundf(v * L.s); }

static float sc_absf(float x) { return x < 0.f ? -x : x; }
static float sc_sqrtf(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x > 0.f ? x : 0.f))); }
static float sc_clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static float sc_sdf_dist(float x, float y, float cx, float cy, float hx, float hy, float r)
{
    float qx = sc_absf(x + 0.5f - cx) - (hx - r);
    float qy = sc_absf(y + 0.5f - cy) - (hy - r);
    if (qx <= 0.f && qy <= 0.f)
        return (qx > qy ? qx : qy) - r;
    float ax = qx > 0.f ? qx : 0.f;
    float ay = qy > 0.f ? qy : 0.f;
    return sc_sqrtf(ax * ax + ay * ay) - r;
}

static uint32_t sc_blend_rgb(uint32_t dst, uint32_t src, int alpha)
{
    int inv = 255 - alpha;
    uint32_t dr = (dst >> 16) & 0xFFu, dg = (dst >> 8) & 0xFFu, db = dst & 0xFFu;
    uint32_t sr = (src >> 16) & 0xFFu, sg = (src >> 8) & 0xFFu, sb = src & 0xFFu;
    uint32_t r = (dr * (uint32_t)inv + sr * (uint32_t)alpha + 127u) / 255u;
    uint32_t g = (dg * (uint32_t)inv + sg * (uint32_t)alpha + 127u) / 255u;
    uint32_t b = (db * (uint32_t)inv + sb * (uint32_t)alpha + 127u) / 255u;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

static uint32_t sc_premul(uint32_t rgb, int a)
{
    if (a <= 0)
        return 0;
    if (a >= 255)
        return 0xFF000000u | (rgb & 0xFFFFFFu);
    uint32_t r = (((rgb >> 16) & 0xFFu) * (uint32_t)a + 127u) / 255u;
    uint32_t g = (((rgb >> 8) & 0xFFu) * (uint32_t)a + 127u) / 255u;
    uint32_t b = ((rgb & 0xFFu) * (uint32_t)a + 127u) / 255u;
    return ((uint32_t)a << 24) | (r << 16) | (g << 8) | b;
}

static void sc_round_fill(Img *buf, float l, float t, float r, float b, float radius, uint32_t col, int alpha)
{
    if (!buf || !buf->px || r <= l || b <= t || alpha <= 0)
        return;
    GdiFlush();
    int x0 = MAXI(0, (int)l - 1), y0 = MAXI(0, (int)t - 1);
    int x1 = MINI(buf->w, (int)r + 2), y1 = MINI(buf->h, (int)b + 2);
    float cx = (l + r) * 0.5f, cy = (t + b) * 0.5f;
    float hx = (r - l) * 0.5f, hy = (b - t) * 0.5f;
    float rad = sc_clampf(radius, 0.f, hx < hy ? hx : hy);
    int a_max = CLAMPI(alpha, 0, 255);
    uint32_t rgb = col & 0xFFFFFFu;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = buf->px + (size_t)y * (size_t)buf->w;
        for (int x = x0; x < x1; x++) {
            float d = sc_sdf_dist((float)x, (float)y, cx, cy, hx, hy, rad);
            float cov = sc_clampf(0.5f - d, 0.f, 1.f);
            if (cov <= 0.002f)
                continue;
            int a = (int)lroundf(cov * (float)a_max);
            if (a >= 255)
                row[x] = 0xFF000000u | rgb;
            else if (a > 0)
                row[x] = sc_blend_rgb(row[x], rgb, a);
        }
    }
}

static void sc_round_ring(Img *buf, float l, float t, float r, float b, float radius, float width,
                          uint32_t col, int alpha)
{
    if (!buf || !buf->px || r <= l || b <= t || width <= 0.f || alpha <= 0)
        return;
    GdiFlush();
    int x0 = MAXI(0, (int)l - 1), y0 = MAXI(0, (int)t - 1);
    int x1 = MINI(buf->w, (int)r + 2), y1 = MINI(buf->h, (int)b + 2);
    float cx = (l + r) * 0.5f, cy = (t + b) * 0.5f;
    float hx = (r - l) * 0.5f, hy = (b - t) * 0.5f;
    float rad = sc_clampf(radius, 0.f, hx < hy ? hx : hy);
    int a_max = CLAMPI(alpha, 0, 255);
    uint32_t rgb = col & 0xFFFFFFu;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = buf->px + (size_t)y * (size_t)buf->w;
        for (int x = x0; x < x1; x++) {
            float d = sc_sdf_dist((float)x, (float)y, cx, cy, hx, hy, rad);
            float cov = sc_clampf(0.5f - d, 0.f, 1.f) - sc_clampf(0.5f - d - width, 0.f, 1.f);
            if (cov <= 0.002f)
                continue;
            int a = (int)lroundf(cov * (float)a_max);
            if (a >= 255)
                row[x] = 0xFF000000u | rgb;
            else if (a > 0)
                row[x] = sc_blend_rgb(row[x], rgb, a);
        }
    }
}

static void sc_round_mask_outside(Img *buf, float l, float t, float r, float b, float radius, uint32_t bg_col)
{
    if (!buf || !buf->px || r <= l || b <= t)
        return;
    GdiFlush();
    int x0 = MAXI(0, (int)l), y0 = MAXI(0, (int)t);
    int x1 = MINI(buf->w, (int)r + 1), y1 = MINI(buf->h, (int)b + 1);
    float cx = (l + r) * 0.5f, cy = (t + b) * 0.5f;
    float hx = (r - l) * 0.5f, hy = (b - t) * 0.5f;
    float rad = sc_clampf(radius, 0.f, hx < hy ? hx : hy);
    uint32_t rgb = bg_col & 0xFFFFFFu;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = buf->px + (size_t)y * (size_t)buf->w;
        bool mid_y = ((float)y + 0.5f) >= t + rad + 1.f && ((float)y + 0.5f) <= b - rad - 1.f;
        for (int x = x0; x < x1; x++) {
            if (mid_y && ((float)x + 0.5f) >= l + 1.f && ((float)x + 0.5f) <= r - 1.f) {
                x = MINI(x1, (int)(r - 1.f)) - 1;
                continue;
            }
            float d = sc_sdf_dist((float)x, (float)y, cx, cy, hx, hy, rad);
            if (d <= -0.5f)
                continue;
            if (d >= 0.5f) {
                row[x] = 0xFF000000u | rgb;
            } else {
                int a = CLAMPI((int)lroundf((d + 0.5f) * 255.f), 0, 255);
                if (a >= 255)
                    row[x] = 0xFF000000u | rgb;
                else if (a > 0)
                    row[x] = sc_blend_rgb(row[x], rgb, a);
            }
        }
    }
}

static void sc_panel_finish(Img *buf, float l, float t, float r, float b, float radius,
                            float border_w, uint32_t border_col)
{
    if (!buf || !buf->px)
        return;
    GdiFlush();
    float cx = (l + r) * 0.5f, cy = (t + b) * 0.5f;
    float hx = (r - l) * 0.5f, hy = (b - t) * 0.5f;
    float rad = sc_clampf(radius, 0.f, hx < hy ? hx : hy);
    uint32_t br = (border_col >> 16) & 0xFFu;
    uint32_t bg = (border_col >> 8) & 0xFFu;
    uint32_t bb = border_col & 0xFFu;
    float in_pad = border_w + 1.5f;
    for (int y = 0; y < buf->h; y++) {
        uint32_t *row = buf->px + (size_t)y * (size_t)buf->w;
        bool mid_y = ((float)y + 0.5f) >= t + rad + in_pad && ((float)y + 0.5f) <= b - rad - in_pad;
        for (int x = 0; x < buf->w; x++) {
            if (mid_y && ((float)x + 0.5f) >= l + in_pad && ((float)x + 0.5f) <= r - in_pad) {
                row[x] |= 0xFF000000u;
                continue;
            }
            float d = sc_sdf_dist((float)x, (float)y, cx, cy, hx, hy, rad);
            if (d >= 0.5f) {
                row[x] = 0;
            } else if (d <= -0.5f - border_w) {
                row[x] |= 0xFF000000u;
            } else {
                float cov_out = sc_clampf(0.5f - d, 0.f, 1.f);
                float cov_in = border_w > 0.f ? sc_clampf(0.5f - d - border_w, 0.f, 1.f) : cov_out;
                float cov_b = cov_out - cov_in;
                if (cov_out <= 0.002f) {
                    row[x] = 0;
                    continue;
                }
                uint32_t dst = row[x];
                uint32_t dr = (dst >> 16) & 0xFFu, dg = (dst >> 8) & 0xFFu, db = dst & 0xFFu;
                float cr = ((float)dr * cov_in + (float)br * cov_b) / cov_out;
                float cg = ((float)dg * cov_in + (float)bg * cov_b) / cov_out;
                float cb = ((float)db * cov_in + (float)bb * cov_b) / cov_out;
                int a = CLAMPI((int)lroundf(cov_out * 255.f), 0, 255);
                uint32_t rgb = ((uint32_t)CLAMPI((int)lroundf(cr), 0, 255) << 16) |
                               ((uint32_t)CLAMPI((int)lroundf(cg), 0, 255) << 8) |
                               (uint32_t)CLAMPI((int)lroundf(cb), 0, 255);
                row[x] = sc_premul(rgb, a);
            }
        }
    }
}

static void sc_ulw(HWND hwnd, const Img *im)
{
    if (!hwnd || !IsWindow(hwnd) || !im || !im->dc || im->w <= 0 || im->h <= 0)
        return;
    SIZE sz = {im->w, im->h};
    POINT pt_src = {0, 0};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd, NULL, NULL, &sz, im->dc, &pt_src, 0, &bf, ULW_ALPHA);
}

/* ---- rows ---- */

static inline uint32_t strip_hash(const uint32_t *p, int n)
{
    uint64_t a = 0x9E3779B97F4A7C15ull, b = 0xC2B2AE3D27D4EB4Full, v;
    int i = 0;
    for (; i + 4 <= n; i += 4) { /* two chains: the multiplies overlap */
        memcpy(&v, p + i, 8);
        a = (a ^ v) * 0xFF51AFD7ED558CCDull;
        memcpy(&v, p + i + 2, 8);
        b = (b ^ v) * 0xC4CEB9FE1A85EC53ull;
    }
    for (; i < n; i++)
        a = (a ^ p[i]) * 0xFF51AFD7ED558CCDull;
    a = (a ^ (b >> 32 | b << 32)) * 0x9E3779B97F4A7C15ull;
    uint32_t h = (uint32_t)(a >> 32);
    return h + !h; /* 0 marks a free slot */
}

/* While lost, fhash still holds the rejected frame; keep phash for matching on recovery. */
static bool hash_frame(void)
{
    const uint32_t *prev = L.lost ? L.fhash : L.phash;
    bool changed = L.first;
    for (int y = 0; y < L.h; y++) {
        const uint32_t *row = L.shot.px + (size_t)y * L.w + L.x0;
        uint32_t hashes[STRIPS];
        for (int s = 0; s < STRIPS; s++)
            hashes[s] = strip_hash(row + s * L.sw, L.sw);
        size_t offset = (size_t)y * STRIPS;
        if (!changed && memcmp(hashes, prev + offset, sizeof hashes))
            changed = true;
        memcpy(L.fhash + offset, hashes, sizeof hashes);
    }
    return changed;
}

static inline Slot *slot_of(uint32_t key)
{
    unsigned mask = (unsigned)L.tsize - 1, i = key & mask;
    while (L.table[i].key && L.table[i].key != key)
        i = (i + 1) & mask;
    return &L.table[i];
}

/* Where on the canvas this frame's top row is; false when it cannot be told. */
static bool place(int *at)
{
    int h = L.h, base = L.pos - h, nbin = 2 * h + 1;
    int lo = MAXI(L.pos - h, 0), hi = MINI(L.pos + 2 * h, L.rows);
    memset(L.vote, 0, (size_t)nbin * sizeof(int));
    for (int s = 0; s < STRIPS; s++) {
        memset(L.table, 0, (size_t)L.tsize * sizeof(Slot));
        for (int r = lo; r < hi; r++) {
            uint32_t key = L.chash[(size_t)r * STRIPS + s];
            Slot *e = slot_of(key);
            e->key = key;
            if (e->n < 3)
                e->row[e->n] = r;
            e->n++;
        }
        for (int y = 0; y < h; y++) {
            uint32_t key = L.fhash[(size_t)y * STRIPS + s];
            if (key == L.phash[(size_t)y * STRIPS + s])
                continue; /* as in the frame before: it did not move, so it says nothing about where */
            const Slot *e = slot_of(key);
            if (!e->key || e->n > 3)
                continue; /* not on the canvas here, or everywhere on it */
            for (int j = 0; j < e->n; j++) {
                unsigned bin = (unsigned)(e->row[j] - y - base);
                if (bin < (unsigned)nbin)
                    L.vote[bin]++;
            }
        }
    }
    int best = -1, most = 0, next = 0, need = MAXI(16, h / 8);
    for (int i = 0; i < nbin; i++) {
        if (L.vote[i] > most) {
            next = most;
            best = i;
            most = L.vote[i];
        } else if (L.vote[i] > next) {
            next = L.vote[i];
        }
    }
    if (most >= need && most >= 2 * next) {
        *at = base + best;
        return true;
    }
    /* What changed is on the canvas nowhere near (something on the page changed where it
     * stands, or the page went too far). Still in place if the frame looks like the
     * canvas does there. */
    int same = 0, all = 0;
    for (int y = MAXI(0, -L.pos); y < h && L.pos + y < L.rows; y++) {
        const uint32_t *f = L.fhash + (size_t)y * STRIPS, *c = L.chash + (size_t)(L.pos + y) * STRIPS;
        for (int s = 0; s < STRIPS; s++)
            same += f[s] == c[s];
        all += STRIPS;
    }
    *at = L.pos;
    return all && same * 4 >= all;
}

/* n rows of the frame, from row y, to the end of the canvas */
static void append(int y, int n)
{
    n = MINI(n, L.max_rows - L.rows);
    if (n <= 0)
        return;
    size_t row = (size_t)L.w * 4, need = (size_t)(L.rows + n) * row;
    if (need > L.committed) {
        size_t upto = (need + (4u << 20)) & ~(size_t)0xFFFF, all = (size_t)L.max_rows * row;
        upto = MINI(upto, all);
        if (!VirtualAlloc(L.canvas, upto, MEM_COMMIT, PAGE_READWRITE))
            return;
        L.committed = upto;
    }
    memcpy(L.canvas + (size_t)L.rows * L.w, L.shot.px + (size_t)y * L.w, (size_t)n * row);
    memcpy(L.chash + (size_t)L.rows * STRIPS, L.fhash + (size_t)y * STRIPS, (size_t)n * STRIPS * sizeof(uint32_t));
    L.rows += n;
}

/* the small copy of the canvas: every finished row of it, each pixel the average of
 * the canvas pixels it stands for */
static void thumb_update(void)
{
    int w = L.w, tw = L.tw;
    if (!tw)
        return;
    for (; L.trows < L.tcap && (L.trows + 1) * w / tw <= L.rows; L.trows++) {
        int y0 = L.trows * w / tw, y1 = (L.trows + 1) * w / tw;
        uint32_t *d = L.thumb + (size_t)L.trows * tw;
        for (int x = 0; x < tw; x++) {
            int xa = x * w / tw, xb = (x + 1) * w / tw;
            unsigned b = 0, g = 0, r = 0, n = (unsigned)((xb - xa) * (y1 - y0));
            for (int y = y0; y < y1; y++) {
                const uint32_t *p = L.canvas + (size_t)y * w;
                for (int i = xa; i < xb; i++) {
                    uint32_t v = p[i];
                    b += v & 255, g += v >> 8 & 255, r += v >> 16 & 255;
                }
            }
            d[x] = (r / n) << 16 | (g / n) << 8 | b / n;
        }
    }
}

static bool grab(void)
{
    HDC scr = GetDC(NULL);
    if (!scr)
        return false;
    BOOL ok = BitBlt(L.shot.dc, 0, 0, L.w, L.h, scr, L.rc.left, L.rc.top, SRCCOPY | CAPTUREBLT);
    ReleaseDC(NULL, scr);
    return ok != 0;
}

/* ---- the windows ---- */

/* the first button the bar has: without the module, not the two for text */
static int bar_first(void) { return ocr_there ? 0 : BT_EDIT; }

static RECT bar_button(int i)
{
    int pad_x = px(10), bs = px(30), ok_w = px(38), gap = px(4);
    int y = (L.barimg.h - bs) / 2;
    if (i == BT_COUNT - 1) {
        int x = L.barimg.w - pad_x - ok_w;
        return (RECT){x, y, x + ok_w, y + bs};
    }
    int x = L.barimg.w - pad_x - ok_w - (BT_COUNT - 1 - i) * (bs + gap);
    return (RECT){x, y, x + bs, y + bs};
}

/* the side of the bar that says what the long picture is doing */
static RECT bar_text_rect(void)
{
    RECT r = {px(10), 0, bar_button(bar_first()).left - px(14), L.barimg.h};
    return r;
}

static void bar_text(WCHAR *t, int cap, int *kind)
{
    *kind = 0; /* 0 = hint, 1 = dims badge, 2 = lost warning, 3 = full */
    if (L.drag_edges) {
        wsprintfW(t, L"%d \x00D7 %d px", L.rc.right - L.rc.left, L.rc.bottom - L.rc.top);
        *kind = 1;
    } else if (L.lost) {
        lstrcpynW(t, T(LONG_LOST), cap);
        *kind = 2;
    } else if (L.rows == L.max_rows) {
        lstrcpynW(t, T(LONG_FULL), cap);
        *kind = 3;
    } else if (L.rows <= L.h) {
        lstrcpynW(t, T(LONG_HINT), cap);
        *kind = 0;
    } else {
        wsprintfW(t, L"%d \x00D7 %d px", L.w, L.rows);
        *kind = 1;
    }
}

/* the bar, into its picture: what the picture is now, and the buttons */
static void bar_draw(void)
{
    if (!L.barimg.px)
        return;
    int bw = L.barimg.w, bh = L.barimg.h;
    RECT rc = {0, 0, bw, bh};
    Surf s = surf_img(&L.barimg, 0, 0);
    bool dark = ui_pal == kPalDark;
    uint32_t card_bg = dark ? 0x1E293Bu : 0xFFFFFFu;
    uint32_t card_edge = dark ? 0x334155u : 0xCBD5E1u;
    uint32_t sep_c = dark ? 0x334155u : 0xE2E8F0u;
    uint32_t sec_bg = dark ? 0x334155u : 0xF1F5F9u;
    uint32_t sec_hov = dark ? 0x475569u : 0xE2E8F0u;
    uint32_t sec_dn = dark ? 0x1E293Bu : 0xCBD5E1u;
    uint32_t sec_fg = dark ? 0xE2E8F0u : 0x334155u;

    d_fill(&s, rc, card_bg);

    int sep_x = bar_button(bar_first()).left - px(7);
    if (sep_x > px(16))
        d_fill(&s, (RECT){sep_x, px(10), sep_x + 1, bh - px(10)}, sep_c);

    float btn_rad = (float)px(7);
    float isz = (float)px(17);
    for (int i = bar_first(); i < BT_COUNT; i++) {
        RECT b = bar_button(i);
        bool hov = i == L.hover;
        bool dn = hov && i == L.down;
        bool act = i == BT_OCR && L.reading;
        uint32_t bfill, fg;
        if (i == BT_OK) {
            bfill = dn ? 0x1E40AFu : hov ? 0x1D4ED8u : 0x2563EBu;
            fg = 0xFFFFFFu;
        } else if (act) {
            bfill = dark ? 0x1E3A5Fu : 0xDBEAFEu;
            fg = dark ? 0x60A5FAu : 0x2563EBu;
        } else if (i == BT_CLOSE && hov) {
            bfill = dn ? (dark ? 0x991B1Bu : 0xFECACAu) : (dark ? 0x7F1D1Du : 0xFEE2E2u);
            fg = dark ? 0xFCA5A5u : 0xEF4444u;
        } else {
            bfill = dn ? sec_dn : hov ? sec_hov : sec_bg;
            fg = sec_fg;
        }
        sc_round_fill(&L.barimg, (float)b.left, (float)b.top, (float)b.right, (float)b.bottom, btn_rad, bfill, 255);
        d_icon(&s, kIcon[i], (float)(b.left + b.right) * 0.5f - isz * 0.5f,
               (float)(b.top + b.bottom) * 0.5f - isz * 0.5f, isz, fg);
    }

    WCHAR t[96];
    int kind = 0;
    bar_text(t, COUNTOF(t), &kind);
    bool mono = (kind == 1);
    HFONT f = CreateFontW(-px(mono ? 12 : 12), 0, 0, 0,
                          kind == 0 ? FW_NORMAL : FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          mono ? (FIXED_PITCH | FF_MODERN) : DEFAULT_PITCH,
                          mono ? L"Consolas" : T(FONT));
    HGDIOBJ old = SelectObject(L.barimg.dc, f ? f : GetStockObject(DEFAULT_GUI_FONT));
    RECT tr = bar_text_rect();
    SIZE tsz = {0, 0};
    GetTextExtentPoint32W(L.barimg.dc, t, lstrlenW(t), &tsz);

    uint32_t text_col = dark ? 0x94A3B8u : 0x64748Bu;
    if (kind == 1 || kind == 3) {
        uint32_t pill_c = dark ? 0x1E3A5Fu : 0xEFF6FFu;
        text_col = dark ? 0x93C5FDu : 0x1D4ED8u;
        int pw = MINI(tr.right - tr.left, (int)tsz.cx + px(16));
        int ph = px(24);
        int py = (bh - ph) / 2;
        if (pw > px(24)) {
            sc_round_fill(&L.barimg, (float)tr.left, (float)py, (float)(tr.left + pw), (float)(py + ph),
                          (float)px(6), pill_c, 255);
            tr.left += px(8);
            tr.right = tr.left + pw - px(16);
        }
    } else if (kind == 2) {
        uint32_t pill_c = dark ? 0x450A0Au : 0xFEF2F2u;
        uint32_t pill_ed = dark ? 0x991B1Bu : 0xFECACAu;
        text_col = dark ? 0xFCA5A5u : 0xDC2626u;
        int pw = MINI(tr.right - tr.left, (int)tsz.cx + px(16));
        int ph = px(24);
        int py = (bh - ph) / 2;
        if (pw > px(24)) {
            sc_round_fill(&L.barimg, (float)tr.left, (float)py, (float)(tr.left + pw), (float)(py + ph),
                          (float)px(6), pill_c, 255);
            sc_round_ring(&L.barimg, (float)tr.left, (float)py, (float)(tr.left + pw), (float)(py + ph),
                          (float)px(6), 1.f, pill_ed, 255);
            tr.left += px(8);
            tr.right = tr.left + pw - px(16);
        }
    }

    SetBkMode(L.barimg.dc, TRANSPARENT);
    SetTextColor(L.barimg.dc, RGB(text_col >> 16, text_col >> 8 & 255, text_col & 255));
    DrawTextW(L.barimg.dc, t, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(L.barimg.dc, old);
    if (f) DeleteObject(f);

    sc_panel_finish(&L.barimg, 0.f, 0.f, (float)bw, (float)bh, (float)px(11), 1.f, card_edge);
}

static void bar_update(void)
{
    if (!L.bar || !IsWindow(L.bar))
        return;
    bar_draw();
    sc_ulw(L.bar, &L.barimg);
}

static void bar_paint(HWND h)
{
    PAINTSTRUCT ps;
    BeginPaint(h, &ps);
    bar_update();
    EndPaint(h, &ps);
}

/* the strip: the end of the long picture so far, and a mark where the page is now */
static void view_draw(void)
{
    if (!L.viewimg.px)
        return;
    int vw = L.viewimg.w, vh = L.viewimg.h;
    bool dark = ui_pal == kPalDark;
    uint32_t card_bg = dark ? 0x1E293Bu : 0xFFFFFFu;
    uint32_t card_edge = dark ? 0x334155u : 0xCBD5E1u;
    uint32_t well_bg = dark ? 0x0F172Au : 0xF8FAFCu;
    uint32_t well_edge = dark ? 0x334155u : 0xE2E8F0u;

    Surf s = surf_img(&L.viewimg, 0, 0);
    d_fill(&s, (RECT){0, 0, vw, vh}, card_bg);

    int pad = px(8);
    bool show_hdr = vh >= px(136);
    int hdr_h = show_hdr ? px(22) : 0;
    if (show_hdr) {
        WCHAR dim[32];
        wsprintfW(dim, L"%d \x00D7 %d", L.w, MAXI(L.h, L.rows));
        RECT pr = {pad, pad, vw - pad, pad + hdr_h};
        uint32_t pbg = dark ? 0x0F172Au : 0xEFF6FFu;
        uint32_t pfg = dark ? 0x93C5FDu : 0x1D4ED8u;
        sc_round_fill(&L.viewimg, (float)pr.left, (float)pr.top, (float)pr.right, (float)pr.bottom,
                      (float)px(6), pbg, 255);
        HFONT f = CreateFontW(-px(11), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
        HGDIOBJ old = SelectObject(L.viewimg.dc, f ? f : GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(L.viewimg.dc, TRANSPARENT);
        SetTextColor(L.viewimg.dc, RGB(pfg >> 16, pfg >> 8 & 255, pfg & 255));
        DrawTextW(L.viewimg.dc, dim, -1, &pr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(L.viewimg.dc, old);
        if (f) DeleteObject(f);
    }

    RECT well = {pad, show_hdr ? (pad + hdr_h + px(6)) : pad, vw - pad, vh - pad};
    int well_w = well.right - well.left;
    int well_h = well.bottom - well.top;
    if (well_w > 4 && well_h > 4) {
        float well_rad = (float)px(9);
        sc_round_fill(&L.viewimg, (float)well.left, (float)well.top, (float)well.right, (float)well.bottom,
                      well_rad, well_bg, 255);
        int shown = MINI(L.trows, well_h), from = L.trows - shown;
        int copy_w = MINI(L.tw, well_w);
        if (shown > 0 && copy_w > 0 && L.thumb) {
            for (int y = 0; y < shown; y++) {
                const uint32_t *src = L.thumb + (size_t)(from + y) * (size_t)L.tw;
                uint32_t *dst = L.viewimg.px + (size_t)(well.top + y) * (size_t)vw + well.left;
                for (int x = 0; x < copy_w; x++)
                    dst[x] = src[x] | 0xFF000000u;
            }
        }
        sc_round_mask_outside(&L.viewimg, (float)well.left, (float)well.top, (float)well.right, (float)well.bottom,
                              well_rad, card_bg);

        if (!L.lost && shown > 0 && L.w > 0) {
            int y0 = well.top + L.pos * L.tw / L.w - from;
            int y1 = well.top + (L.pos + L.h) * L.tw / L.w - from;
            y0 = MAXI(y0, well.top);
            y1 = MINI(y1, well.top + MAXI(shown, 1));
            if (y1 > y0) {
                sc_round_fill(&L.viewimg, (float)(well.left + 1), (float)y0, (float)(well.right - 1), (float)y1,
                              (float)px(5), 0x2563EBu, 28);
                sc_round_ring(&L.viewimg, (float)(well.left + 1), (float)y0, (float)(well.right - 1), (float)y1,
                              (float)px(5), 2.f, 0x2563EBu, 255);
            }
        } else if (L.lost && shown > 0) {
            int yb = well.top + shown;
            int yt = MAXI(well.top, yb - px(6));
            sc_round_fill(&L.viewimg, (float)(well.left + 1), (float)yt, (float)(well.right - 1), (float)yb,
                          (float)px(3), 0xEF4444u, 220);
        }
        sc_round_ring(&L.viewimg, (float)well.left, (float)well.top, (float)well.right, (float)well.bottom,
                      well_rad, 1.f, well_edge, 255);
    }

    sc_panel_finish(&L.viewimg, 0.f, 0.f, (float)vw, (float)vh, (float)px(14), 1.f, card_edge);
}

static void view_update(void)
{
    if (!L.view || !IsWindow(L.view))
        return;
    view_draw();
    sc_ulw(L.view, &L.viewimg);
}

static void view_paint(HWND h)
{
    PAINTSTRUCT ps;
    BeginPaint(h, &ps);
    view_update();
    EndPaint(h, &ps);
}

/* The frame in L.shot goes onto the canvas. False when it is the same as the one before. */
static bool stitch_frame(void)
{
    if (!hash_frame())
        return false;
    if (L.first) {
        L.first = false;
        append(0, L.h);
    } else {
        int at;
        L.lost = !place(&at);
        if (L.lost)
            return true;
        if (at != L.pos) {
            int foot = 0; /* rows at the bottom that stayed where they were while the rest moved */
            while (foot < L.h / 2 && !memcmp(L.fhash + (size_t)(L.h - 1 - foot) * STRIPS, L.phash + (size_t)(L.h - 1 - foot) * STRIPS,
                                             STRIPS * sizeof(uint32_t)))
                foot++;
            /* Drop the previous footer on the way down, or the overshoot on the way back. */
            int keep = MAXI(0, MINI(L.pos, at)) + L.h - foot;
            if (L.rows > keep) {
                L.rows = keep;
                L.trows = MINI(L.trows, keep * L.tw / L.w);
            }
            L.pos = at;
            if (at + L.h - foot > L.rows && L.rows - at >= 0)
                append(L.rows - at, at + L.h - foot - L.rows);
        }
    }
    uint32_t *t = L.fhash;
    L.fhash = L.phash, L.phash = t;
    return true;
}

/* The end: what the last frame has below the canvas, the footer that was held back. */
static void stitch_finish(void)
{
    int rest = L.rows - MAXI(0, L.pos);
    if (!L.lost && rest >= 0 && rest < L.h)
        append(rest, L.h - rest);
}

static void stitch_free(void)
{
    if (L.canvas)
        VirtualFree(L.canvas, 0, MEM_RELEASE);
    img_destroy(&L.shot);
    mem_free(L.chash);
    mem_free(L.fhash);
    mem_free(L.phash);
    mem_free(L.table);
    mem_free(L.vote);
    L.canvas = NULL;
    L.chash = L.fhash = L.phash = NULL;
    L.table = NULL;
    L.vote = NULL;
}

/* a region w by h: everything the stitching needs, the canvas empty */
static bool stitch_start(int w, int h)
{
    L.w = w, L.h = h;
    L.first = true, L.lost = false;
    L.rows = L.pos = 0, L.committed = 0;
    L.max_rows = MAXI(MINI(MAX_ROWS, MAX_PIXELS / w), 2 * h);
    L.x0 = w / 16, L.sw = MAXI((w - 2 * L.x0) / STRIPS, 1);
    for (L.tsize = 1024; L.tsize < 6 * h; L.tsize *= 2)
        ;
    L.canvas = VirtualAlloc(NULL, (size_t)L.max_rows * w * 4, MEM_RESERVE, PAGE_READWRITE);
    L.chash = mem_alloc((size_t)L.max_rows * STRIPS * sizeof(uint32_t));
    L.fhash = mem_alloc((size_t)h * STRIPS * sizeof(uint32_t));
    L.phash = mem_alloc((size_t)h * STRIPS * sizeof(uint32_t));
    L.table = mem_alloc((size_t)L.tsize * sizeof(Slot));
    L.vote = mem_alloc((size_t)(2 * h + 1) * sizeof(int));
    return L.canvas && L.chash && L.fhash && L.phash && L.table && L.vote && img_create(&L.shot, w, h);
}

static void long_end(void);
static void long_done(int button);
static void hotkeys(bool on);
static HWND make(DWORD ex, int x, int y, int w, int h, bool exclude);
static POINT bar_position(RECT rc, RECT work, int bw, int bh, int gap);

static const uint8_t kHandleEdge[8] = {
    SC_EDGE_L | SC_EDGE_T, SC_EDGE_T, SC_EDGE_R | SC_EDGE_T,
    SC_EDGE_L,                        SC_EDGE_R,
    SC_EDGE_L | SC_EDGE_B, SC_EDGE_B, SC_EDGE_R | SC_EDGE_B,
};

static int frame_border_t(void) { return MAXI(2, px(2)); }
static int frame_handle_sz(void) { return MAXI(8, px(8)) & ~1; }

static int frame_pad(void)
{
    int bt = frame_border_t();
    if (L.locked)
        return bt;
    int hs = frame_handle_sz();
    return L.frame_excluded ? MAXI(bt, hs / 2) : hs;
}

static RECT frame_handle_rect(int idx, int w, int h)
{
    int pad = frame_pad(), hs = frame_handle_sz(), half = hs / 2;
    uint8_t e = kHandleEdge[idx];
    int cx = (e & SC_EDGE_L) ? (L.frame_excluded ? pad : pad - half)
           : (e & SC_EDGE_R) ? (L.frame_excluded ? pad + w : pad + w + half)
                             : pad + w / 2;
    int cy = (e & SC_EDGE_T) ? (L.frame_excluded ? pad : pad - half)
           : (e & SC_EDGE_B) ? (L.frame_excluded ? pad + h : pad + h + half)
                             : pad + h / 2;
    return (RECT){cx - half, cy - half, cx + half, cy + half};
}

static void frame_sync_geom(void)
{
    L.frame_t = frame_pad();
    if (!L.frame || !IsWindow(L.frame))
        return;
    if (L.locked) {
        win_move_frame(L.frame, L.rc, frame_border_t());
        return;
    }
    int w = L.rc.right - L.rc.left, h = L.rc.bottom - L.rc.top;
    int pad = L.frame_t, bt = frame_border_t();
    SetWindowPos(L.frame, HWND_TOPMOST, L.rc.left - pad, L.rc.top - pad, w + 2 * pad, h + 2 * pad,
                 SWP_NOACTIVATE | SWP_NOZORDER);
    HRGN rgn = CreateRectRgn(pad - bt, pad - bt, pad + w + bt, pad + h + bt);
    if (!rgn)
        return;
    HRGN hole = CreateRectRgn(pad, pad, pad + w, pad + h);
    if (hole) {
        CombineRgn(rgn, rgn, hole, RGN_DIFF);
        DeleteObject(hole);
    }
    for (int i = 0; i < 8; i++) {
        RECT hr = frame_handle_rect(i, w, h);
        HRGN hrg = CreateRoundRectRgn(hr.left, hr.top, hr.right + 1, hr.bottom + 1, 3, 3);
        if (hrg) {
            CombineRgn(rgn, rgn, hrg, RGN_OR);
            DeleteObject(hrg);
        }
    }
    if (!SetWindowRgn(L.frame, rgn, TRUE))
        DeleteObject(rgn);
}

static int frame_hit_edges(int cx, int cy, int w, int h)
{
    for (int i = 0; i < 8; i++) {
        RECT hr = frame_handle_rect(i, w, h);
        if (cx >= hr.left && cx < hr.right && cy >= hr.top && cy < hr.bottom)
            return kHandleEdge[i];
    }
    int pad = frame_pad(), corn = px(14), e = 0;
    if (cx < pad) e |= SC_EDGE_L;
    else if (cx >= pad + w) e |= SC_EDGE_R;
    if (cy < pad) e |= SC_EDGE_T;
    else if (cy >= pad + h) e |= SC_EDGE_B;
    if ((e & (SC_EDGE_L | SC_EDGE_R)) && !(e & (SC_EDGE_T | SC_EDGE_B))) {
        if (cy < pad + corn) e |= SC_EDGE_T;
        else if (cy >= pad + h - corn) e |= SC_EDGE_B;
    } else if ((e & (SC_EDGE_T | SC_EDGE_B)) && !(e & (SC_EDGE_L | SC_EDGE_R))) {
        if (cx < pad + corn) e |= SC_EDGE_L;
        else if (cx >= pad + w - corn) e |= SC_EDGE_R;
    }
    return e;
}

static LPCWSTR edge_cursor_id(int e)
{
    if (e == (SC_EDGE_L | SC_EDGE_T) || e == (SC_EDGE_R | SC_EDGE_B)) return IDC_SIZENWSE;
    if (e == (SC_EDGE_R | SC_EDGE_T) || e == (SC_EDGE_L | SC_EDGE_B)) return IDC_SIZENESW;
    if (e & (SC_EDGE_L | SC_EDGE_R)) return IDC_SIZEWE;
    if (e & (SC_EDGE_T | SC_EDGE_B)) return IDC_SIZENS;
    return IDC_ARROW;
}

static void frame_paint(HWND h)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    HBRUSH accent = CreateSolidBrush(RGB(37, 99, 235));
    FillRect(dc, &ps.rcPaint, accent);
    DeleteObject(accent);
    if (!L.locked) {
        int hs = frame_handle_sz();
        if (L.handleimg.w != hs || L.handleimg.h != hs) {
            img_destroy(&L.handleimg);
            img_create(&L.handleimg, hs, hs);
            if (L.handleimg.px) {
                Surf s = surf_img(&L.handleimg, 0, 0);
                d_fill(&s, (RECT){0, 0, hs, hs}, 0x2563EBu);
                ui_handle_draw(&s, (RECT){0, 0, hs, hs}, 1.5f * L.s, 1.5f * L.s, 0xFFFFFFu, 0x2563EBu, false);
                GdiFlush();
            }
        }
        if (L.handleimg.dc) {
            int w = L.rc.right - L.rc.left, hgt = L.rc.bottom - L.rc.top;
            for (int i = 0; i < 8; i++) {
                RECT hr = frame_handle_rect(i, w, hgt);
                BitBlt(dc, hr.left, hr.top, hs, hs, L.handleimg.dc, 0, 0, SRCCOPY);
            }
        }
    }
    EndPaint(h, &ps);
}

static void bar_reposition(void)
{
    if (!L.bar || !IsWindow(L.bar))
        return;
    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromRect(&L.rc, MONITOR_DEFAULTTONEAREST), &mi);
    POINT bar = bar_position(L.rc, mi.rcWork, L.barimg.w, L.barimg.h, L.frame_t + px(6));
    RECT bar_rc = {bar.x, bar.y, bar.x + L.barimg.w, bar.y + L.barimg.h}, tmp;
    bool overlap = IntersectRect(&tmp, &bar_rc, &L.rc) != 0;
    if (overlap != L.bar_excluded) {
        SetWindowDisplayAffinity(L.bar, overlap ? 0x11u : 0u);
        L.bar_excluded = overlap;
    }
    SetWindowPos(L.bar, HWND_TOPMOST, bar.x, bar.y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

static void view_setup(const RECT *mon)
{
    if (L.view) {
        DestroyWindow(L.view);
        L.view = NULL;
    }
    img_destroy(&L.viewimg);
    mem_free(L.thumb);
    L.thumb = NULL;
    L.tw = L.trows = L.tcap = 0;

    int w = L.rc.right - L.rc.left, h = L.rc.bottom - L.rc.top;
    int gap = L.frame_t + px(6), vpad = px(8);
    int vw = CLAMPI(w / 5, px(110), px(188)), vx = L.rc.right + gap;
    if (vx + vw > mon->right)
        vx = L.rc.left - gap - vw;
    if (vx >= mon->left && vw < w) {
        L.tw = vw - 2 * vpad;
        L.tcap = (int)((int64_t)L.max_rows * L.tw / w) + 1;
        L.thumb = mem_alloc((size_t)L.tcap * L.tw * 4);
        L.view = L.thumb ? make(WS_EX_LAYERED | WS_EX_TRANSPARENT, vx, L.rc.top, vw, h, false) : NULL;
        if (!L.view || !img_create(&L.viewimg, vw, h)) {
            if (L.view) { DestroyWindow(L.view); L.view = NULL; }
            mem_free(L.thumb);
            L.thumb = NULL;
            L.tw = 0;
        } else {
            int round = 1; /* DWMWCP_DONOTROUND: SDF rounded corners handle transparency */
            DwmSetWindowAttribute(L.view, 33, &round, sizeof round);
        }
    }
}

static void frame_lock(void)
{
    if (L.locked)
        return;
    L.locked = true;
    if (L.frame && IsWindow(L.frame)) {
        LONG_PTR ex = GetWindowLongPtrW(L.frame, GWL_EXSTYLE);
        SetWindowLongPtrW(L.frame, GWL_EXSTYLE, ex | WS_EX_TRANSPARENT);
        frame_sync_geom();
        InvalidateRect(L.frame, NULL, FALSE);
    }
    bar_reposition();
}

static void long_apply_resize(void)
{
    int w = L.rc.right - L.rc.left, h = L.rc.bottom - L.rc.top;
    stitch_free();
    if (!stitch_start(w, h)) {
        long_end();
        return;
    }
    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromRect(&L.rc, MONITOR_DEFAULTTONEAREST), &mi);
    view_setup(&mi.rcMonitor);
    bar_reposition();
    L.quiet = 0;
    if (L.view) {
        view_update();
        SetWindowPos(L.view, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    bar_update();
    SetWindowPos(L.bar, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetTimer(L.bar, TIMER_GRAB, TICK_MS, NULL);
}

/* the text panel is gone: the keys and the scrolling are the long screenshot's again */
static void reading_end(void)
{
    L.reading = false;
    hotkeys(true);
    SetTimer(L.bar, TIMER_GRAB, TICK_MS, NULL);
    bar_update();
}

static void sample_frame(void)
{
    bool was_first = L.first, was_lost = L.lost;
    int rows = L.rows, pos = L.pos;
    grab();
    if (!stitch_frame()) {
        if (++L.quiet == 12)
            SetTimer(L.bar, TIMER_GRAB, TICK_QUIET_MS, NULL);
        return;
    }
    if (L.quiet >= 12 || was_first) {
        if (was_first)
            LOGF("scroll", "first_frame rows=%d lost=%d", L.rows, L.lost);
        SetTimer(L.bar, TIMER_GRAB, TICK_MS, NULL);
    }
    if (!L.locked && L.rows > L.h)
        frame_lock();
    L.quiet = 0;
    thumb_update();
    if (L.view && (rows != L.rows || pos != L.pos || was_lost != L.lost))
        view_update();
    if (rows != L.rows || was_lost != L.lost)
        bar_update();
}

static void tick(void)
{
    if (ov_active()) { /* a capture began: this one is over */
        LOGF("scroll", "tick abort: ov_active=1");
        long_end();
        return;
    }
    if (L.reading) { /* until the text panel is closed */
        if (ocr_picture_shown())
            return;
        reading_end();
    }
    sample_frame();
}

static int bar_hit(LPARAM lp)
{
    POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
    for (int i = bar_first(); i < BT_COUNT; i++) {
        RECT b = bar_button(i);
        if (PtInRect(&b, p))
            return i;
    }
    return -1;
}

static LRESULT CALLBACK frame_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_PAINT:
        frame_paint(h);
        return 0;
    case WM_SETCURSOR:
        if (L.on && !L.locked && !L.reading && LOWORD(lp) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(h, &pt);
            int w = L.rc.right - L.rc.left, hgt = L.rc.bottom - L.rc.top;
            int e = L.drag_edges ? L.drag_edges : frame_hit_edges(pt.x, pt.y, w, hgt);
            SetCursor(LoadCursorW(NULL, edge_cursor_id(e)));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
        if (L.on && !L.locked && !L.reading) {
            POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int w = L.rc.right - L.rc.left, hgt = L.rc.bottom - L.rc.top;
            int e = frame_hit_edges(pt.x, pt.y, w, hgt);
            if (!e)
                break;
            L.drag_edges = e;
            GetCursorPos(&L.drag_pt);
            L.drag_rc0 = L.rc;
            KillTimer(L.bar, TIMER_GRAB);
            if (L.view)
                ShowWindow(L.view, SW_HIDE);
            SetCapture(h);
            bar_update();
            return 0;
        }
        break;
    case WM_MOUSEMOVE:
        if (L.on && !L.locked && L.drag_edges) {
            POINT pt;
            GetCursorPos(&pt);
            int dx = pt.x - L.drag_pt.x, dy = pt.y - L.drag_pt.y;
            RECT nr = L.drag_rc0;
            const int min_sz = 32;
            if (L.drag_edges & SC_EDGE_L) nr.left = CLAMPI(nr.left + dx, L.vscr_rc.left, nr.right - min_sz);
            if (L.drag_edges & SC_EDGE_R) nr.right = CLAMPI(nr.right + dx, nr.left + min_sz, L.vscr_rc.right);
            if (L.drag_edges & SC_EDGE_T) nr.top = CLAMPI(nr.top + dy, L.vscr_rc.top, nr.bottom - min_sz);
            if (L.drag_edges & SC_EDGE_B) nr.bottom = CLAMPI(nr.bottom + dy, nr.top + min_sz, L.vscr_rc.bottom);
            if (!rect_eq(&nr, &L.rc)) {
                L.rc = nr;
                frame_sync_geom();
                InvalidateRect(L.frame, NULL, FALSE);
                bar_reposition();
                bar_update();
            }
            return 0;
        }
        break;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (L.drag_edges) {
            L.drag_edges = 0;
            if (GetCapture() == h)
                ReleaseCapture();
            if (!L.on)
                return 0;
            if (!rect_eq(&L.rc, &L.drag_rc0)) {
                long_apply_resize();
            } else {
                if (L.view)
                    SetWindowPos(L.view, HWND_TOPMOST, 0, 0, 0, 0,
                                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
                SetWindowPos(L.bar, HWND_TOPMOST, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
                bar_update();
                SetTimer(L.bar, TIMER_GRAB, TICK_MS, NULL);
            }
        }
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static LRESULT CALLBACK long_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_ERASEBKGND)
        return 1;
    if (m == WM_MOUSEACTIVATE)
        return MA_NOACTIVATE; /* the keyboard stays with the page being scrolled */
    if (h == L.view && m == WM_PAINT) {
        view_paint(h);
        return 0;
    }
    if (h == L.frame)
        return frame_proc(h, m, wp, lp);
    if (h != L.bar || !L.on)
        return DefWindowProcW(h, m, wp, lp);
    switch (m) {
    case WM_PAINT: bar_paint(h); return 0;
    case WM_TIMER: tick(); return 0;
    case WM_HOTKEY:
        LOGF("scroll", "WM_HOTKEY wp=%d", (int)wp);
        if (wp == HK_DONE && L.drag_edges)
            return 0;
        long_done(wp == HK_DONE ? BT_OK : BT_CLOSE);
        return 0;
    case WM_MOUSEMOVE: {
        int at = bar_hit(lp);
        if (at != L.hover) {
            L.hover = at;
            bar_update();
        }
        TRACKMOUSEEVENT tme = {sizeof tme, TME_LEAVE, h, 0};
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        L.hover = L.down = -1;
        bar_update();
        return 0;
    case WM_LBUTTONDOWN:
        L.down = bar_hit(lp);
        bar_update();
        return 0;
    case WM_LBUTTONUP: {
        int at = bar_hit(lp), was = L.down;
        L.down = -1;
        bar_update();
        if (at >= 0 && at == was)
            long_done(at);
        return 0;
    }
    }
    return DefWindowProcW(h, m, wp, lp);
}

static HWND make(DWORD ex, int x, int y, int w, int h, bool exclude)
{
    HWND wnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | ex, LONG_CLASS, L"CapGo", WS_POPUP, x, y, w, h, NULL,
                               NULL, GetModuleHandleW(NULL), NULL);
    if (wnd && exclude)
        SetWindowDisplayAffinity(wnd, 0x11); /* WDA_EXCLUDEFROMCAPTURE: when overlapping rc */
    return wnd;
}

static void show_windows(bool show)
{
    if (show) {
        view_update();
        bar_update();
    }
    HWND windows[] = {L.frame, L.view, L.bar}; /* raise the buttons last */
    for (int i = 0; i < COUNTOF(windows); i++) {
        HWND wnd = windows[i];
        if (!wnd)
            continue;
        if (show)
            SetWindowPos(wnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        else
            ShowWindow(wnd, SW_HIDE);
    }
}

/* The keyboard belongs to the page being scrolled, so Esc and Enter come as hotkeys. */
static void hotkeys(bool on)
{
    if (on) {
        BOOL ok1 = RegisterHotKey(L.bar, HK_CANCEL, 0, VK_ESCAPE);
        BOOL ok2 = RegisterHotKey(L.bar, HK_DONE, 0, VK_RETURN);
        LOGF("scroll", "hotkeys on esc=%d enter=%d", ok1 != 0, ok2 != 0);
    } else {
        UnregisterHotKey(L.bar, HK_CANCEL);
        UnregisterHotKey(L.bar, HK_DONE);
    }
}

static void long_end_ex(bool notify)
{
    if (!L.on)
        return;
    LOGF("scroll", "long_end rows=%d", L.rows);
    L.on = false;
    if (L.bar) {
        KillTimer(L.bar, TIMER_GRAB);
        hotkeys(false);
    }
    if (L.reading)
        ocr_picture_hide();
    if (L.drag_edges && L.frame && GetCapture() == L.frame)
        ReleaseCapture();
    HWND w[3] = {L.frame, L.bar, L.view};
    for (int i = 0; i < 3; i++)
        if (w[i])
            DestroyWindow(w[i]);
    stitch_free();
    img_destroy(&L.handleimg);
    img_destroy(&L.barimg);
    img_destroy(&L.viewimg);
    mem_free(L.thumb);
    memset(&L, 0, sizeof L);
    if (notify)
        capture_note(END_LONG_DONE, NULL, true);
}

static void long_end(void) { long_end_ex(true); }

/* The text of the long picture as it is now. In the panel (it stands beside the region
 * and the strip, and the picture stops growing while it shows), or to the clipboard,
 * which ends the long screenshot like copying the picture does. */
static void long_text(bool panel)
{
    if (L.reading) { /* the button again: the panel goes, scrolling goes on */
        ocr_picture_hide();
        reading_end();
        return;
    }
    int rows = L.rows;
    RECT beside = L.rc, view;
    if (L.view && GetWindowRect(L.view, &view))
        beside = rect_union(beside, view);
    stitch_finish(); /* with what the last frame has below the canvas */
    bool sent = ocr_picture(L.canvas, L.w, L.rows, beside, panel ? L.bar : NULL);
    L.rows = rows;
    L.trows = MINI(L.trows, rows * L.tw / L.w);
    if (!sent && ocr_there) { /* the module is there, the picture could not be handed over: it stays */
        MessageBeep(MB_ICONWARNING);
        return;
    }
    if (!panel || !sent) {
        long_end();
        return;
    }
    L.reading = true;
    hotkeys(false); /* Enter and Esc are for the panel's text now */
    SetTimer(L.bar, TIMER_GRAB, 300, NULL);
    bar_update();
}

void long_cancel(void) { long_end(); }

/* a button of the bar, Enter (like its check mark) or Esc (like its cross) */
static void long_done(int button)
{
    LOGF("scroll", "long_done btn=%d first=%d rows=%d", button, L.first, L.rows);
    if (button == BT_CLOSE && !L.first && L.rows) { /* a picture would be lost: the user may be asked first */
        bool keys = !L.reading;
        if (keys)
            hotkeys(false); /* Esc and Enter are the question's while it shows */
        KillTimer(L.bar, TIMER_GRAB);
        bool go = leave_ok(L.bar);
        if (!L.on)
            return; /* ended meanwhile: a capture began */
        if (!go) {
            SetTimer(L.bar, TIMER_GRAB, L.reading ? 300 : TICK_MS, NULL);
            if (keys && !L.reading)
                hotkeys(true);
            return;
        }
    }
    if (button == BT_CLOSE || L.first || !L.rows) {
        long_end();
        return;
    }
    if (!L.reading)
        sample_frame(); /* the last scroll may have arrived between timer ticks */
    if (button == BT_OCR || button == BT_OCRCOPY) {
        long_text(button == BT_OCR);
        return;
    }
    if (L.reading) {
        ocr_picture_hide();
        L.reading = false;
        hotkeys(true); /* as long_end and the save dialog expect them */
    }
    KillTimer(L.bar, TIMER_GRAB);
    int rows = L.rows;
    stitch_finish();
    HWND daemon = *(HWND *)(O + OV_DAEMON);
    if (button == BT_EDIT) {
        uint32_t *canvas = L.canvas;
        int w = L.w, h = L.rows;
        POINT mid = {(L.rc.left + L.rc.right) / 2, (L.rc.top + L.rc.bottom) / 2};
        L.canvas = NULL;
        if (scroll_edit_open(canvas, w, h, mid, daemon)) {
            long_end_ex(false);
            return;
        }
        L.canvas = canvas;
        L.rows = rows;
        L.trows = MINI(L.trows, rows * L.tw / L.w);
        MessageBeep(MB_ICONWARNING);
        L.quiet = 0;
        SetTimer(L.bar, TIMER_GRAB, TICK_MS, NULL);
        return;
    }
    bool done; /* false: the dialog was cancelled, or the pin or the copy failed */
    if (button == BT_SAVE) {
        WCHAR path[MAX_PATH * 2];
        unsigned mine = begun;
        show_windows(false);
        hotkeys(false); /* Enter and Esc are the dialog's now */
        done = save_dialog(path, COUNTOF(path), (L.rc.left + L.rc.right) / 2, (L.rc.top + L.rc.bottom) / 2);
        if (!L.on || mine != begun)
            return; /* ended while the dialog was open, maybe by a capture that began another */
        if (done && !capture_saved(path, L.canvas, L.w, L.w, L.rows)) {
            MessageBoxW(NULL, T(OV_SAVE_FAILED), L"CapGo", MB_OK | MB_ICONWARNING);
            if (mine != begun)
                return;
        }
    } else if (button == BT_PIN) {
        Img im;
        done = img_create(&im, L.w, L.rows);
        if (done) {
            memcpy(im.px, L.canvas, (size_t)L.w * L.rows * 4);
            done = capture_pin(&im, 0, 0, true);
        }
    } else {
        done = capture_copy(daemon, L.canvas, L.w, L.w, L.rows);
    }
    if (!done) {
        L.rows = rows; /* the picture stays: on with the scrolling */
        L.trows = MINI(L.trows, rows * L.tw / L.w);
        if (button == BT_SAVE) {
            show_windows(true);
            hotkeys(true);
        } else {
            MessageBeep(MB_ICONWARNING);
        }
        L.quiet = 0;
        SetTimer(L.bar, TIMER_GRAB, TICK_MS, NULL);
        return;
    }
    if (button == BT_SAVE) {
        long_end();
        return;
    }
    /* the end comes before also_save, so the canvas outlives it */
    uint32_t *canvas = L.canvas;
    int w = L.w, h = L.rows, x = (L.rc.left + L.rc.right) / 2, y = (L.rc.top + L.rc.bottom) / 2;
    L.canvas = NULL;
    long_end();
    also_save(canvas, w, h, x, y);
    VirtualFree(canvas, 0, MEM_RELEASE);
}

/* Keep the buttons clear of the taskbar on the selection's monitor, even for a spanning selection. */
static POINT bar_position(RECT rc, RECT work, int bw, int bh, int gap)
{
    int x = CLAMPI(rc.right - bw, work.left, MAXI(work.left, work.right - bw));
    int y = rc.bottom + gap;
    if (y + bh > work.bottom)
        y = rc.top - gap - bh >= work.top ? rc.top - gap - bh : rc.bottom - bh - px(6);
    return (POINT){x, CLAMPI(y, work.top, MAXI(work.top, work.bottom - bh))};
}

/* Called by the capture, which closes right after: the selection becomes the region. */
void long_begin(void)
{
    long_end();
    begun++;
    const Shot *sh = (const Shot *)(O + OV_SHOT);
    const RECT *sel = (const RECT *)(O + OV_SEL);
    RECT rc = {sh->vx + sel->left, sh->vy + sel->top, sh->vx + sel->right, sh->vy + sel->bottom};
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    LOGF("scroll", "long_begin sh=(%d,%d,%d,%d) sel=(%d,%d,%d,%d) rc=(%d,%d,%d,%d) w=%d h=%d ocr=%d",
         sh->vx, sh->vy, sh->vw, sh->vh, sel->left, sel->top, sel->right, sel->bottom,
         rc.left, rc.top, rc.right, rc.bottom, w, h, ocr_there);
    if (w < 32 || h < 32) {
        LOGF("scroll", "long_begin abort: too small w=%d h=%d", w, h);
        return;
    }
    POINT mid = {(rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2};
    int vx0 = GetSystemMetrics(SM_XVIRTUALSCREEN), vy0 = GetSystemMetrics(SM_YVIRTUALSCREEN);
    L.vscr_rc = (RECT){vx0, vy0, vx0 + GetSystemMetrics(SM_CXVIRTUALSCREEN), vy0 + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    L.rc = rc, L.s = dpi_scale_at(mid);
    L.locked = false;
    L.hover = L.down = -1;
    L.on = true;
    if (!stitch_start(w, h)) {
        LOGF("scroll", "long_begin abort: stitch_start failed canvas=%d chash=%d fhash=%d phash=%d table=%d vote=%d shot=%d",
             L.canvas != NULL, L.chash != NULL, L.fhash != NULL, L.phash != NULL,
             L.table != NULL, L.vote != NULL, L.shot.px != NULL);
        long_end();
        return;
    }

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = long_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = LONG_CLASS;
    RegisterClassW(&wc);
    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT *mon = &mi.rcMonitor;

    /* the frame: a solid accent ring + 8 handles matching the capture overlay until scrolling starts */
    L.frame = win_make_frame(LONG_CLASS, rc, frame_border_t(), WS_EX_LAYERED);
    L.frame_excluded = L.frame && SetWindowDisplayAffinity(L.frame, 0x11u) != 0;
    frame_sync_geom();
    int gap = L.frame_t + px(6);
    /* the strip with the long picture: right of the region, else left of it, else none */
    view_setup(mon);
    /* the bar: below the region, else above it, else inside its bottom edge */
    int bw = px(244) + (BT_COUNT - 1 - bar_first()) * px(34) + px(38) + px(20), bh = px(42);
    POINT bar = bar_position(rc, mi.rcWork, bw, bh, gap);
    RECT bar_rc = {bar.x, bar.y, bar.x + bw, bar.y + bh}, tmp;
    bool bar_overlaps = IntersectRect(&tmp, &bar_rc, &rc) != 0;
    L.bar_excluded = bar_overlaps;
    SetLastError(0);
    L.bar = make(WS_EX_LAYERED, bar.x, bar.y, bw, bh, bar_overlaps);
    DWORD bar_err = GetLastError();
    bool bar_img_ok = L.bar && img_create(&L.barimg, bw, bh);
    LOGF("scroll", "long_begin wins frame=%d view=%d bar=%d bar=(%d,%d,%d,%d) overlap=%d err=%lu",
         L.frame != NULL, L.view != NULL, L.bar != NULL, bar.x, bar.y, bw, bh, bar_overlaps, (unsigned long)bar_err);
    if (!bar_img_ok) {
        LOGF("scroll", "long_begin abort: bar=%d barimg=%d err=%lu", L.bar != NULL, L.barimg.px != NULL,
             (unsigned long)bar_err);
        long_end();
        return;
    }
    int round = 1; /* DWMWCP_DONOTROUND: SDF rounded corners handle transparency */
    DwmSetWindowAttribute(L.bar, 33, &round, sizeof round);
    hotkeys(true);
    show_windows(true);
    LOGF("scroll", "long_begin shown frame_vis=%d view_vis=%d bar_vis=%d",
         L.frame ? IsWindowVisible(L.frame) : -1, L.view ? IsWindowVisible(L.view) : -1,
         L.bar ? IsWindowVisible(L.bar) : -1);
    SetTimer(L.bar, TIMER_GRAB, 150, NULL); /* the first frame: once the capture window is off the screen */
    capture_note(END_LONG, NULL, true);
}

/* ---- headless CLI auto-scroll (`CapGo.exe --scroll-cli`) ------------------------ */

static void scroll_write_utf8(const WCHAR *p, int len)
{
    if (!p || len <= 0)
        return;
    int n = WideCharToMultiByte(CP_UTF8, 0, p, len, NULL, 0, NULL, NULL);
    char *u = n > 0 ? mem_alloc((size_t)n + 1) : NULL;
    DWORD wr;
    if (u) {
        WideCharToMultiByte(CP_UTF8, 0, p, len, u, n, NULL, NULL);
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), u, (DWORD)n, &wr, NULL);
        mem_free(u);
    }
}

static void scroll_cli_err(bool json, int code, const WCHAR *kind, const WCHAR *msg)
{
    if (!json) {
        if (msg && *msg)
            scroll_write_utf8(msg, lstrlenW(msg));
        return;
    }
    Str clean = {0}, j = {0};
    int mlen = msg ? lstrlenW(msg) : 0;
    while (mlen > 0 && (msg[mlen - 1] == L'\n' || msg[mlen - 1] == L'\r'))
        mlen--;
    if (mlen > 0)
        str_addn(&clean, msg, mlen);
    str_addf(&j, L"{\"ok\":false,\"code\":%d,\"error\":", code);
    str_add_json(&j, kind);
    str_add(&j, L",\"message\":");
    str_add_json(&j, clean.p ? clean.p : L"");
    str_add(&j, L"}\n");
    scroll_write_utf8(j.p, j.n);
    str_free(&clean);
    str_free(&j);
}

static int scroll_parse_int(const WCHAR *s, bool *ok_out)
{
    if (!s || !*s) {
        if (ok_out) *ok_out = false;
        return 0;
    }
    int sign = 1;
    if (*s == L'-') {
        sign = -1;
        s++;
    }
    if (!*s) {
        if (ok_out) *ok_out = false;
        return 0;
    }
    long long v = 0;
    while (*s) {
        if (*s < L'0' || *s > L'9' || v > 10000000LL) {
            if (ok_out) *ok_out = false;
            return 0;
        }
        v = v * 10 + (*s++ - L'0');
    }
    if (ok_out) *ok_out = true;
    return (int)(v * sign);
}

/* The helper receives the resolved root as fixed-width hexadecimal (%p), including NULL. */
static bool scroll_parse_target(const WCHAR *s, HWND *out)
{
    uintptr_t v = 0;
    if (lstrlenW(s) != 2 * sizeof(uintptr_t))
        return false;
    for (; *s; s++) {
        unsigned d = *s >= L'0' && *s <= L'9' ? (unsigned)(*s - L'0') :
                     *s >= L'A' && *s <= L'F' ? (unsigned)(*s - L'A' + 10) : 16;
        if (d >= 16)
            return false;
        v = (v << 4) | d;
    }
    *out = (HWND)v;
    return true;
}

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002u
#endif

typedef struct {
    bool window_mode;
    HWND root;
    Img buf;
    int crop_x, crop_y;
} ScrollGrab;

/* Find the deepest visible, enabled child at screen_pt inside root without relying on screen Z-order. */
static HWND scroll_child_at(HWND root, POINT screen_pt)
{
    HWND cur = root;
    for (int depth = 0; depth < 64; depth++) {
        POINT cpt = screen_pt;
        if (!ScreenToClient(cur, &cpt))
            break;
        HWND child = ChildWindowFromPointEx(cur, cpt, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT);
        if (!child || child == cur)
            break;
        cur = child;
    }
    return cur;
}

/* Keep the target stationary and unminimized without requiring foreground focus; screen mode also checks occlusion. */
static bool scroll_target_ready(bool window_mode, HWND target, HWND root, POINT pt, const RECT *bounds)
{
    RECT now;
    if (!IsWindow(target) || !IsWindow(root) || !IsWindowVisible(root) || IsIconic(root) ||
        !GetWindowRect(root, &now) || !EqualRect(&now, bounds))
        return false;
    return window_mode || GetAncestor(WindowFromPoint(pt), GA_ROOT) == root;
}

static bool scroll_cli_grab(const ScrollGrab *sg)
{
    if (!sg->window_mode)
        return grab();
    HDC dst = sg->buf.px ? sg->buf.dc : L.shot.dc;
    BOOL ok = PrintWindow(sg->root, dst, PW_RENDERFULLCONTENT);
    if (!ok)
        ok = PrintWindow(sg->root, dst, 0);
    if (!ok)
        return false;
    GdiFlush();
    if (sg->buf.px) {
        for (int y = 0; y < L.h; y++) {
            const uint32_t *src = sg->buf.px + (size_t)(sg->crop_y + y) * sg->buf.w + sg->crop_x;
            uint32_t *out = L.shot.px + (size_t)y * L.w;
            for (int x = 0; x < L.w; x++)
                out[x] = src[x] | 0xFF000000u;
        }
    } else {
        size_t npx = (size_t)L.w * L.h;
        for (size_t i = 0; i < npx; i++)
            L.shot.px[i] |= 0xFF000000u;
    }
    return true;
}

static void scroll_cli_cleanup(ScrollGrab *sg)
{
    img_destroy(&sg->buf);
    stitch_free();
}

/* CapGo.exe --scroll-cli x y w h sx sy steps wheel delay_ms max_h max_w timeout_s out root [--json] */
int scroll_cli_main(int argc, WCHAR **argv)
{
    bool json = argc > 16 && arg_eq(argv[16], L"--json");
    if (argc < 16 || argc > 17 || (argc == 17 && !json)) {
        scroll_cli_err(json, EXIT_USAGE, L"usage", L"Invalid --scroll-cli arguments\n");
        return EXIT_USAGE;
    }
    bool okp = true;
    int x = scroll_parse_int(argv[2], &okp); if (!okp) goto bad_usage;
    int y = scroll_parse_int(argv[3], &okp); if (!okp) goto bad_usage;
    int w = scroll_parse_int(argv[4], &okp); if (!okp) goto bad_usage;
    int h = scroll_parse_int(argv[5], &okp); if (!okp) goto bad_usage;
    int sx = scroll_parse_int(argv[6], &okp); if (!okp) goto bad_usage;
    int sy = scroll_parse_int(argv[7], &okp); if (!okp) goto bad_usage;
    int max_steps = scroll_parse_int(argv[8], &okp); if (!okp) goto bad_usage;
    int wheel = scroll_parse_int(argv[9], &okp); if (!okp) goto bad_usage;
    int delay_ms = scroll_parse_int(argv[10], &okp); if (!okp) goto bad_usage;
    int max_height = scroll_parse_int(argv[11], &okp); if (!okp) goto bad_usage;
    int max_width = scroll_parse_int(argv[12], &okp); if (!okp) goto bad_usage;
    int timeout_s = scroll_parse_int(argv[13], &okp); if (!okp) goto bad_usage;
    const WCHAR *out_path = argv[14];
    HWND expected_root;
    if (!scroll_parse_target(argv[15], &expected_root))
        goto bad_usage;

    if (w < 32 || h < 32) {
        scroll_cli_err(json, EXIT_USAGE, L"scroll_small", T(ERR_SCROLL_SMALL));
        return EXIT_USAGE;
    }
    if (max_steps < 1 || max_steps > 500 || wheel == 0 || wheel < -50 || wheel > 50 ||
        delay_ms < 50 || delay_ms > 5000 || max_height < 0 || max_width < 0 ||
        timeout_s < 1 || timeout_s > 300 || !out_path || !*out_path) {
bad_usage:
        scroll_cli_err(json, EXIT_USAGE, L"usage", L"Invalid --scroll-cli parameters\n");
        return EXIT_USAGE;
    }

    bool window_mode = expected_root != NULL;
    RECT rc = {x, y, x + w, y + h};
    RECT bounds;
    HWND root = NULL, target = NULL;
    POINT pt = {sx, sy};
    if (window_mode) {
        root = GetAncestor(expected_root, GA_ROOT);
        if (!root)
            root = expected_root;
        if (!IsWindow(root) || !IsWindowVisible(root) || IsIconic(root) || !GetWindowRect(root, &bounds)) {
            scroll_cli_err(json, EXIT_FAIL, L"scroll_target_changed", T(ERR_SCROLL_TARGET));
            return EXIT_FAIL;
        }
        rc = rect_isect(rc, bounds);
        w = (int)(rc.right - rc.left);
        h = (int)(rc.bottom - rc.top);
        if (w < 32 || h < 32) {
            scroll_cli_err(json, EXIT_FAIL, L"scroll_target_changed", T(ERR_SCROLL_TARGET));
            return EXIT_FAIL;
        }
        if (!PtInRect(&rc, pt) || sx < -32768 || sx > 32767 || sy < -32768 || sy > 32767) {
            scroll_cli_err(json, EXIT_USAGE, L"scroll_point", T(ERR_SCROLL_POINT));
            return EXIT_USAGE;
        }
        target = scroll_child_at(root, pt);
        if (!target || !scroll_target_ready(true, target, root, pt, &bounds)) {
            scroll_cli_err(json, EXIT_FAIL, L"scroll_target_changed", T(ERR_SCROLL_TARGET));
            return EXIT_FAIL;
        }
    } else {
        MONITORINFO mi = {sizeof mi};
        GetMonitorInfoW(MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST), &mi);
        rc = rect_isect(rc, mi.rcMonitor);
        w = (int)(rc.right - rc.left);
        h = (int)(rc.bottom - rc.top);
        if (w < 32 || h < 32) {
            scroll_cli_err(json, EXIT_FAIL, L"off_screen", T(CAP_OUTSIDE));
            return EXIT_FAIL;
        }
        if (!PtInRect(&rc, pt) || sx < -32768 || sx > 32767 || sy < -32768 || sy > 32767) {
            scroll_cli_err(json, EXIT_USAGE, L"scroll_point", T(ERR_SCROLL_POINT));
            return EXIT_USAGE;
        }
        target = WindowFromPoint(pt);
        root = GetAncestor(target, GA_ROOT);
        if (!target || !root || !GetWindowRect(root, &bounds) ||
            !scroll_target_ready(false, target, root, pt, &bounds)) {
            scroll_cli_err(json, EXIT_FAIL, L"scroll_target_changed", T(ERR_SCROLL_TARGET));
            return EXIT_FAIL;
        }
    }

    ScrollGrab sg = {0};
    sg.window_mode = window_mode;
    sg.root = root;
    memset(&L, 0, sizeof L);
    L.rc = rc;
    if (!stitch_start(w, h)) {
        scroll_cli_cleanup(&sg);
        scroll_cli_err(json, EXIT_FAIL, L"no_memory", T(NO_MEMORY));
        return EXIT_FAIL;
    }
    if (window_mode) {
        int wr_w = (int)(bounds.right - bounds.left), wr_h = (int)(bounds.bottom - bounds.top);
        sg.crop_x = (int)(rc.left - bounds.left);
        sg.crop_y = (int)(rc.top - bounds.top);
        if (sg.crop_x != 0 || sg.crop_y != 0 || wr_w != w || wr_h != h) {
            if (!img_create(&sg.buf, wr_w, wr_h)) {
                scroll_cli_cleanup(&sg);
                scroll_cli_err(json, EXIT_FAIL, L"no_memory", T(NO_MEMORY));
                return EXIT_FAIL;
            }
        }
    }
    if (max_height > 0)
        L.max_rows = MAXI(h, MINI(L.max_rows, max_height));

    if (!scroll_cli_grab(&sg)) {
        scroll_cli_cleanup(&sg);
        scroll_cli_err(json, EXIT_FAIL, L"scroll_failed", T(CAP_FAILED));
        return EXIT_FAIL;
    }
    stitch_frame();

    ULONGLONG t0 = GetTickCount64();
    int steps_done = 0, unchanged = 0;
    const WCHAR *error = NULL, *message = NULL;
    const WCHAR *stop_reason = L"max_steps";

    for (int step = 0; step < max_steps; step++) {
        if (L.rows >= L.max_rows) {
            stop_reason = L"max_height";
            break;
        }
        if ((GetTickCount64() - t0) >= (ULONGLONG)timeout_s * 1000ull) {
            stop_reason = L"timeout";
            break;
        }
        if (!scroll_target_ready(window_mode, target, root, pt, &bounds)) {
            error = L"scroll_target_changed";
            message = T(ERR_SCROLL_TARGET);
            break;
        }
        DWORD_PTR result;
        if (!SendMessageTimeoutW(target, WM_MOUSEWHEEL, MAKEWPARAM(0, wheel * WHEEL_DELTA),
                                 MAKELPARAM(sx, sy), SMTO_ABORTIFHUNG | SMTO_BLOCK, 200, &result)) {
            error = L"scroll_input_failed";
            message = T(ERR_SCROLL_INPUT);
            break;
        }
        steps_done++;
        Sleep((DWORD)delay_ms);
        if (!scroll_target_ready(window_mode, target, root, pt, &bounds)) {
            error = L"scroll_target_changed";
            message = T(ERR_SCROLL_TARGET);
            break;
        }
        if (!scroll_cli_grab(&sg)) {
            error = L"scroll_failed";
            message = T(CAP_FAILED);
            break;
        }
        int prev_pos = L.pos;
        stitch_frame();
        if (L.lost) {
            error = L"scroll_lost";
            message = T(ERR_SCROLL_LOST);
            break;
        }
        if (L.pos == prev_pos) {
            if (++unchanged >= 3) {
                stop_reason = L"bottom_reached";
                break;
            }
        } else {
            unchanged = 0;
        }
        if (L.rows >= L.max_rows) {
            stop_reason = L"max_height";
            break;
        }
        if ((GetTickCount64() - t0) >= (ULONGLONG)timeout_s * 1000ull) {
            stop_reason = L"timeout";
            break;
        }
    }
    if (error) {
        scroll_cli_cleanup(&sg);
        scroll_cli_err(json, EXIT_FAIL, error, message);
        return EXIT_FAIL;
    }

    stitch_finish();
    int out_w = L.w, out_h = L.rows;
    if (out_w <= 0 || out_h <= 0 || !L.canvas) {
        scroll_cli_cleanup(&sg);
        scroll_cli_err(json, EXIT_FAIL, L"scroll_failed", T(CAP_FAILED));
        return EXIT_FAIL;
    }
    if (out_h <= h) {
        scroll_cli_cleanup(&sg);
        scroll_cli_err(json, EXIT_FAIL, L"scroll_no_progress", T(ERR_SCROLL_PROGRESS));
        return EXIT_FAIL;
    }

    size_t npx = (size_t)out_w * (size_t)out_h;
    for (size_t i = 0; i < npx; i++)
        L.canvas[i] |= 0xFF000000u;

    int save_w = out_w, save_h = out_h;
    bool saved = false;
    if (max_width > 0 && out_w > max_width) {
        int sw = max_width;
        int sh = MAXI(1, (int)((int64_t)out_h * sw / out_w));
        Img scaled = {0};
        if (img_create(&scaled, sw, sh)) {
            BITMAPINFO bmi = {0};
            bmi.bmiHeader.biSize = sizeof bmi.bmiHeader;
            bmi.bmiHeader.biWidth = out_w;
            bmi.bmiHeader.biHeight = -out_h;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            SetStretchBltMode(scaled.dc, HALFTONE);
            SetBrushOrgEx(scaled.dc, 0, 0, NULL);
            StretchDIBits(scaled.dc, 0, 0, sw, sh, 0, 0, out_w, out_h, L.canvas, &bmi, DIB_RGB_COLORS, SRCCOPY);
            GdiFlush();
            size_t snpx = (size_t)sw * (size_t)sh;
            for (size_t i = 0; i < snpx; i++)
                scaled.px[i] |= 0xFF000000u;
            saved = image_save(out_path, scaled.px, sw, sw, sh);
            img_destroy(&scaled);
            if (saved) {
                save_w = sw;
                save_h = sh;
            }
        }
    } else {
        saved = image_save(out_path, L.canvas, out_w, out_w, out_h);
    }
    scroll_cli_cleanup(&sg);

    if (!saved) {
        Str msg = {0};
        str_addf(&msg, T(SAVE_FAILED), out_path);
        scroll_cli_err(json, EXIT_FAIL, L"save_failed", msg.p ? msg.p : L"");
        str_free(&msg);
        return EXIT_FAIL;
    }
    if (json) {
        Str j = {0};
        str_add(&j, L"{\"ok\":true,\"path\":");
        str_add_json(&j, out_path);
        str_addf(&j, L",\"width\":%d,\"height\":%d,\"steps\":%d,\"stop_reason\":", save_w, save_h, steps_done);
        str_add_json(&j, stop_reason);
        str_add(&j, L",\"lost\":false}\n");
        scroll_write_utf8(j.p, j.n);
        str_free(&j);
    } else {
        Str m = {0};
        str_addf(&m, T(SCROLL_DONE), save_w, save_h, steps_done, out_path);
        scroll_write_utf8(m.p, m.n);
        str_free(&m);
    }
    return EXIT_OK;
}
