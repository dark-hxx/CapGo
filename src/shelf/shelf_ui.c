/* Pin Shelf painting, SDF rounded surfaces, layout, and hover preview. */
#include "shelf/shelf_internal.h"
#include "image.h"
#include "lang.h"
#include <dwmapi.h>
#include <math.h>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif

static COLORREF rgb_of(uint32_t c)
{
    return RGB((c >> 16) & 0xFFu, (c >> 8) & 0xFFu, c & 0xFFu);
}

static uint32_t blend_rgb(uint32_t dst, uint32_t src, int alpha)
{
    int inv = 255 - alpha;
    uint32_t dr = (dst >> 16) & 0xFFu, dg = (dst >> 8) & 0xFFu, db = dst & 0xFFu;
    uint32_t sr = (src >> 16) & 0xFFu, sg = (src >> 8) & 0xFFu, sb = src & 0xFFu;
    uint32_t r = (dr * (uint32_t)inv + sr * (uint32_t)alpha + 127u) / 255u;
    uint32_t g = (dg * (uint32_t)inv + sg * (uint32_t)alpha + 127u) / 255u;
    uint32_t b = (db * (uint32_t)inv + sb * (uint32_t)alpha + 127u) / 255u;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

static uint32_t premul_rgb(uint32_t rgb, int alpha)
{
    if (alpha <= 0)
        return 0u;
    if (alpha >= 255)
        return 0xFF000000u | (rgb & 0xFFFFFFu);
    uint32_t r = (((rgb >> 16) & 0xFFu) * (uint32_t)alpha + 127u) / 255u;
    uint32_t g = (((rgb >> 8) & 0xFFu) * (uint32_t)alpha + 127u) / 255u;
    uint32_t b = ((rgb & 0xFFu) * (uint32_t)alpha + 127u) / 255u;
    return ((uint32_t)alpha << 24) | (r << 16) | (g << 8) | b;
}

static float sdf_rrect_dist(float x, float y, float cx, float cy, float hx, float hy,
                            float r_tl, float r_tr, float r_bl, float r_br)
{
    float px = x + 0.5f - cx;
    float py = y + 0.5f - cy;
    float radius = (px < 0.f) ? ((py < 0.f) ? r_tl : r_bl) : ((py < 0.f) ? r_tr : r_br);
    float qx = fabsf(px) - (hx - radius);
    float qy = fabsf(py) - (hy - radius);
    if (qx <= 0.f && qy <= 0.f)
        return MAXI(qx, qy) - radius;
    float ax = MAXI(qx, 0.f);
    float ay = MAXI(qy, 0.f);
    return sqrtf(ax * ax + ay * ay) - radius;
}

static RECT clamp_clip(const Img *buf, RECT clip)
{
    RECT full = {0, 0, buf->w, buf->h};
    if (clip.left < full.left) clip.left = full.left;
    if (clip.top < full.top) clip.top = full.top;
    if (clip.right > full.right) clip.right = full.right;
    if (clip.bottom > full.bottom) clip.bottom = full.bottom;
    return clip;
}

static void sdf_rrect_shape(Img *buf, RECT clip, float l, float t, float r, float b,
                            float r_tl, float r_tr, float r_bl, float r_br,
                            float ring, uint32_t col, int alpha)
{
    if (!buf || !buf->px || r <= l || b <= t || alpha <= 0)
        return;
    GdiFlush();
    clip = clamp_clip(buf, clip);
    int x0 = MAXI(clip.left, (int)l - 1);
    int y0 = MAXI(clip.top, (int)t - 1);
    int x1 = MINI(clip.right, (int)r + 2);
    int y1 = MINI(clip.bottom, (int)b + 2);
    if (x0 >= x1 || y0 >= y1)
        return;

    float cx = (l + r) * 0.5f;
    float cy = (t + b) * 0.5f;
    float hx = (r - l) * 0.5f;
    float hy = (b - t) * 0.5f;
    float rmax = MINI(hx, hy);
    r_tl = CLAMPI(r_tl, 0.f, rmax);
    r_tr = CLAMPI(r_tr, 0.f, rmax);
    r_bl = CLAMPI(r_bl, 0.f, rmax);
    r_br = CLAMPI(r_br, 0.f, rmax);
    int a_max = CLAMPI(alpha, 0, 255);
    uint32_t rgb = col & 0xFFFFFFu;

    for (int y = y0; y < y1; y++) {
        uint32_t *row = buf->px + (size_t)y * (size_t)buf->w;
        for (int x = x0; x < x1; x++) {
            float d = sdf_rrect_dist((float)x, (float)y, cx, cy, hx, hy, r_tl, r_tr, r_bl, r_br);
            float cover = CLAMPI(0.5f - d, 0.f, 1.f);
            if (ring > 0.f)
                cover -= CLAMPI(0.5f - d - ring, 0.f, 1.f);
            if (cover <= 0.002f)
                continue;
            int a = (int)lroundf(cover * (float)a_max);
            if (a >= 255)
                row[x] = 0xFF000000u | rgb;
            else if (a > 0)
                row[x] = blend_rgb(row[x], rgb, a);
        }
    }
}

static void sdf_round_fill(Img *buf, RECT clip, float l, float t, float r, float b, float radius,
                           uint32_t col, int alpha)
{
    sdf_rrect_shape(buf, clip, l, t, r, b, radius, radius, radius, radius, 0.f, col, alpha);
}

static void sdf_round_ring(Img *buf, RECT clip, float l, float t, float r, float b, float radius,
                           float width, uint32_t col, int alpha)
{
    if (width > 0.f)
        sdf_rrect_shape(buf, clip, l, t, r, b, radius, radius, radius, radius, width, col, alpha);
}

static void sdf_round_dash_ring(Img *buf, RECT clip, float l, float t, float r, float b, float radius,
                                float width, int dash, int gap, uint32_t col, int alpha)
{
    if (!buf || !buf->px || r <= l || b <= t || width <= 0.f || alpha <= 0)
        return;
    GdiFlush();
    clip = clamp_clip(buf, clip);
    int x0 = MAXI(clip.left, (int)l - 1);
    int y0 = MAXI(clip.top, (int)t - 1);
    int x1 = MINI(clip.right, (int)r + 2);
    int y1 = MINI(clip.bottom, (int)b + 2);
    if (x0 >= x1 || y0 >= y1)
        return;

    float cx = (l + r) * 0.5f;
    float cy = (t + b) * 0.5f;
    float hx = (r - l) * 0.5f;
    float hy = (b - t) * 0.5f;
    radius = CLAMPI(radius, 0.f, MINI(hx, hy));
    int period = MAXI(2, dash + gap);
    int a_max = CLAMPI(alpha, 0, 255);
    uint32_t rgb = col & 0xFFFFFFu;

    for (int y = y0; y < y1; y++) {
        uint32_t *row = buf->px + (size_t)y * (size_t)buf->w;
        for (int x = x0; x < x1; x++) {
            float d = sdf_rrect_dist((float)x, (float)y, cx, cy, hx, hy, radius, radius, radius, radius);
            float cover = CLAMPI(0.5f - d, 0.f, 1.f) - CLAMPI(0.5f - d - width, 0.f, 1.f);
            if (cover <= 0.002f)
                continue;
            float px = (float)x + 0.5f;
            float py = (float)y + 0.5f;
            int pos;
            if (px >= l + radius && px <= r - radius)
                pos = (int)(px - l);
            else if (py >= t + radius && py <= b - radius)
                pos = (int)(py - t);
            else
                pos = (int)(fabsf(px - cx) + fabsf(py - cy));
            if ((pos % period) >= dash)
                continue;
            int a = (int)lroundf(cover * (float)a_max);
            if (a >= 255)
                row[x] = 0xFF000000u | rgb;
            else if (a > 0)
                row[x] = blend_rgb(row[x], rgb, a);
        }
    }
}

static void sdf_round_mask_outside(Img *buf, RECT clip, float l, float t, float r, float b, float radius,
                                   uint32_t bg_col)
{
    if (!buf || !buf->px || r <= l || b <= t)
        return;
    GdiFlush();
    clip = clamp_clip(buf, clip);
    int x0 = MAXI(clip.left, (int)l);
    int y0 = MAXI(clip.top, (int)t);
    int x1 = MINI(clip.right, (int)r + 1);
    int y1 = MINI(clip.bottom, (int)b + 1);
    if (x0 >= x1 || y0 >= y1)
        return;

    float cx = (l + r) * 0.5f;
    float cy = (t + b) * 0.5f;
    float hx = (r - l) * 0.5f;
    float hy = (b - t) * 0.5f;
    radius = CLAMPI(radius, 0.f, MINI(hx, hy));
    uint32_t rgb = bg_col & 0xFFFFFFu;

    for (int y = y0; y < y1; y++) {
        uint32_t *row = buf->px + (size_t)y * (size_t)buf->w;
        bool mid_y = ((float)y + 0.5f) >= t + radius + 1.f && ((float)y + 0.5f) <= b - radius - 1.f;
        for (int x = x0; x < x1; x++) {
            if (mid_y && ((float)x + 0.5f) >= l + 1.f && ((float)x + 0.5f) <= r - 1.f) {
                x = MINI(x1, (int)(r - 1.f)) - 1;
                continue;
            }
            float d = sdf_rrect_dist((float)x, (float)y, cx, cy, hx, hy, radius, radius, radius, radius);
            if (d <= -0.5f)
                continue;
            if (d >= 0.5f) {
                row[x] = 0xFF000000u | rgb;
            } else {
                int a = (int)lroundf((d + 0.5f) * 255.f);
                if (a >= 255)
                    row[x] = 0xFF000000u | rgb;
                else if (a > 0)
                    row[x] = blend_rgb(row[x], rgb, a);
            }
        }
    }
}

/* Paint outer border extending slightly past the SDF boundary so the subsequent
 * premultiplied alpha mask produces crisp edges without background color bleed. */
static void sdf_outer_border_for_mask(Img *buf, bool skip_top, float r_tl, float r_tr, float r_bl, float r_br,
                                      float width, uint32_t col)
{
    if (!buf || !buf->px || buf->w <= 0 || buf->h <= 0 || width <= 0.f)
        return;
    GdiFlush();
    float l = 0.f, t = skip_top ? -2.f : 0.f, r = (float)buf->w, b = (float)buf->h;
    float cx = (l + r) * 0.5f;
    float cy = (t + b) * 0.5f;
    float hx = (r - l) * 0.5f;
    float hy = (b - t) * 0.5f;
    float rmax = MINI(hx, hy);
    r_tl = CLAMPI(r_tl, 0.f, rmax);
    r_tr = CLAMPI(r_tr, 0.f, rmax);
    r_bl = CLAMPI(r_bl, 0.f, rmax);
    r_br = CLAMPI(r_br, 0.f, rmax);
    uint32_t rgb = col & 0xFFFFFFu;
    int inset_y0 = skip_top ? 0 : (int)(width + rmax + 2.f);
    int inset_y1 = buf->h - (int)(width + rmax + 2.f);
    int inset_x0 = (int)(width + 2.f);
    int inset_x1 = buf->w - (int)(width + 2.f);

    for (int y = 0; y < buf->h; y++) {
        uint32_t *row = buf->px + (size_t)y * (size_t)buf->w;
        bool mid_y = (y >= inset_y0 && y < inset_y1);
        for (int x = 0; x < buf->w; x++) {
            if (mid_y && x >= inset_x0 && x < inset_x1) {
                x = inset_x1 - 1;
                continue;
            }
            float d = sdf_rrect_dist((float)x, (float)y, cx, cy, hx, hy, r_tl, r_tr, r_bl, r_br);
            float cover = CLAMPI(d + width + 0.5f, 0.f, 1.f);
            if (cover <= 0.002f)
                continue;
            int a = (int)lroundf(cover * 255.f);
            if (a >= 255)
                row[x] = 0xFF000000u | rgb;
            else if (a > 0)
                row[x] = blend_rgb(row[x], rgb, a);
        }
    }
}

/* Convert buffer to premultiplied BGRA with SDF anti-aliased rounded window corners. */
static void sdf_apply_ulw_mask(Img *buf, float r_tl, float r_tr, float r_bl, float r_br)
{
    if (!buf || !buf->px || buf->w <= 0 || buf->h <= 0)
        return;
    GdiFlush();
    float w = (float)buf->w, h = (float)buf->h;
    float cx = w * 0.5f, cy = h * 0.5f;
    float hx = w * 0.5f, hy = h * 0.5f;
    float rmax = MINI(hx, hy);
    r_tl = CLAMPI(r_tl, 0.f, rmax);
    r_tr = CLAMPI(r_tr, 0.f, rmax);
    r_bl = CLAMPI(r_bl, 0.f, rmax);
    r_br = CLAMPI(r_br, 0.f, rmax);

    int top_lim = (int)(MAXI(r_tl, r_tr) + 2.f);
    int bot_lim = buf->h - (int)(MAXI(r_bl, r_br) + 2.f);

    for (int y = 0; y < buf->h; y++) {
        uint32_t *row = buf->px + (size_t)y * (size_t)buf->w;
        if (y >= top_lim && y < bot_lim) {
            for (int x = 0; x < buf->w; x++)
                row[x] |= 0xFF000000u;
            continue;
        }
        int x_l = (int)((y < top_lim ? MAXI(r_tl, r_tr) : MAXI(r_bl, r_br)) + 2.f);
        int x_r = buf->w - x_l;
        for (int x = 0; x < buf->w; x++) {
            if (x >= x_l && x < x_r) {
                for (; x < x_r; x++)
                    row[x] |= 0xFF000000u;
                if (x >= buf->w)
                    break;
            }
            float d = sdf_rrect_dist((float)x, (float)y, cx, cy, hx, hy, r_tl, r_tr, r_bl, r_br);
            if (d <= -0.5f) {
                row[x] |= 0xFF000000u;
            } else if (d >= 0.5f) {
                row[x] = 0u;
            } else {
                int a = (int)lroundf((0.5f - d) * 255.f);
                row[x] = premul_rgb(row[x], a);
            }
        }
    }
}

int shelf_px(const Shelf *s, float v)
{
    return MAXI(1, (int)lroundf(v * s->scale));
}

static HFONT shelf_font_face(float s, float size, int weight, const WCHAR *face)
{
    return CreateFontW(-(int)lroundf(size * s), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

static HFONT shelf_font_w(float s, float size, int weight)
{
    return shelf_font_face(s, size, weight, T(FONT));
}

static HFONT shelf_font_mono(float s, float size, int weight)
{
    return shelf_font_face(s, size, weight, L"Consolas");
}

HFONT shelf_font(float s, float size)
{
    return shelf_font_w(s, size, FW_NORMAL);
}

void shelf_palette(bool dark, ShelfPalette *p)
{
    if (dark) {
        *p = (ShelfPalette){
            .bg = 0x1E293B,
            .border = 0x334155,
            .preview_border = 0x334155,
            .divider = 0x334155,
            .header_pill = 0x334155,
            .header_pill_hover = 0x475569,
            .card_bg = 0x0F172A,
            .card_well = 0x0F172A,
            .card_shadow = 0x3B82F6,
            .card_hover = 0x1E3A5F,
            .card_border = 0x334155,
            .accent = 0x3B82F6,
            .accent_soft = 0x1E3A5F,
            .on_accent = 0xFFFFFF,
            .danger = 0xF87171,
            .danger_soft = 0x451A1A,
            .text = 0xF8FAFC,
            .subtle = 0x94A3B8,
            .muted = 0x94A3B8,
            .overlay_bg = 0x0F172A,
            .overlay_fg = 0xFFFFFF,
        };
    } else {
        *p = (ShelfPalette){
            .bg = 0xFFFFFF,
            .border = 0xD1D5DB,
            .preview_border = 0xCBD5E1,
            .divider = 0xE2E8F0,
            .header_pill = 0xF1F5F9,
            .header_pill_hover = 0xE2E8F0,
            .card_bg = 0xF8FAFC,
            .card_well = 0xFFFFFF,
            .card_shadow = 0x2563EB,
            .card_hover = 0xFFFFFF,
            .card_border = 0xE2E8F0,
            .accent = 0x2563EB,
            .accent_soft = 0xEFF6FF,
            .on_accent = 0xFFFFFF,
            .danger = 0xEF4444,
            .danger_soft = 0xFEE2E2,
            .text = 0x0F172A,
            .subtle = 0x64748B,
            .muted = 0x475569,
            .overlay_bg = 0x0F172A,
            .overlay_fg = 0xFFFFFF,
        };
    }
}

void shelf_sync_dwm(Shelf *s)
{
    s->dark = theme_is_dark(s->theme);
    BOOL use_dark = s->dark ? TRUE : FALSE;
    int mode = s->dark ? 1 : 0;

    if (s->hwnd && s->dwm_dark != mode) {
        DwmSetWindowAttribute(s->hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &use_dark, sizeof use_dark);
        s->dwm_dark = mode;
    }
    if (s->preview_hwnd && s->preview_dwm_dark != mode) {
        DwmSetWindowAttribute(s->preview_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &use_dark, sizeof use_dark);
        s->preview_dwm_dark = mode;
    }
}

static int measure_text_w(HDC dc, HFONT f, const WCHAR *text)
{
    if (!text || !text[0])
        return 0;
    HGDIOBJ old = SelectObject(dc, f);
    SIZE sz = {0};
    GetTextExtentPoint32W(dc, text, lstrlenW(text), &sz);
    SelectObject(dc, old);
    return (int)sz.cx;
}

static void format_shelf_title(const Shelf *s, WCHAR *out, int cap)
{
    (void)cap;
    if (s->count > 0)
        wsprintfW(out, L"%s \x00B7 %d", T(P_SHELF_HEAD), s->count);
    else
        lstrcpynW(out, T(P_SHELF_HEAD), cap);
}

void shelf_layout(Shelf *s)
{
    s->scale = s->active_mon ? dpi_scale_of(s->active_mon) : 1.0f;
    if (s->scale < 1.0f)
        s->scale = 1.0f;
    shelf_sync_dwm(s);

    if (s->drop_cue) {
        s->bar_w = shelf_px(s, 360.f);
        s->bar_h = shelf_px(s, 64.f);
        s->scroll_x = s->max_scroll = 0;
        SetRectEmpty(&s->prev_rc);
        SetRectEmpty(&s->next_rc);
        SetRectEmpty(&s->btn_dir_rc);
        SetRectEmpty(&s->btn_clear_rc);
        SetRectEmpty(&s->btn_close_rc);
        return;
    }

    int pad_x = shelf_px(s, 14.f);
    int hdr_top = shelf_px(s, 10.f);
    int pill_h = shelf_px(s, 22.f);
    int pill_pad = shelf_px(s, 8.f);
    int bgap = shelf_px(s, 6.f);
    int cards_top = hdr_top + pill_h + shelf_px(s, 10.f);
    int bot_pad = shelf_px(s, 14.f);

    HDC hdc = GetDC(NULL);
    HFONT f_title = shelf_font_w(s->scale, 12.f, FW_BOLD);
    HFONT f_hint = shelf_font_mono(s->scale, 10.5f, FW_MEDIUM);
    HFONT f_btn = shelf_font_w(s->scale, 11.f, FW_MEDIUM);

    WCHAR title[96];
    format_shelf_title(s, title, COUNTOF(title));
    int title_w = measure_text_w(hdc, f_title, title);
    int hint_w = s->hotkey_hint[0] ? measure_text_w(hdc, f_hint, s->hotkey_hint) : 0;
    int dir_txt_w = measure_text_w(hdc, f_btn, T(SH_OPEN_DIR));
    int clr_txt_w = (s->count > 0) ? measure_text_w(hdc, f_btn, T(SH_CLEAR_ALL)) : 0;

    DeleteObject(f_title);
    DeleteObject(f_hint);
    DeleteObject(f_btn);
    if (hdc)
        ReleaseDC(NULL, hdc);

    int brand_sz = shelf_px(s, 16.f);
    int left_full = brand_sz + shelf_px(s, 7.f) + title_w + (hint_w > 0 ? shelf_px(s, 7.f) + hint_w : 0);
    int dir_full_w = dir_txt_w + pill_pad * 2;
    int clr_full_w = (s->count > 0) ? (clr_txt_w + pill_pad * 2) : 0;
    int close_w = pill_h;
    int compact_w = shelf_px(s, 24.f);
    int right_full = dir_full_w + bgap + (s->count > 0 ? clr_full_w + bgap : 0) + close_w;
    int hdr_need_w = pad_x * 2 + left_full + shelf_px(s, 18.f) + right_full;

    int work_w = MAXI(400, s->work_rc.right - s->work_rc.left);
    int max_bar_w = MAXI(shelf_px(s, 360.f), work_w * 88 / 100);

    if (s->count <= 0) {
        int min_empty_w = MAXI(shelf_px(s, 400.f), hdr_need_w);
        s->bar_w = MINI(max_bar_w, min_empty_w);
        s->bar_h = cards_top + shelf_px(s, 72.f) + bot_pad;
        s->scroll_x = s->max_scroll = 0;
        SetRectEmpty(&s->prev_rc);
        SetRectEmpty(&s->next_rc);
    } else {
        int nav_w = shelf_px(s, 26.f);
        int card_w = shelf_px(s, 148.f);
        int card_h = shelf_px(s, 102.f);
        int gap = shelf_px(s, 10.f);
        s->bar_h = cards_top + card_h + bot_pad;

        int content_w = s->count * card_w + (s->count - 1) * gap;
        int view_l;
        if (content_w + pad_x * 2 <= max_bar_w) {
            int min_w = MAXI(shelf_px(s, 360.f), MINI(max_bar_w, hdr_need_w));
            s->bar_w = MAXI(min_w, content_w + pad_x * 2);
            s->scroll_x = s->max_scroll = 0;
            SetRectEmpty(&s->prev_rc);
            SetRectEmpty(&s->next_rc);
            view_l = (s->bar_w - content_w) / 2;
        } else {
            s->bar_w = max_bar_w;
            int nav_gap = shelf_px(s, 8.f);
            view_l = pad_x + nav_w + nav_gap;
            int view_r = s->bar_w - pad_x - nav_w - nav_gap;
            int view_w = MAXI(card_w, view_r - view_l);
            s->max_scroll = MAXI(0, content_w - view_w);
            s->scroll_x = CLAMPI(s->scroll_x, 0, s->max_scroll);
            int nav_h = shelf_px(s, 54.f);
            int nav_y = cards_top + (card_h - nav_h) / 2;
            s->prev_rc = (RECT){pad_x, nav_y, pad_x + nav_w, nav_y + nav_h};
            s->next_rc = (RECT){s->bar_w - pad_x - nav_w, nav_y, s->bar_w - pad_x, nav_y + nav_h};
        }

        int btn_sz = shelf_px(s, 19.f);
        int pgap = shelf_px(s, 3.f);
        int inset = shelf_px(s, 5.f);
        int py = cards_top + inset;
        for (int i = 0; i < s->count; i++) {
            int cx = view_l + i * (card_w + gap) - s->scroll_x;
            SetRect(&s->items[i].card_rc, cx, cards_top, cx + card_w, cards_top + card_h);
            int dl = cx + card_w - inset - btn_sz;
            SetRect(&s->items[i].del_rc, dl, py, dl + btn_sz, py + btn_sz);
            SetRect(&s->items[i].clip_rc, dl - pgap - btn_sz, py, dl - pgap, py + btn_sz);
        }
    }

    int avail = s->bar_w - pad_x * 2;
    int left_min = brand_sz + shelf_px(s, 7.f) + title_w + shelf_px(s, 12.f);
    s->hdr_dir_text = true;
    s->hdr_clear_text = (s->count > 0);
    int dir_w = dir_full_w;
    int clr_w = clr_full_w;

    int cur_right = dir_w + bgap + (s->count > 0 ? clr_w + bgap : 0) + close_w;
    if (left_min + cur_right > avail && s->count > 0) {
        s->hdr_clear_text = false;
        clr_w = compact_w;
        cur_right = dir_w + bgap + clr_w + bgap + close_w;
    }
    if (left_min + cur_right > avail) {
        s->hdr_dir_text = false;
        dir_w = compact_w;
    }

    int rx = s->bar_w - pad_x;
    SetRect(&s->btn_close_rc, rx - close_w, hdr_top, rx, hdr_top + pill_h);
    rx -= close_w + bgap;
    if (s->count > 0) {
        SetRect(&s->btn_clear_rc, rx - clr_w, hdr_top, rx, hdr_top + pill_h);
        rx -= clr_w + bgap;
    } else {
        SetRectEmpty(&s->btn_clear_rc);
    }
    SetRect(&s->btn_dir_rc, rx - dir_w, hdr_top, rx, hdr_top + pill_h);
}

static void paint_brand_mark(const Shelf *s, Img *buf, const Surf *sf, float x, float y, float sz,
                             const ShelfPalette *pal)
{
    float rad = sz * (54.f / 256.f);
    sdf_round_fill(buf, sf->clip, x, y, x + sz, y + sz, rad, pal->card_bg, 255);
    sdf_round_ring(buf, sf->clip, x, y, x + sz, y + sz, rad, 1.f, pal->card_border, 255);

    float u = sz * (1.f / 256.f);
    float arm = 0.8f;
    sdf_round_fill(buf, sf->clip, x + 56.f * u, y + 56.f * u, x + 80.f * u, y + 144.f * u, arm, pal->text, 255);
    sdf_round_fill(buf, sf->clip, x + 56.f * u, y + 56.f * u, x + 144.f * u, y + 80.f * u, arm, pal->text, 255);

    float tri[6] = {x + 116.f * u, y + 114.f * u, x + 188.f * u, y + 151.f * u, x + 116.f * u, y + 188.f * u};
    d_convex(sf, tri, 3, pal->accent, 255);
}

static void paint_hdr_pill_btn(Shelf *s, const Surf *sf, RECT r, const WCHAR *text, int icon,
                               bool show_text, bool hovered, bool danger, const ShelfPalette *pal)
{
    if (rect_empty(&r))
        return;
    float rad = (float)shelf_px(s, 6.f);
    uint32_t bg = hovered ? (danger ? pal->danger_soft : pal->header_pill_hover) : pal->header_pill;
    uint32_t bd = (hovered && danger) ? pal->danger : pal->divider;
    uint32_t fg = hovered ? (danger ? pal->danger : pal->text) : pal->muted;

    sdf_round_fill(&s->buf, sf->clip, (float)r.left, (float)r.top, (float)r.right, (float)r.bottom, rad, bg, 255);
    sdf_round_ring(&s->buf, sf->clip, (float)r.left, (float)r.top, (float)r.right, (float)r.bottom, rad, 1.f, bd, 255);

    if (show_text && text && text[0]) {
        HFONT f = shelf_font_w(s->scale, 11.f, FW_MEDIUM);
        HGDIOBJ old = SelectObject(s->buf.dc, f);
        SetBkMode(s->buf.dc, TRANSPARENT);
        SetTextColor(s->buf.dc, rgb_of(fg));
        DrawTextW(s->buf.dc, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(s->buf.dc, old);
        DeleteObject(f);
        GdiFlush();
    } else {
        float isz = (float)shelf_px(s, 11.5f);
        d_icon(sf, icon, ((float)(r.left + r.right) - isz) * 0.5f,
               ((float)(r.top + r.bottom) - isz) * 0.5f, isz, fg);
    }
}

static void paint_header(Shelf *s, const Surf *sf, RECT rc, const ShelfPalette *pal)
{
    int pad_x = shelf_px(s, 14.f);
    int hdr_top = shelf_px(s, 10.f);
    int pill_h = shelf_px(s, 22.f);
    int brand_sz = shelf_px(s, 16.f);

    paint_hdr_pill_btn(s, sf, s->btn_dir_rc, T(SH_OPEN_DIR), IC_FOLDER, s->hdr_dir_text,
                       s->hover_hdr == 1, false, pal);
    if (s->count > 0)
        paint_hdr_pill_btn(s, sf, s->btn_clear_rc, T(SH_CLEAR_ALL), IC_TRASH, s->hdr_clear_text,
                           s->hover_hdr == 2, true, pal);
    paint_hdr_pill_btn(s, sf, s->btn_close_rc, NULL, IC_CLOSE, false, s->hover_hdr == 3, false, pal);

    paint_brand_mark(s, &s->buf, sf, (float)pad_x, (float)hdr_top + (float)(pill_h - brand_sz) * 0.5f,
                     (float)brand_sz, pal);

    int title_x = pad_x + brand_sz + shelf_px(s, 7.f);
    int hdr_right = (s->btn_dir_rc.left > 0 ? s->btn_dir_rc.left : rc.right - pad_x) - shelf_px(s, 10.f);

    WCHAR title[96];
    format_shelf_title(s, title, COUNTOF(title));
    HFONT f_title = shelf_font_w(s->scale, 12.f, FW_BOLD);
    HGDIOBJ old = SelectObject(s->buf.dc, f_title);
    SIZE sz_t = {0};
    GetTextExtentPoint32W(s->buf.dc, title, lstrlenW(title), &sz_t);
    int title_w = MINI(sz_t.cx, MAXI(20, hdr_right - title_x));
    RECT tr = {title_x, hdr_top, title_x + title_w, hdr_top + pill_h};
    SetBkMode(s->buf.dc, TRANSPARENT);
    SetTextColor(s->buf.dc, rgb_of(pal->text));
    DrawTextW(s->buf.dc, title, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(s->buf.dc, old);
    DeleteObject(f_title);

    if (s->toast[0]) {
        HFONT f_toast = shelf_font_w(s->scale, 10.5f, FW_SEMIBOLD);
        old = SelectObject(s->buf.dc, f_toast);
        SIZE sz_m = {0};
        GetTextExtentPoint32W(s->buf.dc, s->toast, lstrlenW(s->toast), &sz_m);
        int ic_t = shelf_px(s, 11.f);
        int pad_t = shelf_px(s, 7.f);
        int ic_gap = shelf_px(s, 4.f);
        int tx = title_x + title_w + shelf_px(s, 8.f);
        int max_tw = hdr_right - tx;
        if (max_tw < shelf_px(s, 64.f)) {
            tx = title_x;
            max_tw = MAXI(40, hdr_right - title_x);
        }
        int tw = MINI(max_tw, sz_m.cx + pad_t * 2 + ic_t + ic_gap);
        int th = shelf_px(s, 20.f);
        RECT mr = {tx, hdr_top + (pill_h - th) / 2, tx + tw, hdr_top + (pill_h + th) / 2};
        float r = (float)shelf_px(s, 6.f);
        sdf_round_fill(&s->buf, sf->clip, (float)mr.left, (float)mr.top, (float)mr.right, (float)mr.bottom,
                       r, pal->accent_soft, 255);
        sdf_round_ring(&s->buf, sf->clip, (float)mr.left, (float)mr.top, (float)mr.right, (float)mr.bottom,
                       r, 1.f, pal->accent, 110);
        d_icon(sf, IC_OK, (float)(mr.left + pad_t), (float)mr.top + (float)(th - ic_t) * 0.5f,
               (float)ic_t, pal->accent);
        RECT txt_r = {mr.left + pad_t + ic_t + ic_gap, mr.top, mr.right - pad_t, mr.bottom};
        SetTextColor(s->buf.dc, rgb_of(pal->accent));
        DrawTextW(s->buf.dc, s->toast, -1, &txt_r,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(s->buf.dc, old);
        DeleteObject(f_toast);
    } else if (s->hotkey_hint[0]) {
        HFONT f_hint = shelf_font_mono(s->scale, 10.5f, FW_MEDIUM);
        old = SelectObject(s->buf.dc, f_hint);
        SIZE sz_h = {0};
        GetTextExtentPoint32W(s->buf.dc, s->hotkey_hint, lstrlenW(s->hotkey_hint), &sz_h);
        int hx = title_x + title_w + shelf_px(s, 7.f);
        if (hx + sz_h.cx <= hdr_right) {
            RECT hr = {hx, hdr_top, hdr_right, hdr_top + pill_h};
            SetTextColor(s->buf.dc, rgb_of(pal->subtle));
            DrawTextW(s->buf.dc, s->hotkey_hint, -1, &hr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        SelectObject(s->buf.dc, old);
        DeleteObject(f_hint);
    }
    GdiFlush();
}

static void paint_nav_btn(Shelf *s, const Surf *sf, RECT r, bool left, bool enabled, bool hovered,
                          const ShelfPalette *pal)
{
    float rad = (float)shelf_px(s, 8.f);
    uint32_t bg = (hovered && enabled) ? pal->accent_soft : pal->card_bg;
    uint32_t bd = (hovered && enabled) ? pal->accent : pal->card_border;
    sdf_round_fill(&s->buf, sf->clip, (float)r.left, (float)r.top, (float)r.right, (float)r.bottom, rad, bg, 255);
    sdf_round_ring(&s->buf, sf->clip, (float)r.left, (float)r.top, (float)r.right, (float)r.bottom,
                   rad, (hovered && enabled) ? 1.5f : 1.f, bd, 255);
    float cx = (float)(r.left + r.right) * 0.5f;
    float cy = (float)(r.top + r.bottom) * 0.5f;
    float aw = (float)shelf_px(s, 4.f);
    float ah = (float)shelf_px(s, 6.f);
    float dx = left ? -aw : aw;
    float pts[6] = {cx - dx * 0.4f, cy - ah, cx + dx * 0.6f, cy, cx - dx * 0.4f, cy + ah};
    uint32_t col = enabled ? (hovered ? pal->accent : pal->text) : pal->muted;
    d_polyline(sf, pts, 3, (float)shelf_px(s, 1.6f), col, enabled ? 255 : 100, false);
}

static void paint_card(Shelf *s, const Surf *sf, int i, const ShelfPalette *pal)
{
    ShelfItem *it = &s->items[i];
    RECT rc = it->card_rc;
    if (rc.right <= sf->clip.left || rc.left >= sf->clip.right)
        return;

    bool hov = s->hover_idx == i;
    float card_r = (float)shelf_px(s, 11.f);
    uint32_t surf_col = hov ? pal->card_hover : pal->card_bg;

    if (hov) {
        float s1 = (float)shelf_px(s, 2.f);
        float s2 = (float)shelf_px(s, 4.f);
        sdf_round_fill(&s->buf, sf->clip, (float)rc.left - s1, (float)rc.top + 1.f,
                       (float)rc.right + s1, (float)rc.bottom + s2, card_r + s1, pal->card_shadow, 22);
        sdf_round_fill(&s->buf, sf->clip, (float)rc.left - 1.f, (float)rc.top + 0.5f,
                       (float)rc.right + 1.f, (float)rc.bottom + s1, card_r + 1.f, pal->card_shadow, 36);
    }

    sdf_round_fill(&s->buf, sf->clip, (float)rc.left, (float)rc.top, (float)rc.right, (float)rc.bottom,
                   card_r, surf_col, 255);

    int cpad = shelf_px(s, 8.f);
    int cap_h = shelf_px(s, 15.f);
    int cap_gap = shelf_px(s, 6.f);
    RECT well = {rc.left + cpad, rc.top + cpad, rc.right - cpad, rc.bottom - cpad - cap_gap - cap_h};
    float well_r = (float)shelf_px(s, 7.f);
    sdf_round_fill(&s->buf, sf->clip, (float)well.left, (float)well.top, (float)well.right, (float)well.bottom,
                   well_r, pal->card_well, 255);

    int pad_in = shelf_px(s, 2.f);
    int inner_w = MAXI(1, (well.right - well.left) - pad_in * 2);
    int inner_h = MAXI(1, (well.bottom - well.top) - pad_in * 2);
    if (it->thumb_ready && it->thumb.dc) {
        int tw = it->thumb_w, th = it->thumb_h;
        float sc = fminf((float)inner_w / (float)MAXI(1, tw), (float)inner_h / (float)MAXI(1, th));
        if (sc > 1.f)
            sc = 1.f;
        int dw = MAXI(1, (int)lroundf((float)tw * sc));
        int dh = MAXI(1, (int)lroundf((float)th * sc));
        int dx = well.left + pad_in + (inner_w - dw) / 2;
        int dy = well.top + pad_in + (inner_h - dh) / 2;
        SetStretchBltMode(s->buf.dc, HALFTONE);
        SetBrushOrgEx(s->buf.dc, 0, 0, NULL);
        StretchBlt(s->buf.dc, dx, dy, dw, dh, it->thumb.dc, 0, 0, tw, th, SRCCOPY);
        GdiFlush();
    }

    sdf_round_mask_outside(&s->buf, sf->clip, (float)well.left, (float)well.top, (float)well.right,
                           (float)well.bottom, well_r, surf_col);
    sdf_round_ring(&s->buf, sf->clip, (float)well.left, (float)well.top, (float)well.right,
                   (float)well.bottom, well_r, 1.f, pal->card_border, 255);

    float ring_w = 1.5f * s->scale;
    if (ring_w < 1.5f)
        ring_w = 1.5f;
    sdf_round_ring(&s->buf, sf->clip, (float)rc.left, (float)rc.top, (float)rc.right, (float)rc.bottom,
                   card_r, ring_w, hov ? pal->accent : pal->card_border, 255);

    /* Card footer: dimensions on left + PNG format tag on right. */
    RECT cap_rc = {rc.left + cpad, well.bottom + cap_gap, rc.right - cpad, rc.bottom - cpad};
    HFONT f_tag = shelf_font_mono(s->scale, 10.f, FW_SEMIBOLD);
    HGDIOBJ old = SelectObject(s->buf.dc, f_tag);
    SIZE sz_tag = {0};
    GetTextExtentPoint32W(s->buf.dc, L"PNG", 3, &sz_tag);
    SetBkMode(s->buf.dc, TRANSPARENT);
    SetTextColor(s->buf.dc, rgb_of(hov ? pal->accent : pal->subtle));
    DrawTextW(s->buf.dc, L"PNG", -1, &cap_rc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(s->buf.dc, old);
    DeleteObject(f_tag);

    WCHAR cap_txt[32];
    if (it->orig_w > 0 && it->orig_h > 0)
        wsprintfW(cap_txt, L"%d\x00D7%d", it->orig_w, it->orig_h);
    else
        wsprintfW(cap_txt, L"#%d", i + 1);
    HFONT f_cap = shelf_font_w(s->scale, 11.f, FW_SEMIBOLD);
    old = SelectObject(s->buf.dc, f_cap);
    RECT lbl_rc = {cap_rc.left, cap_rc.top, MAXI(cap_rc.left + 8, cap_rc.right - (int)sz_tag.cx - shelf_px(s, 6.f)),
                   cap_rc.bottom};
    SetTextColor(s->buf.dc, rgb_of(pal->text));
    DrawTextW(s->buf.dc, cap_txt, -1, &lbl_rc,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(s->buf.dc, old);
    DeleteObject(f_cap);
    GdiFlush();

    if (hov) {
        float btn_r = (float)shelf_px(s, 5.f);
        uint32_t clip_bg = s->hover_clip ? pal->accent : pal->overlay_bg;
        sdf_round_fill(&s->buf, sf->clip, (float)it->clip_rc.left, (float)it->clip_rc.top,
                       (float)it->clip_rc.right, (float)it->clip_rc.bottom, btn_r, clip_bg, 255);
        if (s->dark && !s->hover_clip)
            sdf_round_ring(&s->buf, sf->clip, (float)it->clip_rc.left, (float)it->clip_rc.top,
                           (float)it->clip_rc.right, (float)it->clip_rc.bottom, btn_r, 1.f, pal->border, 220);
        float p_isz = (float)shelf_px(s, 11.f);
        d_icon(sf, IC_ARROW, ((float)(it->clip_rc.left + it->clip_rc.right) - p_isz) * 0.5f,
               ((float)(it->clip_rc.top + it->clip_rc.bottom) - p_isz) * 0.5f, p_isz, pal->overlay_fg);

        uint32_t del_bg = s->hover_del ? pal->danger : pal->overlay_bg;
        sdf_round_fill(&s->buf, sf->clip, (float)it->del_rc.left, (float)it->del_rc.top,
                       (float)it->del_rc.right, (float)it->del_rc.bottom, btn_r, del_bg, 255);
        if (s->dark && !s->hover_del)
            sdf_round_ring(&s->buf, sf->clip, (float)it->del_rc.left, (float)it->del_rc.top,
                           (float)it->del_rc.right, (float)it->del_rc.bottom, btn_r, 1.f, pal->border, 220);
        float d_isz = (float)shelf_px(s, 10.f);
        d_icon(sf, IC_CLOSE, ((float)(it->del_rc.left + it->del_rc.right) - d_isz) * 0.5f,
               ((float)(it->del_rc.top + it->del_rc.bottom) - d_isz) * 0.5f, d_isz, pal->overlay_fg);
    }
}

static void shelf_render_buf(Shelf *s, int w, int h, bool for_ulw)
{
    if (s->buf.w != w || s->buf.h != h) {
        img_destroy(&s->buf);
        img_create(&s->buf, w, h);
    }
    if (!s->buf.px)
        return;

    RECT rc = {0, 0, w, h};
    ShelfPalette pal;
    shelf_palette(s->dark, &pal);
    Surf sf = surf_img(&s->buf, 0, 0);
    float bot_r = (float)shelf_px(s, 18.f);

    d_fill(&sf, rc, pal.bg);

    if (s->drop_cue) {
        int pad_x = shelf_px(s, 12.f);
        int pad_y = shelf_px(s, 10.f);
        RECT dz = {pad_x, pad_y, rc.right - pad_x, rc.bottom - pad_y};
        float dz_r = (float)shelf_px(s, 10.f);
        sdf_round_fill(&s->buf, rc, (float)dz.left, (float)dz.top, (float)dz.right, (float)dz.bottom,
                       dz_r, pal.accent_soft, 255);
        sdf_round_dash_ring(&s->buf, rc, (float)dz.left, (float)dz.top, (float)dz.right, (float)dz.bottom,
                            dz_r, (float)shelf_px(s, 1.8f), shelf_px(s, 6.f), shelf_px(s, 5.f), pal.accent, 255);

        float isz = (float)shelf_px(s, 16.f);
        HFONT f = shelf_font_w(s->scale, 12.5f, FW_SEMIBOLD);
        HGDIOBJ old = SelectObject(s->buf.dc, f);
        SIZE sz = {0};
        const WCHAR *hint = T(SH_DROP_HINT);
        GetTextExtentPoint32W(s->buf.dc, hint, lstrlenW(hint), &sz);
        int gap = shelf_px(s, 8.f);
        int max_tw = MAXI(40, (dz.right - dz.left) - shelf_px(s, 20.f) - (int)isz - gap);
        int tw = MINI((int)sz.cx, max_tw);
        int total_w = (int)isz + gap + tw;
        int sx = dz.left + ((dz.right - dz.left) - total_w) / 2;
        d_icon(&sf, IC_SHELF, (float)sx, (float)rc.bottom * 0.5f - isz * 0.5f, isz, pal.accent);
        SetBkMode(s->buf.dc, TRANSPARENT);
        SetTextColor(s->buf.dc, rgb_of(pal.accent));
        RECT tr = {sx + (int)isz + gap, dz.top, sx + total_w + 2, dz.bottom};
        DrawTextW(s->buf.dc, hint, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(s->buf.dc, old);
        DeleteObject(f);
        GdiFlush();
    } else {
        paint_header(s, &sf, rc, &pal);

        int hdr_bottom = shelf_px(s, 42.f);
        int pad_x = shelf_px(s, 14.f);
        int bot_pad = shelf_px(s, 14.f);

        if (s->count == 0) {
            RECT ecard = {pad_x, hdr_bottom, rc.right - pad_x, rc.bottom - bot_pad};
            float er = (float)shelf_px(s, 11.f);
            sdf_round_fill(&s->buf, rc, (float)ecard.left, (float)ecard.top, (float)ecard.right, (float)ecard.bottom,
                           er, pal.card_bg, 255);
            sdf_round_ring(&s->buf, rc, (float)ecard.left, (float)ecard.top, (float)ecard.right, (float)ecard.bottom,
                           er, 1.5f, pal.card_border, 255);
            float badge_r = (float)shelf_px(s, 16.f);
            float badge_cx = (float)ecard.left + (float)shelf_px(s, 28.f);
            float badge_cy = (float)(ecard.top + ecard.bottom) * 0.5f;
            d_disc(&sf, badge_cx, badge_cy, badge_r, pal.accent_soft, 255);
            float isz = (float)shelf_px(s, 15.f);
            d_icon(&sf, IC_SHELF, badge_cx - isz * 0.5f, badge_cy - isz * 0.5f, isz, pal.accent);

            HFONT f = shelf_font(s->scale, 12.f);
            HGDIOBJ old = SelectObject(s->buf.dc, f);
            SetBkMode(s->buf.dc, TRANSPARENT);
            SetTextColor(s->buf.dc, rgb_of(pal.muted));
            RECT tr = {ecard.left + shelf_px(s, 54.f), ecard.top + shelf_px(s, 6.f),
                       ecard.right - shelf_px(s, 12.f), ecard.bottom - shelf_px(s, 6.f)};
            RECT calc = tr;
            int th = DrawTextW(s->buf.dc, T(SH_EMPTY), -1, &calc, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
            int ty = tr.top + MAXI(0, ((tr.bottom - tr.top) - th) / 2);
            RECT dr = {tr.left, ty, tr.right, tr.bottom};
            DrawTextW(s->buf.dc, T(SH_EMPTY), -1, &dr, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
            SelectObject(s->buf.dc, old);
            DeleteObject(f);
            GdiFlush();
        } else {
            int view_l = s->max_scroll > 0 ? s->prev_rc.right + shelf_px(s, 8.f) : shelf_px(s, 8.f);
            int view_r = s->max_scroll > 0 ? s->next_rc.left - shelf_px(s, 8.f) : rc.right - shelf_px(s, 8.f);
            Surf card_sf = sf;
            card_sf.clip = (RECT){view_l, hdr_bottom - shelf_px(s, 4.f), view_r, rc.bottom};
            int saved = SaveDC(s->buf.dc);
            IntersectClipRect(s->buf.dc, view_l, card_sf.clip.top, view_r, rc.bottom);
            for (int i = 0; i < s->count; i++)
                paint_card(s, &card_sf, i, &pal);
            RestoreDC(s->buf.dc, saved);

            if (s->max_scroll > 0) {
                paint_nav_btn(s, &sf, s->prev_rc, true, s->scroll_x > 0, s->hover_nav < 0, &pal);
                paint_nav_btn(s, &sf, s->next_rc, false, s->scroll_x < s->max_scroll, s->hover_nav > 0, &pal);
            }
        }
    }

    if (for_ulw) {
        sdf_outer_border_for_mask(&s->buf, true, 0.f, 0.f, bot_r, bot_r, 1.f, pal.border);
        sdf_apply_ulw_mask(&s->buf, 0.f, 0.f, bot_r, bot_r);
    } else {
        sdf_rrect_shape(&s->buf, rc, 0.f, -2.f, (float)w, (float)h, 0.f, 0.f, bot_r, bot_r, 1.f, pal.border, 255);
    }
}

void shelf_paint(Shelf *s, HDC dst_dc)
{
    RECT rc;
    GetClientRect(s->hwnd, &rc);
    int w = rc.right > 0 ? rc.right : s->bar_w;
    int h = rc.bottom > 0 ? rc.bottom : s->bar_h;
    if (w <= 0 || h <= 0)
        return;
    shelf_sync_dwm(s);
    shelf_render_buf(s, w, h, dst_dc == NULL);
    if (dst_dc && s->buf.dc)
        BitBlt(dst_dc, 0, 0, w, h, s->buf.dc, 0, 0, SRCCOPY);
}

void shelf_present(Shelf *s)
{
    if (!s->hwnd || s->bar_w <= 0 || s->bar_h <= 0)
        return;
    shelf_sync_dwm(s);
    shelf_render_buf(s, s->bar_w, s->bar_h, true);
    if (!s->buf.dc)
        return;
    POINT dst = {s->win_x, s->win_y};
    POINT src = {0, 0};
    SIZE sz = {s->bar_w, s->bar_h};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 246, AC_SRC_ALPHA};
    UpdateLayeredWindow(s->hwnd, NULL, &dst, &sz, s->buf.dc, &src, 0, &bf, ULW_ALPHA);
    ValidateRect(s->hwnd, NULL);
}

/* ---- hover preview window ------------------------------------------------ */

void shelf_preview_hide(Shelf *s)
{
    s->preview_idx = -1;
    if (s->preview_hwnd && IsWindowVisible(s->preview_hwnd))
        ShowWindow(s->preview_hwnd, SW_HIDE);
    img_destroy(&s->preview_img);
    img_destroy(&s->preview_buf);
    s->preview_w = s->preview_h = s->preview_orig_w = s->preview_orig_h = 0;
    s->preview_win_w = s->preview_win_h = 0;
}

static void preview_render_buf(Shelf *s, int w, int h, bool for_ulw)
{
    if (w <= 0 || h <= 0 || !s->preview_img.dc)
        return;
    if (s->preview_buf.w != w || s->preview_buf.h != h) {
        img_destroy(&s->preview_buf);
        img_create(&s->preview_buf, w, h);
    }
    if (!s->preview_buf.px)
        return;

    RECT rc = {0, 0, w, h};
    ShelfPalette pal;
    shelf_palette(s->dark, &pal);
    Surf sf = surf_img(&s->preview_buf, 0, 0);
    d_fill(&sf, rc, pal.bg);

    int pad = shelf_px(s, 10.f);
    int hdr_h = shelf_px(s, 20.f);
    int hdr_gap = shelf_px(s, 8.f);

    /* Preview card header: dimensions on left + format/zoom tag on right. */
    WCHAR dims[32], tag[24];
    wsprintfW(dims, L"%d \x00D7 %d", s->preview_orig_w, s->preview_orig_h);
    int pct = s->preview_orig_w > 0 ? (int)lroundf((float)s->preview_w * 100.f / (float)s->preview_orig_w) : 100;
    if (pct < 99)
        wsprintfW(tag, L"PNG \x00B7 %d%%", pct);
    else
        lstrcpynW(tag, L"PNG", COUNTOF(tag));

    HFONT f_tag = shelf_font_mono(s->scale, 10.f, FW_SEMIBOLD);
    HGDIOBJ old = SelectObject(s->preview_buf.dc, f_tag);
    SIZE sz_tag = {0};
    GetTextExtentPoint32W(s->preview_buf.dc, tag, lstrlenW(tag), &sz_tag);
    RECT hdr_r = {pad, pad, w - pad, pad + hdr_h};
    SetBkMode(s->preview_buf.dc, TRANSPARENT);
    SetTextColor(s->preview_buf.dc, rgb_of(pal.accent));
    DrawTextW(s->preview_buf.dc, tag, -1, &hdr_r, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(s->preview_buf.dc, old);
    DeleteObject(f_tag);

    HFONT f_dim = shelf_font_w(s->scale, 12.f, FW_BOLD);
    old = SelectObject(s->preview_buf.dc, f_dim);
    RECT dim_r = {pad, pad, MAXI(pad + 20, w - pad - (int)sz_tag.cx - shelf_px(s, 8.f)), pad + hdr_h};
    SetTextColor(s->preview_buf.dc, rgb_of(pal.text));
    DrawTextW(s->preview_buf.dc, dims, -1, &dim_r,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(s->preview_buf.dc, old);
    DeleteObject(f_dim);
    GdiFlush();

    /* Rounded inner well holding the scaled image. */
    int well_t = pad + hdr_h + hdr_gap;
    RECT well = {pad, well_t, w - pad, h - pad};
    float well_r = (float)shelf_px(s, 9.f);
    sdf_round_fill(&s->preview_buf, rc, (float)well.left, (float)well.top, (float)well.right, (float)well.bottom,
                   well_r, pal.card_bg, 255);

    int img_pad = shelf_px(s, 2.f);
    if (s->preview_w > 0 && s->preview_h > 0) {
        int dw = MINI(s->preview_w, MAXI(1, (well.right - well.left) - img_pad * 2));
        int dh = MINI(s->preview_h, MAXI(1, (well.bottom - well.top) - img_pad * 2));
        int dx = well.left + ((well.right - well.left) - dw) / 2;
        int dy = well.top + ((well.bottom - well.top) - dh) / 2;
        SetStretchBltMode(s->preview_buf.dc, HALFTONE);
        SetBrushOrgEx(s->preview_buf.dc, 0, 0, NULL);
        StretchBlt(s->preview_buf.dc, dx, dy, dw, dh, s->preview_img.dc, 0, 0,
                   s->preview_img.w, s->preview_img.h, SRCCOPY);
        GdiFlush();
    }

    sdf_round_mask_outside(&s->preview_buf, rc, (float)well.left, (float)well.top, (float)well.right,
                           (float)well.bottom, well_r, pal.bg);
    sdf_round_ring(&s->preview_buf, rc, (float)well.left, (float)well.top, (float)well.right,
                   (float)well.bottom, well_r, 1.f, pal.card_border, 255);

    float card_r = (float)shelf_px(s, 13.f);
    if (for_ulw) {
        sdf_outer_border_for_mask(&s->preview_buf, false, card_r, card_r, card_r, card_r, 1.f, pal.preview_border);
        sdf_apply_ulw_mask(&s->preview_buf, card_r, card_r, card_r, card_r);
    } else {
        sdf_round_ring(&s->preview_buf, rc, 0.f, 0.f, (float)w, (float)h, card_r, 1.f, pal.preview_border, 255);
    }
}

void shelf_preview_show(Shelf *s, int idx)
{
    if (!s->preview_hwnd || idx < 0 || idx >= s->count || s->drop_cue || s->dragging || s->in_menu) {
        shelf_preview_hide(s);
        return;
    }
    if (s->preview_idx == idx && IsWindowVisible(s->preview_hwnd) && s->preview_img.px)
        return;

    Img im = {0};
    if (!image_load(s->items[idx].path, &im)) {
        shelf_preview_hide(s);
        return;
    }
    img_destroy(&s->preview_img);
    s->preview_img = im;
    s->preview_orig_w = im.w;
    s->preview_orig_h = im.h;
    s->preview_idx = idx;

    shelf_sync_dwm(s);

    int work_w = s->work_rc.right - s->work_rc.left;
    int work_h = s->work_rc.bottom - s->work_rc.top;
    int max_w = MINI(shelf_px(s, 520.f), work_w * 70 / 100);
    int max_h = MINI(shelf_px(s, 380.f), work_h * 55 / 100);
    int pad = shelf_px(s, 10.f);
    int hdr_total = shelf_px(s, 20.f) + shelf_px(s, 8.f);
    int img_pad = shelf_px(s, 2.f);

    float sc = fminf(1.f, fminf((float)MAXI(64, max_w - (pad + img_pad) * 2) / (float)im.w,
                                (float)MAXI(64, max_h - pad * 2 - hdr_total - img_pad * 2) / (float)im.h));
    int dw = MAXI(32, (int)lroundf((float)im.w * sc));
    int dh = MAXI(32, (int)lroundf((float)im.h * sc));
    s->preview_w = dw;
    s->preview_h = dh;

    int win_w = MAXI(shelf_px(s, 180.f), dw + (pad + img_pad) * 2);
    int win_h = pad * 2 + hdr_total + dh + img_pad * 2;

    int x = CLAMPI(s->win_x + (s->items[idx].card_rc.left + s->items[idx].card_rc.right) / 2 - win_w / 2,
                   (int)s->work_rc.left + shelf_px(s, 8.f),
                   (int)s->work_rc.right - win_w - shelf_px(s, 8.f));
    int y = CLAMPI(s->win_y + s->bar_h + shelf_px(s, 8.f), (int)s->work_rc.top,
                   (int)s->work_rc.bottom - win_h - shelf_px(s, 8.f));

    s->preview_x = x;
    s->preview_y = y;
    s->preview_win_w = win_w;
    s->preview_win_h = win_h;

    shelf_preview_present(s);
    SetWindowPos(s->preview_hwnd, HWND_TOPMOST, x, y, win_w, win_h,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void shelf_preview_present(Shelf *s)
{
    if (!s->preview_hwnd || s->preview_win_w <= 0 || s->preview_win_h <= 0 || !s->preview_img.dc)
        return;
    shelf_sync_dwm(s);
    preview_render_buf(s, s->preview_win_w, s->preview_win_h, true);
    if (!s->preview_buf.dc)
        return;
    POINT dst = {s->preview_x, s->preview_y};
    POINT src = {0, 0};
    SIZE sz = {s->preview_win_w, s->preview_win_h};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(s->preview_hwnd, NULL, &dst, &sz, s->preview_buf.dc, &src, 0, &bf, ULW_ALPHA);
    ValidateRect(s->preview_hwnd, NULL);
}

void shelf_preview_paint(Shelf *s, HDC dst_dc)
{
    RECT rc;
    GetClientRect(s->preview_hwnd, &rc);
    int w = rc.right > 0 ? rc.right : s->preview_win_w;
    int h = rc.bottom > 0 ? rc.bottom : s->preview_win_h;
    if (w <= 0 || h <= 0 || !s->preview_img.dc)
        return;
    shelf_sync_dwm(s);
    preview_render_buf(s, w, h, dst_dc == NULL);
    if (dst_dc && s->preview_buf.dc)
        BitBlt(dst_dc, 0, 0, w, h, s->preview_buf.dc, 0, 0, SRCCOPY);
}
