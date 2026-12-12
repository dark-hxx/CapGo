/* Image translation: OCR boxes re-typeset in the target language, and the card that shows it beside the selection. */
#include "translate_picture.h"
#include "translate_offline.h"
#include "image.h"
#include "pin.h"
#include "lang.h"
#include "config.h"
#include "draw.h"
#include <dwmapi.h>
#include <math.h>
#include <windowsx.h>

/* ---- the capture's translation: the picture over the selection, a card beside it ----
 *
 * Both windows belong to the capture window, so they stay above it and go with it. The
 * layer shows the translated picture exactly where the selection is and lets the mouse
 * through to the capture; the card holds the text, the languages, the service and what
 * can be done with the result. Translation runs on a thread; its result comes back to a
 * message-only window that outlives the card. */

#define LAYER_CLASS L"CapGo.trlayer"
#define WM_CARD_DONE (WM_APP + 72)
#define TIMER_SPIN 1
#define TIMER_FADE 2
#define CARD_W 400.f /* sizes in 96-DPI units */
#define CARD_MAX_W 560.f
#define HEAD_H 52.f
#define SEG_H 44.f
#define STATUS_H 28.f
#define FOOT_H 58.f
#define BODY_MIN 84.f
#define BODY_MAX 300.f
#define PAD 16.f

enum { K_NONE, K_SOURCE, K_SWAP, K_TARGET, K_CLOSE, K_SERVICE, K_ORIGINAL, K_RESULT, K_COPY_IMAGE, K_PIN, K_SAVE,
       K_COPY_TEXT, K_SCROLL, K_COUNT };

typedef struct {
    HANDLE cancel;
    TrService service;
    WCHAR source[32], target[32];
    TrPicture *picture;
    TrResult result;
    Img image;
} CardJob;

typedef struct {
    uint32_t bg, well, well_border, ink, muted, hair, fill, hover, down;
    uint32_t accent, accent_hover, accent_down, on_accent, pill, error, ok;
    uint32_t badge_bg, badge_fg, badge_border, sb;
} Tone;

static const Tone kLight = {
    .bg = 0xFFFFFF, .well = 0xF8FAFC, .well_border = 0xE2E8F0,
    .ink = 0x0F172A, .muted = 0x6E6E73, .hair = 0xE5E5EA,
    .fill = 0xF2F2F7, .hover = 0xE5E7EB, .down = 0xD1D5DB,
    .accent = 0x2563EB, .accent_hover = 0x1D4ED8, .accent_down = 0x1E40AF, .on_accent = 0xFFFFFF,
    .pill = 0xFFFFFF, .error = 0xEF4444, .ok = 0x16A34A,
    .badge_bg = 0xEFF6FF, .badge_fg = 0x2563EB, .badge_border = 0xBFDBFE,
    .sb = 0xC7C7CC,
};

static const Tone kDark = {
    .bg = 0x1E293B, .well = 0x0F172A, .well_border = 0x334155,
    .ink = 0xF8FAFC, .muted = 0x94A3B8, .hair = 0x334155,
    .fill = 0x0F172A, .hover = 0x334155, .down = 0x475569,
    .accent = 0x3B82F6, .accent_hover = 0x60A5FA, .accent_down = 0x2563EB, .on_accent = 0xFFFFFF,
    .pill = 0x334155, .error = 0xF87171, .ok = 0x22C55E,
    .badge_bg = 0x1E3A5F, .badge_fg = 0x60A5FA, .badge_border = 0x2563EB,
    .sb = 0x475569,
};

static Tone kHigh;

static struct {
    HWND hub, card, layer, edit, owner;
    WNDPROC edit_proc;
    RECT at; /* the selection on the screen */
    float s;
    const Tone *c;
    HBRUSH well_brush;
    HFONT body, label, strong, small;
    int line_h;
    Img canvas;
    RECT hit[K_COUNT];
    RECT seg_track, well_rc, status_rc;
    RECT sb_track, sb_thumb;
    int w, hover, down, spin, alpha, jobs, sb_drag_off, sb_wheel;
    bool original, paused, busy, ok, error, sb_on, sb_drag, high_contrast;
    TrPicture *picture;
    Img image; /* the translated picture: none while translating, or when it could not be laid out */
    Str text;
    CardJob *job;
    int service_id;
    WCHAR source[32], target[32], service[96], status[256];
} C;

static int cp(float v) { return (int)lroundf(v * C.s); }
static COLORREF cref(uint32_t c) { return RGB(c >> 16 & 255, c >> 8 & 255, c & 255); }
static uint32_t sys_rgb(int idx)
{
    COLORREF sc = GetSysColor(idx);
    return ((uint32_t)GetRValue(sc) << 16) | ((uint32_t)GetGValue(sc) << 8) | GetBValue(sc);
}
static bool card_shown(void) { return C.card && IsWindowVisible(C.card); }

static uint32_t mix_rgb(uint32_t bg, uint32_t fg, float t)
{
    if (t <= 0.f) return bg;
    if (t >= 1.f) return fg;
    int a = (int)(t * 255.f + 0.5f), ia = 255 - a;
    uint32_t r = (((bg >> 16 & 255) * ia + (fg >> 16 & 255) * a + 127) / 255);
    uint32_t g = (((bg >> 8 & 255) * ia + (fg >> 8 & 255) * a + 127) / 255);
    uint32_t b = (((bg & 255) * ia + (fg & 255) * a + 127) / 255);
    return (r << 16) | (g << 8) | b;
}

static void round_box(const Surf *s, RECT r, float radius, float border_w, uint32_t fill, uint32_t border)
{
    if (!s->px || r.right <= r.left || r.bottom <= r.top)
        return;
    GdiFlush();
    float cx = (r.left + r.right) * 0.5f, cy = (r.top + r.bottom) * 0.5f;
    float hw = (r.right - r.left) * 0.5f, hh = (r.bottom - r.top) * 0.5f;
    float rad = fminf(radius, fminf(hw, hh));
    int x0 = MAXI(s->clip.left, r.left - 1), y0 = MAXI(s->clip.top, r.top - 1);
    int x1 = MINI(s->clip.right, r.right + 1), y1 = MINI(s->clip.bottom, r.bottom + 1);
    for (int y = y0; y < y1; y++) {
        float qy = fabsf(y + 0.5f - cy) - (hh - rad);
        uint32_t *row = surf_at(s, 0, y);
        for (int x = x0; x < x1; x++) {
            float qx = fabsf(x + 0.5f - cx) - (hw - rad), d;
            if (qx <= 0.f && qy <= 0.f) {
                d = fmaxf(qx, qy) - rad;
            } else {
                float ax = fmaxf(qx, 0.f), ay = fmaxf(qy, 0.f);
                d = sqrtf(ax * ax + ay * ay) - rad;
            }
            float cov_out = CLAMPI(0.5f - d, 0.f, 1.f);
            if (cov_out <= 0.002f)
                continue;
            float cov_in = border_w > 0.f ? CLAMPI(0.5f - d - border_w, 0.f, 1.f) : cov_out;
            uint32_t bg = row[x] & 0xFFFFFFu;
            uint32_t target = border_w > 0.f ? mix_rgb(border, fill, cov_in / cov_out) : fill;
            row[x] = 0xFF000000u | mix_rgb(bg, target, cov_out);
        }
    }
}

static void round_fill(const Surf *s, RECT r, float radius, uint32_t c)
{
    round_box(s, r, radius, 0.f, c, c);
}

static void chevron(const Surf *s, float x, float y, float size, uint32_t c)
{
    float w = fmaxf(1.2f, size * .16f);
    d_line(s, x - size / 2, y - size / 4, x, y + size / 4, w, c, 255);
    d_line(s, x, y + size / 4, x + size / 2, y - size / 4, w, c, 255);
}

static int text_width(HFONT font, const WCHAR *text)
{
    HDC dc = GetDC(C.card);
    HGDIOBJ old = SelectObject(dc, font);
    SIZE sz = {0, 0};
    GetTextExtentPoint32W(dc, text, lstrlenW(text), &sz);
    SelectObject(dc, old);
    ReleaseDC(C.card, dc);
    return sz.cx;
}

static void text_at(HFONT font, uint32_t color, const WCHAR *text, RECT r, UINT flags)
{
    HGDIOBJ old = SelectObject(C.canvas.dc, font);
    SetBkMode(C.canvas.dc, TRANSPARENT);
    SetTextColor(C.canvas.dc, cref(color));
    DrawTextW(C.canvas.dc, text, -1, &r, flags | DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER);
    SelectObject(C.canvas.dc, old);
}

static int code_index(const WCHAR *code)
{
    for (int i = 0; i < TR_CODES; i++)
        if (arg_eq(tr_codes[i], code))
            return i;
    return 0;
}

static void fonts_make(void)
{
    HFONT *f[] = {&C.body, &C.label, &C.strong, &C.small};
    const float size[] = {15.f, 13.f, 13.f, 12.f};
    for (int i = 0; i < 4; i++) {
        if (*f[i])
            DeleteObject(*f[i]);
        *f[i] = CreateFontW(-cp(size[i]), 0, 0, 0, i == 2 ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, T(FONT));
    }
    C.line_h = MAXI(1, cp(18));
    HDC dc = GetDC(C.card);
    if (dc) {
        HGDIOBJ old = SelectObject(dc, C.body);
        TEXTMETRICW tm = {0};
        if (GetTextMetricsW(dc, &tm) && tm.tmHeight > 0)
            C.line_h = MAXI(1, (int)(tm.tmHeight + tm.tmExternalLeading));
        SelectObject(dc, old);
        ReleaseDC(C.card, dc);
    }
}

/* The service and the languages, as the translation window last left them. */
static void prefs_load(void)
{
    tr_preferences(&C.service_id, C.source, C.target, false);
    TrService *s = mem_alloc(sizeof *s);
    C.service[0] = 0;
    if (s && tr_load(C.service_id, s))
        lstrcpynW(C.service, s->name, COUNTOF(C.service));
    mem_free(s);
}

static void status_set(const WCHAR *text, bool ok, bool error)
{
    lstrcpynW(C.status, text ? text : L"", COUNTOF(C.status));
    C.ok = ok;
    C.error = error;
    if (C.card)
        InvalidateRect(C.card, NULL, FALSE);
}

static bool image_ready(void) { return C.picture && C.image.px && !C.busy; }
static const Img *shown_image(void) { return C.original ? &C.picture->original : &C.image; }

static bool key_enabled(int k)
{
    switch (k) {
    case K_ORIGINAL:
    case K_RESULT:
    case K_COPY_IMAGE:
    case K_PIN:
    case K_SAVE: return image_ready();
    case K_COPY_TEXT: return C.text.n > 0 && !C.busy;
    case K_SWAP: return code_index(C.source) > 0;
    case K_SCROLL: return C.sb_on;
    default: return k != K_NONE;
    }
}

static void scroll_sync(void)
{
    if (!C.edit || !C.card) {
        C.sb_on = C.sb_drag = false;
        C.sb_track = C.sb_thumb = C.hit[K_SCROLL] = (RECT){0};
        return;
    }
    int total = (int)SendMessageW(C.edit, EM_GETLINECOUNT, 0, 0);
    int first = (int)SendMessageW(C.edit, EM_GETFIRSTVISIBLELINE, 0, 0);
    RECT cr = {0}, wr = {0};
    GetClientRect(C.edit, &cr);
    GetWindowRect(C.edit, &wr);
    MapWindowPoints(NULL, C.card, (POINT *)&wr, 2);
    int lh = MAXI(1, C.line_h);
    int vis = MAXI(1, (cr.bottom - cr.top) / lh);
    if (total <= vis || wr.bottom <= wr.top) {
        C.sb_on = C.sb_drag = false;
        C.sb_track = C.sb_thumb = C.hit[K_SCROLL] = (RECT){0};
        return;
    }
    C.sb_on = true;
    int left = C.well_rc.right - cp(10), right = C.well_rc.right - cp(3);
    C.sb_track = (RECT){left, wr.top, right, wr.bottom};
    int track_h = C.sb_track.bottom - C.sb_track.top;
    int th = CLAMPI((track_h * vis) / total, cp(24), track_h);
    int max_first = MAXI(1, total - vis);
    int clamped = CLAMPI(first, 0, max_first);
    int ty = C.sb_track.top + ((track_h - th) * clamped) / max_first;
    C.sb_thumb = (RECT){left, ty, right, ty + th};
    C.hit[K_SCROLL] = C.sb_track;
}

static void scroll_by_wheel(WPARAM wp)
{
    if (!C.sb_on || !C.edit)
        return;
    RECT cr = {0};
    GetClientRect(C.edit, &cr);
    int vis = MAXI(1, (cr.bottom - cr.top) / MAXI(1, C.line_h));
    UINT ulines = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &ulines, 0);
    int step = ulines == WHEEL_PAGESCROLL ? vis : MAXI(1, (int)ulines);
    C.sb_wheel += -GET_WHEEL_DELTA_WPARAM(wp) * step;
    int lines = C.sb_wheel / WHEEL_DELTA;
    if (lines) {
        C.sb_wheel %= WHEEL_DELTA;
        SendMessageW(C.edit, EM_LINESCROLL, 0, lines);
        scroll_sync();
        if (C.card)
            InvalidateRect(C.card, &C.sb_track, FALSE);
    }
}

static void set_edit_text(const WCHAR *txt)
{
    if (!C.edit)
        return;
    C.sb_wheel = 0;
    SetWindowTextW(C.edit, txt ? txt : L"");
    SendMessageW(C.edit, EM_SETSEL, 0, 0);
    SendMessageW(C.edit, EM_SCROLLCARET, 0, 0);
}

/* Where everything is, for a card w pixels wide and h high. */
static void card_layout(int w, int h)
{
    RECT *k = C.hit;
    int pad = cp(PAD), chip = cp(28), mid = cp(HEAD_H) / 2;
    int close = cp(26);
    k[K_CLOSE] = (RECT){w - cp(12) - close, mid - close / 2, w - cp(12), mid + close / 2};
    int svc_sh = cp(24);
    int svc_w = MINI(text_width(C.small, C.service) + cp(24), (w - 2 * pad) * 40 / 100);
    svc_w = MAXI(cp(54), svc_w);
    k[K_SERVICE] = (RECT){k[K_CLOSE].left - cp(6) - svc_w, mid - svc_sh / 2, k[K_CLOSE].left - cp(6), mid + svc_sh / 2};

    int swap_w = cp(26), gap = cp(4);
    int lang_room = MAXI(cp(48), k[K_SERVICE].left - cp(8) - pad - swap_w - 2 * gap);
    int src_want = text_width(C.strong, tr_code_name(code_index(C.source))) + cp(28);
    int dst_want = text_width(C.strong, tr_code_name(code_index(C.target))) + cp(28);
    int src_w = src_want, dst_w = dst_want;
    if (src_w + dst_w > lang_room) {
        int half = lang_room / 2;
        if (src_w <= half)
            dst_w = lang_room - src_w;
        else if (dst_w <= half)
            src_w = lang_room - dst_w;
        else
            src_w = half, dst_w = lang_room - half;
    }
    k[K_SOURCE] = (RECT){pad, mid - chip / 2, pad + src_w, mid + chip / 2};
    k[K_SWAP] = (RECT){k[K_SOURCE].right + gap, mid - chip / 2, k[K_SOURCE].right + gap + swap_w, mid + chip / 2};
    k[K_TARGET] = (RECT){k[K_SWAP].right + gap, mid - chip / 2, k[K_SWAP].right + gap + dst_w, mid + chip / 2};

    /* Segmented mode row below header */
    int seg_mid = cp(HEAD_H) + cp(SEG_H) / 2, sh = cp(30), tp = cp(3);
    int seg = MAXI(text_width(C.label, T(TR_PIC_ORIGINAL)), text_width(C.label, T(TR_PIC_RESULT))) + cp(24);
    int max_seg = MAXI(cp(44), (w - 2 * pad - text_width(C.label, T(TR_RESULT)) - cp(12) - 2 * tp) / 2);
    seg = MINI(seg, max_seg);
    int track_w = 2 * seg + 2 * tp;
    C.seg_track = (RECT){w - pad - track_w, seg_mid - sh / 2, w - pad, seg_mid + sh / 2};
    k[K_ORIGINAL] = (RECT){C.seg_track.left + tp, C.seg_track.top + tp, C.seg_track.left + tp + seg, C.seg_track.bottom - tp};
    k[K_RESULT] = (RECT){k[K_ORIGINAL].right, C.seg_track.top + tp, C.seg_track.right - tp, C.seg_track.bottom - tp};

    /* Body well & status row */
    C.well_rc = (RECT){pad, cp(HEAD_H) + cp(SEG_H) + cp(2), w - pad, h - cp(FOOT_H) - cp(STATUS_H)};
    C.status_rc = (RECT){pad, h - cp(FOOT_H) - cp(STATUS_H), w - pad, h - cp(FOOT_H)};

    /* Footer row: primary Copy Image pill on left (flex), secondary Pin / Save / Copy Text pills on right */
    int fy = h - cp(FOOT_H) / 2, bh = cp(32), fg = cp(8);
    int w_copy_txt = text_width(C.label, T(TR_COPY_RESULT)) + cp(22);
    int w_save = text_width(C.label, T(SC_SAVE)) + cp(22);
    int w_pin = text_width(C.label, T(M_PIN)) + cp(22);
    int sec_total = w_copy_txt + w_save + w_pin + 3 * fg;
    int max_sec = (w - 2 * pad) * 66 / 100;
    if (sec_total > max_sec && sec_total > 0) {
        w_copy_txt = MAXI(cp(54), w_copy_txt * max_sec / sec_total);
        w_save = MAXI(cp(44), w_save * max_sec / sec_total);
        w_pin = MAXI(cp(44), w_pin * max_sec / sec_total);
    }
    int x = w - pad;
    k[K_COPY_TEXT] = (RECT){x - w_copy_txt, fy - bh / 2, x, fy + bh / 2};
    x = k[K_COPY_TEXT].left - fg;
    k[K_SAVE] = (RECT){x - w_save, fy - bh / 2, x, fy + bh / 2};
    x = k[K_SAVE].left - fg;
    k[K_PIN] = (RECT){x - w_pin, fy - bh / 2, x, fy + bh / 2};
    x = k[K_PIN].left - fg;
    k[K_COPY_IMAGE] = (RECT){pad, fy - bh / 2, MAXI(pad + cp(64), x), fy + bh / 2};
    k[K_SCROLL] = (RECT){0};
}

/* As wide as the footer and header need; as high as the text, between a few lines and BODY_MAX. beside:
 * placed by the selection again, else kept where it is (it may have been moved). */
static void card_fit(bool beside)
{
    if (!C.card)
        return;
    int pad = cp(PAD);
    int seg = 2 * (MAXI(text_width(C.label, T(TR_PIC_ORIGINAL)), text_width(C.label, T(TR_PIC_RESULT))) + cp(24)) + cp(6);
    int need_seg = 2 * pad + text_width(C.label, T(TR_RESULT)) + cp(16) + seg;
    int need_foot = 2 * pad + (text_width(C.strong, T(SH_COPY)) + cp(26)) + cp(8)
                  + (text_width(C.label, T(M_PIN)) + cp(22)) + cp(8)
                  + (text_width(C.label, T(SC_SAVE)) + cp(22)) + cp(8)
                  + (text_width(C.label, T(TR_COPY_RESULT)) + cp(22));
    int need = MAXI(need_seg, need_foot);
    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromRect(&C.at, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT *mon = &mi.rcWork;
    int gap = cp(10), room = mon->right - mon->left - 2 * gap;
    int w = MINI(MAXI(cp(CARD_W), MINI(need, cp(CARD_MAX_W))), room);
    int body = cp(BODY_MIN);
    if (C.text.n) {
        HDC dc = GetDC(C.card);
        HGDIOBJ old = SelectObject(dc, C.body);
        RECT r = {0, 0, MAXI(1, w - 2 * pad - cp(24)), 0};
        DrawTextW(dc, C.text.p, C.text.n, &r, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
        SelectObject(dc, old);
        ReleaseDC(C.card, dc);
        body = CLAMPI(r.bottom + cp(22), cp(BODY_MIN), cp(BODY_MAX));
    }
    int h = MINI(cp(HEAD_H) + cp(SEG_H) + body + cp(STATUS_H) + cp(FOOT_H), mon->bottom - mon->top - 2 * gap);
    RECT now;
    GetWindowRect(C.card, &now);
    int x = now.left, y = now.top;
    if (beside) { /* to the right of the selection, else to its left, else below or above it, else inside it */
        const RECT *a = &C.at;
        if (mon->right - gap - (a->right + gap) >= w)
            x = a->right + gap, y = a->top;
        else if (a->left - gap - (mon->left + gap) >= w)
            x = a->left - gap - w, y = a->top;
        else if (mon->bottom - gap - (a->bottom + gap) >= h)
            x = a->right - w, y = a->bottom + gap;
        else if (a->top - gap - (mon->top + gap) >= h)
            x = a->right - w, y = a->top - gap - h;
        else
            x = MINI(a->right, mon->right) - gap - w, y = MINI(a->bottom, mon->bottom) - gap - h;
    }
    x = CLAMPI(x, mon->left + gap, MAXI(mon->left + gap, mon->right - gap - w));
    y = CLAMPI(y, mon->top + gap, MAXI(mon->top + gap, mon->bottom - gap - h));
    C.w = w;
    card_layout(w, h);
    SetWindowPos(C.card, HWND_TOP, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    int ex = C.well_rc.left + cp(12), er = C.well_rc.right - cp(12);
    int ey0 = C.well_rc.top + cp(10), eb0 = C.well_rc.bottom - cp(10);
    int avail = MAXI(1, eb0 - ey0);
    int lh = MAXI(1, C.line_h);
    int edit_h = avail >= lh ? (avail / lh) * lh : avail;
    int edit_y = ey0 + (avail - edit_h) / 2;
    int full_w = MAXI(1, er - ex);
    SetWindowPos(C.edit, NULL, ex, edit_y, full_w, edit_h, SWP_NOZORDER | SWP_NOACTIVATE);
    scroll_sync();
    if (C.sb_on) {
        SetWindowPos(C.edit, NULL, ex, edit_y, MAXI(1, full_w - cp(12)), edit_h, SWP_NOZORDER | SWP_NOACTIVATE);
        scroll_sync();
    }
    InvalidateRect(C.card, NULL, FALSE);
}

static void layer_show(void)
{
    if (!C.layer)
        return;
    if (C.paused || !image_ready()) {
        KillTimer(C.layer, TIMER_FADE);
        ShowWindow(C.layer, SW_HIDE);
        return;
    }
    const Img *im = shown_image();
    if (!IsWindowVisible(C.layer)) { /* fades in, as a picture that settles there */
        C.alpha = 0;
        SetLayeredWindowAttributes(C.layer, 0, 0, LWA_ALPHA);
        SetTimer(C.layer, TIMER_FADE, 15, NULL);
    }
    SetWindowPos(C.layer, C.card, C.at.left, C.at.top, im->w, im->h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(C.layer, NULL, FALSE);
}

/* ---- translating ---- */

static void job_free(CardJob *j)
{
    tr_picture_release(j->picture);
    img_destroy(&j->image);
    str_free(&j->result.text);
    if (j->cancel)
        CloseHandle(j->cancel);
    mem_free(j);
}

static DWORD WINAPI card_worker(void *arg)
{
    CardJob *j = arg;
    tr_picture_run(j->picture, &j->service, j->source, j->target, j->cancel, &j->result, &j->image);
    PostMessageW(C.hub, WM_CARD_DONE, 0, (LPARAM)j);
    return 0;
}

static void card_cancel(void)
{
    if (C.job)
        SetEvent(C.job->cancel);
    C.job = NULL;
}

static void spin(bool on)
{
    C.busy = on;
    if (!C.card)
        return;
    if (on)
        SetTimer(C.card, TIMER_SPIN, 80, NULL);
    else
        KillTimer(C.card, TIMER_SPIN);
}

static void card_translate(void)
{
    card_cancel();
    img_destroy(&C.image);
    str_free(&C.text);
    set_edit_text(L"");
    layer_show();
    CardJob *j = mem_alloc(sizeof *j);
    if (!j)
        return;
    if (!tr_load(C.service_id, &j->service)) {
        mem_free(j);
        spin(false);
        status_set(T(TR_CONFIG_ERROR), false, true);
        return;
    }
    lstrcpynW(j->source, C.source, COUNTOF(j->source));
    lstrcpynW(j->target, C.target, COUNTOF(j->target));
    j->cancel = CreateEventW(NULL, TRUE, FALSE, NULL);
    j->picture = C.picture;
    InterlockedIncrement(&C.picture->refs);
    HANDLE th = j->cancel ? CreateThread(NULL, 0, card_worker, j, 0, NULL) : NULL;
    if (!th) {
        job_free(j);
        spin(false);
        status_set(tr_error(TR_NETWORK), false, true);
        return;
    }
    CloseHandle(th);
    C.job = j;
    C.jobs++;
    spin(true);
    status_set(T(TR_WORKING), false, false);
    card_fit(false);
}

static void card_done(CardJob *j)
{
    C.jobs--;
    if (j != C.job || !card_shown()) { /* cancelled, or the card has gone meanwhile */
        job_free(j);
        return;
    }
    C.job = NULL;
    spin(false);
    int code = j->result.code;
    Str line = {0};
    if (code == TR_OK || code == TR_LAYOUT) {
        C.text = j->result.text;
        memset(&j->result.text, 0, sizeof j->result.text);
        set_edit_text(C.text.p ? C.text.p : L"");
        C.image = j->image; /* none for TR_LAYOUT: a picture with text cut off is never shown or given */
        memset(&j->image, 0, sizeof j->image);
        if (code == TR_LAYOUT) {
            str_add(&line, T(TR_PIC_LAYOUT));
        } else {
            str_add(&line, T(TR_SUCCESS));
            str_add(&line, L" · ");
            str_add_ms(&line, j->result.ms);
            str_add(&line, L" ms");
        }
        C.original = false;
        status_set(line.p, code == TR_OK && C.image.px != NULL, false);
        layer_show();
    } else {
        str_add(&line, tr_error(code));
        if (j->result.status)
            str_addf(&line, L" (HTTP %u)", j->result.status);
        else if (j->result.error)
            str_addf(&line, L" (%u)", j->result.error);
        status_set(line.p, false, code != TR_CANCEL);
    }
    str_free(&line);
    job_free(j);
    card_fit(false);
}

static LRESULT CALLBACK card_hub_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_CARD_DONE) {
        card_done((CardJob *)lp);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

/* ---- painting ---- */

static void paint_lang_pill(const Surf *s, int k, const WCHAR *text)
{
    RECT r = C.hit[k];
    bool en = key_enabled(k);
    uint32_t bg = (C.hover == k && en) ? (C.down == k ? C.c->down : C.c->hover) : C.c->fill;
    if (C.c == &kDark || C.high_contrast)
        round_box(s, r, (float)cp(8), 1.f, bg, C.c->hair);
    else
        round_fill(s, r, (float)cp(8), bg);
    text_at(C.strong, en ? C.c->ink : C.c->muted, text,
            (RECT){r.left + cp(10), r.top, r.right - cp(20), r.bottom}, DT_LEFT | DT_END_ELLIPSIS);
    chevron(s, (float)r.right - cp(11), (r.top + r.bottom) / 2.f, (float)cp(7), C.c->muted);
}

static void paint_service_pill(const Surf *s)
{
    RECT r = C.hit[K_SERVICE];
    bool hot = C.hover == K_SERVICE;
    uint32_t bg = hot ? (C.down == K_SERVICE ? C.c->hover : mix_rgb(C.c->badge_bg, C.c->badge_fg, 0.12f)) : C.c->badge_bg;
    round_box(s, r, (float)cp(6), C.c == &kDark || C.high_contrast ? 1.f : 0.f, bg, C.c->badge_border);
    text_at(C.small, C.c->badge_fg, C.service, (RECT){r.left + cp(8), r.top, r.right - cp(16), r.bottom},
            DT_LEFT | DT_END_ELLIPSIS);
    chevron(s, (float)r.right - cp(9), (r.top + r.bottom) / 2.f, (float)cp(6), C.c->badge_fg);
}

static void paint_swap(const Surf *s)
{
    RECT r = C.hit[K_SWAP];
    bool en = key_enabled(K_SWAP);
    if (C.hover == K_SWAP && en)
        round_fill(s, r, (float)cp(8), C.down == K_SWAP ? C.c->hover : C.c->fill);
    float mx = (r.left + r.right) / 2.f, my = (r.top + r.bottom) / 2.f, a = (float)cp(5.5f), w = fmaxf(1.2f, C.s * 1.4f);
    uint32_t c = en ? C.c->ink : C.c->muted;
    d_line(s, mx - a, my - a * .45f, mx + a, my - a * .45f, w, c, 255);
    d_line(s, mx + a, my - a * .45f, mx + a * .4f, my - a, w, c, 255);
    d_line(s, mx + a, my + a * .45f, mx - a, my + a * .45f, w, c, 255);
    d_line(s, mx - a, my + a * .45f, mx - a * .4f, my + a, w, c, 255);
}

static void paint_sec_button(const Surf *s, int k, const WCHAR *text)
{
    RECT r = C.hit[k];
    bool en = key_enabled(k);
    uint32_t bg = !en ? C.c->fill : C.hover == k ? (C.down == k ? C.c->down : C.c->hover) : C.c->fill;
    if (C.c == &kDark || C.high_contrast)
        round_box(s, r, (float)cp(8), 1.f, bg, C.c->hair);
    else
        round_fill(s, r, (float)cp(8), bg);
    text_at(C.label, en ? C.c->ink : C.c->muted, text, (RECT){r.left + cp(6), r.top, r.right - cp(6), r.bottom},
            DT_CENTER | DT_END_ELLIPSIS);
}

/* The activity indicator: eight spokes, the brightest going round. */
static void paint_spinner(const Surf *s, float cx, float cy, float r)
{
    static const float kx[8] = {1.f, .70710678f, 0.f, -.70710678f, -1.f, -.70710678f, 0.f, .70710678f};
    for (int i = 0; i < 8; i++) {
        float x = kx[i], y = kx[(i + 6) % 8]; /* cos and sin of i * 45 degrees */
        int fade = (C.spin - i + 8) % 8;
        d_line(s, cx + x * r * .45f, cy + y * r * .45f, cx + x * r, cy + y * r,
               r * .24f > 1.5f ? r * .24f : 1.5f, C.c->muted, 255 - fade * 28);
    }
}

static void card_paint(HWND h)
{
    PAINTSTRUCT ps;
    HDC win = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    if (C.canvas.w != rc.right || C.canvas.h != rc.bottom) {
        img_destroy(&C.canvas);
        img_create(&C.canvas, rc.right, rc.bottom);
    }
    if (C.canvas.px) {
        const Tone *c = C.c;
        Surf s = surf_img(&C.canvas, 0, 0);
        int pad = cp(PAD), w = rc.right, h = rc.bottom;
        d_fill(&s, rc, c->bg);

        /* Header: language pills, service badge pill, close button */
        paint_lang_pill(&s, K_SOURCE, tr_code_name(code_index(C.source)));
        paint_swap(&s);
        paint_lang_pill(&s, K_TARGET, tr_code_name(code_index(C.target)));
        paint_service_pill(&s);
        RECT cl = C.hit[K_CLOSE];
        if (C.hover == K_CLOSE)
            round_fill(&s, cl, (float)(cl.right - cl.left) * 0.5f, C.down == K_CLOSE ? c->down : c->fill);
        float cs = (float)cp(11);
        d_icon(&s, IC_CLOSE, (cl.left + cl.right - cs) / 2.f, (cl.top + cl.bottom - cs) / 2.f, cs, c->muted);
        d_fill(&s, (RECT){0, cp(HEAD_H) - 1, w, cp(HEAD_H)}, c->hair);

        /* Mode row: Translation label + Original | Translated segmented control */
        text_at(C.label, c->muted, T(TR_RESULT),
                (RECT){pad, C.seg_track.top, C.seg_track.left - cp(8), C.seg_track.bottom}, DT_LEFT | DT_END_ELLIPSIS);
        RECT so = C.hit[K_ORIGINAL], sr = C.hit[K_RESULT];
        bool images = image_ready();
        round_fill(&s, C.seg_track, (float)cp(9), c->fill);
        if (images) {
            RECT pick = C.original ? so : sr;
            round_box(&s, pick, (float)cp(7), C.high_contrast ? 1.f : 0.f, c->pill, c->hair);
        }
        text_at(C.strong, images && C.original ? c->ink : c->muted, T(TR_PIC_ORIGINAL), so, DT_CENTER);
        text_at(C.strong, images && !C.original ? c->ink : c->muted, T(TR_PIC_RESULT), sr, DT_CENTER);

        /* Rounded body well */
        round_box(&s, C.well_rc, (float)cp(10), 1.f, c->well, c->well_border);

        /* Status row: spinner, green verified status, error, or button hover hint */
        RECT st = C.status_rc;
        const WCHAR *hint = !key_enabled(C.hover) ? NULL : C.hover == K_COPY_IMAGE ? T(TR_PIC_COPY)
                          : C.hover == K_PIN ? T(TR_PIC_PIN) : C.hover == K_SAVE ? T(TR_PIC_SAVE)
                          : C.hover == K_COPY_TEXT ? T(TR_COPY_RESULT) : NULL;
        if (hint) {
            text_at(C.small, c->muted, hint, st, DT_LEFT | DT_END_ELLIPSIS);
        } else if (C.busy) {
            paint_spinner(&s, st.left + cp(7), (st.top + st.bottom) / 2.f, (float)cp(6));
            st.left += cp(19);
            text_at(C.small, c->muted, C.status, st, DT_LEFT | DT_END_ELLIPSIS);
        } else if (C.ok && !C.error) {
            float isz = (float)cp(13);
            d_icon(&s, IC_OK, (float)st.left, (st.top + st.bottom - isz) * 0.5f, isz, c->ok);
            st.left += cp(18);
            text_at(C.small, c->ok, C.status, st, DT_LEFT | DT_END_ELLIPSIS);
        } else {
            text_at(C.small, C.error ? c->error : c->muted, C.status, st, DT_LEFT | DT_END_ELLIPSIS);
        }

        /* Footer: primary Copy Image pill + secondary Pin / Save / Copy Text pills */
        d_fill(&s, (RECT){0, h - cp(FOOT_H), w, h - cp(FOOT_H) + 1}, c->hair);
        bool img_ok = key_enabled(K_COPY_IMAGE);
        uint32_t pfill = !img_ok ? c->fill : C.hover != K_COPY_IMAGE ? c->accent
                       : C.down == K_COPY_IMAGE ? c->accent_down : c->accent_hover;
        round_fill(&s, C.hit[K_COPY_IMAGE], (float)cp(8), pfill);
        text_at(C.strong, img_ok ? c->on_accent : c->muted, T(SH_COPY),
                (RECT){C.hit[K_COPY_IMAGE].left + cp(8), C.hit[K_COPY_IMAGE].top,
                       C.hit[K_COPY_IMAGE].right - cp(8), C.hit[K_COPY_IMAGE].bottom},
                DT_CENTER | DT_END_ELLIPSIS);
        paint_sec_button(&s, K_PIN, T(M_PIN));
        paint_sec_button(&s, K_SAVE, T(SC_SAVE));
        paint_sec_button(&s, K_COPY_TEXT, T(TR_COPY_RESULT));

        if (C.sb_on && !IsRectEmpty(&C.sb_thumb)) {
            bool hot = C.hover == K_SCROLL || C.sb_drag;
            int tw = MAXI(2, hot ? cp(6) : cp(4));
            int cx = (C.sb_track.left + C.sb_track.right) / 2;
            RECT pill = {cx - tw / 2, C.sb_thumb.top, cx + (tw + 1) / 2, C.sb_thumb.bottom};
            uint32_t col = C.high_contrast ? sys_rgb(hot ? COLOR_HIGHLIGHT : COLOR_BTNTEXT) : (hot ? c->muted : c->sb);
            round_fill(&s, pill, tw * 0.5f, col);
        }
        BitBlt(win, 0, 0, w, h, C.canvas.dc, 0, 0, SRCCOPY);
    }
    EndPaint(h, &ps);
}

/* ---- what the card does ---- */

static void card_close(bool by_user)
{
    card_cancel();
    spin(false);
    C.sb_drag = C.sb_on = false;
    C.sb_wheel = 0;
    if (C.card && GetCapture() == C.card)
        ReleaseCapture();
    bool focused = C.card && GetForegroundWindow() == C.card;
    if (C.layer)
        ShowWindow(C.layer, SW_HIDE);
    if (C.card)
        ShowWindow(C.card, SW_HIDE);
    tr_picture_release(C.picture);
    C.picture = NULL;
    img_destroy(&C.image);
    str_free(&C.text);
    if (by_user && focused && IsWindow(C.owner))
        SetForegroundWindow(C.owner); /* the keyboard back to the capture */
}

/* A result taken: the capture is done, and a short notice says so where it was. */
static void card_finish(const WCHAR *line, const WCHAR *more)
{
    RECT at = C.at;
    Str keep = {0};
    if (more)
        str_add(&keep, more); /* the card's text goes with it */
    card_close(false);
    ocr_end_capture();
    if (line)
        ocr_notice(line, keep.p, at);
    str_free(&keep);
}

static void retranslate(void)
{
    int id = C.service_id;
    if (!tr_preferences(&id, C.source, C.target, true))
        status_set(T(SETTINGS_SAVE_FAILED), false, true);
    prefs_load();
    if (C.picture)
        card_translate();
    card_fit(false);
}

static int card_menu(HMENU m, int k)
{
    POINT p = {C.hit[k].left, C.hit[k].bottom + cp(4)};
    ClientToScreen(C.card, &p);
    SetForegroundWindow(C.card); /* a menu closes on a click elsewhere only for the foreground window */
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN | TPM_TOPALIGN, p.x, p.y, 0, C.card, NULL);
    PostMessageW(C.card, WM_NULL, 0, 0);
    if (IsWindow(C.owner))
        SetForegroundWindow(C.owner);
    return cmd;
}

static void card_click(int k)
{
    if (!key_enabled(k))
        return;
    switch (k) {
    case K_SOURCE:
    case K_TARGET: {
        HMENU m = CreatePopupMenu();
        WCHAR *code = k == K_SOURCE ? C.source : C.target;
        int now = code_index(code);
        for (int i = k == K_SOURCE ? 0 : 1; i < TR_CODES; i++)
            AppendMenuW(m, MF_STRING | (i == now ? MF_CHECKED : 0), (UINT_PTR)i + 1, tr_code_name(i));
        int cmd = card_menu(m, k);
        DestroyMenu(m);
        if (cmd > 0 && cmd - 1 != now) {
            lstrcpynW(code, tr_codes[cmd - 1], 32);
            retranslate();
        }
        break;
    }
    case K_SWAP: {
        WCHAR t[32];
        lstrcpyW(t, C.source);
        lstrcpyW(C.source, C.target);
        lstrcpyW(C.target, t);
        retranslate();
        break;
    }
    case K_SERVICE: {
        HMENU m = CreatePopupMenu();
        TrService *s = mem_alloc(sizeof *s);
        if (s)
            for (int id = 0; id <= TR_LAST_ID; id++)
                if (tr_load(id, s))
                    AppendMenuW(m, MF_STRING | (id == C.service_id ? MF_CHECKED : 0), (UINT_PTR)id + 2, s->name);
        mem_free(s);
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        AppendMenuW(m, MF_STRING, 1, T(TR_SERVICES_LABEL));
        int cmd = card_menu(m, k);
        DestroyMenu(m);
        if (cmd == 1) {
            translate_manage(C.card); /* the services' editor, above the card */
            if (card_shown())
                retranslate();
        } else if (cmd >= 2 && cmd - 2 != C.service_id) {
            C.service_id = cmd - 2;
            retranslate();
        }
        break;
    }
    case K_CLOSE: card_close(true); break;
    case K_ORIGINAL:
    case K_RESULT:
        C.original = k == K_ORIGINAL;
        layer_show();
        InvalidateRect(C.card, NULL, FALSE);
        break;
    case K_COPY_TEXT:
        if (clip_put_text(C.card, C.text.p))
            card_finish(T(PIN_COPIED), C.text.p);
        else
            status_set(T(COPY_FAILED), false, true);
        break;
    case K_COPY_IMAGE: {
        const Img *im = shown_image();
        if (clip_put_image(C.card, im->px, im->w, im->w, im->h))
            card_finish(T(PIN_COPIED), NULL);
        else
            status_set(T(COPY_FAILED), false, true);
        break;
    }
    case K_PIN: {
        POINT at = {C.at.left, C.at.top}; /* where the selection was: the picture stays in its place */
        if (pin_send(shown_image(), &at))
            card_finish(NULL, NULL);
        else
            status_set(T(PIN_FAILED), false, true);
        break;
    }
    case K_SAVE: {
        const Img *im = shown_image();
        Img copy = {0};
        if (!img_create(&copy, im->w, im->h)) {
            status_set(T(TR_PIC_SAVE_ERROR), false, true);
            break;
        }
        memcpy(copy.px, im->px, (size_t)im->w * im->h * 4);
        RECT at = C.at;
        card_finish(NULL, NULL); /* the capture is gone before the dialog comes */
        WCHAR path[MAX_PATH * 2] = {0};
        if (save_dialog(path, COUNTOF(path), at.left, at.top) && !image_save(path, copy.px, copy.w, copy.w, copy.h))
            ocr_notice(T(TR_PIC_SAVE_ERROR), path, at);
        img_destroy(&copy);
        break;
    }
    }
}

static int card_hit(POINT p)
{
    for (int k = K_NONE + 1; k < K_COUNT; k++)
        if (PtInRect(&C.hit[k], p))
            return k;
    return K_NONE;
}

static LRESULT CALLBACK edit_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_MOUSEWHEEL && C.sb_on) {
        scroll_by_wheel(wp);
        return 0;
    }
    WNDPROC base = C.edit_proc;
    bool track = base && C.sb_on &&
        (m == WM_VSCROLL || m == WM_KEYDOWN || m == WM_KEYUP || m == WM_LBUTTONUP ||
         (m == WM_MOUSEMOVE && (wp & MK_LBUTTON)) || m == EM_LINESCROLL || m == EM_SCROLL || m == EM_SETSEL ||
         m == EM_SCROLLCARET);
    int prev = track ? (int)CallWindowProcW(base, h, EM_GETFIRSTVISIBLELINE, 0, 0) : 0;
    LRESULT res = base ? CallWindowProcW(base, h, m, wp, lp) : DefWindowProcW(h, m, wp, lp);
    if (track && C.sb_on && C.edit_proc && (int)CallWindowProcW(base, h, EM_GETFIRSTVISIBLELINE, 0, 0) != prev) {
        scroll_sync();
        if (C.card)
            InvalidateRect(C.card, &C.sb_track, FALSE);
    } else if (m == WM_NCDESTROY) {
        C.edit_proc = NULL;
    }
    return res;
}

static LRESULT CALLBACK card_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_PAINT: card_paint(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
        SetTextColor((HDC)wp, cref(C.c->ink));
        SetBkColor((HDC)wp, cref(C.c->well));
        return (LRESULT)C.well_brush;
    case WM_MOUSEACTIVATE: { /* the keyboard stays with the capture, unless the text is to be selected */
        DWORD pos = GetMessagePos();
        POINT p = {GET_X_LPARAM(pos), GET_Y_LPARAM(pos)};
        return WindowFromPoint(p) == C.edit ? MA_ACTIVATE : MA_NOACTIVATE;
    }
    case WM_NCHITTEST: { /* the bar at the top, where it is empty, moves the card */
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(h, &p);
        return p.y < cp(HEAD_H) && card_hit(p) == K_NONE ? HTCAPTION : HTCLIENT;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && (HWND)wp == h) {
            bool hand = C.hover != K_NONE && C.hover != K_SCROLL && key_enabled(C.hover);
            SetCursor(LoadCursorW(NULL, hand ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_MOUSEWHEEL:
        if (C.sb_on) {
            scroll_by_wheel(wp);
            return 0;
        }
        break;
    case WM_MOUSEMOVE: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (C.sb_drag && C.sb_on && C.edit) {
            int total = (int)SendMessageW(C.edit, EM_GETLINECOUNT, 0, 0);
            int first = (int)SendMessageW(C.edit, EM_GETFIRSTVISIBLELINE, 0, 0);
            RECT cr = {0};
            GetClientRect(C.edit, &cr);
            int vis = MAXI(1, (cr.bottom - cr.top) / MAXI(1, C.line_h));
            int max_first = MAXI(1, total - vis);
            int track_h = C.sb_track.bottom - C.sb_track.top;
            int th = C.sb_thumb.bottom - C.sb_thumb.top;
            int span = MAXI(1, track_h - th);
            int top = CLAMPI(p.y - C.sb_drag_off, C.sb_track.top, C.sb_track.bottom - th);
            int target = ((top - C.sb_track.top) * max_first + span / 2) / span;
            if (target != first)
                SendMessageW(C.edit, EM_LINESCROLL, 0, target - first);
            scroll_sync();
            InvalidateRect(h, &C.sb_track, FALSE);
            return 0;
        }
        int at = card_hit(p);
        if (at != C.hover) {
            C.hover = at;
            InvalidateRect(h, NULL, FALSE);
            bool hand = at != K_NONE && at != K_SCROLL && key_enabled(at);
            SetCursor(LoadCursorW(NULL, hand ? IDC_HAND : IDC_ARROW));
        }
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (!C.sb_drag) {
            C.hover = C.down = K_NONE;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        C.down = card_hit(p);
        if (C.down == K_SCROLL && C.sb_on && C.edit) {
            if (PtInRect(&C.sb_thumb, p)) {
                C.sb_drag = true;
                C.sb_drag_off = p.y - C.sb_thumb.top;
                SetCapture(h);
                InvalidateRect(h, &C.sb_track, FALSE);
            } else {
                C.down = K_NONE;
                RECT cr = {0};
                GetClientRect(C.edit, &cr);
                int vis = MAXI(1, (cr.bottom - cr.top) / MAXI(1, C.line_h));
                SendMessageW(C.edit, EM_LINESCROLL, 0, p.y < C.sb_thumb.top ? -vis : vis);
                scroll_sync();
                InvalidateRect(h, &C.sb_track, FALSE);
            }
            return 0;
        }
        SetCapture(h);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int at = card_hit(p), was = C.down;
        bool was_sb = C.sb_drag || was == K_SCROLL;
        C.down = K_NONE;
        C.sb_drag = false;
        if (GetCapture() == h)
            ReleaseCapture();
        InvalidateRect(h, NULL, FALSE);
        if (!was_sb && at != K_NONE && at == was)
            card_click(at);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (C.sb_drag || C.down != K_NONE) {
            C.sb_drag = false;
            C.down = K_NONE;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_TIMER:
        if (wp == TIMER_SPIN) {
            C.spin = (C.spin + 1) % 8;
            InvalidateRect(h, &C.status_rc, FALSE);
        }
        return 0;
    case WM_DESTROY: /* the capture window took it along */
        card_cancel();
        C.busy = false;
        C.sb_on = C.sb_drag = false;
        C.sb_wheel = 0;
        C.sb_track = C.sb_thumb = (RECT){0};
        C.edit_proc = NULL;
        C.card = C.edit = NULL;
        img_destroy(&C.canvas);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static LRESULT CALLBACK layer_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_NCHITTEST: return HTTRANSPARENT; /* the capture beneath gets the mouse */
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (image_ready()) {
            const Img *im = shown_image();
            BitBlt(dc, 0, 0, im->w, im->h, im->dc, 0, 0, SRCCOPY);
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_TIMER:
        C.alpha = MINI(255, C.alpha + 40);
        SetLayeredWindowAttributes(h, 0, (BYTE)C.alpha, LWA_ALPHA);
        if (C.alpha == 255)
            KillTimer(h, TIMER_FADE);
        return 0;
    case WM_DESTROY: C.layer = NULL; return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static bool card_make(HWND owner, float s)
{
    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSW wc = {0};
    wc.hInstance = inst;
    if (!C.hub) {
        wc.lpfnWndProc = card_hub_proc;
        wc.lpszClassName = L"CapGo.trcard.hub";
        RegisterClassW(&wc);
        C.hub = CreateWindowExW(0, wc.lpszClassName, NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, inst, NULL);
        if (!C.hub)
            return false;
    }
    Config cfg;
    config_load(&cfg);
    HIGHCONTRASTW hc = {sizeof hc};
    C.high_contrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
    bool dark = !C.high_contrast && theme_is_dark(cfg.theme);
    if (C.high_contrast) {
        kHigh = (Tone){
            .bg = sys_rgb(COLOR_WINDOW), .well = sys_rgb(COLOR_WINDOW), .well_border = sys_rgb(COLOR_WINDOWTEXT),
            .ink = sys_rgb(COLOR_WINDOWTEXT), .muted = sys_rgb(COLOR_GRAYTEXT), .hair = sys_rgb(COLOR_WINDOWTEXT),
            .fill = sys_rgb(COLOR_BTNFACE), .hover = sys_rgb(COLOR_HIGHLIGHT), .down = sys_rgb(COLOR_HIGHLIGHT),
            .accent = sys_rgb(COLOR_HIGHLIGHT), .accent_hover = sys_rgb(COLOR_HIGHLIGHT),
            .accent_down = sys_rgb(COLOR_HIGHLIGHT), .on_accent = sys_rgb(COLOR_HIGHLIGHTTEXT),
            .pill = sys_rgb(COLOR_WINDOW), .error = sys_rgb(COLOR_HIGHLIGHT), .ok = sys_rgb(COLOR_HIGHLIGHT),
            .badge_bg = sys_rgb(COLOR_BTNFACE), .badge_fg = sys_rgb(COLOR_HIGHLIGHT),
            .badge_border = sys_rgb(COLOR_HIGHLIGHT), .sb = sys_rgb(COLOR_BTNTEXT),
        };
        C.c = &kHigh;
    } else {
        C.c = dark ? &kDark : &kLight;
    }
    if (C.well_brush)
        DeleteObject(C.well_brush);
    C.well_brush = CreateSolidBrush(cref(C.c->well));
    C.s = s;
    fonts_make();
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpfnWndProc = layer_proc;
    wc.lpszClassName = LAYER_CLASS;
    RegisterClassW(&wc);
    wc.lpfnWndProc = card_proc;
    wc.lpszClassName = TR_CARD_CLASS;
    wc.style = CS_DROPSHADOW;
    RegisterClassW(&wc);
    if (!C.layer)
        C.layer = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
                                  LAYER_CLASS, L"CapGo", WS_POPUP, 0, 0, 0, 0, owner, NULL, inst, NULL);
    C.card = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, TR_CARD_CLASS, L"CapGo", WS_POPUP | WS_CLIPCHILDREN,
                             0, 0, 0, 0, owner, NULL, inst, NULL);
    if (!C.card)
        return false;
    int round = 2; /* DWMWCP_ROUND, Windows 11; ignored before */
    DwmSetWindowAttribute(C.card, 33, &round, sizeof round);
    BOOL use_dark = dark;
    DwmSetWindowAttribute(C.card, 20, &use_dark, sizeof use_dark);
    COLORREF bcol = C.high_contrast ? 0xFFFFFFFF : cref(C.c->hair);
    DwmSetWindowAttribute(C.card, 34, &bcol, sizeof bcol);
    C.edit = CreateWindowExW(0, L"EDIT", NULL, WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL |
                             ES_NOHIDESEL, 0, 0, 0, 0, C.card, NULL, inst, NULL);
    C.edit_proc = C.edit ? (WNDPROC)SetWindowLongPtrW(C.edit, GWLP_WNDPROC, (LONG_PTR)edit_proc) : NULL;
    SendMessageW(C.edit, WM_SETFONT, (WPARAM)C.body, 0);
    SendMessageW(C.edit, EM_SETLIMITTEXT, 0, 0);
    SendMessageW(C.edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    return true;
}

/* ---- the OCR helper's side ---- */

void tr_card_place(HWND owner, RECT at)
{
    card_cancel();
    tr_picture_release(C.picture);
    C.picture = NULL;
    img_destroy(&C.image);
    str_free(&C.text);
    POINT mid = {(at.left + at.right) / 2, (at.top + at.bottom) / 2};
    float s = dpi_scale_at(mid);
    if (C.card && (C.owner != owner || s != C.s || !card_shown())) {
        DestroyWindow(C.card); /* another capture window or scaling, or a new start: the theme may have changed */
        if (C.layer)
            DestroyWindow(C.layer);
    }
    C.owner = owner;
    C.at = at;
    C.paused = C.original = false;
    C.hover = C.down = K_NONE;
    if (!C.card && !card_make(owner, s))
        return;
    prefs_load();
    set_edit_text(L"");
    layer_show();
    spin(true);
    status_set(T(OCR_WORKING), false, false);
    card_fit(true);
}

void tr_card_status(const WCHAR *line, const WCHAR *more)
{
    if (!card_shown())
        return;
    spin(false);
    status_set(line, false, more != NULL);
    set_edit_text(more ? more : L""); /* a reason, not a translation to copy */
    card_fit(false);
}

void tr_card_start(const Img *image, const OcrOut *layout)
{
    if (!card_shown())
        return;
    C.picture = tr_picture_create(image, layout);
    if (C.picture)
        card_translate();
    else
        tr_card_status(tr_error(TR_NETWORK), NULL);
}

void tr_card_picture(HWND owner, RECT at, TrPicture *picture)
{
    tr_card_place(owner, at);
    if (!card_shown())
        return;
    InterlockedIncrement(&picture->refs);
    C.picture = picture;
    card_translate();
}

void tr_card_pause(bool pause)
{
    if (!card_shown())
        return;
    C.paused = pause;
    layer_show();
}

void tr_card_hide(void) { card_close(false); }

bool tr_card_busy(void) { return card_shown() || C.jobs > 0; }

bool tr_card_message(MSG *m)
{
    if (!C.card || m->message != WM_KEYDOWN || (m->hwnd != C.card && !IsChild(C.card, m->hwnd)))
        return false;
    if (m->wParam == VK_ESCAPE) {
        card_close(true);
        return true;
    }
    if (m->wParam == 'A' && GetKeyState(VK_CONTROL) < 0 && m->hwnd == C.edit) {
        SendMessageW(C.edit, EM_SETSEL, 0, -1);
        return true;
    }
    return false;
}
