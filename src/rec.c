/* Recording UI & CLI entry points:
 *   Ready (resizable hollow border + quick settings bar) ->
 *   3-2-1 Countdown (skippable) ->
 *   Live recording (click-through border + draggable themed control pill).
 * All UI windows set WDA_EXCLUDEFROMCAPTURE so they never appear in the recording. */
#include "common.h"
#include "config.h"
#include "draw.h"
#include "lang.h"
#include "ov_layout.inc"
#include "rec.h"
#include <dwmapi.h>
#include <math.h>
#include <windowsx.h>
#include <xmmintrin.h>

#define REC_FRAME_CLASS L"CapGo.rec.frame"
#define REC_CD_CLASS    L"CapGo.rec.cd"
#define REC_TIP_CLASS   L"CapGo.rec.tip"

#define REC_WM_STARTED  (WM_APP + 20)
#define REC_WM_DONE     (WM_APP + 22)

#define TMR_TICK        1
#define TMR_CD          2

#define HK_READY_START  1
#define HK_READY_CANCEL 2
#define HK_LIVE_PAUSE   3

enum { ST_READY = 0, ST_COUNTDOWN, ST_RECORDING, ST_SAVING };

enum {
    RB_NONE = 0,
    /* Ready bar items */
    RB_FMT, RB_FPS, RB_AUDIO, RB_CURSOR, RB_CLICKFX, RB_COUNTDOWN, RB_START, RB_CANCEL,
    /* Live bar items */
    RB_L_CURSOR, RB_L_MUTE, RB_L_PAUSE, RB_L_DISCARD, RB_L_STOP,
};

typedef struct {
    int id;
    RECT rc;
} RecBtn;

extern const uint32_t kPalLight[], kPalDark[];
extern const uint32_t *ui_pal;

static struct {
    int state;
    RECT rc;          /* screen capture region */
    RECT mon_rc;      /* monitor bounds */
    RECT work_rc;     /* monitor work area */
    float s;          /* DPI scale */
    int frame_t;      /* current hollow frame thickness */

    /* options */
    int format;
    int fps_mp4, fps_gif;
    int countdown;
    int audio;
    bool click_fx;
    volatile LONG opt_cursor;
    volatile LONG opt_mute;
    bool audio_active;

    /* paths & stats */
    WCHAR base_path[2 * MAX_PATH];
    WCHAR out_path[2 * MAX_PATH];
    uint64_t file_bytes;
    double size_at;

    /* windows */
    HWND frame, bar, cd, tip;
    Img bar_img, frame_img, cd_img;
    HFONT font_ui, font_mono, font_mono_sub, font_cd;
    RecBtn btns[12];
    int nbtn;
    int seps[4];
    int nsep;
    int hover, down;
    WCHAR tip_text[96];
    int live_text_w, live_meta_w;
    int ready_size_w, ready_audio_w;

    /* frame drag in Ready state */
    int drag_edges; /* EDGE_L/T/R/B or 15 = move */
    POINT drag_pt;
    RECT drag_rc0;

    /* countdown & worker */
    int cd_val;
    HANDLE stop_ev, pause_ev;
    bool started_set, paused, discard, ok;
    double started_at, paused_at, paused_total;
    int final_ms;
} R;

static int px(float v) { return (int)lroundf(v * R.s); }

/* ---- SDF rounded rect & premultiplied-alpha layered helpers --------------------- */

static float rec_absf(float x) { return x < 0.f ? -x : x; }

static float rec_sqrtf(float x)
{
    return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x > 0.f ? x : 0.f)));
}

static float rec_clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static float rec_sdf_dist(float x, float y, float cx, float cy, float hx, float hy, float r)
{
    float qx = rec_absf(x + 0.5f - cx) - (hx - r);
    float qy = rec_absf(y + 0.5f - cy) - (hy - r);
    if (qx <= 0.f && qy <= 0.f)
        return (qx > qy ? qx : qy) - r;
    float ax = qx > 0.f ? qx : 0.f;
    float ay = qy > 0.f ? qy : 0.f;
    return rec_sqrtf(ax * ax + ay * ay) - r;
}

static uint32_t rec_blend_rgb(uint32_t dst, uint32_t src, int alpha)
{
    int inv = 255 - alpha;
    uint32_t dr = (dst >> 16) & 0xFFu, dg = (dst >> 8) & 0xFFu, db = dst & 0xFFu;
    uint32_t sr = (src >> 16) & 0xFFu, sg = (src >> 8) & 0xFFu, sb = src & 0xFFu;
    uint32_t r = (dr * (uint32_t)inv + sr * (uint32_t)alpha + 127u) / 255u;
    uint32_t g = (dg * (uint32_t)inv + sg * (uint32_t)alpha + 127u) / 255u;
    uint32_t b = (db * (uint32_t)inv + sb * (uint32_t)alpha + 127u) / 255u;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

static uint32_t rec_premul(uint32_t rgb, int a)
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

static void rec_round_fill(Img *buf, float l, float t, float r, float b, float radius,
                           uint32_t col, int alpha)
{
    if (!buf || !buf->px || r <= l || b <= t || alpha <= 0)
        return;
    GdiFlush();
    int x0 = MAXI(0, (int)l - 1), y0 = MAXI(0, (int)t - 1);
    int x1 = MINI(buf->w, (int)r + 2), y1 = MINI(buf->h, (int)b + 2);
    float cx = (l + r) * 0.5f, cy = (t + b) * 0.5f;
    float hx = (r - l) * 0.5f, hy = (b - t) * 0.5f;
    float rad = rec_clampf(radius, 0.f, hx < hy ? hx : hy);
    int a_max = CLAMPI(alpha, 0, 255);
    uint32_t rgb = col & 0xFFFFFFu;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = buf->px + (size_t)y * (size_t)buf->w;
        for (int x = x0; x < x1; x++) {
            float d = rec_sdf_dist((float)x, (float)y, cx, cy, hx, hy, rad);
            float cov = rec_clampf(0.5f - d, 0.f, 1.f);
            if (cov <= 0.002f)
                continue;
            int a = (int)lroundf(cov * (float)a_max);
            if (a >= 255)
                row[x] = 0xFF000000u | rgb;
            else if (a > 0)
                row[x] = rec_blend_rgb(row[x], rgb, a);
        }
    }
}

static void rec_round_ring(Img *buf, float l, float t, float r, float b, float radius,
                           float width, uint32_t col, int alpha)
{
    if (!buf || !buf->px || r <= l || b <= t || width <= 0.f || alpha <= 0)
        return;
    GdiFlush();
    int x0 = MAXI(0, (int)l - 1), y0 = MAXI(0, (int)t - 1);
    int x1 = MINI(buf->w, (int)r + 2), y1 = MINI(buf->h, (int)b + 2);
    float cx = (l + r) * 0.5f, cy = (t + b) * 0.5f;
    float hx = (r - l) * 0.5f, hy = (b - t) * 0.5f;
    float rad = rec_clampf(radius, 0.f, hx < hy ? hx : hy);
    int a_max = CLAMPI(alpha, 0, 255);
    uint32_t rgb = col & 0xFFFFFFu;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = buf->px + (size_t)y * (size_t)buf->w;
        for (int x = x0; x < x1; x++) {
            float d = rec_sdf_dist((float)x, (float)y, cx, cy, hx, hy, rad);
            float cov = rec_clampf(0.5f - d, 0.f, 1.f) - rec_clampf(0.5f - d - width, 0.f, 1.f);
            if (cov <= 0.002f)
                continue;
            int a = (int)lroundf(cov * (float)a_max);
            if (a >= 255)
                row[x] = 0xFF000000u | rgb;
            else if (a > 0)
                row[x] = rec_blend_rgb(row[x], rgb, a);
        }
    }
}

/* Fix interior GDI alpha (DrawTextW clears alpha to 0), composite anti-aliased border,
 * and make pixels strictly outside the rounded SDF boundary completely transparent (0). */
static void rec_panel_finish(Img *buf, float l, float t, float r, float b, float radius,
                             float border_w, uint32_t border_col)
{
    if (!buf || !buf->px)
        return;
    GdiFlush();
    float cx = (l + r) * 0.5f, cy = (t + b) * 0.5f;
    float hx = (r - l) * 0.5f, hy = (b - t) * 0.5f;
    float rad = rec_clampf(radius, 0.f, hx < hy ? hx : hy);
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
            float d = rec_sdf_dist((float)x, (float)y, cx, cy, hx, hy, rad);
            if (d >= 0.5f) {
                row[x] = 0;
            } else if (d <= -0.5f - border_w) {
                row[x] |= 0xFF000000u;
            } else {
                float cov_out = rec_clampf(0.5f - d, 0.f, 1.f);
                float cov_in = border_w > 0.f ? rec_clampf(0.5f - d - border_w, 0.f, 1.f) : cov_out;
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
                row[x] = rec_premul(rgb, a);
            }
        }
    }
}

static void rec_ulw(HWND hwnd, const Img *im, const POINT *pt_dst, BYTE alpha)
{
    if (!hwnd || !IsWindow(hwnd) || !im || !im->dc || im->w <= 0 || im->h <= 0)
        return;
    SIZE sz = {im->w, im->h};
    POINT pt_src = {0, 0};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd, NULL, (POINT *)pt_dst, &sz, im->dc, &pt_src, 0, &bf, ULW_ALPHA);
}

static int parse_int(const WCHAR *s)
{
    int sign = 1, v = 0;
    if (*s == L'-') {
        sign = -1;
        s++;
    }
    while (*s >= L'0' && *s <= L'9') {
        v = v * 10 + (*s - L'0');
        s++;
    }
    return v * sign;
}

static int active_fps(void) { return R.format == REC_FMT_GIF ? R.fps_gif : R.fps_mp4; }

static void format_bytes_short(uint64_t b, WCHAR *out)
{
    if (b < 1024)
        wsprintfW(out, L"%u B", (unsigned)b);
    else if (b < 1024 * 1024)
        wsprintfW(out, L"%u KB", (unsigned)((b + 512) / 1024));
    else {
        unsigned mb10 = (unsigned)((b * 10 + 524288) / 1048576);
        wsprintfW(out, L"%u.%u MB", mb10 / 10, mb10 % 10);
    }
}

static void rec_make_out_path(void)
{
    lstrcpynW(R.out_path, R.base_path, COUNTOF(R.out_path));
    if (R.format != REC_FMT_GIF)
        return;
    int n = lstrlenW(R.out_path);
    int stem = n;
    if (n > 4 && arg_eq(R.out_path + n - 4, L".mp4"))
        stem = n - 4;
    if (stem + 10 >= COUNTOF(R.out_path))
        return;
    lstrcpynW(R.out_path + stem, L".gif", COUNTOF(R.out_path) - stem);
    for (int k = 2; k < 100; k++) {
        if (GetFileAttributesW(R.out_path) == INVALID_FILE_ATTRIBUTES)
            return;
        wsprintfW(R.out_path + stem, L"_%d.gif", k);
    }
}

static void rec_bar_place(int bw, int bh, bool move_win);
static void rec_bar_layout(void);
static void rec_bar_update(const POINT *pt_dst);
static void cd_update(const POINT *pt_dst);
static void rec_start_countdown_or_run(void);
static void rec_cancel_exit(void);
static void rec_stop_click(void);
static void rec_pause_toggle(void);
static void rec_discard_click(void);

/* ---- hover tooltip -------------------------------------------------------------- */

static LRESULT CALLBACK tip_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_ERASEBKGND)
        return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        bool dark_tip = (ui_pal == kPalDark) || (R.state != ST_READY);
        uint32_t bg = dark_tip ? 0x0F172Au : 0xFFFFFFu;
        uint32_t ed = dark_tip ? 0x334155u : 0xCBD5E1u;
        uint32_t fg = dark_tip ? 0xF8FAFCu : 0x0F172Au;
        HBRUSH br = CreateSolidBrush(RGB(bg >> 16, bg >> 8 & 255, bg & 255));
        FillRect(dc, &rc, br);
        DeleteObject(br);
        HBRUSH ebr = CreateSolidBrush(RGB(ed >> 16, ed >> 8 & 255, ed & 255));
        FrameRect(dc, &rc, ebr);
        DeleteObject(ebr);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(fg >> 16, fg >> 8 & 255, fg & 255));
        HGDIOBJ old = SelectObject(dc, R.font_ui);
        DrawTextW(dc, R.tip_text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, old);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void tip_hide(void)
{
    if (R.tip)
        ShowWindow(R.tip, SW_HIDE);
}

static void tip_show(const WCHAR *text, RECT btn_client)
{
    if (!text || !text[0] || !R.bar) {
        tip_hide();
        return;
    }
    lstrcpynW(R.tip_text, text, COUNTOF(R.tip_text));
    if (!R.tip) {
        R.tip = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                                REC_TIP_CLASS, L"", WS_POPUP, 0, 0, 1, 1, NULL, NULL, GetModuleHandleW(NULL), NULL);
        if (!R.tip)
            return;
        SetWindowDisplayAffinity(R.tip, 0x11);
        int round = 3; /* DWMWCP_ROUNDSMALL */
        DwmSetWindowAttribute(R.tip, 33, &round, sizeof round);
    }
    HDC dc = GetDC(R.tip);
    HGDIOBJ old = SelectObject(dc, R.font_ui);
    SIZE sz = {0, 0};
    GetTextExtentPoint32W(dc, R.tip_text, lstrlenW(R.tip_text), &sz);
    SelectObject(dc, old);
    ReleaseDC(R.tip, dc);
    int tw = sz.cx + px(14), th = px(24);
    RECT br;
    GetWindowRect(R.bar, &br);
    int cx = br.left + (btn_client.left + btn_client.right) / 2;
    int tx = CLAMPI(cx - tw / 2, R.work_rc.left + px(4), MAXI(R.work_rc.left + px(4), R.work_rc.right - tw - px(4)));
    int ty = br.bottom + px(4);
    if (ty + th > R.work_rc.bottom - px(4))
        ty = br.top - th - px(4);
    SetWindowPos(R.tip, HWND_TOPMOST, tx, ty, tw, th, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(R.tip, NULL, FALSE);
}

/* ---- hollow region frame -------------------------------------------------------- */

static int frame_hit_edges(int cx, int cy, int fw, int fh)
{
    int corn = px(18);
    int e = 0;
    if (cx < R.frame_t + corn) e |= EDGE_L;
    else if (cx >= fw - R.frame_t - corn) e |= EDGE_R;
    if (cy < R.frame_t + corn) e |= EDGE_T;
    else if (cy >= fh - R.frame_t - corn) e |= EDGE_B;
    /* Edge strips outside corners: resize on that edge; top-middle allows moving. */
    if ((e == EDGE_T) && cx >= fw / 3 && cx <= fw * 2 / 3)
        return EDGE_L | EDGE_T | EDGE_R | EDGE_B; /* move */
    return e ? e : (EDGE_L | EDGE_T | EDGE_R | EDGE_B);
}

static LPCWSTR edge_cursor_id(int e)
{
    if (e == (EDGE_L | EDGE_T | EDGE_R | EDGE_B)) return IDC_SIZEALL;
    if (e == (EDGE_L | EDGE_T) || e == (EDGE_R | EDGE_B)) return IDC_SIZENWSE;
    if (e == (EDGE_R | EDGE_T) || e == (EDGE_L | EDGE_B)) return IDC_SIZENESW;
    if (e & (EDGE_L | EDGE_R)) return IDC_SIZEWE;
    if (e & (EDGE_T | EDGE_B)) return IDC_SIZENS;
    return IDC_ARROW;
}

static void frame_paint(HWND h)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    int w = rc.right, hgt = rc.bottom;
    if (R.frame_img.w != w || R.frame_img.h != hgt) {
        img_destroy(&R.frame_img);
        img_create(&R.frame_img, w, hgt);
    }
    if (R.frame_img.px) {
        bool dark = ui_pal == kPalDark;
        Surf s = surf_img(&R.frame_img, 0, 0);
        if (R.state == ST_READY) {
            uint32_t gap_col = dark ? 0x0F172Au : 0xFFFFFFu;
            d_fill(&s, rc, gap_col);
            for (int i = 0; i < R.frame_t; i++)
                d_dash_frame(&s, rect_inflate(rc, -i), 0x2563EBu, gap_col, MAXI(6, px(8)));
            /* Crisp corner L-brackets for clear resize affordance */
            int cl = px(12), t = R.frame_t;
            RECT corners[8] = {
                {0, 0, cl, t}, {0, 0, t, cl},
                {w - cl, 0, w, t}, {w - t, 0, w, cl},
                {0, hgt - t, cl, hgt}, {0, hgt - cl, t, hgt},
                {w - cl, hgt - t, w, hgt}, {w - t, hgt - cl, w, hgt},
            };
            for (int i = 0; i < 8; i++)
                d_fill(&s, corners[i], 0x2563EBu);
        } else if (R.state == ST_COUNTDOWN) {
            uint32_t gap_col = dark ? 0x0F172Au : 0xFFFFFFu;
            d_fill(&s, rc, gap_col);
            for (int i = 0; i < R.frame_t; i++)
                d_dash_frame(&s, rect_inflate(rc, -i), 0x2563EBu, gap_col, MAXI(6, px(8)));
        } else if (R.paused) {
            /* Amber dashed border while paused */
            d_fill(&s, rc, 0x1E293Bu);
            for (int i = 0; i < R.frame_t; i++)
                d_dash_frame(&s, rect_inflate(rc, -i), 0xF59E0Bu, 0x1E293Bu, MAXI(6, px(8)));
        } else {
            /* Solid red border while actively recording */
            d_fill(&s, rc, 0xEF4444u);
        }
        BitBlt(dc, 0, 0, w, hgt, R.frame_img.dc, 0, 0, SRCCOPY);
    }
    EndPaint(h, &ps);
}

static LRESULT CALLBACK frame_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_PAINT:
        frame_paint(h);
        return 0;
    case WM_SETCURSOR:
        if (R.state == ST_READY && LOWORD(lp) == HTCLIENT) {
            POINT pt;
            RECT cr;
            GetCursorPos(&pt);
            ScreenToClient(h, &pt);
            GetClientRect(h, &cr);
            int e = R.drag_edges ? R.drag_edges : frame_hit_edges(pt.x, pt.y, cr.right, cr.bottom);
            SetCursor(LoadCursorW(NULL, edge_cursor_id(e)));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
        if (R.state == ST_READY) {
            POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            RECT cr;
            GetClientRect(h, &cr);
            R.drag_edges = frame_hit_edges(pt.x, pt.y, cr.right, cr.bottom);
            GetCursorPos(&R.drag_pt);
            R.drag_rc0 = R.rc;
            SetCapture(h);
            tip_hide();
            return 0;
        }
        break;
    case WM_MOUSEMOVE:
        if (R.state == ST_READY && R.drag_edges) {
            POINT pt;
            GetCursorPos(&pt);
            int dx = pt.x - R.drag_pt.x, dy = pt.y - R.drag_pt.y;
            RECT nr = R.drag_rc0;
            int min_sz = 32;
            if (R.drag_edges == (EDGE_L | EDGE_T | EDGE_R | EDGE_B)) {
                int w = nr.right - nr.left, hgt = nr.bottom - nr.top;
                nr.left = CLAMPI(nr.left + dx, R.mon_rc.left, R.mon_rc.right - w);
                nr.top = CLAMPI(nr.top + dy, R.mon_rc.top, R.mon_rc.bottom - hgt);
                nr.right = nr.left + w;
                nr.bottom = nr.top + hgt;
            } else {
                if (R.drag_edges & EDGE_L) nr.left = CLAMPI(nr.left + dx, R.mon_rc.left, nr.right - min_sz);
                if (R.drag_edges & EDGE_R) nr.right = CLAMPI(nr.right + dx, nr.left + min_sz, R.mon_rc.right);
                if (R.drag_edges & EDGE_T) nr.top = CLAMPI(nr.top + dy, R.mon_rc.top, nr.bottom - min_sz);
                if (R.drag_edges & EDGE_B) nr.bottom = CLAMPI(nr.bottom + dy, nr.top + min_sz, R.mon_rc.bottom);
            }
            /* Keep even dimensions for H.264 compatibility */
            if (((nr.right - nr.left) & 1) && nr.right - nr.left > min_sz)
                nr.right--;
            if (((nr.bottom - nr.top) & 1) && nr.bottom - nr.top > min_sz)
                nr.bottom--;
            if (!rect_eq(&nr, &R.rc)) {
                R.rc = nr;
                win_move_frame(R.frame, R.rc, R.frame_t);
                InvalidateRect(R.frame, NULL, FALSE);
                rec_bar_place(R.bar_img.w, R.bar_img.h, true);
                rec_bar_update(NULL);
            }
            return 0;
        }
        break;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (R.drag_edges) {
            R.drag_edges = 0;
            if (GetCapture() == h)
                ReleaseCapture();
        }
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void frame_set_live_style(bool live)
{
    if (!R.frame)
        return;
    LONG_PTR ex = GetWindowLongPtrW(R.frame, GWL_EXSTYLE);
    if (live)
        ex |= WS_EX_TRANSPARENT;
    else
        ex &= ~WS_EX_TRANSPARENT;
    SetWindowLongPtrW(R.frame, GWL_EXSTYLE, ex);
    R.frame_t = live ? MAXI(2, px(2)) : MAXI(2, px(3));
    win_move_frame(R.frame, R.rc, R.frame_t);
    InvalidateRect(R.frame, NULL, FALSE);
}

/* ---- 3-2-1 countdown badge ------------------------------------------------------ */

static void cd_update(const POINT *pt_dst)
{
    if (!R.cd || !IsWindow(R.cd))
        return;
    RECT rc;
    GetClientRect(R.cd, &rc);
    int sz = rc.right;
    if (sz <= 0 || rc.bottom <= 0)
        return;
    if (R.cd_img.w != sz || R.cd_img.h != rc.bottom) {
        img_destroy(&R.cd_img);
        img_create(&R.cd_img, sz, rc.bottom);
    }
    if (!R.cd_img.px)
        return;
    memset(R.cd_img.px, 0, (size_t)sz * (size_t)rc.bottom * 4);
    float pad = 2.f;
    float cx = (float)sz * 0.5f, cy = (float)rc.bottom * 0.5f;
    float rad = (float)sz * 0.5f - pad;
    float ring_w = (float)MAXI(2, px(3));
    Surf s = surf_img(&R.cd_img, 0, 0);
    d_fill(&s, rc, 0x0F172Au);
    rec_round_ring(&R.cd_img, pad + ring_w, pad + ring_w, (float)sz - pad - ring_w,
                   (float)rc.bottom - pad - ring_w, rad - ring_w, (float)MAXI(1, px(2)), 0x1E293Bu, 255);
    WCHAR t[4] = {(WCHAR)(L'0' + CLAMPI(R.cd_val, 1, 9)), 0};
    HGDIOBJ old = SelectObject(R.cd_img.dc, R.font_cd);
    SetBkMode(R.cd_img.dc, TRANSPARENT);
    SetTextColor(R.cd_img.dc, RGB(248, 250, 252));
    RECT tr = {0, 0, sz, rc.bottom};
    DrawTextW(R.cd_img.dc, t, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(R.cd_img.dc, old);
    (void)cx; (void)cy;
    rec_panel_finish(&R.cd_img, pad, pad, (float)sz - pad, (float)rc.bottom - pad, rad, ring_w, 0x2563EBu);
    rec_ulw(R.cd, &R.cd_img, pt_dst, 244);
}

static LRESULT CALLBACK cd_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_ERASEBKGND)
        return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        cd_update(NULL);
        EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_LBUTTONUP) {
        /* Clicking countdown skips straight to recording */
        PostMessageW(R.bar, WM_TIMER, TMR_CD, 1);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

/* ---- bar layout & themed Surf/d_icon painting ----------------------------------- */

static const WCHAR *audio_label(int mode)
{
    switch (mode) {
    case REC_AUD_SYS:  return T(REC_AUD_SYS);
    case REC_AUD_MIC:  return T(REC_AUD_MIC);
    case REC_AUD_BOTH: return T(REC_AUD_BOTH);
    default:           return T(REC_AUD_OFF);
    }
}

static const WCHAR *bar_btn_tip(int id)
{
    switch (id) {
    case RB_FMT:       return L"MP4 / GIF";
    case RB_FPS:       return L"FPS";
    case RB_AUDIO:     return audio_label(R.audio);
    case RB_CURSOR:
    case RB_L_CURSOR:  return T(REC_CURSOR);
    case RB_CLICKFX:   return T(REC_CLICK_FX);
    case RB_COUNTDOWN: return T(REC_COUNTDOWN);
    case RB_START:     return T(REC_START);
    case RB_CANCEL:    return T(REC_CANCEL);
    case RB_L_MUTE:    return R.opt_mute ? T(REC_UNMUTE) : T(REC_MUTE);
    case RB_L_PAUSE:   return R.paused ? T(REC_RESUME) : T(REC_PAUSE);
    case RB_L_DISCARD: return T(REC_DISCARD);
    case RB_L_STOP:    return T(REC_STOP);
    default:           return L"";
    }
}

static void add_btn(int id, int x, int y, int w, int h)
{
    if (R.nbtn < COUNTOF(R.btns)) {
        R.btns[R.nbtn].id = id;
        SetRect(&R.btns[R.nbtn].rc, x, y, x + w, y + h);
        R.nbtn++;
    }
}

static void add_sep(int *x)
{
    int sep_w = px(9);
    if (R.nsep < COUNTOF(R.seps))
        R.seps[R.nsep++] = *x + sep_w / 2;
    *x += sep_w;
}

static int bar_hit(POINT p)
{
    for (int i = 0; i < R.nbtn; i++)
        if (PtInRect(&R.btns[i].rc, p))
            return R.btns[i].id;
    return RB_NONE;
}

static RECT bar_btn_rc(int id)
{
    for (int i = 0; i < R.nbtn; i++)
        if (R.btns[i].id == id)
            return R.btns[i].rc;
    return (RECT){0, 0, 0, 0};
}

static int measure_text_w(HFONT font, const WCHAR *text)
{
    if (!text || !text[0])
        return 0;
    HDC dc = GetDC(NULL);
    if (!dc)
        return 0;
    HGDIOBJ old = SelectObject(dc, font ? font : (HFONT)GetStockObject(DEFAULT_GUI_FONT));
    SIZE sz = {0, 0};
    GetTextExtentPoint32W(dc, text, lstrlenW(text), &sz);
    SelectObject(dc, old);
    ReleaseDC(NULL, dc);
    return (int)sz.cx;
}

static void rec_bar_place(int bw, int bh, bool move_win)
{
    int gap = R.frame_t + px(8);
    int wx = R.rc.right - bw;
    int wy = R.rc.bottom + gap;
    if (wy + bh > R.work_rc.bottom)
        wy = R.rc.top - gap - bh;
    if (wy < R.work_rc.top) {
        wx = R.work_rc.right - bw - px(14);
        wy = R.work_rc.bottom - bh - px(14);
    }
    wx = CLAMPI(wx, R.work_rc.left + px(4), MAXI(R.work_rc.left + px(4), R.work_rc.right - bw - px(4)));
    wy = CLAMPI(wy, R.work_rc.top + px(4), MAXI(R.work_rc.top + px(4), R.work_rc.bottom - bh - px(4)));
    if (move_win && R.bar)
        SetWindowPos(R.bar, HWND_TOPMOST, wx, wy, bw, bh, SWP_NOACTIVATE | SWP_NOZORDER);
}

static void rec_bar_layout(void)
{
    R.nbtn = 0;
    R.nsep = 0;
    if (R.state == ST_READY) {
        int pad_x = px(10), pad_y = px(6), bs = px(30), by = pad_y, bh = 2 * pad_y + bs, gap = px(4);
        WCHAR sz_txt[32];
        wsprintfW(sz_txt, L"%d \x00D7 %d", R.rc.right - R.rc.left, R.rc.bottom - R.rc.top);
        int sw = MAXI(px(76), measure_text_w(R.font_mono, sz_txt) + px(6));
        R.ready_size_w = sw;
        int aw = MAXI(px(64), measure_text_w(R.font_ui, audio_label(R.audio)) + px(30));
        R.ready_audio_w = aw;

        int x = pad_x;
        x += sw;
        add_sep(&x);
        add_btn(RB_FMT, x, by, px(42), bs); x += px(42) + gap;
        add_btn(RB_FPS, x, by, px(54), bs); x += px(54);
        if (R.format == REC_FMT_MP4) {
            x += gap;
            add_btn(RB_AUDIO, x, by, aw, bs); x += aw;
        }
        add_sep(&x);
        add_btn(RB_CURSOR, x, by, bs, bs); x += bs + gap;
        add_btn(RB_CLICKFX, x, by, bs, bs); x += bs + gap;
        add_btn(RB_COUNTDOWN, x, by, px(34), bs); x += px(34);
        add_sep(&x);
        add_btn(RB_START, x, by, px(38), bs); x += px(38) + gap;
        add_btn(RB_CANCEL, x, by, bs, bs); x += bs;
        x += pad_x;

        int bw = x;
        if (R.bar_img.w != bw || R.bar_img.h != bh) {
            img_destroy(&R.bar_img);
            img_create(&R.bar_img, bw, bh);
        }
    } else {
        /* Dark capsule pill: [glow dot + REC 00:24] | [MP4 · 60fps · 1.2 MB] | [cur] [mute?] [pause] | [discard] [stop] */
        int pad_x = px(12), bs = px(26), bh = px(40), by = (bh - bs) / 2, gap = px(5);
        int dot_zone = px(18);
        int t_w = MAXI(px(74), measure_text_w(R.font_mono, L"REC 0:00:00") + px(4));
        int m_w = MAXI(px(126), measure_text_w(R.font_mono_sub, L"MP4 \x00B7 60fps \x00B7 999.9 MB") + px(4));
        int pw = measure_text_w(R.font_mono_sub, T(REC_PAUSED)) + px(6);
        int svw = measure_text_w(R.font_mono_sub, T(REC_SAVING)) + px(6);
        m_w = MAXI(m_w, MAXI(pw, svw));
        R.live_text_w = t_w;
        R.live_meta_w = m_w;

        int x = pad_x + dot_zone + t_w;
        add_sep(&x);
        x += m_w;
        add_sep(&x);
        add_btn(RB_L_CURSOR, x, by, px(28), bs); x += px(28) + gap;
        if (R.audio_active) {
            add_btn(RB_L_MUTE, x, by, px(28), bs); x += px(28) + gap;
        }
        add_btn(RB_L_PAUSE, x, by, px(28), bs); x += px(28);
        add_sep(&x);
        add_btn(RB_L_DISCARD, x, by, px(28), bs); x += px(28) + gap;
        add_btn(RB_L_STOP, x, by, px(36), bs); x += px(36);
        x += pad_x;

        int bw = x;
        if (R.bar_img.w != bw || R.bar_img.h != bh) {
            img_destroy(&R.bar_img);
            img_create(&R.bar_img, bw, bh);
        }
    }
}

static void draw_label_in(HDC dc, HFONT font, RECT rc, const WCHAR *text, uint32_t col, UINT align)
{
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(col >> 16, col >> 8 & 255, col & 255));
    DrawTextW(dc, text, -1, &rc, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, old);
}

static void rec_time_str(WCHAR *out, int cap, bool with_prefix)
{
    if (R.state == ST_SAVING) {
        lstrcpynW(out, T(REC_SAVING), cap);
        return;
    }
    double active_ms = 0.0;
    if (R.started_set) {
        double ref = R.paused ? R.paused_at : now_ms();
        active_ms = ref - R.started_at - R.paused_total;
        if (active_ms < 0.0)
            active_ms = 0.0;
    }
    int sec = (int)(active_ms / 1000.0);
    WCHAR tm[24];
    if (sec >= 3600)
        wsprintfW(tm, L"%d:%02d:%02d", sec / 3600, sec / 60 % 60, sec % 60);
    else
        wsprintfW(tm, L"%02d:%02d", sec / 60, sec % 60);
    if (with_prefix)
        wsprintfW(out, L"REC %s", tm);
    else
        lstrcpynW(out, tm, cap);
}

static void rec_bar_paint_buf(void)
{
    if (!R.bar_img.px)
        return;
    int bw = R.bar_img.w, bh = R.bar_img.h;
    RECT all = {0, 0, bw, bh};
    Surf s = surf_img(&R.bar_img, 0, 0);
    bool dark = ui_pal == kPalDark;

    if (R.state == ST_READY) {
        uint32_t bg = dark ? 0x1E293Bu : 0xFFFFFFu;
        uint32_t edge = dark ? 0x334155u : 0xD1D5DBu;
        uint32_t sep_c = dark ? 0x334155u : 0xE2E8F0u;
        uint32_t pill_bg = dark ? 0x334155u : 0xF1F5F9u;
        uint32_t pill_hov = dark ? 0x475569u : 0xE2E8F0u;
        uint32_t pill_dn = dark ? 0x1E293Bu : 0xCBD5E1u;
        uint32_t ink = dark ? 0xF8FAFCu : 0x0F172Au;
        uint32_t muted = dark ? 0x94A3B8u : 0x475569u;
        uint32_t dis_c = dark ? 0x475569u : 0x94A3B8u;

        d_fill(&s, all, bg);
        for (int i = 0; i < R.nsep; i++) {
            RECT sep = {R.seps[i], px(10), R.seps[i] + 1, bh - px(10)};
            d_fill(&s, sep, sep_c);
        }

        WCHAR sz_txt[32];
        wsprintfW(sz_txt, L"%d \x00D7 %d", R.rc.right - R.rc.left, R.rc.bottom - R.rc.top);
        RECT sr = {px(10), 0, px(10) + R.ready_size_w, bh};
        draw_label_in(R.bar_img.dc, R.font_mono, sr, sz_txt, ink, DT_CENTER);

        float isz = (float)px(16);
        float btn_rad = (float)px(7);
        for (int i = 0; i < R.nbtn; i++) {
            int id = R.btns[i].id;
            RECT b = R.btns[i].rc;
            bool disabled = (id == RB_AUDIO && R.format == REC_FMT_GIF) || (id == RB_CLICKFX && !R.opt_cursor);
            bool active = (id == RB_CURSOR && R.opt_cursor) ||
                          (id == RB_CLICKFX && R.opt_cursor && R.click_fx) ||
                          (id == RB_AUDIO && R.format == REC_FMT_MP4 && R.audio != REC_AUD_OFF) ||
                          (id == RB_COUNTDOWN && R.countdown > 0);
            bool hov = !disabled && R.hover == id;
            bool dn = hov && R.down == id;

            uint32_t bfill = pill_bg;
            uint32_t fg = disabled ? dis_c : muted;
            if (id == RB_START) {
                bfill = dn ? 0xB91C1Cu : hov ? 0xDC2626u : 0xEF4444u;
                fg = 0xFFFFFFu;
            } else if (id == RB_CANCEL) {
                bfill = dn ? (dark ? 0x991B1Bu : 0xFECACAu)
                      : hov ? (dark ? 0x7F1D1Du : 0xFEE2E2u)
                            : pill_bg;
                fg = hov ? (dark ? 0xFCA5A5u : 0xEF4444u) : muted;
            } else if (active) {
                bfill = dn ? 0x1E40AFu : hov ? 0x1D4ED8u : 0x2563EBu;
                fg = 0xFFFFFFu;
            } else {
                bfill = dn ? pill_dn : hov ? pill_hov : pill_bg;
                if (!disabled)
                    fg = (id == RB_FMT || id == RB_FPS) ? ink : muted;
            }
            rec_round_fill(&R.bar_img, (float)b.left, (float)b.top, (float)b.right, (float)b.bottom, btn_rad, bfill, 255);

            if (id == RB_START) {
                d_icon(&s, IC_PLAY, (float)(b.left + b.right) * 0.5f - isz * 0.5f,
                       (float)(b.top + b.bottom) * 0.5f - isz * 0.5f, isz, fg);
            } else if (id == RB_FMT) {
                draw_label_in(R.bar_img.dc, R.font_ui, b, R.format == REC_FMT_GIF ? L"GIF" : L"MP4", fg, DT_CENTER);
            } else if (id == RB_FPS) {
                WCHAR t[16];
                wsprintfW(t, L"%d fps", active_fps());
                draw_label_in(R.bar_img.dc, R.font_ui, b, t, fg, DT_CENTER);
            } else if (id == RB_AUDIO) {
                int ic = R.audio == REC_AUD_OFF ? IC_VOLUME_OFF : R.audio == REC_AUD_MIC ? IC_MIC : IC_VOLUME;
                float aisz = (float)px(14);
                d_icon(&s, ic, (float)(b.left + px(7)), (float)(b.top + b.bottom) * 0.5f - aisz * 0.5f, aisz, fg);
                RECT tr = {b.left + px(24), b.top, b.right - px(6), b.bottom};
                draw_label_in(R.bar_img.dc, R.font_ui, tr, audio_label(R.audio), fg, DT_LEFT);
            } else if (id == RB_CURSOR) {
                d_icon(&s, IC_CURSOR, (float)(b.left + b.right) * 0.5f - isz * 0.5f,
                       (float)(b.top + b.bottom) * 0.5f - isz * 0.5f, isz, fg);
            } else if (id == RB_CLICKFX) {
                float cx = (float)(b.left + b.right) * 0.5f, cy = (float)(b.top + b.bottom) * 0.5f;
                d_ellipse(&s, cx, cy, (float)px(6.5f), (float)px(6.5f), 1.5f * R.s, fg, 225);
                d_disc(&s, cx, cy, (float)px(2.8f), fg, 255);
            } else if (id == RB_COUNTDOWN) {
                draw_label_in(R.bar_img.dc, R.font_ui, b, R.countdown > 0 ? L"3s" : L"0s", fg, DT_CENTER);
            } else if (id == RB_CANCEL) {
                d_icon(&s, IC_CLOSE, (float)(b.left + b.right) * 0.5f - isz * 0.5f,
                       (float)(b.top + b.bottom) * 0.5f - isz * 0.5f, isz, fg);
            }
        }
        rec_panel_finish(&R.bar_img, 0.f, 0.f, (float)bw, (float)bh, (float)px(11), 1.f, edge);
    } else {
        /* Dark capsule pill (#1C1C1E surface, 1px #3F3F46 border, full-pill ends) */
        uint32_t bg = 0x1C1C1Eu;
        uint32_t edge = 0x3F3F46u;
        d_fill(&s, all, bg);

        for (int i = 0; i < R.nsep; i++) {
            RECT sep = {R.seps[i], px(11), R.seps[i] + 1, bh - px(11)};
            d_fill(&s, sep, 0x3F3F46u);
        }

        float cy = (float)bh * 0.5f;
        float dot_x = (float)px(19);
        bool lit = R.state == ST_SAVING || !R.started_set || ((GetTickCount64() / 500) & 1) == 0;
        if (R.state == ST_SAVING) {
            d_disc(&s, dot_x, cy, (float)px(4), 0x94A3B8u, 255);
        } else if (R.paused) {
            d_disc(&s, dot_x, cy, (float)px(7.5f), 0xF59E0Bu, 72);
            d_disc(&s, dot_x, cy, (float)px(4), 0xF59E0Bu, 255);
        } else {
            d_disc(&s, dot_x, cy, (float)px(7.5f), 0xEF4444u, lit ? 82 : 34);
            d_disc(&s, dot_x, cy, (float)px(5.5f), 0xEF4444u, lit ? 110 : 54);
            d_disc(&s, dot_x, cy, (float)px(4), lit ? 0xEF4444u : 0xDC2626u, 255);
        }

        int tx = px(12) + px(18);
        RECT tr = {tx, 0, tx + R.live_text_w, bh};
        if (R.state == ST_SAVING) {
            draw_label_in(R.bar_img.dc, R.font_mono, tr, L"REC", 0x94A3B8u, DT_LEFT);
        } else {
            WCHAR tm[32];
            rec_time_str(tm, COUNTOF(tm), true);
            draw_label_in(R.bar_img.dc, R.font_mono, tr, tm, R.paused ? 0xF59E0Bu : 0xF8FAFCu, DT_LEFT);
        }

        if (R.nsep >= 2) {
            RECT mr = {R.seps[0] + px(5), 0, R.seps[1] - px(4), bh};
            if (R.state == ST_SAVING) {
                draw_label_in(R.bar_img.dc, R.font_mono_sub, mr, T(REC_SAVING), 0xCBD5E1u, DT_CENTER);
            } else if (R.paused) {
                draw_label_in(R.bar_img.dc, R.font_mono_sub, mr, T(REC_PAUSED), 0xF59E0Bu, DT_CENTER);
            } else {
                WCHAR sz[24], meta[64];
                format_bytes_short(R.file_bytes, sz);
                wsprintfW(meta, L"%s \x00B7 %dfps \x00B7 %s",
                          R.format == REC_FMT_GIF ? L"GIF" : L"MP4", active_fps(), sz);
                draw_label_in(R.bar_img.dc, R.font_mono_sub, mr, meta, 0xCBD5E1u, DT_CENTER);
            }
        }

        float isz = (float)px(15);
        for (int i = 0; i < R.nbtn; i++) {
            int id = R.btns[i].id;
            RECT b = R.btns[i].rc;
            float btn_rad = (float)(b.bottom - b.top) * 0.5f;
            bool disabled = (id == RB_L_STOP && R.state == ST_SAVING);
            bool active = (id == RB_L_CURSOR && R.opt_cursor) ||
                          (id == RB_L_MUTE && !R.opt_mute) ||
                          (id == RB_L_PAUSE && R.paused);
            bool hov = !disabled && R.hover == id;
            bool dn = hov && R.down == id;

            uint32_t bfill, fg;
            if (id == RB_L_STOP) {
                bfill = disabled ? 0x3F3F46u : dn ? 0xB91C1Cu : hov ? 0xDC2626u : 0xEF4444u;
                fg = disabled ? 0x71717Au : 0xFFFFFFu;
            } else if (id == RB_L_PAUSE && R.paused) {
                bfill = dn ? 0xB45309u : hov ? 0xD97706u : 0xF59E0Bu;
                fg = 0x1C1C1Eu;
            } else if (id == RB_L_DISCARD) {
                bfill = dn ? 0x1E293Bu : hov ? 0x475569u : 0x334155u;
                fg = hov ? 0xFCA5A5u : 0xCBD5E1u;
            } else {
                bfill = dn ? 0x1E293Bu : hov ? 0x475569u : active ? 0x334155u : 0x27272Au;
                fg = disabled ? 0x71717Au
                   : (id == RB_L_MUTE && active) ? 0x86EFACu
                   : (id == RB_L_CURSOR && active) ? 0x60A5FAu
                   : active ? 0xF8FAFCu
                            : 0x94A3B8u;
            }
            rec_round_fill(&R.bar_img, (float)b.left, (float)b.top, (float)b.right, (float)b.bottom, btn_rad, bfill, 255);

            int ic = IC_STOP;
            if (id == RB_L_CURSOR) ic = IC_CURSOR;
            else if (id == RB_L_MUTE)
                ic = (R.audio == REC_AUD_SYS) ? (R.opt_mute ? IC_VOLUME_OFF : IC_VOLUME)
                                              : (R.opt_mute ? IC_MIC_OFF : IC_MIC);
            else if (id == RB_L_PAUSE) ic = R.paused ? IC_PLAY : IC_PAUSE;
            else if (id == RB_L_DISCARD) ic = IC_TRASH;

            d_icon(&s, ic, (float)(b.left + b.right) * 0.5f - isz * 0.5f,
                   (float)(b.top + b.bottom) * 0.5f - isz * 0.5f, isz, fg);
        }
        rec_panel_finish(&R.bar_img, 0.f, 0.f, (float)bw, (float)bh, (float)bh * 0.5f, 1.f, edge);
    }
}

static void rec_bar_update(const POINT *pt_dst)
{
    if (!R.bar || !IsWindow(R.bar))
        return;
    rec_bar_paint_buf();
    rec_ulw(R.bar, &R.bar_img, pt_dst, 255);
}

static void rec_bar_paint(HWND h)
{
    PAINTSTRUCT ps;
    BeginPaint(h, &ps);
    rec_bar_update(NULL);
    EndPaint(h, &ps);
}

/* ---- worker & state transitions ------------------------------------------------- */

static DWORD WINAPI rec_worker(void *arg)
{
    (void)arg;
    RecParams p;
    memset(&p, 0, sizeof p);
    p.region = R.rc;
    lstrcpynW(p.path, R.out_path, COUNTOF(p.path));
    p.format = R.format;
    p.fps = active_fps();
    p.audio = R.format == REC_FMT_MP4 ? R.audio : REC_AUD_OFF;
    p.click_fx = R.click_fx;
    p.cursor = &R.opt_cursor;
    p.mute = &R.opt_mute;
    HRESULT hr = rec_session_run(&p, R.stop_ev, R.pause_ev, 0, R.bar, REC_WM_STARTED, NULL);
    PostMessageW(R.bar, REC_WM_DONE, SUCCEEDED(hr) ? 1 : 0, 0);
    return 0;
}

static void rec_hotkeys_ready(bool on)
{
    if (!R.bar)
        return;
    if (on) {
        RegisterHotKey(R.bar, HK_READY_START, 0, VK_RETURN);
        RegisterHotKey(R.bar, HK_READY_CANCEL, 0, VK_ESCAPE);
    } else {
        UnregisterHotKey(R.bar, HK_READY_START);
        UnregisterHotKey(R.bar, HK_READY_CANCEL);
    }
}

static void rec_hotkeys_live(bool on)
{
    if (!R.bar)
        return;
    if (on)
        RegisterHotKey(R.bar, HK_LIVE_PAUSE, MOD_CONTROL | MOD_SHIFT, 'P');
    else
        UnregisterHotKey(R.bar, HK_LIVE_PAUSE);
}

static void rec_begin_worker(void)
{
    if (R.cd) {
        DestroyWindow(R.cd);
        R.cd = NULL;
    }
    KillTimer(R.bar, TMR_CD);
    rec_hotkeys_ready(false);
    config_set_rec(R.format, active_fps(), R.countdown, R.opt_cursor != 0, R.click_fx, R.audio);
    rec_make_out_path();

    R.state = ST_RECORDING;
    R.started_set = false;
    R.paused = false;
    R.discard = false;
    R.paused_total = 0.0;
    R.file_bytes = 0;
    R.audio_active = false;
    R.hover = R.down = RB_NONE;
    frame_set_live_style(true);
    rec_bar_layout();
    rec_bar_place(R.bar_img.w, R.bar_img.h, true);
    rec_bar_update(NULL);
    ShowWindow(R.bar, SW_SHOWNOACTIVATE);
    rec_hotkeys_live(true);
    SetTimer(R.bar, TMR_TICK, 200, NULL);

    HANDLE th = CreateThread(NULL, 0, rec_worker, NULL, 0, NULL);
    if (!th) {
        R.ok = false;
        DestroyWindow(R.bar);
    } else {
        CloseHandle(th);
    }
}

static void rec_start_countdown_or_run(void)
{
    if (R.state != ST_READY)
        return;
    tip_hide();
    if (R.countdown <= 0) {
        rec_begin_worker();
        return;
    }
    R.state = ST_COUNTDOWN;
    R.cd_val = R.countdown;
    ShowWindow(R.bar, SW_HIDE);
    frame_set_live_style(true);
    int sz = px(96);
    int cx = R.rc.left + (R.rc.right - R.rc.left - sz) / 2;
    int cy = R.rc.top + (R.rc.bottom - R.rc.top - sz) / 2;
    R.cd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, REC_CD_CLASS, L"", WS_POPUP,
                           cx, cy, sz, sz, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (R.cd) {
        SetWindowDisplayAffinity(R.cd, 0x11);
        int round = 1;
        DwmSetWindowAttribute(R.cd, 33, &round, sizeof round);
        POINT pt = {cx, cy};
        cd_update(&pt);
        ShowWindow(R.cd, SW_SHOWNOACTIVATE);
    }
    SetTimer(R.bar, TMR_CD, 1000, NULL);
}

static void rec_cancel_exit(void)
{
    R.discard = true;
    R.ok = false;
    DestroyWindow(R.bar);
}

static void rec_stop_click(void)
{
    if (R.state == ST_READY || R.state == ST_COUNTDOWN) {
        rec_cancel_exit();
        return;
    }
    if (R.state != ST_RECORDING)
        return;
    if (R.started_set) {
        double ref = R.paused ? R.paused_at : now_ms();
        double ms = ref - R.started_at - R.paused_total;
        R.final_ms = ms > 0.0 ? (int)ms : 0;
    }
    R.state = ST_SAVING;
    tip_hide();
    if (R.stop_ev)
        SetEvent(R.stop_ev);
    if (R.bar)
        rec_bar_update(NULL);
}

static void rec_discard_click(void)
{
    if (R.state != ST_RECORDING)
        return;
    R.discard = true;
    rec_stop_click();
}

static void rec_pause_toggle(void)
{
    if (R.state != ST_RECORDING || !R.started_set)
        return;
    double t = now_ms();
    if (R.paused) {
        R.paused_total += t - R.paused_at;
        R.paused = false;
        if (R.pause_ev)
            ResetEvent(R.pause_ev);
    } else {
        R.paused_at = t;
        R.paused = true;
        if (R.pause_ev)
            SetEvent(R.pause_ev);
    }
    if (R.frame)
        InvalidateRect(R.frame, NULL, FALSE);
    if (R.bar)
        rec_bar_update(NULL);
}

static void rec_handle_click(int id)
{
    bool relayout = false;
    switch (id) {
    case RB_FMT:
        R.format = (R.format == REC_FMT_MP4) ? REC_FMT_GIF : REC_FMT_MP4;
        relayout = true;
        break;
    case RB_FPS:
        if (R.format == REC_FMT_GIF)
            R.fps_gif = (R.fps_gif == 10) ? 15 : 10;
        else
            R.fps_mp4 = (R.fps_mp4 == 15) ? 30 : (R.fps_mp4 == 30) ? 60 : 15;
        break;
    case RB_AUDIO:
        if (R.format == REC_FMT_MP4)
            R.audio = (R.audio + 1) % 4;
        break;
    case RB_CURSOR:
    case RB_L_CURSOR:
        InterlockedExchange(&R.opt_cursor, R.opt_cursor ? 0 : 1);
        break;
    case RB_CLICKFX:
        if (R.opt_cursor)
            R.click_fx = !R.click_fx;
        break;
    case RB_COUNTDOWN:
        R.countdown = R.countdown > 0 ? 0 : 3;
        break;
    case RB_START:
        rec_start_countdown_or_run();
        return;
    case RB_CANCEL:
        rec_cancel_exit();
        return;
    case RB_L_MUTE:
        InterlockedExchange(&R.opt_mute, R.opt_mute ? 0 : 1);
        break;
    case RB_L_PAUSE:
        rec_pause_toggle();
        return;
    case RB_L_DISCARD:
        rec_discard_click();
        return;
    case RB_L_STOP:
        rec_stop_click();
        return;
    default:
        return;
    }
    if (R.bar) {
        if (relayout) {
            rec_bar_layout();
            rec_bar_place(R.bar_img.w, R.bar_img.h, true);
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(R.bar, &pt);
            R.hover = bar_hit(pt);
        }
        rec_bar_update(NULL);
        if (R.hover != RB_NONE)
            tip_show(bar_btn_tip(R.hover), bar_btn_rc(R.hover));
        else
            tip_hide();
    }
}

static void rec_emit_result_stdout(void)
{
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!out || out == INVALID_HANDLE_VALUE)
        return;
    WCHAR line[2 * MAX_PATH + 32];
    int n = wsprintfW(line, L"%s\t%d\n", R.out_path, R.final_ms);
    if (n > 0) {
        DWORD wr = 0;
        WriteFile(out, line, (DWORD)n * sizeof(WCHAR), &wr, NULL);
    }
}

static LRESULT CALLBACK bar_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CREATE:
        SetWindowDisplayAffinity(h, 0x11);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_NCHITTEST: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(h, &p);
        return bar_hit(p) != RB_NONE ? HTCLIENT : HTCAPTION;
    }
    case WM_EXITSIZEMOVE: {
        RECT wr;
        if (GetWindowRect(h, &wr)) {
            int w = wr.right - wr.left, hgt = wr.bottom - wr.top;
            int x = CLAMPI(wr.left, R.work_rc.left + px(4), MAXI(R.work_rc.left + px(4), R.work_rc.right - w - px(4)));
            int y = CLAMPI(wr.top, R.work_rc.top + px(4), MAXI(R.work_rc.top + px(4), R.work_rc.bottom - hgt - px(4)));
            if (x != wr.left || y != wr.top)
                SetWindowPos(h, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;
    }
    case WM_PAINT:
        rec_bar_paint(h);
        return 0;
    case WM_TIMER:
        if (wp == TMR_CD) {
            if (lp == 1 || --R.cd_val <= 0)
                rec_begin_worker();
            else if (R.cd)
                cd_update(NULL);
        } else if (wp == TMR_TICK) {
            double now = now_ms();
            if (R.state == ST_RECORDING && now - R.size_at >= 1000.0) {
                R.size_at = now;
                WIN32_FILE_ATTRIBUTE_DATA fad;
                if (GetFileAttributesExW(R.out_path, GetFileExInfoStandard, &fad))
                    R.file_bytes = ((uint64_t)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
            }
            rec_bar_update(NULL);
        }
        return 0;
    case WM_HOTKEY:
        if (wp == HK_READY_START) {
            if (R.state == ST_READY)
                rec_start_countdown_or_run();
            else if (R.state == ST_COUNTDOWN)
                rec_begin_worker();
        } else if (wp == HK_READY_CANCEL) {
            if (R.state == ST_READY || R.state == ST_COUNTDOWN)
                rec_cancel_exit();
        } else if (wp == HK_LIVE_PAUSE) {
            rec_pause_toggle();
        }
        return 0;
    case WM_MOUSEMOVE: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int at = bar_hit(p);
        if (at != R.hover) {
            R.hover = at;
            rec_bar_update(NULL);
            if (at != RB_NONE)
                tip_show(bar_btn_tip(at), bar_btn_rc(at));
            else
                tip_hide();
        }
        SetCursor(LoadCursorW(NULL, IDC_ARROW));
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (R.hover != RB_NONE || R.down != RB_NONE) {
            R.hover = R.down = RB_NONE;
            tip_hide();
            rec_bar_update(NULL);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        R.down = bar_hit(p);
        rec_bar_update(NULL);
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int at = bar_hit(p), was = R.down;
        R.down = RB_NONE;
        rec_bar_update(NULL);
        if (at != RB_NONE && at == was)
            rec_handle_click(at);
        return 0;
    }
    case WM_CLOSE:
        rec_stop_click();
        return 0;
    case REC_WM_STARTED:
        R.started_at = now_ms();
        R.started_set = true;
        R.audio_active = wp != 0;
        if (R.audio_active) {
            rec_bar_layout();
            RECT wr;
            if (GetWindowRect(h, &wr)) {
                int x = CLAMPI(wr.left, R.work_rc.left + px(4),
                               MAXI(R.work_rc.left + px(4), R.work_rc.right - R.bar_img.w - px(4)));
                SetWindowPos(h, HWND_TOPMOST, x, wr.top, R.bar_img.w, R.bar_img.h, SWP_NOACTIVATE | SWP_NOZORDER);
                POINT pt = {x, wr.top};
                rec_bar_update(&pt);
                return 0;
            }
        }
        rec_bar_update(NULL);
        return 0;
    case REC_WM_DONE:
        if (R.discard) {
            DeleteFileW(R.out_path);
            R.ok = false;
        } else {
            R.ok = wp != 0;
            if (R.ok)
                rec_emit_result_stdout();
        }
        DestroyWindow(h);
        return 0;
    case REC_WM_PAUSE:
        rec_pause_toggle();
        return 0;
    case REC_WM_STATE:
        return R.state == ST_RECORDING && R.started_set ? (R.paused ? REC_ON_PAUSE : REC_ON) : REC_IDLE;
    case REC_WM_CONTROL:
        if (R.state == ST_RECORDING && R.started_set) {
            if (wp == REC_CTL_END)
                rec_stop_click();
            else if ((wp == REC_CTL_PAUSE && !R.paused) || (wp == REC_CTL_RESUME && R.paused))
                rec_pause_toggle();
        }
        return 0;
    case REC_WM_STOP:
        rec_stop_click();
        return 0;
    case WM_DESTROY:
        KillTimer(h, TMR_TICK);
        KillTimer(h, TMR_CD);
        rec_hotkeys_ready(false);
        rec_hotkeys_live(false);
        if (R.tip) { DestroyWindow(R.tip); R.tip = NULL; }
        if (R.cd) { DestroyWindow(R.cd); R.cd = NULL; }
        if (R.frame) { DestroyWindow(R.frame); R.frame = NULL; }
        PostQuitMessage(R.discard ? EXIT_CANCELLED : R.ok ? EXIT_OK : EXIT_FAIL);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

int rec_main(int argc, WCHAR **argv)
{
    if (argc < 7)
        return EXIT_USAGE;
    int x = parse_int(argv[2]), y = parse_int(argv[3]);
    int w = parse_int(argv[4]), h = parse_int(argv[5]);
    if (w < 2 || h < 2)
        return EXIT_USAGE;

    memset(&R, 0, sizeof R);
    Config cfg;
    config_load(&cfg);
    ui_pal = theme_is_dark(cfg.theme) ? kPalDark : kPalLight;

    R.format = cfg.rec_format;
    if (argc > 7) {
        if (arg_eq(argv[7], L"gif"))
            R.format = REC_FMT_GIF;
        else if (arg_eq(argv[7], L"mp4"))
            R.format = REC_FMT_MP4;
    }
    R.fps_mp4 = (cfg.rec_fps == 15 || cfg.rec_fps == 60) ? cfg.rec_fps : 30;
    R.fps_gif = (cfg.rec_fps == 10) ? 10 : 15;
    R.countdown = cfg.rec_countdown;
    R.audio = cfg.rec_audio;
    R.click_fx = cfg.rec_click_fx;
    R.opt_cursor = cfg.rec_cursor ? 1 : 0;
    R.opt_mute = 0;

    RECT rc = {x, y, x + w, y + h};
    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST), &mi);
    R.mon_rc = mi.rcMonitor;
    R.work_rc = mi.rcWork;
    rc = rect_isect(rc, R.mon_rc);
    if ((rc.right - rc.left) < 32) rc.right = MINI(R.mon_rc.right, rc.left + 32);
    if ((rc.bottom - rc.top) < 32) rc.bottom = MINI(R.mon_rc.bottom, rc.top + 32);
    if (((rc.right - rc.left) & 1) && rc.right - rc.left > 2) rc.right--;
    if (((rc.bottom - rc.top) & 1) && rc.bottom - rc.top > 2) rc.bottom--;
    R.rc = rc;
    lstrcpynW(R.base_path, argv[6], COUNTOF(R.base_path));

    POINT centre = {(rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2};
    R.s = dpi_scale_at(centre);
    if (R.s < 1.f)
        R.s = 1.f;
    R.state = ST_READY;
    R.frame_t = MAXI(2, px(3));

    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSW wc = {0};
    wc.hInstance = inst;
    wc.lpfnWndProc = bar_proc;
    wc.lpszClassName = REC_CLASS;
    RegisterClassW(&wc);
    wc.lpfnWndProc = frame_proc;
    wc.lpszClassName = REC_FRAME_CLASS;
    RegisterClassW(&wc);
    wc.lpfnWndProc = cd_proc;
    wc.lpszClassName = REC_CD_CLASS;
    RegisterClassW(&wc);
    wc.lpfnWndProc = tip_proc;
    wc.lpszClassName = REC_TIP_CLASS;
    RegisterClassW(&wc);

    R.font_ui = CreateFontW(-px(12), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, T(FONT));
    R.font_mono = CreateFontW(-px(12), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    R.font_mono_sub = CreateFontW(-px(11), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                  CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    R.font_cd = CreateFontW(-px(44), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");

    R.stop_ev = CreateEventW(NULL, FALSE, FALSE, NULL);
    R.pause_ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!R.stop_ev || !R.pause_ev)
        return EXIT_FAIL;

    R.frame = win_make_frame(REC_FRAME_CLASS, R.rc, R.frame_t, WS_EX_LAYERED);
    rec_bar_layout();
    R.bar = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED,
                            REC_CLASS, L"CapGo recording", WS_POPUP, 0, 0, R.bar_img.w, R.bar_img.h,
                            NULL, NULL, inst, NULL);
    if (!R.bar || !R.bar_img.px) {
        if (R.frame) DestroyWindow(R.frame);
        CloseHandle(R.stop_ev);
        CloseHandle(R.pause_ev);
        return EXIT_FAIL;
    }
    int round = 1; /* DWMWCP_DONOTROUND: SDF rounded corners handle transparency */
    DwmSetWindowAttribute(R.bar, 33, &round, sizeof round);
    rec_bar_place(R.bar_img.w, R.bar_img.h, true);
    rec_bar_update(NULL);
    rec_hotkeys_ready(true);

    if (R.frame) {
        ShowWindow(R.frame, SW_SHOWNOACTIVATE);
        UpdateWindow(R.frame);
    }
    ShowWindow(R.bar, SW_SHOWNOACTIVATE);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    int code = (int)msg.wParam;
    img_destroy(&R.bar_img);
    img_destroy(&R.frame_img);
    img_destroy(&R.cd_img);
    if (R.font_ui) DeleteObject(R.font_ui);
    if (R.font_mono) DeleteObject(R.font_mono);
    if (R.font_mono_sub) DeleteObject(R.font_mono_sub);
    if (R.font_cd) DeleteObject(R.font_cd);
    CloseHandle(R.stop_ev);
    CloseHandle(R.pause_ev);
    return code;
}

int rec_test_main(int argc, WCHAR **argv)
{
    if (argc < 8)
        return EXIT_USAGE;
    int x = parse_int(argv[2]), y = parse_int(argv[3]);
    int w = parse_int(argv[4]), h = parse_int(argv[5]);
    int sec = parse_int(argv[6]);
    if (w < 2 || h < 2 || sec <= 0)
        return EXIT_USAGE;
    RecParams p;
    memset(&p, 0, sizeof p);
    SetRect(&p.region, x, y, x + w, y + h);
    lstrcpynW(p.path, argv[7], COUNTOF(p.path));
    int plen = lstrlenW(p.path);
    bool is_gif = plen > 4 && arg_eq(p.path + plen - 4, L".gif");
    p.format = is_gif ? REC_FMT_GIF : REC_FMT_MP4;
    p.fps = is_gif ? 12 : 30;
    p.click_fx = true;
    p.audio = REC_AUD_OFF;
    if (argc > 8) {
        if (arg_eq(argv[8], L"sys")) p.audio = REC_AUD_SYS;
        else if (arg_eq(argv[8], L"mic")) p.audio = REC_AUD_MIC;
        else if (arg_eq(argv[8], L"both")) p.audio = REC_AUD_BOTH;
    }
    HRESULT hr = rec_session_run(&p, NULL, NULL, sec * 1000, NULL, 0, NULL);
    rec_log(SUCCEEDED(hr) ? L"done" : L"run", hr);
    return SUCCEEDED(hr) ? EXIT_OK : EXIT_FAIL;
}

/* ---- headless CLI recording (`CapGo.exe --record-cli`) --------------------------- */

#define CLI_WM_STARTED (WM_APP + 50)
#define CLI_WM_DONE    (WM_APP + 51)

enum { CLI_ST_STARTING = 0, CLI_ST_RECORDING, CLI_ST_STOPPING, CLI_ST_DONE };

static struct {
    HWND hwnd;
    HWND stop_reply;
    HANDLE stop_ev;
    RecParams p;
    volatile LONG opt_cursor;
    int max_ms;
    int state;
    double started_at;
    int final_ms;
    bool audio_active;
    bool ok;
} RC;

static void rec_cli_write_utf8(const WCHAR *p, int len)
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

static void rec_cli_add_u64(Str *s, uint64_t v)
{
    WCHAR buf[24];
    int n = 0;
    do {
        buf[n++] = (WCHAR)(L'0' + (v % 10));
        v /= 10;
    } while (v && n < (int)COUNTOF(buf));
    while (n > 0)
        str_addn(s, &buf[--n], 1);
}

static uint64_t rec_cli_file_bytes(const WCHAR *path)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &fad))
        return 0;
    return ((uint64_t)fad.nFileSizeHigh << 32) | (uint64_t)fad.nFileSizeLow;
}

static void rec_cli_err(bool json, int code, const WCHAR *kind, const WCHAR *msg)
{
    if (!json) {
        if (msg && *msg)
            rec_cli_write_utf8(msg, lstrlenW(msg));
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
    rec_cli_write_utf8(j.p, j.n);
    str_free(&clean);
    str_free(&j);
}

static void rec_cli_add_done_json(Str *j, bool ok, const WCHAR *mode, const WCHAR *state,
                                  const RecParams *p, int dur_ms, uint64_t bytes, bool audio_on)
{
    if (!ok) {
        str_add(j, L"{\"ok\":false,\"code\":1,\"error\":\"record_failed\",\"message\":\"Recording failed\"}");
        return;
    }
    int w = (int)(p->region.right - p->region.left);
    int h = (int)(p->region.bottom - p->region.top);
    str_add(j, L"{\"ok\":true,\"mode\":");
    str_add_json(j, mode);
    str_add(j, L",\"state\":");
    str_add_json(j, state);
    str_add(j, L",\"file\":");
    str_add_json(j, p->path);
    str_addf(j, L",\"format\":\"%s\",\"fps\":%d,\"width\":%d,\"height\":%d,\"duration_ms\":%d,\"size_bytes\":",
             p->format == REC_FMT_GIF ? L"gif" : L"mp4", p->fps, w, h, dur_ms);
    rec_cli_add_u64(j, bytes);
    str_addf(j, L",\"audio\":%s}", audio_on ? L"true" : L"false");
}

static void rec_cli_add_status_json(Str *j)
{
    const WCHAR *st = RC.state == CLI_ST_STARTING ? L"starting"
                    : RC.state == CLI_ST_RECORDING ? L"recording"
                    : RC.state == CLI_ST_STOPPING ? L"stopping"
                    : L"stopped";
    int elapsed = (RC.state == CLI_ST_DONE) ? RC.final_ms
                : (RC.started_at > 0.0 ? MAXI(0, (int)(now_ms() - RC.started_at)) : 0);
    int w = (int)(RC.p.region.right - RC.p.region.left);
    int h = (int)(RC.p.region.bottom - RC.p.region.top);
    str_add(j, L"{\"ok\":true,\"mode\":\"async\",\"state\":");
    str_add_json(j, st);
    str_add(j, L",\"file\":");
    str_add_json(j, RC.p.path);
    str_addf(j, L",\"format\":\"%s\",\"fps\":%d,\"width\":%d,\"height\":%d,\"elapsed_ms\":%d,\"audio\":%s,\"pid\":%u}",
             RC.p.format == REC_FMT_GIF ? L"gif" : L"mp4", RC.p.fps, w, h, elapsed,
             (RC.p.format == REC_FMT_MP4 && RC.p.audio != REC_AUD_OFF) ? L"true" : L"false",
             (unsigned)GetCurrentProcessId());
}

static void rec_cli_send_ipc(HWND target, ULONG_PTR type, HWND self, const Str *s)
{
    if (!target || !s || !s->p)
        return;
    COPYDATASTRUCT cd = {type, (DWORD)((s->n + 1) * sizeof(WCHAR)), s->p};
    SendMessageW(target, WM_COPYDATA, (WPARAM)self, (LPARAM)&cd);
}

static DWORD WINAPI rec_cli_worker(void *arg)
{
    (void)arg;
    bool aud = false;
    HRESULT hr = rec_session_run(&RC.p, RC.stop_ev, NULL, RC.max_ms, RC.hwnd, CLI_WM_STARTED, &aud);
    RC.audio_active = aud;
    PostMessageW(RC.hwnd, CLI_WM_DONE, SUCCEEDED(hr) ? 1 : 0, (LPARAM)hr);
    return 0;
}

static LRESULT CALLBACK rec_cli_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CREATE:
        ChangeWindowMessageFilterEx(h, WM_COPYDATA, MSGFLT_ALLOW, NULL);
        return 0;
    case CLI_WM_STARTED:
        if (RC.state == CLI_ST_STARTING)
            RC.state = CLI_ST_RECORDING;
        RC.started_at = now_ms();
        return 0;
    case CLI_WM_DONE: {
        RC.ok = wp != 0;
        double dt = RC.started_at > 0.0 ? (now_ms() - RC.started_at) : 0.0;
        RC.final_ms = dt > 0.0 ? (int)dt : 0;
        RC.state = CLI_ST_DONE;
        rec_log(RC.ok ? L"done" : L"run", (HRESULT)lp);
        if (RC.stop_reply) {
            Str reply = {0};
            WCHAR ec = (WCHAR)(L'0' + (RC.ok ? EXIT_OK : EXIT_FAIL));
            str_addn(&reply, &ec, 1);
            uint64_t bytes = RC.ok ? rec_cli_file_bytes(RC.p.path) : 0;
            rec_cli_add_done_json(&reply, RC.ok, L"async", L"stopped", &RC.p, RC.final_ms, bytes, RC.audio_active);
            str_add(&reply, L"\n");
            rec_cli_send_ipc(RC.stop_reply, IPC_DONE, h, &reply);
            str_free(&reply);
            RC.stop_reply = NULL;
        }
        DestroyWindow(h);
        PostQuitMessage(RC.ok ? EXIT_OK : EXIT_FAIL);
        return 0;
    }
    case WM_COPYDATA: {
        const COPYDATASTRUCT *cd = (const COPYDATASTRUCT *)lp;
        if (!cd || cd->dwData != IPC_REQ || !cd->lpData || cd->cbData < sizeof(WCHAR))
            return FALSE;
        int nch = (int)(cd->cbData / sizeof(WCHAR));
        const WCHAR *buf = (const WCHAR *)cd->lpData;
        if (buf[nch - 1] != 0)
            return FALSE;
        const WCHAR *sep = wcschr(buf, IPC_SEP);
        if (!sep)
            return IPC_BASE + EXIT_USAGE;
        const WCHAR *a0 = sep + 1;
        const WCHAR *sep2 = wcschr(a0, IPC_SEP);
        int len0 = sep2 ? (int)(sep2 - a0) : lstrlenW(a0);
        if (len0 == 7 && wcsncmp(a0, L"_status", 7) == 0) {
            Str j = {0};
            rec_cli_add_status_json(&j);
            str_add(&j, L"\n");
            rec_cli_send_ipc((HWND)wp, IPC_REPLY, h, &j);
            str_free(&j);
            return IPC_BASE + EXIT_OK;
        }
        if (len0 == 5 && wcsncmp(a0, L"_stop", 5) == 0) {
            if (RC.state == CLI_ST_DONE) {
                Str j = {0};
                uint64_t bytes = RC.ok ? rec_cli_file_bytes(RC.p.path) : 0;
                rec_cli_add_done_json(&j, RC.ok, L"async", L"stopped", &RC.p, RC.final_ms, bytes, RC.audio_active);
                str_add(&j, L"\n");
                rec_cli_send_ipc((HWND)wp, IPC_REPLY, h, &j);
                str_free(&j);
                return IPC_BASE + (RC.ok ? EXIT_OK : EXIT_FAIL);
            }
            RC.stop_reply = (HWND)wp;
            if (RC.state != CLI_ST_STOPPING) {
                RC.state = CLI_ST_STOPPING;
                if (RC.stop_ev)
                    SetEvent(RC.stop_ev);
            }
            return IPC_PENDING;
        }
        return IPC_BASE + EXIT_USAGE;
    }
    }
    return DefWindowProcW(h, m, wp, lp);
}

/* CapGo.exe --record-cli <sync|async> <x> <y> <w> <h> <mp4|gif> <fps> <off|sys|mic|both> <cursor> <clickfx> <sec_or_0> <out> [--json] */
int rec_cli_main(int argc, WCHAR **argv)
{
    bool json = argc > 14 && arg_eq(argv[14], L"--json");
    if (argc < 14 || argc > 15 || (argc == 15 && !json)) {
        rec_cli_err(json, EXIT_USAGE, L"usage", L"Invalid --record-cli arguments\n");
        return EXIT_USAGE;
    }
    bool is_async = arg_eq(argv[2], L"async");
    if (!is_async && !arg_eq(argv[2], L"sync")) {
        rec_cli_err(json, EXIT_USAGE, L"usage", L"Invalid --record-cli mode\n");
        return EXIT_USAGE;
    }
    int x = parse_int(argv[3]), y = parse_int(argv[4]);
    int w = parse_int(argv[5]), h = parse_int(argv[6]);
    int fps = parse_int(argv[8]);
    int cursor = parse_int(argv[10]);
    int click_fx = parse_int(argv[11]);
    int sec = parse_int(argv[12]);
    if (w < 2 || h < 2 || fps < 5 || fps > 60 || (!is_async && sec <= 0) || (is_async && sec < 0)) {
        rec_cli_err(json, EXIT_USAGE, L"usage", L"Invalid --record-cli geometry or timing\n");
        return EXIT_USAGE;
    }

    int fmt;
    if (arg_eq(argv[7], L"gif"))
        fmt = REC_FMT_GIF;
    else if (arg_eq(argv[7], L"mp4"))
        fmt = REC_FMT_MP4;
    else {
        rec_cli_err(json, EXIT_USAGE, L"usage", L"Invalid --record-cli format\n");
        return EXIT_USAGE;
    }

    int audio = REC_AUD_OFF;
    if (arg_eq(argv[9], L"off"))
        audio = REC_AUD_OFF;
    else if (arg_eq(argv[9], L"sys"))
        audio = REC_AUD_SYS;
    else if (arg_eq(argv[9], L"mic"))
        audio = REC_AUD_MIC;
    else if (arg_eq(argv[9], L"both"))
        audio = REC_AUD_BOTH;
    else {
        rec_cli_err(json, EXIT_USAGE, L"usage", L"Invalid --record-cli audio mode\n");
        return EXIT_USAGE;
    }
    if (fmt == REC_FMT_GIF)
        audio = REC_AUD_OFF;

    RECT rc = {x, y, x + w, y + h};
    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST), &mi);
    rc = rect_isect(rc, mi.rcMonitor);
    if ((rc.right - rc.left) < 2 || (rc.bottom - rc.top) < 2) {
        rec_cli_err(json, EXIT_FAIL, L"off_screen", T(CAP_OUTSIDE));
        return EXIT_FAIL;
    }
    if (((rc.right - rc.left) & 1) && rc.right - rc.left > 2)
        rc.right--;
    if (((rc.bottom - rc.top) & 1) && rc.bottom - rc.top > 2)
        rc.bottom--;

    memset(&RC, 0, sizeof RC);
    RC.opt_cursor = cursor ? 1 : 0;
    RC.p.region = rc;
    lstrcpynW(RC.p.path, argv[13], COUNTOF(RC.p.path));
    RC.p.format = fmt;
    RC.p.fps = fps;
    RC.p.audio = audio;
    RC.p.click_fx = click_fx != 0;
    RC.p.cursor = &RC.opt_cursor;
    RC.p.mute = NULL;
    RC.max_ms = sec > 0 ? sec * 1000 : 0;

    if (!is_async) {
        bool aud_on = false;
        double t0 = now_ms();
        HRESULT hr = rec_session_run(&RC.p, NULL, NULL, RC.max_ms, NULL, 0, &aud_on);
        int elapsed = MAXI(0, (int)(now_ms() - t0));
        bool ok = SUCCEEDED(hr);
        rec_log(ok ? L"done" : L"run", hr);
        if (!ok) {
            rec_cli_err(json, EXIT_FAIL, L"record_failed", L"Recording failed\n");
            return EXIT_FAIL;
        }
        uint64_t bytes = rec_cli_file_bytes(RC.p.path);
        if (json) {
            Str j = {0};
            rec_cli_add_done_json(&j, true, L"sync", L"stopped", &RC.p, elapsed, bytes, aud_on);
            str_add(&j, L"\n");
            rec_cli_write_utf8(j.p, j.n);
            str_free(&j);
        } else {
            Str m = {0};
            str_addf(&m, T(REC_DONE), RC.p.path);
            rec_cli_write_utf8(m.p, m.n);
            str_free(&m);
        }
        return EXIT_OK;
    }

    if (FindWindowW(REC_CLI_CLASS, NULL)) {
        rec_cli_err(json, EXIT_FAIL, L"rec_busy", T(ERR_REC_BUSY));
        return EXIT_FAIL;
    }
    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSW wc = {0};
    wc.hInstance = inst;
    wc.lpfnWndProc = rec_cli_proc;
    wc.lpszClassName = REC_CLI_CLASS;
    RegisterClassW(&wc);

    RC.stop_ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!RC.stop_ev)
        return EXIT_FAIL;
    RC.state = CLI_ST_STARTING;
    RC.hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, REC_CLI_CLASS, L"",
                              WS_POPUP, 0, 0, 0, 0, NULL, NULL, inst, NULL);
    if (!RC.hwnd) {
        CloseHandle(RC.stop_ev);
        return EXIT_FAIL;
    }
    HANDLE th = CreateThread(NULL, 0, rec_cli_worker, NULL, 0, NULL);
    if (!th) {
        DestroyWindow(RC.hwnd);
        CloseHandle(RC.stop_ev);
        return EXIT_FAIL;
    }
    CloseHandle(th);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CloseHandle(RC.stop_ev);
    return (int)msg.wParam;
}
