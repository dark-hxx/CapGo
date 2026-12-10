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

static float sdf_box_dist(float x, float y, float cx, float cy, float hx, float hy, float radius)
{
    float qx = fabsf(x + 0.5f - cx) - (hx - radius);
    float qy = fabsf(y + 0.5f - cy) - (hy - radius);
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

static void sdf_round_shape(Img *buf, RECT clip, float l, float t, float r, float b, float radius,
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
    radius = CLAMPI(radius, 0.f, MINI(hx, hy));
    int a_max = CLAMPI(alpha, 0, 255);
    uint32_t rgb = col & 0xFFFFFFu;

    for (int y = y0; y < y1; y++) {
        uint32_t *row = buf->px + (size_t)y * (size_t)buf->w;
        for (int x = x0; x < x1; x++) {
            float d = sdf_box_dist((float)x, (float)y, cx, cy, hx, hy, radius);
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
    sdf_round_shape(buf, clip, l, t, r, b, radius, 0.f, col, alpha);
}

static void sdf_round_ring(Img *buf, RECT clip, float l, float t, float r, float b, float radius,
                           float width, uint32_t col, int alpha)
{
    if (width > 0.f)
        sdf_round_shape(buf, clip, l, t, r, b, radius, width, col, alpha);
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
            float d = sdf_box_dist((float)x, (float)y, cx, cy, hx, hy, radius);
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

int shelf_px(const Shelf *s, float v)
{
    return MAXI(1, (int)lroundf(v * s->scale));
}

static HFONT shelf_font_w(float s, float size, int weight)
{
    return CreateFontW(-(int)lroundf(size * s), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, T(FONT));
}

HFONT shelf_font(float s, float size)
{
    return shelf_font_w(s, size, FW_NORMAL);
}

void shelf_palette(bool dark, ShelfPalette *p)
{
    if (dark) {
        *p = (ShelfPalette){
            .bg = 0x1F2023,
            .border = 0x3A3C42,
            .divider = 0x303238,
            .header_pill = 0x2D2F35,
            .card_bg = 0x2A2B30,
            .card_well = 0x16171A,
            .card_shadow = 0x141518,
            .card_hover = 0x233142,
            .card_border = 0x3A3C42,
            .accent = 0x0A84FF,
            .accent_soft = 0x1C334D,
            .on_accent = 0xFFFFFF,
            .danger = 0xFF6961,
            .danger_soft = 0x3D2224,
            .text = 0xF5F5F7,
            .muted = 0x98989D,
            .overlay_bg = 0x141519,
            .overlay_fg = 0xFFFFFF,
        };
    } else {
        *p = (ShelfPalette){
            .bg = 0xF5F6F8,
            .border = 0xD8DCE3,
            .divider = 0xE6E8EE,
            .header_pill = 0xE8EBF0,
            .card_bg = 0xFFFFFF,
            .card_well = 0xEAECEF,
            .card_shadow = 0xDCE0E8,
            .card_hover = 0xF2F7FF,
            .card_border = 0xE1E4EB,
            .accent = 0x007AFF,
            .accent_soft = 0xE6F1FF,
            .on_accent = 0xFFFFFF,
            .danger = 0xE5484D,
            .danger_soft = 0xFCE8E8,
            .text = 0x1D1D1F,
            .muted = 0x6E6E73,
            .overlay_bg = 0x1C1D22,
            .overlay_fg = 0xFFFFFF,
        };
    }
}

void shelf_sync_dwm(Shelf *s)
{
    s->dark = theme_is_dark(s->theme);
    ShelfPalette pal;
    shelf_palette(s->dark, &pal);
    BOOL use_dark = s->dark ? TRUE : FALSE;
    COLORREF bc = rgb_of(pal.border);
    int mode = s->dark ? 1 : 0;

    if (s->hwnd && s->dwm_dark != mode) {
        DwmSetWindowAttribute(s->hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &use_dark, sizeof use_dark);
        DwmSetWindowAttribute(s->hwnd, DWMWA_BORDER_COLOR, &bc, sizeof bc);
        s->dwm_dark = mode;
    }
    if (s->preview_hwnd && s->preview_dwm_dark != mode) {
        DwmSetWindowAttribute(s->preview_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &use_dark, sizeof use_dark);
        DwmSetWindowAttribute(s->preview_hwnd, DWMWA_BORDER_COLOR, &bc, sizeof bc);
        s->preview_dwm_dark = mode;
    }
}

void shelf_layout(Shelf *s)
{
    s->scale = s->active_mon ? dpi_scale_of(s->active_mon) : 1.0f;
    if (s->scale < 1.0f)
        s->scale = 1.0f;
    shelf_sync_dwm(s);

    if (s->drop_cue) {
        s->bar_w = shelf_px(s, 300.f);
        s->bar_h = shelf_px(s, 52.f);
        s->scroll_x = s->max_scroll = 0;
        SetRectEmpty(&s->prev_rc);
        SetRectEmpty(&s->next_rc);
        SetRectEmpty(&s->btn_dir_rc);
        SetRectEmpty(&s->btn_clear_rc);
        SetRectEmpty(&s->btn_close_rc);
        return;
    }

    int pad_x = shelf_px(s, 12.f);
    int hdr_h = shelf_px(s, 34.f);
    int bsz = shelf_px(s, 24.f);
    int bgap = shelf_px(s, 4.f);
    int by = (hdr_h - bsz) / 2;

    int work_w = MAXI(400, s->work_rc.right - s->work_rc.left);
    int max_bar_w = MAXI(shelf_px(s, 360.f), work_w * 86 / 100);

    if (s->count <= 0) {
        s->bar_w = MINI(max_bar_w, shelf_px(s, 360.f));
        s->bar_h = shelf_px(s, 126.f);
        s->scroll_x = s->max_scroll = 0;
        SetRectEmpty(&s->prev_rc);
        SetRectEmpty(&s->next_rc);
    } else {
        int nav_w = shelf_px(s, 26.f);
        int card_w = shelf_px(s, 116.f);
        int card_h = shelf_px(s, 88.f);
        int gap = shelf_px(s, 10.f);
        int cards_top = shelf_px(s, 38.f);
        int bot_pad = shelf_px(s, 12.f);
        s->bar_h = cards_top + card_h + bot_pad;

        int content_w = s->count * card_w + (s->count - 1) * gap;
        int view_l;
        if (content_w + pad_x * 2 <= max_bar_w) {
            s->bar_w = MAXI(shelf_px(s, 320.f), content_w + pad_x * 2);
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
            int nav_h = shelf_px(s, 52.f);
            int nav_y = cards_top + (card_h - nav_h) / 2;
            s->prev_rc = (RECT){pad_x, nav_y, pad_x + nav_w, nav_y + nav_h};
            s->next_rc = (RECT){s->bar_w - pad_x - nav_w, nav_y, s->bar_w - pad_x, nav_y + nav_h};
        }

        int btn_sz = shelf_px(s, 20.f);
        int pgap = shelf_px(s, 2.f);
        int inset = shelf_px(s, 8.f);
        int py = cards_top + inset;
        for (int i = 0; i < s->count; i++) {
            int cx = view_l + i * (card_w + gap) - s->scroll_x;
            SetRect(&s->items[i].card_rc, cx, cards_top, cx + card_w, cards_top + card_h);
            int dl = cx + card_w - inset - btn_sz;
            SetRect(&s->items[i].del_rc, dl, py, dl + btn_sz, py + btn_sz);
            SetRect(&s->items[i].clip_rc, dl - pgap - btn_sz, py, dl - pgap, py + btn_sz);
        }
    }

    int rx = s->bar_w - pad_x;
    SetRect(&s->btn_close_rc, rx - bsz, by, rx, by + bsz);
    rx -= bsz + bgap;
    if (s->count > 0) {
        SetRect(&s->btn_clear_rc, rx - bsz, by, rx, by + bsz);
        rx -= bsz + bgap;
    } else {
        SetRectEmpty(&s->btn_clear_rc);
    }
    SetRect(&s->btn_dir_rc, rx - bsz, by, rx, by + bsz);
}

static void paint_hdr_btn(Shelf *s, const Surf *sf, RECT r, int icon, bool hovered, bool danger,
                          const ShelfPalette *pal)
{
    if (rect_empty(&r))
        return;
    if (hovered) {
        uint32_t bg = danger ? pal->danger_soft : pal->header_pill;
        sdf_round_fill(&s->buf, sf->clip, (float)r.left, (float)r.top, (float)r.right, (float)r.bottom,
                       (float)shelf_px(s, 6.f), bg, 255);
    }
    float isz = (float)shelf_px(s, 13.5f);
    uint32_t fg = hovered ? (danger ? pal->danger : pal->text) : pal->muted;
    d_icon(sf, icon, ((float)(r.left + r.right) - isz) * 0.5f,
           ((float)(r.top + r.bottom) - isz) * 0.5f, isz, fg);
}

static void paint_header(Shelf *s, const Surf *sf, RECT rc, const ShelfPalette *pal)
{
    int pad_x = shelf_px(s, 12.f);
    int hdr_h = shelf_px(s, 34.f);

    paint_hdr_btn(s, sf, s->btn_dir_rc, IC_FOLDER, s->hover_hdr == 1, false, pal);
    if (s->count > 0)
        paint_hdr_btn(s, sf, s->btn_clear_rc, IC_TRASH, s->hover_hdr == 2, true, pal);
    paint_hdr_btn(s, sf, s->btn_close_rc, IC_CLOSE, s->hover_hdr == 3, false, pal);

    float isz = (float)shelf_px(s, 14.f);
    d_icon(sf, IC_SHELF, (float)pad_x, ((float)hdr_h - isz) * 0.5f, isz, pal->accent);

    int title_x = pad_x + shelf_px(s, 20.f);
    int hdr_right = (s->btn_dir_rc.left > 0 ? s->btn_dir_rc.left : rc.right - pad_x) - shelf_px(s, 8.f);

    HFONT f_title = shelf_font_w(s->scale, 12.5f, FW_SEMIBOLD);
    HGDIOBJ old = SelectObject(s->buf.dc, f_title);
    const WCHAR *head = T(P_SHELF_HEAD);
    SIZE sz_t = {0};
    GetTextExtentPoint32W(s->buf.dc, head, lstrlenW(head), &sz_t);
    int title_w = MINI(sz_t.cx, MAXI(20, hdr_right - title_x));
    RECT tr = {title_x, 0, title_x + title_w, hdr_h};
    SetBkMode(s->buf.dc, TRANSPARENT);
    SetTextColor(s->buf.dc, rgb_of(pal->text));
    DrawTextW(s->buf.dc, head, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(s->buf.dc, old);
    DeleteObject(f_title);

    if (s->toast[0]) {
        HFONT f_toast = shelf_font_w(s->scale, 11.f, FW_SEMIBOLD);
        old = SelectObject(s->buf.dc, f_toast);
        SIZE sz_m = {0};
        GetTextExtentPoint32W(s->buf.dc, s->toast, lstrlenW(s->toast), &sz_m);
        int ic_t = shelf_px(s, 11.f);
        int pad_t = shelf_px(s, 8.f);
        int ic_gap = shelf_px(s, 5.f);
        int max_tw = MAXI(40, hdr_right - (title_x + title_w + shelf_px(s, 6.f)));
        if (max_tw < shelf_px(s, 72.f))
            max_tw = MAXI(40, hdr_right - title_x);
        int tw = MINI(max_tw, sz_m.cx + pad_t * 2 + ic_t + ic_gap);
        int th = shelf_px(s, 20.f);
        RECT mr = {hdr_right - tw, (hdr_h - th) / 2, hdr_right, (hdr_h + th) / 2};
        float r = (float)th * 0.5f;
        sdf_round_fill(&s->buf, sf->clip, (float)mr.left, (float)mr.top, (float)mr.right, (float)mr.bottom,
                       r, pal->accent_soft, 255);
        sdf_round_ring(&s->buf, sf->clip, (float)mr.left, (float)mr.top, (float)mr.right, (float)mr.bottom,
                       r, 1.f, pal->accent, 90);
        d_icon(sf, IC_OK, (float)(mr.left + pad_t), ((float)hdr_h - (float)ic_t) * 0.5f, (float)ic_t, pal->accent);
        RECT txt_r = {mr.left + pad_t + ic_t + ic_gap, mr.top, mr.right - pad_t, mr.bottom};
        SetTextColor(s->buf.dc, rgb_of(pal->accent));
        DrawTextW(s->buf.dc, s->toast, -1, &txt_r,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(s->buf.dc, old);
        DeleteObject(f_toast);
    } else if (s->count > 0) {
        WCHAR cnt[24];
        wsprintfW(cnt, L"%d / %d", s->count, s->max_items);
        HFONT f_cnt = shelf_font_w(s->scale, 10.5f, FW_SEMIBOLD);
        old = SelectObject(s->buf.dc, f_cnt);
        SIZE sz_c = {0};
        GetTextExtentPoint32W(s->buf.dc, cnt, lstrlenW(cnt), &sz_c);
        int pw = sz_c.cx + shelf_px(s, 12.f);
        int ph = shelf_px(s, 18.f);
        int px = title_x + title_w + shelf_px(s, 7.f);
        if (px + pw <= hdr_right) {
            RECT pr = {px, (hdr_h - ph) / 2, px + pw, (hdr_h + ph) / 2};
            sdf_round_fill(&s->buf, sf->clip, (float)pr.left, (float)pr.top, (float)pr.right, (float)pr.bottom,
                           (float)ph * 0.5f, pal->header_pill, 255);
            SetTextColor(s->buf.dc, rgb_of(pal->muted));
            DrawTextW(s->buf.dc, cnt, -1, &pr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        SelectObject(s->buf.dc, old);
        DeleteObject(f_cnt);
    }

    RECT div_rc = {pad_x, hdr_h - 1, rc.right - pad_x, hdr_h};
    GdiFlush();
    d_fill(sf, div_rc, pal->divider);
}

static void paint_nav_btn(Shelf *s, const Surf *sf, RECT r, bool left, bool enabled, bool hovered,
                          const ShelfPalette *pal)
{
    float rad = (float)shelf_px(s, 8.f);
    sdf_round_fill(&s->buf, sf->clip, (float)r.left, (float)r.top, (float)r.right, (float)r.bottom,
                   rad, hovered && enabled ? pal->card_hover : pal->card_bg, 255);
    sdf_round_ring(&s->buf, sf->clip, (float)r.left, (float)r.top, (float)r.right, (float)r.bottom,
                   rad, 1.f, hovered && enabled ? pal->accent : pal->card_border, 255);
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
    float card_r = (float)shelf_px(s, 9.5f);
    uint32_t surf_col = hov ? pal->card_hover : pal->card_bg;

    if (!s->dark)
        sdf_round_fill(&s->buf, sf->clip, (float)rc.left + 0.5f, (float)rc.top + 1.f,
                       (float)rc.right - 0.5f, (float)rc.bottom + 1.5f, card_r, pal->card_shadow, 175);

    sdf_round_fill(&s->buf, sf->clip, (float)rc.left, (float)rc.top, (float)rc.right, (float)rc.bottom,
                   card_r, surf_col, 255);

    int wpad = shelf_px(s, 5.f);
    RECT well = {rc.left + wpad, rc.top + wpad, rc.right - wpad, rc.bottom - wpad};
    float well_r = (float)shelf_px(s, 6.f);
    sdf_round_fill(&s->buf, sf->clip, (float)well.left, (float)well.top, (float)well.right, (float)well.bottom,
                   well_r, pal->card_well, 255);

    int inner_w = well.right - well.left;
    int inner_h = well.bottom - well.top;
    if (it->thumb_ready && it->thumb.dc && inner_w > 0 && inner_h > 0) {
        int tw = it->thumb_w, th = it->thumb_h;
        float sc = fminf((float)inner_w / (float)MAXI(1, tw), (float)inner_h / (float)MAXI(1, th));
        if (sc > 1.f)
            sc = 1.f;
        int dw = MAXI(1, (int)lroundf((float)tw * sc));
        int dh = MAXI(1, (int)lroundf((float)th * sc));
        int dx = well.left + (inner_w - dw) / 2;
        int dy = well.top + (inner_h - dh) / 2;
        SetStretchBltMode(s->buf.dc, HALFTONE);
        SetBrushOrgEx(s->buf.dc, 0, 0, NULL);
        StretchBlt(s->buf.dc, dx, dy, dw, dh, it->thumb.dc, 0, 0, tw, th, SRCCOPY);
        GdiFlush();
    }

    sdf_round_mask_outside(&s->buf, sf->clip, (float)well.left, (float)well.top, (float)well.right,
                           (float)well.bottom, well_r, surf_col);
    sdf_round_ring(&s->buf, sf->clip, (float)well.left, (float)well.top, (float)well.right,
                   (float)well.bottom, well_r, 1.f, pal->card_border, 130);

    sdf_round_ring(&s->buf, sf->clip, (float)rc.left, (float)rc.top, (float)rc.right, (float)rc.bottom,
                   card_r, hov ? 1.5f : 1.f, hov ? pal->accent : pal->card_border, 255);

    if (hov) {
        int ppad = shelf_px(s, 2.f);
        RECT pill = {it->clip_rc.left - ppad, it->clip_rc.top - ppad,
                     it->del_rc.right + ppad, it->del_rc.bottom + ppad};
        sdf_round_fill(&s->buf, sf->clip, (float)pill.left, (float)pill.top, (float)pill.right,
                       (float)pill.bottom, (float)shelf_px(s, 5.5f), pal->overlay_bg, 212);

        float btn_r = (float)shelf_px(s, 4.f);
        if (s->hover_clip)
            sdf_round_fill(&s->buf, sf->clip, (float)it->clip_rc.left, (float)it->clip_rc.top,
                           (float)it->clip_rc.right, (float)it->clip_rc.bottom, btn_r, pal->accent, 248);
        float p_isz = (float)shelf_px(s, 11.5f);
        d_icon(sf, IC_PIN, ((float)(it->clip_rc.left + it->clip_rc.right) - p_isz) * 0.5f,
               ((float)(it->clip_rc.top + it->clip_rc.bottom) - p_isz) * 0.5f, p_isz,
               s->hover_clip ? pal->overlay_fg : 0xEFEFEFu);

        if (s->hover_del)
            sdf_round_fill(&s->buf, sf->clip, (float)it->del_rc.left, (float)it->del_rc.top,
                           (float)it->del_rc.right, (float)it->del_rc.bottom, btn_r, pal->danger, 248);
        float d_isz = (float)shelf_px(s, 10.5f);
        d_icon(sf, IC_CLOSE, ((float)(it->del_rc.left + it->del_rc.right) - d_isz) * 0.5f,
               ((float)(it->del_rc.top + it->del_rc.bottom) - d_isz) * 0.5f, d_isz,
               s->hover_del ? pal->overlay_fg : 0xEFEFEFu);

        if (it->orig_w > 0 && it->orig_h > 0) {
            WCHAR dim[32];
            wsprintfW(dim, L"%d\x00D7%d", it->orig_w, it->orig_h);
            HFONT f = shelf_font_w(s->scale, 10.f, FW_SEMIBOLD);
            HGDIOBJ old = SelectObject(s->buf.dc, f);
            SIZE sz = {0};
            GetTextExtentPoint32W(s->buf.dc, dim, lstrlenW(dim), &sz);
            int bw = MINI(inner_w - shelf_px(s, 8.f), sz.cx + shelf_px(s, 10.f));
            int bh = shelf_px(s, 17.f);
            int bl = well.left + shelf_px(s, 4.f);
            int bb = well.bottom - shelf_px(s, 4.f);
            RECT br = {bl, bb - bh, bl + bw, bb};
            sdf_round_fill(&s->buf, sf->clip, (float)br.left, (float)br.top, (float)br.right, (float)br.bottom,
                           (float)shelf_px(s, 4.5f), pal->overlay_bg, 190);
            SetBkMode(s->buf.dc, TRANSPARENT);
            SetTextColor(s->buf.dc, rgb_of(pal->overlay_fg));
            DrawTextW(s->buf.dc, dim, -1, &br, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(s->buf.dc, old);
            DeleteObject(f);
            GdiFlush();
        }
    }
}

void shelf_paint(Shelf *s, HDC dst_dc)
{
    RECT rc;
    GetClientRect(s->hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0)
        return;
    shelf_sync_dwm(s);
    if (s->buf.w != rc.right || s->buf.h != rc.bottom) {
        img_destroy(&s->buf);
        img_create(&s->buf, rc.right, rc.bottom);
    }
    if (!s->buf.px)
        return;

    ShelfPalette pal;
    shelf_palette(s->dark, &pal);
    Surf sf = surf_img(&s->buf, 0, 0);

    if (s->drop_cue) {
        d_fill(&sf, rc, pal.accent_soft);
        if (!s->win11_round)
            d_frame(&sf, rc, 1, pal.accent);
        float ins = (float)shelf_px(s, 4.f);
        sdf_round_ring(&s->buf, rc, ins, ins, (float)rc.right - ins, (float)rc.bottom - ins,
                       (float)shelf_px(s, 9.f), 1.5f, pal.accent, 210);
        float b_r = (float)shelf_px(s, 14.f);
        float b_cx = (float)shelf_px(s, 28.f);
        float b_cy = (float)rc.bottom * 0.5f;
        d_disc(&sf, b_cx, b_cy, b_r, pal.accent, 255);
        float isz = (float)shelf_px(s, 15.f);
        d_icon(&sf, IC_SHELF, b_cx - isz * 0.5f, b_cy - isz * 0.5f, isz, pal.on_accent);
        HFONT f = shelf_font_w(s->scale, 13.f, FW_SEMIBOLD);
        HGDIOBJ old = SelectObject(s->buf.dc, f);
        SetBkMode(s->buf.dc, TRANSPARENT);
        SetTextColor(s->buf.dc, rgb_of(pal.text));
        RECT tr = {shelf_px(s, 52.f), 0, rc.right - shelf_px(s, 14.f), rc.bottom};
        DrawTextW(s->buf.dc, T(SH_DROP_HINT), -1, &tr,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(s->buf.dc, old);
        DeleteObject(f);
        BitBlt(dst_dc, 0, 0, rc.right, rc.bottom, s->buf.dc, 0, 0, SRCCOPY);
        return;
    }

    d_fill(&sf, rc, pal.bg);
    if (!s->win11_round)
        d_frame(&sf, rc, 1, pal.border);

    paint_header(s, &sf, rc, &pal);

    int hdr_h = shelf_px(s, 34.f);
    int pad_x = shelf_px(s, 12.f);

    if (s->count == 0) {
        RECT ecard = {pad_x, hdr_h + shelf_px(s, 10.f), rc.right - pad_x, rc.bottom - pad_x};
        float er = (float)shelf_px(s, 9.f);
        sdf_round_fill(&s->buf, rc, (float)ecard.left, (float)ecard.top, (float)ecard.right, (float)ecard.bottom,
                       er, pal.card_bg, 255);
        sdf_round_ring(&s->buf, rc, (float)ecard.left, (float)ecard.top, (float)ecard.right, (float)ecard.bottom,
                       er, 1.f, pal.card_border, 255);
        float badge_r = (float)shelf_px(s, 17.f);
        float badge_cx = (float)ecard.left + (float)shelf_px(s, 30.f);
        float badge_cy = (float)(ecard.top + ecard.bottom) * 0.5f;
        d_disc(&sf, badge_cx, badge_cy, badge_r, pal.accent_soft, 255);
        float isz = (float)shelf_px(s, 16.f);
        d_icon(&sf, IC_SHELF, badge_cx - isz * 0.5f, badge_cy - isz * 0.5f, isz, pal.accent);

        HFONT f = shelf_font(s->scale, 12.f);
        HGDIOBJ old = SelectObject(s->buf.dc, f);
        SetBkMode(s->buf.dc, TRANSPARENT);
        SetTextColor(s->buf.dc, rgb_of(pal.muted));
        RECT tr = {ecard.left + shelf_px(s, 58.f), ecard.top + shelf_px(s, 6.f),
                   ecard.right - shelf_px(s, 12.f), ecard.bottom - shelf_px(s, 6.f)};
        RECT calc = tr;
        int th = DrawTextW(s->buf.dc, T(SH_EMPTY), -1, &calc, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
        int ty = tr.top + MAXI(0, ((tr.bottom - tr.top) - th) / 2);
        RECT dr = {tr.left, ty, tr.right, tr.bottom};
        DrawTextW(s->buf.dc, T(SH_EMPTY), -1, &dr, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(s->buf.dc, old);
        DeleteObject(f);
    } else {
        int view_l = s->max_scroll > 0 ? s->prev_rc.right + shelf_px(s, 8.f) : shelf_px(s, 8.f);
        int view_r = s->max_scroll > 0 ? s->next_rc.left - shelf_px(s, 8.f) : rc.right - shelf_px(s, 8.f);
        Surf card_sf = sf;
        card_sf.clip = (RECT){view_l, hdr_h, view_r, rc.bottom};
        int saved = SaveDC(s->buf.dc);
        IntersectClipRect(s->buf.dc, view_l, hdr_h, view_r, rc.bottom);
        for (int i = 0; i < s->count; i++)
            paint_card(s, &card_sf, i, &pal);
        RestoreDC(s->buf.dc, saved);

        if (s->max_scroll > 0) {
            paint_nav_btn(s, &sf, s->prev_rc, true, s->scroll_x > 0, s->hover_nav < 0, &pal);
            paint_nav_btn(s, &sf, s->next_rc, false, s->scroll_x < s->max_scroll, s->hover_nav > 0, &pal);
        }
    }

    BitBlt(dst_dc, 0, 0, rc.right, rc.bottom, s->buf.dc, 0, 0, SRCCOPY);
}

/* ---- hover preview window ------------------------------------------------ */

void shelf_preview_hide(Shelf *s)
{
    s->preview_idx = -1;
    if (s->preview_hwnd && IsWindowVisible(s->preview_hwnd))
        ShowWindow(s->preview_hwnd, SW_HIDE);
    img_destroy(&s->preview_img);
    s->preview_w = s->preview_h = s->preview_orig_w = s->preview_orig_h = 0;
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
    int max_h = MINI(shelf_px(s, 360.f), work_h * 55 / 100);
    int pad = shelf_px(s, 8.f);
    int foot = shelf_px(s, 26.f);

    float sc = fminf(1.f, fminf((float)MAXI(64, max_w - pad * 2) / (float)im.w,
                                (float)MAXI(64, max_h - pad - foot) / (float)im.h));
    int dw = MAXI(32, (int)lroundf((float)im.w * sc));
    int dh = MAXI(32, (int)lroundf((float)im.h * sc));
    s->preview_w = dw;
    s->preview_h = dh;

    int win_w = MAXI(shelf_px(s, 112.f), dw + pad * 2);
    int win_h = dh + pad + foot;

    RECT wr;
    GetWindowRect(s->hwnd, &wr);
    RECT cr = s->items[idx].card_rc;
    int anchor_x = wr.left + (cr.left + cr.right) / 2;
    int x = CLAMPI(anchor_x - win_w / 2, (int)s->work_rc.left + shelf_px(s, 8.f),
                   (int)s->work_rc.right - win_w - shelf_px(s, 8.f));
    int y = CLAMPI(wr.bottom + shelf_px(s, 8.f), (int)s->work_rc.top,
                   (int)s->work_rc.bottom - win_h - shelf_px(s, 8.f));

    SetWindowPos(s->preview_hwnd, HWND_TOPMOST, x, y, win_w, win_h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(s->preview_hwnd, NULL, FALSE);
    UpdateWindow(s->preview_hwnd);
}

void shelf_preview_paint(Shelf *s, HDC dst_dc)
{
    RECT rc;
    GetClientRect(s->preview_hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0 || !s->preview_img.dc)
        return;

    shelf_sync_dwm(s);

    Img tmp = {0};
    if (!img_create(&tmp, rc.right, rc.bottom))
        return;

    ShelfPalette pal;
    shelf_palette(s->dark, &pal);
    Surf sf = surf_img(&tmp, 0, 0);
    d_fill(&sf, rc, pal.bg);
    if (!s->win11_round)
        d_frame(&sf, rc, 1, pal.border);

    int pad = shelf_px(s, 8.f);
    int dx = (rc.right - s->preview_w) / 2;
    RECT well = {dx, pad, dx + s->preview_w, pad + s->preview_h};
    float well_r = (float)shelf_px(s, 7.f);
    sdf_round_fill(&tmp, rc, (float)well.left, (float)well.top, (float)well.right, (float)well.bottom,
                   well_r, pal.card_well, 255);

    SetStretchBltMode(tmp.dc, HALFTONE);
    SetBrushOrgEx(tmp.dc, 0, 0, NULL);
    StretchBlt(tmp.dc, dx, pad, s->preview_w, s->preview_h, s->preview_img.dc, 0, 0,
               s->preview_img.w, s->preview_img.h, SRCCOPY);
    GdiFlush();

    sdf_round_mask_outside(&tmp, rc, (float)well.left, (float)well.top, (float)well.right, (float)well.bottom,
                           well_r, pal.bg);
    sdf_round_ring(&tmp, rc, (float)well.left, (float)well.top, (float)well.right, (float)well.bottom,
                   well_r, 1.f, pal.card_border, 150);

    WCHAR meta[48];
    wsprintfW(meta, L"%d \x00D7 %d", s->preview_orig_w, s->preview_orig_h);
    HFONT f = shelf_font_w(s->scale, 11.f, FW_SEMIBOLD);
    HGDIOBJ old = SelectObject(tmp.dc, f);
    SetBkMode(tmp.dc, TRANSPARENT);
    SetTextColor(tmp.dc, rgb_of(pal.muted));
    RECT mr = {pad, pad + s->preview_h + shelf_px(s, 2.f), rc.right - pad, rc.bottom - shelf_px(s, 4.f)};
    DrawTextW(tmp.dc, meta, -1, &mr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(tmp.dc, old);
    DeleteObject(f);

    BitBlt(dst_dc, 0, 0, rc.right, rc.bottom, tmp.dc, 0, 0, SRCCOPY);
    img_destroy(&tmp);
}
