#include "ripple.h"
/* Preferences owns one palette, one active ink animation and no idle timer.
 * The sidebar uses the same 24x24 Lucide outline icons as the capture toolbar
 * and a tinted selection pill with an accent bar; cards group controls on a
 * light canvas with switches and popup buttons. High contrast keeps system colors. */
typedef struct {
    DWORD *px;  /* top-down 32-bit pixels */
    int w, h;
    int ox, oy; /* the drawing coordinate of px[0] */
} Pix;
enum { LOOK_PLAIN, LOOK_LINK, LOOK_BOX, LOOK_MUTED, LOOK_PRIMARY, LOOK_DANGER, LOOK_DISCLOSE, LOOK_CHIP,
       LOOK_WELL_TEXT, LOOK_WELL_MUTED, LOOK_ICON }; /* GWLP_USERDATA of a preference control */
static const WCHAR kTextWidth[] = L"CapGo.text.width"; /* a switch's label, when its help button follows it */
static const WCHAR kRowIcon[] = L"CapGo.row.icon";     /* optional 1-based tool/agent icon on a switch row */
static const WCHAR kExpanded[] = L"CapGo.expanded";    /* non-null when a disclosure button is expanded */
static struct {
    COLORREF paper, rail, ink, slate, muted, field, well, selected, card, line, hairline, accent, sel_accent, on_accent, off, danger, nav_icon, chip_done_bg, chip_done_fg;
    HBRUSH paper_brush, rail_brush, field_brush, card_brush, well_brush;
    HDC button_dc;
    HBITMAP button_bitmap;
    DWORD *button_bits;
    int button_w, button_h;
    Pix pix; /* where owner drawing lands now */
    bool painting;
    HFONT title, brand, heading, body, nav_sel, small, small_sel, mono;
    HWND wave, hover, flip, well_hover, well_error;
    Ripple ripple;
    double last_ink, flip_began;
    bool motion, high, dark, key_focus;
} style;
/* Sidebar icons share the same Lucide outline set as the capture toolbar. */
static const int kPageIcon[PG_COUNT] = {
    [PG_GENERAL] = IC_SLIDERS,   [PG_CAPTURE] = IC_CAPTURE, [PG_TOOLBAR] = IC_PEN,   [PG_PIN] = IC_PIN,
    [PG_RECORD] = IC_VIDEO,      [PG_PICKER] = IC_EYEDROPPER, [PG_OCR] = IC_OCR,     [PG_TRANSLATE] = IC_TRANSLATE,
    [PG_AGENT] = IC_AGENT,       [PG_HOTKEYS] = IC_KEYBOARD,  [PG_ABOUT] = IC_INFO,
};
_Static_assert(COUNTOF(kPageIcon) == PG_COUNT, "one icon per page");
static COLORREF ground(HWND h); /* the color a control stands on (preferences_pages.inc) */
static void paint_deck(HWND page, HDC dc); /* the canvas and cards of a page (preferences_pages.inc) */

static int dip(HWND h, int value)
{
    return MulDiv(value, GetDpiForWindow(h), 96);
}
static COLORREF tone(COLORREF a, COLORREF b, int alpha)
{
    return RGB((GetRValue(a) * (255 - alpha) + GetRValue(b) * alpha) / 255,
               (GetGValue(a) * (255 - alpha) + GetGValue(b) * alpha) / 255,
               (GetBValue(a) * (255 - alpha) + GetBValue(b) * alpha) / 255);
}
static void pref_palette(void)
{
    HIGHCONTRASTW hc = {sizeof hc};
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0);
    style.high = (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
    style.motion = ripple_motion();
    bool dark = S.cfg.theme == THEME_DARK;
    if (S.cfg.theme == THEME_AUTO) {
        typedef LSTATUS(WINAPI * GetValue)(HKEY, LPCWSTR, LPCWSTR, DWORD, LPDWORD, PVOID, LPDWORD);
        GetValue get = (GetValue)(void *)GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), "RegGetValueW");
        DWORD light = 1, n = sizeof light;
        if (get && !get(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                        L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &light, &n))
            dark = !light;
    }
    style.dark = dark && !style.high;
    if (style.high) {
        style.paper = style.card = style.field = style.well = GetSysColor(COLOR_WINDOW);
        style.rail = GetSysColor(COLOR_BTNFACE);
        style.ink = style.slate = style.nav_icon = GetSysColor(COLOR_WINDOWTEXT);
        style.muted = style.line = style.hairline = style.off = GetSysColor(COLOR_GRAYTEXT);
        style.accent = style.selected = style.chip_done_bg = GetSysColor(COLOR_HIGHLIGHT);
        style.sel_accent = style.on_accent = style.chip_done_fg = GetSysColor(COLOR_HIGHLIGHTTEXT);
        style.danger = style.ink;
    } else if (dark) {
        style.rail = RGB(11, 17, 32);
        style.paper = RGB(15, 23, 42);
        style.card = RGB(30, 41, 59);
        style.line = RGB(51, 65, 85);
        style.hairline = RGB(40, 53, 72);
        style.field = RGB(42, 55, 76);
        style.well = RGB(19, 28, 46);
        style.off = RGB(71, 85, 105);
        style.ink = RGB(248, 250, 252);
        style.slate = RGB(248, 250, 252);
        style.muted = RGB(148, 163, 184);
        style.nav_icon = RGB(148, 163, 184);
        style.accent = RGB(37, 99, 235);
        style.selected = RGB(23, 43, 77);
        style.sel_accent = RGB(96, 165, 250);
        style.on_accent = RGB(255, 255, 255);
        style.danger = RGB(248, 113, 113);
        style.chip_done_bg = RGB(29, 58, 114);
        style.chip_done_fg = RGB(147, 197, 253);
    } else {
        style.rail = RGB(237, 237, 240);
        style.paper = RGB(245, 245, 247);
        style.card = RGB(255, 255, 255);
        style.line = RGB(229, 229, 234);
        style.hairline = RGB(242, 242, 247);
        style.field = RGB(242, 242, 247);
        style.well = RGB(250, 250, 252);
        style.off = RGB(209, 213, 219);
        style.ink = RGB(29, 29, 31);
        style.slate = RGB(15, 23, 42);
        style.muted = RGB(110, 110, 115);
        style.nav_icon = RGB(71, 85, 105);
        style.accent = RGB(0, 122, 255);
        style.selected = RGB(220, 232, 248);
        style.sel_accent = RGB(0, 95, 184);
        style.on_accent = RGB(255, 255, 255);
        style.danger = RGB(215, 0, 21);
        style.chip_done_bg = RGB(239, 246, 255);
        style.chip_done_fg = RGB(29, 78, 216);
    }
    HBRUSH *brushes[] = {&style.paper_brush, &style.rail_brush, &style.field_brush, &style.card_brush, &style.well_brush};
    COLORREF colors[] = {style.paper, style.rail, style.field, style.card, style.well};
    for (int i = 0; i < COUNTOF(brushes); i++) {
        if (*brushes[i])
            DeleteObject(*brushes[i]);
        *brushes[i] = CreateSolidBrush(colors[i]);
    }
    BOOL use_dark = dark && !style.high;
    DwmSetWindowAttribute(S.dlg, 20, &use_dark, sizeof use_dark);
    COLORREF caption = style.high ? 0xFFFFFFFF : style.rail; /* DWMWA_CAPTION_COLOR (Windows 11); default in high contrast */
    DwmSetWindowAttribute(S.dlg, 35, &caption, sizeof caption);
}
static void pref_fonts(HWND h)
{
    HFONT base = (HFONT)SendMessageW(h, WM_GETFONT, 0, 0);
    LOGFONTW lf = {0};
    if (base)
        GetObjectW(base, sizeof lf, &lf);
    lstrcpynW(lf.lfFaceName, T(FONT), LF_FACESIZE);
    lf.lfQuality = CLEARTYPE_QUALITY;
    lf.lfHeight = -dip(h, 14);
    lf.lfWeight = FW_NORMAL;
    if (style.body)
        DeleteObject(style.body);
    style.body = CreateFontIndirectW(&lf);
    lf.lfWeight = FW_SEMIBOLD;
    if (style.nav_sel)
        DeleteObject(style.nav_sel);
    style.nav_sel = CreateFontIndirectW(&lf);
    lf.lfHeight = -dip(h, 13);
    if (style.heading)
        DeleteObject(style.heading);
    style.heading = CreateFontIndirectW(&lf);
    lf.lfWeight = FW_BOLD;
    if (style.brand)
        DeleteObject(style.brand);
    style.brand = CreateFontIndirectW(&lf);
    lf.lfHeight = -dip(h, 24);
    if (style.title)
        DeleteObject(style.title);
    style.title = CreateFontIndirectW(&lf);
    lf.lfHeight = -dip(h, 12);
    lf.lfWeight = FW_NORMAL;
    if (style.small)
        DeleteObject(style.small);
    style.small = CreateFontIndirectW(&lf);
    lf.lfWeight = FW_SEMIBOLD;
    if (style.small_sel)
        DeleteObject(style.small_sel);
    style.small_sel = CreateFontIndirectW(&lf);
    LOGFONTW mlf = lf;
    lstrcpynW(mlf.lfFaceName, L"Consolas", LF_FACESIZE);
    mlf.lfHeight = -dip(h, 13);
    mlf.lfWeight = FW_NORMAL;
    if (style.mono)
        DeleteObject(style.mono);
    style.mono = CreateFontIndirectW(&mlf);
}
/* GDI's rounded rectangle, for what is not composed (the scroll bar's thumb). */
static void shape(HDC dc, RECT r, int radius, COLORREF color)
{
    HGDIOBJ pen = SelectObject(dc, GetStockObject(NULL_PEN)), brush = SelectObject(dc, GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc, color);
    RoundRect(dc, r.left, r.top, r.right + 1, r.bottom + 1, radius, radius);
    SelectObject(dc, brush);
    SelectObject(dc, pen);
}

/* ---- antialiased shapes, straight into the pixels being composed ---- */

static DWORD dib_color(COLORREF c)
{
    return (DWORD)GetRValue(c) << 16 | (DWORD)GetGValue(c) << 8 | GetBValue(c);
}
static COLORREF ref_color(DWORD d)
{
    return RGB(d >> 16 & 255, d >> 8 & 255, d & 255);
}
static void px_put(DWORD *d, COLORREF c, float coverage)
{
    if (coverage >= .999f)
        *d = dib_color(c);
    else if (coverage > .002f)
        *d = dib_color(tone(ref_color(*d), c, (int)(coverage * 255.f + .5f)));
}
/* A rounded rectangle by its signed distance: corners are smooth at any radius. With a
 * ring width, only the band of that width inside its edge. */
static void px_shape(float l, float t, float r, float b, float radius, float ring, COLORREF c)
{
    const Pix *p = &style.pix;
    if (!p->px || r <= l || b <= t)
        return;
    GdiFlush();
    float cx = (l + r) * .5f, cy = (t + b) * .5f, hw = (r - l) * .5f, hh = (b - t) * .5f;
    radius = CLAMPI(radius, 0.f, MINI(hw, hh));
    int x0 = MAXI(p->ox, (int)l - 1), y0 = MAXI(p->oy, (int)t - 1);
    int x1 = MINI(p->ox + p->w, (int)r + 1), y1 = MINI(p->oy + p->h, (int)b + 1);
    for (int y = y0; y < y1; y++) {
        float qy = fabsf(y + .5f - cy) - (hh - radius);
        DWORD *row = p->px + (size_t)(y - p->oy) * p->w - p->ox;
        for (int x = x0; x < x1; x++) {
            float qx = fabsf(x + .5f - cx) - (hw - radius), d;
            if (qx <= 0.f && qy <= 0.f)
                d = MAXI(qx, qy) - radius;
            else {
                float ax = MAXI(qx, 0.f), ay = MAXI(qy, 0.f);
                d = sqrtf(ax * ax + ay * ay) - radius;
            }
            float cover = CLAMPI(.5f - d, 0.f, 1.f);
            if (ring > 0.f)
                cover -= CLAMPI(.5f - d - ring, 0.f, 1.f);
            px_put(row + x, c, cover);
        }
    }
}
static void px_round(float l, float t, float r, float b, float radius, COLORREF c)
{
    px_shape(l, t, r, b, radius, 0.f, c);
}
/* Keyboard focus: a ring in the accent, subtle and crisp. */
static void focus_ring(HWND h, HDC dc, RECT box, int radius, COLORREF c)
{
    if (!style.pix.px) {
        DrawFocusRect(dc, &box);
        return;
    }
    float w = MAXI(1.5f, dip(h, 15) / 10.f);
    px_shape((float)box.left, (float)box.top, (float)box.right, (float)box.bottom, (float)radius, w, c);
}
/* A stroke with round ends from a to b, w wide. */
static void px_line(float ax, float ay, float bx, float by, float w, COLORREF c)
{
    const Pix *p = &style.pix;
    if (!p->px)
        return;
    GdiFlush();
    float half = w * .5f, dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
    int x0 = MAXI(p->ox, (int)(MINI(ax, bx) - half) - 1), y0 = MAXI(p->oy, (int)(MINI(ay, by) - half) - 1);
    int x1 = MINI(p->ox + p->w, (int)(MAXI(ax, bx) + half) + 2);
    int y1 = MINI(p->oy + p->h, (int)(MAXI(ay, by) + half) + 2);
    for (int y = y0; y < y1; y++) {
        DWORD *row = p->px + (size_t)(y - p->oy) * p->w - p->ox;
        for (int x = x0; x < x1; x++) {
            float qx = x + .5f - ax, qy = y + .5f - ay;
            float k = len2 > 0.f ? CLAMPI((qx * dx + qy * dy) / len2, 0.f, 1.f) : 0.f;
            qx -= k * dx;
            qy -= k * dy;
            px_put(row + x, c, CLAMPI(half + .5f - sqrtf(qx * qx + qy * qy), 0.f, 1.f));
        }
    }
}
static void px_check(RECT box, float w, COLORREF c) /* a check mark filling box */
{
    float l = (float)box.left, t = (float)box.top, s = (float)(box.right - box.left);
    px_line(l + s * .14f, t + s * .54f, l + s * .40f, t + s * .78f, w, c);
    px_line(l + s * .40f, t + s * .78f, l + s * .88f, t + s * .24f, w, c);
}
static void px_chevrons(HWND h, int cx, int cy, COLORREF c) /* the up and down marks of a popup button */
{
    float d = (float)dip(h, 3), g = (float)dip(h, 2), w = MAXI(1.f, dip(h, 15) / 10.f);
    px_line(cx - d, cy - g, (float)cx, cy - g - d, w, c);
    px_line((float)cx, cy - g - d, cx + d, cy - g, w, c);
    px_line(cx - d, cy + g, (float)cx, cy + g + d, w, c);
    px_line((float)cx, cy + g + d, cx + d, cy + g, w, c);
}

static void start_wave(HWND h, int x, int y)
{
    if (!style.motion || !IsWindowEnabled(h))
        return;
    HWND old = style.wave;
    style.wave = h;
    style.ripple.point = (POINT){x, y};
    style.last_ink = style.ripple.began = now_ms();
    if (old && old != h)
        InvalidateRect(old, NULL, FALSE);
    if (!SetTimer(S.dlg, PREF_WAVE_TIMER, USER_TIMER_MINIMUM, NULL))
        style.wave = NULL;
    InvalidateRect(h, NULL, FALSE);
}
static void ink_wave(HWND h, HDC dc, RECT box, COLORREF bg)
{
    if (h != style.wave || h == style.flip)
        return;
    style.last_ink = now_ms();
    double progress = (style.last_ink - style.ripple.began) / RIPPLE_MS;
    if (progress < 0.0 || progress >= 1.0)
        return;
    double left = 1.0 - progress;
    int alpha = (int)(30.0 * left + .5);
    int dx = MAXI(style.ripple.point.x - box.left, box.right - style.ripple.point.x);
    int dy = MAXI(style.ripple.point.y - box.top, box.bottom - style.ripple.point.y);
    int radius = 1 + (int)(sqrt((double)dx * dx + (double)dy * dy) * (1.0 - left * left));
    ripple_ellipse(dc, box, 0, dip(h, 7), style.ripple.point, radius, tone(bg, style.ink, alpha));
}
/* Render a toolbar-style Lucide outline icon straight into the composed surface, centered vertically in box. */
static void pref_icon(RECT box, int icon, COLORREF fg)
{
    const Pix *p = &style.pix;
    int side = box.right - box.left;
    if (!p->px || side < 1)
        return;
    GdiFlush();
    Surf s = {(uint32_t *)p->px, p->w, p->ox, p->oy, {p->ox, p->oy, p->ox + p->w, p->oy + p->h}};
    float top = (box.top + box.bottom - side) * 0.5f;
    d_icon(&s, icon, (float)box.left, top, (float)side, dib_color(fg));
}

static void skill_chip_labels(WCHAR *done, int done_cap, WCHAR *todo, int todo_cap)
{
    if (done && done_cap > 0) {
        const WCHAR *src = T(AG_SKILL_COUNT);
        const WCHAR *pct = wcschr(src, L'%');
        int n = pct ? (int)(pct - src) : lstrlenW(src);
        n = MINI(n, done_cap - 1);
        if (n > 0)
            memcpy(done, src, (size_t)n * sizeof(WCHAR));
        done[n > 0 ? n : 0] = 0;
        while (n > 0 && (done[n - 1] == L' ' || done[n - 1] == L':' || done[n - 1] == L'\xFF1A'))
            done[--n] = 0;
    }
    if (todo && todo_cap > 0) {
        static const WCHAR *const seps[] = {L"\x5E76", L"\x4E26", L" and ", L"\x3057\x3066", L" \xBC0F ", L" et ", L" und ", L" e "};
        const WCHAR *src = T(O_INSTALL_BTN), *picked = NULL;
        for (int i = 0; i < COUNTOF(seps); i++) {
            const WCHAR *hit = wcsstr(src, seps[i]);
            if (hit) {
                picked = hit + lstrlenW(seps[i]);
                break;
            }
        }
        if (picked && *picked) {
            lstrcpynW(todo, picked, todo_cap);
            if (todo[0] >= L'a' && todo[0] <= L'z')
                todo[0] -= L'a' - L'A';
        } else {
            lstrcpynW(todo, T(AG_INSTALL_ALL), todo_cap);
        }
    }
}

static bool is_switch(HWND h)
{
    int look = (int)GetWindowLongPtrW(h, GWLP_USERDATA);
    return ((DWORD)GetWindowLongPtrW(h, GWL_STYLE) & BS_TYPEMASK) == BS_AUTOCHECKBOX &&
           look != LOOK_BOX && look != LOOK_CHIP;
}
/* On the right of the row: an accent track when on, a gray one when off, and a white knob
 * that slides between them once the value changed. */
static void draw_switch(HWND h, RECT r, bool on, bool enabled, COLORREF bg)
{
    float w = (float)dip(h, 38), ht = (float)dip(h, 22);
    float x = r.right - w, y = (float)((r.top + r.bottom - (int)ht) / 2);
    double t = on ? 1.0 : 0.0;
    if (h == style.flip) {
        double k = (now_ms() - style.flip_began) / 150.0;
        if (k >= 0.0 && k < 1.0) {
            k = k * (2.0 - k);
            t = on ? k : 1.0 - k;
        }
    }
    COLORREF track = tone(style.off, style.accent, (int)(t * 255.0 + .5));
    if (!enabled)
        track = tone(track, bg, 110);
    px_round(x, y, x + w, y + ht, ht / 2.f, track);
    if (style.high)
        px_shape(x, y, x + w, y + ht, ht / 2.f, 1.f, style.ink);
    float m = (float)dip(h, 2), d = ht - 2.f * m, k = x + m + (float)t * (w - ht);
    COLORREF knob = style.high ? style.paper : enabled ? RGB(255, 255, 255) : tone(RGB(255, 255, 255), bg, 70);
    if (!style.high) {
        px_round(k - .8f, y + m + .4f, k + d + .8f, y + m + d + 1.8f, d / 2.f + .8f, tone(track, RGB(0, 0, 0), 34));
        px_round(k - .3f, y + m + .1f, k + d + .3f, y + m + d + 1.1f, d / 2.f + .3f, tone(track, RGB(0, 0, 0), 56));
    }
    px_round(k, y + m, k + d, y + m + d, d / 2.f, knob);
}
static void box_mark(HWND h, RECT box, bool checked, bool enabled, COLORREF bg)
{
    float l = (float)box.left, t = (float)box.top, r = (float)box.right, b = (float)box.bottom, rad = (float)dip(h, 4);
    if (checked) {
        px_round(l, t, r, b, rad, enabled ? style.accent : style.muted);
        RECT in = box;
        InflateRect(&in, -dip(h, 3), -dip(h, 3));
        px_check(in, MAXI(1.4f, dip(h, 17) / 10.f), style.on_accent);
        return;
    }
    px_round(l, t, r, b, rad, style.high ? style.ink : tone(bg, style.ink, style.dark ? 90 : 60));
    px_round(l + 1.f, t + 1.f, r - 1.f, b - 1.f, rad - 1.f, bg);
}
static void text_in(HDC dc, const WCHAR *text, RECT box, COLORREF fg, UINT flags)
{
    SetTextColor(dc, fg);
    RECT tm = box;
    DrawTextW(dc, text, -1, &tm, flags | DT_CALCRECT);
    box.top += MAXI(0, (box.bottom - box.top - (tm.bottom - tm.top)) / 2);
    DrawTextW(dc, text, -1, &box, flags);
}
/* Windows shows focus cues again after Alt as well, Alt+Tab included; only the keys that move the
 * focus show the ring. */
static bool nav_key_down(void)
{
    static const int keys[] = {VK_TAB, VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_HOME, VK_END, VK_PRIOR, VK_NEXT};
    for (int i = 0; i < COUNTOF(keys); i++)
        if (GetKeyState(keys[i]) < 0)
            return true;
    return false;
}
static void track_key_focus(UINT m, WPARAM w)
{
    if ((m == WM_UPDATEUISTATE && LOWORD(w) == UIS_CLEAR && (HIWORD(w) & UISF_HIDEFOCUS)) || m == WM_SETFOCUS) {
        if (nav_key_down())
            style.key_focus = true;
    } else if (m == WM_UPDATEUISTATE && LOWORD(w) == UIS_SET && (HIWORD(w) & UISF_HIDEFOCUS))
        style.key_focus = false;
}
static bool show_focus(HWND h)
{
    return style.key_focus && GetFocus() == h && !(SendMessageW(h, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS);
}

static void draw_pref_button(HWND h, HDC dc)
{
    int id = GetDlgCtrlID(h);
    bool nav = id >= PREF_NAV && id < PREF_NAV + PG_COUNT;
    bool sel = nav && id == PREF_NAV + S.active_page;
    DWORD type = (DWORD)GetWindowLongPtrW(h, GWL_STYLE) & BS_TYPEMASK;
    bool check = type == BS_AUTOCHECKBOX, radio = type == BS_AUTORADIOBUTTON;
    bool checked = (check || radio) && SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
    bool enabled = IsWindowEnabled(h), focus = show_focus(h);
    bool pushed = (SendMessageW(h, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0, hot = style.hover == h && enabled;
    int look = (int)GetWindowLongPtrW(h, GWLP_USERDATA);
    RECT r;
    GetClientRect(h, &r);
    COLORREF bg = ground(h), fg = enabled ? style.ink : style.muted;
    SetDCBrushColor(dc, bg);
    FillRect(dc, &r, GetStockObject(DC_BRUSH));
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ orig = SelectObject(dc, style.body);
    WCHAR text[512];
    GetWindowTextW(h, text, COUNTOF(text));
    RECT focus_box = r; /* the row, unless the control has a shape of its own */
    int focus_radius = dip(h, 7);
    COLORREF focus_color = style.high ? style.ink : style.accent;
    if (id >= PREF_HELP && id < PREF_HELP + S_COUNT) {
        bool lit = hot || focus;
        focus = false; /* the glyph takes the accent instead */
        int side = MINI(dip(h, 18), MINI(r.right, r.bottom)), x = (r.right - side) / 2;
        RECT glyph = {x, 0, x + side, r.bottom};
        pref_icon(glyph, IC_HELP, lit ? style.sel_accent : style.muted);
    } else if (nav) {
        float top = (float)dip(h, 2), bottom = (float)(r.bottom - dip(h, 2)), rad = (float)dip(h, 7);
        if (sel) {
            COLORREF pill = style.high ? style.selected : hot ? tone(style.selected, style.accent, 14) : style.selected;
            px_round(0.f, top, (float)r.right, bottom, rad, pill);
            float iw = MAXI(3.f, (float)dip(h, 3));
            float ih = MINI((float)dip(h, 18), (bottom - top) * 0.56f);
            float ix = (float)dip(h, 2), iy = (top + bottom - ih) * 0.5f;
            px_round(ix, iy, ix + iw, iy + ih, iw * 0.5f, style.high ? style.on_accent : style.sel_accent);
        } else if (hot)
            px_round(0.f, top, (float)r.right, bottom, rad, tone(bg, style.ink, style.dark ? 16 : 10));
        COLORREF ink = sel ? (style.high ? style.on_accent : style.slate) : style.ink;
        COLORREF icon_fg = style.high ? ink : sel ? style.sel_accent : hot ? style.ink : style.nav_icon;
        int left = dip(h, 10);
        if (r.right >= dip(h, 106)) {
            int side = dip(h, 18);
            RECT glyph = {left, 0, left + side, r.bottom};
            pref_icon(glyph, kPageIcon[id - PREF_NAV], icon_fg);
            left += side + dip(h, 10);
        }
        RECT label = {left, 0, r.right - dip(h, 6), r.bottom};
        SelectObject(dc, sel ? style.nav_sel : style.body);
        SetTextColor(dc, ink);
        DrawTextW(dc, text, -1, &label, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        focus_box = (RECT){0, (int)top, r.right, (int)bottom};
        focus_radius = dip(h, 7);
        focus_color = style.high ? style.ink : style.sel_accent;
    } else if (check && look == LOOK_CHIP) {
        int icon = (int)(INT_PTR)GetPropW(h, kRowIcon) - 1;
        HANDLE width = GetPropW(h, kTextWidth);
        int tleft = 0;
        if (icon >= 0) {
            int well = dip(h, 28), top = (r.bottom - well) / 2;
            COLORREF wbg = style.high ? bg
                                      : tone(bg, checked ? style.accent : style.ink,
                                             style.dark ? (checked ? 36 : 14) : (checked ? 20 : 6));
            px_round(0.f, (float)top, (float)well, (float)(top + well), (float)dip(h, 7), wbg);
            if (style.high)
                px_shape(0.f, (float)top, (float)well, (float)(top + well), (float)dip(h, 7), 1.f, fg);
            int side = dip(h, 16), ix = (well - side) / 2;
            RECT glyph = {ix, 0, ix + side, r.bottom};
            COLORREF ic_fg = style.high ? fg
                             : !enabled ? style.muted
                             : checked  ? style.sel_accent
                                        : tone(bg, style.ink, style.dark ? 190 : 185);
            pref_icon(glyph, icon, ic_fg);
            tleft = well + dip(h, 10);
        }
        WCHAR done_txt[48], todo_txt[48];
        skill_chip_labels(done_txt, COUNTOF(done_txt), todo_txt, COUNTOF(todo_txt));
        const WCHAR *chip_txt = checked ? done_txt : todo_txt;
        HFONT cf = style.small_sel ? style.small_sel : style.body;
        SelectObject(dc, cf);
        SIZE csz = {0};
        GetTextExtentPoint32W(dc, chip_txt, lstrlenW(chip_txt), &csz);
        int check_w = checked ? dip(h, 14) : 0;
        int cw = csz.cx + check_w + dip(h, 18), ch = dip(h, 24);
        int right = r.right - dip(h, 3);
        int max_cw = MAXI(dip(h, 40), right - tleft - dip(h, 8));
        cw = MINI(cw, max_cw);
        RECT chip = {right - cw, (r.bottom - ch) / 2, right, (r.bottom + ch) / 2};
        int label_right = width ? MINI((int)(INT_PTR)width, chip.left - dip(h, 8)) : chip.left - dip(h, 8);
        RECT label = {tleft, 0, MAXI(tleft + 1, label_right), r.bottom};
        SelectObject(dc, style.body);
        text_in(dc, text, label, fg, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
        float rad = (float)dip(h, 6);
        COLORREF cbg, cfg;
        if (checked) {
            cbg = style.high ? style.selected
                : pushed     ? tone(style.chip_done_bg, style.chip_done_fg, 28)
                : hot        ? tone(style.chip_done_bg, style.chip_done_fg, 14)
                             : style.chip_done_bg;
            cfg = style.high ? style.on_accent : style.chip_done_fg;
            px_round((float)chip.left, (float)chip.top, (float)chip.right, (float)chip.bottom, rad, cbg);
            if (style.high || hot || pushed)
                px_shape((float)chip.left, (float)chip.top, (float)chip.right, (float)chip.bottom, rad, 1.f,
                         style.high ? style.ink : tone(cbg, cfg, 60));
            int cs = dip(h, 10), cx = chip.left + dip(h, 8), cy = (chip.top + chip.bottom - cs) / 2;
            px_check((RECT){cx, cy, cx + cs, cy + cs}, MAXI(1.4f, dip(h, 15) / 10.f), cfg);
            RECT cl = {cx + cs + dip(h, 4), chip.top, chip.right - dip(h, 8), chip.bottom};
            SelectObject(dc, cf);
            SetTextColor(dc, cfg);
            DrawTextW(dc, chip_txt, -1, &cl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        } else {
            cbg = style.high ? style.card
                : pushed     ? tone(style.field, style.ink, 24)
                : hot        ? tone(style.field, style.ink, 10)
                             : style.field;
            COLORREF cbd = style.high ? style.ink : hot ? tone(style.line, style.ink, 30) : style.line;
            cfg = enabled ? style.ink : style.muted;
            px_round((float)chip.left, (float)chip.top, (float)chip.right, (float)chip.bottom, rad, cbd);
            px_round(chip.left + 1.f, chip.top + 1.f, chip.right - 1.f, chip.bottom - 1.f, rad - 1.f, cbg);
            RECT cl = {chip.left + dip(h, 8), chip.top, chip.right - dip(h, 8), chip.bottom};
            SelectObject(dc, cf);
            SetTextColor(dc, cfg);
            DrawTextW(dc, chip_txt, -1, &cl, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        }
        focus_box = chip;
        InflateRect(&focus_box, dip(h, 2), dip(h, 2));
        focus_radius = dip(h, 8);
    } else if (check && look != LOOK_BOX) {
        int icon = (int)(INT_PTR)GetPropW(h, kRowIcon) - 1;
        HANDLE width = GetPropW(h, kTextWidth);
        int tleft = 0;
        if (icon >= 0) {
            int well = dip(h, 28), top = (r.bottom - well) / 2;
            COLORREF wbg = style.high ? bg
                                      : tone(bg, checked ? style.accent : style.ink,
                                             style.dark ? (checked ? 36 : 14) : (checked ? 20 : 6));
            px_round(0.f, (float)top, (float)well, (float)(top + well), (float)dip(h, 7), wbg);
            if (style.high)
                px_shape(0.f, (float)top, (float)well, (float)(top + well), (float)dip(h, 7), 1.f, fg);
            int side = dip(h, 16), ix = (well - side) / 2;
            RECT glyph = {ix, 0, ix + side, r.bottom};
            COLORREF ic_fg = style.high ? fg
                             : !enabled ? style.muted
                             : checked  ? style.sel_accent
                                        : tone(bg, style.ink, style.dark ? 190 : 185);
            pref_icon(glyph, icon, ic_fg);
            tleft = well + dip(h, 10);
        }
        RECT label = {tleft, 0, width ? (int)(INT_PTR)width : r.right - dip(h, 50), r.bottom};
        text_in(dc, text, label, fg, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
        int g = dip(h, 3), sw = dip(h, 38), sh = dip(h, 22), top = (r.bottom - sh) / 2;
        RECT track = {0, 0, r.right - g, r.bottom}; /* room for the ring on its right */
        draw_switch(h, track, checked, enabled, bg);
        focus_box = (RECT){track.right - sw - g, top - g, r.right, top + sh + g};
        focus_radius = sh / 2 + g;
    } else if (check) {
        int side = dip(h, 16), top = (r.bottom - side) / 2;
        RECT mark = {0, top, side, top + side};
        box_mark(h, mark, checked, enabled, bg);
        RECT label = {side + dip(h, 8), 0, r.right, r.bottom};
        text_in(dc, text, label, fg, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
    } else if (radio) {
        int side = dip(h, 15);
        RECT label = {0, 0, r.right - side - dip(h, 12), r.bottom};
        text_in(dc, text, label, fg, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
        if (checked) {
            RECT mark = {r.right - side, (r.bottom - side) / 2, r.right, (r.bottom - side) / 2 + side};
            px_check(mark, MAXI(1.4f, dip(h, 20) / 10.f), enabled ? style.accent : style.muted);
        }
    } else if (look == LOOK_LINK || look == LOOK_DISCLOSE) {
        if (pushed)
            px_round(0.f, 0.f, (float)r.right, (float)r.bottom, (float)dip(h, 6), tone(bg, style.ink, 14));
        else if (look == LOOK_DISCLOSE && hot)
            px_round(0.f, 0.f, (float)r.right, (float)r.bottom, (float)dip(h, 6),
                     tone(bg, style.ink, style.dark ? 12 : 8));
        RECT label = {0, 0, r.right - dip(h, 22), r.bottom};
        text_in(dc, text, label, fg, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
        float cx = (float)(r.right - dip(h, 6)), cy = r.bottom / 2.f, d = (float)dip(h, 4), w = MAXI(1.f, dip(h, 16) / 10.f);
        if (look == LOOK_DISCLOSE && GetPropW(h, kExpanded) != NULL) {
            px_line(cx - d * 1.5f, cy - d * .5f, cx - d * .5f, cy + d * .5f, w, style.muted);
            px_line(cx - d * .5f, cy + d * .5f, cx + d * .5f, cy - d * .5f, w, style.muted);
        } else {
            px_line(cx - d, cy - d, cx, cy, w, style.muted);
            px_line(cx, cy, cx - d, cy + d, w, style.muted);
        }
    } else if (look == LOOK_PRIMARY) {
        COLORREF face = style.accent;
        if (!enabled)
            face = style.high ? bg : style.dark ? tone(bg, style.accent, 68) : tone(style.field, style.accent, 34);
        else if (pushed)
            face = tone(face, style.ink, 45);
        else if (hot)
            face = tone(face, RGB(255, 255, 255), 24);
        float rad = (float)dip(h, 6);
        px_round(0.f, 0.f, (float)r.right, (float)r.bottom, rad, face);
        if (style.high)
            px_shape(0.f, 0.f, (float)r.right, (float)r.bottom, rad, 1.f, enabled ? style.ink : style.muted);
        ink_wave(h, dc, r, face);
        RECT label = r;
        InflateRect(&label, -dip(h, 8), 0);
        SelectObject(dc, style.nav_sel ? style.nav_sel : style.body);
        COLORREF pfg = enabled    ? style.on_accent
                     : style.high ? style.muted
                     : style.dark ? tone(style.muted, style.sel_accent, 110)
                                  : tone(style.muted, style.sel_accent, 100);
        text_in(dc, text, label, pfg, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    } else if (look == LOOK_ICON) {
        COLORREF face = bg == style.card ? style.field : style.card;
        if (enabled) {
            if (pushed)
                face = tone(face, style.ink, 30);
            else if (hot)
                face = tone(face, style.ink, 12);
        }
        float rad = (float)dip(h, 6);
        COLORREF border = style.high ? style.ink
                        : (enabled && hot) ? tone(style.line, style.ink, style.dark ? 45 : 30)
                                           : style.line;
        px_round(0.f, 0.f, (float)r.right, (float)r.bottom, rad, border);
        px_round(1.f, 1.f, (float)r.right - 1.f, (float)r.bottom - 1.f, rad - 1.f, face);
        ink_wave(h, dc, r, face);
        int icon = (int)(INT_PTR)GetPropW(h, kRowIcon) - 1;
        if (icon >= 0) {
            int side = MINI(dip(h, 16), MAXI(dip(h, 12), MINI(r.right, r.bottom) - dip(h, 10)));
            int ix = (r.right - side) / 2;
            RECT glyph = {ix, 0, ix + side, r.bottom};
            COLORREF ic_fg = style.high ? fg
                           : !enabled   ? style.muted
                           : hot        ? style.ink
                                        : tone(bg, style.ink, style.dark ? 215 : 205);
            pref_icon(glyph, icon, ic_fg);
        }
    } else {
        bool danger = look == LOOK_DANGER;
        COLORREF face = bg == style.card ? style.field : style.card;
        if (danger && enabled) {
            if (pushed)
                face = tone(face, style.danger, style.dark ? 65 : 38);
            else if (hot)
                face = tone(face, style.danger, style.dark ? 40 : 22);
        } else if (enabled) {
            if (pushed)
                face = tone(face, style.ink, 30);
            else if (hot)
                face = tone(face, style.ink, 12);
        }
        float rad = (float)dip(h, 6);
        COLORREF border = style.high ? style.ink
                        : (danger && enabled && (hot || pushed)) ? tone(style.line, style.danger, 120)
                                                                 : style.line;
        px_round(0.f, 0.f, (float)r.right, (float)r.bottom, rad, border);
        px_round(1.f, 1.f, (float)r.right - 1.f, (float)r.bottom - 1.f, rad - 1.f, face);
        ink_wave(h, dc, r, face);
        RECT label = r;
        InflateRect(&label, -dip(h, 8), 0);
        text_in(dc, text, label, danger && enabled ? style.danger : fg, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
    }
    if (focus)
        focus_ring(h, dc, focus_box, focus_radius, focus_color);
    SelectObject(dc, orig);
}
/* Each control is composed in one 32-bit surface (shared, or its own while another is
 * being composed), so shapes, ink, icon and label reach the screen as one frame. */
static void paint_control(HWND h, HDC target, void (*draw)(HWND, HDC))
{
    RECT r;
    GetClientRect(h, &r);
    if (!target || r.right <= 0 || r.bottom <= 0)
        return;
    if (!style.painting && !style.button_dc)
        style.button_dc = CreateCompatibleDC(target);
    if (!style.painting && style.button_dc && (r.right > style.button_w || r.bottom > style.button_h)) {
        int w = MAXI(r.right, style.button_w), ht = MAXI(r.bottom, style.button_h);
        BITMAPINFO bi = {.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -ht, 1, 32, BI_RGB}};
        DWORD *bits = NULL;
        HBITMAP bmp = CreateDIBSection(target, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
        if (bmp) {
            SelectObject(style.button_dc, bmp);
            if (style.button_bitmap)
                DeleteObject(style.button_bitmap);
            style.button_bitmap = bmp;
            style.button_bits = bits;
            style.button_w = w;
            style.button_h = ht;
        }
    }
    bool shared = !style.painting && style.button_dc && r.right <= style.button_w && r.bottom <= style.button_h;
    HDC dc = shared ? style.button_dc : CreateCompatibleDC(target);
    DWORD *bits = shared ? style.button_bits : NULL;
    HBITMAP own = NULL;
    HGDIOBJ old = NULL;
    if (!shared && dc) {
        BITMAPINFO bi = {.bmiHeader = {sizeof(BITMAPINFOHEADER), r.right, -r.bottom, 1, 32, BI_RGB}};
        own = CreateDIBSection(target, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
        if (own)
            old = SelectObject(dc, own);
    }
    Pix saved = style.pix;
    bool was = style.painting;
    if (dc && bits) {
        style.pix = (Pix){bits, shared ? style.button_w : r.right, shared ? style.button_h : r.bottom, 0, 0};
        style.painting = true;
        draw(h, dc);
        GdiFlush();
        BitBlt(target, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
    } else {
        style.pix = (Pix){0};
        draw(h, target); /* no surface to be had: the labels at least */
    }
    style.pix = saved;
    style.painting = was;
    if (!shared) {
        if (own) {
            SelectObject(dc, old);
            DeleteObject(own);
        }
        if (dc)
            DeleteDC(dc);
    }
}

static LRESULT CALLBACK pref_button_proc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data)
{
    if (m == WM_PAINT || m == WM_PRINTCLIENT || (m == WM_PRINT && (l & PRF_CLIENT))) {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)w;
        paint_control(h, dc, draw_pref_button);
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_ERASEBKGND)
        return 1;
    int cid = GetDlgCtrlID(h);
    bool sw = is_switch(h);
    if (cid >= PREF_HELP && cid < PREF_HELP + S_COUNT) {
        if ((m == WM_MOUSEMOVE && style.hover != h) || m == WM_SETFOCUS || m == BM_CLICK ||
            (m == WM_KEYDOWN && (w == VK_SPACE || w == VK_RETURN)))
            show_tip(h, g_tr[cid - PREF_HELP], false);
        if (tip_anchor == h && (m == WM_KILLFOCUS || m == WM_NCDESTROY ||
            (m == WM_MOUSELEAVE && GetFocus() != h)))
            hide_tip();
        if (m == WM_GETDLGCODE && w == VK_ESCAPE && tip_anchor == h)
            return DLGC_WANTMESSAGE;
        if (m == WM_KEYDOWN && w == VK_ESCAPE && tip_anchor == h) {
            hide_tip();
            return 0;
        }
    }
    track_key_focus(m, w);
    if (cid >= PREF_NAV && cid < PREF_NAV + PG_COUNT) {
        if (m == WM_GETDLGCODE && (w == VK_UP || w == VK_DOWN || w == VK_HOME || w == VK_END))
            return DLGC_WANTMESSAGE;
        if (m == WM_KEYDOWN && (w == VK_UP || w == VK_DOWN || w == VK_HOME || w == VK_END)) {
            int page = w == VK_HOME  ? 0
                       : w == VK_END ? PG_COUNT - 1
                                     : (cid - PREF_NAV + PG_COUNT + (w == VK_DOWN ? 1 : -1)) % PG_COUNT;
            HWND next = S.nav[page];
            style.key_focus = true;
            SendMessageW(S.dlg, WM_CHANGEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEFOCUS), 0);
            SetFocus(next);
            SendMessageW(S.dlg, WM_COMMAND, MAKEWPARAM(PREF_NAV + page, BN_CLICKED), (LPARAM)next);
            return 0;
        }
    }
    if (m == WM_LBUTTONDOWN) {
        if (style.key_focus) {
            HWND prev = GetFocus();
            style.key_focus = false;
            if (prev)
                InvalidateRect(prev, NULL, FALSE);
        }
        if (!(SendMessageW(S.dlg, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
            SendMessageW(S.dlg, WM_CHANGEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);
    }
    /* Switches and skill chips answer directly; the other buttons answer with ink. */
    if (!sw && GetWindowLongPtrW(h, GWLP_USERDATA) != LOOK_CHIP) {
        if (m == BM_CLICK && h != style.wave && GetFocus() == h) {
            RECT r;
            GetClientRect(h, &r);
            start_wave(h, r.right / 2, r.bottom / 2);
        }
        if (m == WM_LBUTTONDOWN)
            start_wave(h, GET_X_LPARAM(l), GET_Y_LPARAM(l));
        if (m == WM_KEYDOWN && (w == VK_SPACE || w == VK_RETURN) && !(l & (1L << 30))) {
            RECT r;
            GetClientRect(h, &r);
            start_wave(h, r.right / 2, r.bottom / 2);
        }
    }
    if (m == WM_MOUSEMOVE && style.hover != h) {
        HWND old = style.hover;
        style.hover = h;
        DWORD flags = TME_LEAVE | (GetWindowLongPtrW(h, GWLP_USERDATA) == LOOK_ICON ? TME_HOVER : 0);
        TRACKMOUSEEVENT t = {sizeof t, flags, h, HOVER_DEFAULT};
        TrackMouseEvent(&t);
        if (old)
            InvalidateRect(old, NULL, FALSE);
        InvalidateRect(h, NULL, FALSE);
    }
    if (m == WM_MOUSEHOVER && GetWindowLongPtrW(h, GWLP_USERDATA) == LOOK_ICON) {
        WCHAR tip[128];
        if (GetWindowTextW(h, tip, COUNTOF(tip)) > 0)
            show_tip(h, tip, false);
    }
    if (m == WM_SETFOCUS && style.key_focus && GetWindowLongPtrW(h, GWLP_USERDATA) == LOOK_ICON) {
        WCHAR tip[128];
        if (GetWindowTextW(h, tip, COUNTOF(tip)) > 0)
            show_tip(h, tip, false);
    }
    if ((m == WM_MOUSELEAVE || m == WM_LBUTTONDOWN || m == WM_KILLFOCUS || m == WM_NCDESTROY) &&
        tip_anchor == h && GetWindowLongPtrW(h, GWLP_USERDATA) == LOOK_ICON)
        hide_tip();
    if (m == WM_MOUSELEAVE && style.hover == h) {
        style.hover = NULL;
        InvalidateRect(h, NULL, FALSE);
    }
    if (m == WM_NCDESTROY) {
        if (style.wave == h)
            style.wave = NULL;
        if (style.hover == h)
            style.hover = NULL;
        if (style.flip == h)
            style.flip = NULL;
        RemovePropW(h, kTextWidth);
        RemovePropW(h, kRowIcon);
        RemovePropW(h, kExpanded);
    }
    /* Only input and BM_CLICK turn a switch; BM_SETCHECK from code jumps. */
    bool turns = sw && (m == WM_LBUTTONUP || m == WM_KEYUP || m == BM_CLICK);
    LRESULT before = turns ? SendMessageW(h, BM_GETCHECK, 0, 0) : 0;
    LRESULT result = S.subclass_default(h, m, w, l);
    if (turns && IsWindow(h) && SendMessageW(h, BM_GETCHECK, 0, 0) != before && IsWindowVisible(h)) {
        style.flip = h;
        style.flip_began = now_ms();
        start_wave(h, 0, 0);
    }
    if (m == BM_SETCHECK || m == WM_SETFOCUS || m == WM_KILLFOCUS || m == WM_ENABLE || m == WM_SETTEXT ||
        m == WM_UPDATEUISTATE || m == BM_SETSTATE || m == WM_LBUTTONUP || m == WM_CAPTURECHANGED)
        InvalidateRect(h, NULL, FALSE);
    return result;
}

/* Keep the native combo's selection, keyboard navigation, list and accessible
 * role. Its face is a popup button; the chosen row of its list takes the accent. */
static void combo_row(HWND h, HDC dc, RECT r, int index, UINT state)
{
    bool selected = !!(state & ODS_SELECTED), enabled = IsWindowEnabled(h);
    COLORREF bg = selected ? style.selected : style.card;
    COLORREF fg = !enabled ? style.muted : selected && style.high ? style.on_accent : style.ink;
    SetDCBrushColor(dc, bg);
    FillRect(dc, &r, GetStockObject(DC_BRUSH));
    int len = (int)SendMessageW(h, CB_GETLBTEXTLEN, index, 0);
    WCHAR txt[256];
    if (len < 0 || len >= COUNTOF(txt))
        return;
    SendMessageW(h, CB_GETLBTEXT, index, (LPARAM)txt);
    HGDIOBJ old = SelectObject(dc, style.body);
    r.left += dip(h, 10);
    r.right -= dip(h, 6);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, fg);
    DrawTextW(dc, txt, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, old);
}
static void combo_face(HWND h, HDC dc)
{
    RECT r;
    GetClientRect(h, &r);
    COLORREF bg = ground(h);
    SetDCBrushColor(dc, bg);
    FillRect(dc, &r, GetStockObject(DC_BRUSH));
    bool enabled = IsWindowEnabled(h);
    COLORREF face = bg == style.card ? style.field : style.card;
    COLORREF fg = enabled ? style.ink : style.muted;
    float rad = (float)dip(h, 6);
    px_round(0.f, 0.f, (float)r.right, (float)r.bottom, rad, style.high ? style.ink : style.line);
    px_round(1.f, 1.f, r.right - 1.f, r.bottom - 1.f, rad - 1.f, face);
    WCHAR txt[256];
    GetWindowTextW(h, txt, COUNTOF(txt));
    HGDIOBJ old = SelectObject(dc, style.body);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, fg);
    RECT label = r;
    label.left += dip(h, 10);
    label.right -= dip(h, 26);
    DrawTextW(dc, txt, -1, &label, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    px_chevrons(h, r.right - dip(h, 13), r.bottom / 2, enabled ? tone(style.muted, style.ink, 110) : style.muted);
    SelectObject(dc, old);
    if (show_focus(h))
        focus_ring(h, dc, r, dip(h, 7), style.high ? style.ink : style.accent);
}
/* The native combo draws its depressed face directly to a DC when its popup
 * releases capture. A transparent-to-input child owns the displayed pixels,
 * including during those synchronous draws. The combo still owns all input. */
static LRESULT CALLBACK combo_cover_proc(HWND cover, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data)
{
    if (m == WM_NCHITTEST)
        return HTTRANSPARENT;
    if (m == WM_ERASEBKGND)
        return 1;
    if (m == WM_PAINT || m == WM_PRINTCLIENT || (m == WM_PRINT && (l & PRF_CLIENT))) {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(cover, &ps) : (HDC)w;
        paint_control(GetParent(cover), dc, combo_face);
        if (m == WM_PAINT)
            EndPaint(cover, &ps);
        return 0;
    }
    return S.subclass_default(cover, m, w, l);
}
static void fit_combo_cover(HWND h, HWND cover)
{
    RECT r;
    if (GetClientRect(h, &r))
        SetWindowPos(cover, HWND_TOP, 0, 0, r.right, r.bottom, SWP_NOACTIVATE);
}
#define PREF_COMBO_COVER 1
static LRESULT CALLBACK pref_combo_proc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data)
{
    if (msg == WM_PAINT || msg == WM_PRINTCLIENT || (msg == WM_PRINT && (l & PRF_CLIENT))) {
        PAINTSTRUCT ps;
        HDC dc = msg == WM_PAINT ? BeginPaint(h, &ps) : (HDC)w;
        paint_control(h, dc, combo_face);
        if (msg == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    if (msg == WM_ERASEBKGND)
        return 1;
    track_key_focus(msg, w);
    if (msg == WM_LBUTTONDOWN && style.key_focus) {
        HWND prev = GetFocus();
        style.key_focus = false;
        if (prev)
            InvalidateRect(prev, NULL, FALSE);
    }
    LRESULT result = S.subclass_default(h, msg, w, l);
    HWND cover = IsWindow(h) ? GetDlgItem(h, PREF_COMBO_COVER) : NULL;
    if (msg == WM_SIZE && cover)
        fit_combo_cover(h, cover);
    if (msg == CB_SETCURSEL || msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == WM_ENABLE ||
        msg == CB_SHOWDROPDOWN || msg == WM_KEYUP || msg == WM_MOUSELEAVE || msg == WM_CAPTURECHANGED ||
        msg == WM_LBUTTONUP || msg == WM_UPDATEUISTATE || msg == WM_SETFONT) {
        if (cover)
            InvalidateRect(cover, NULL, FALSE);
        else if (IsWindow(h))
            InvalidateRect(h, NULL, FALSE);
    }
    return result;
}

static void draw_pref_progress(HWND h, HDC dc)
{
    RECT r;
    GetClientRect(h, &r);
    COLORREF bg = ground(h);
    SetDCBrushColor(dc, bg);
    FillRect(dc, &r, GetStockObject(DC_BRUSH));
    float rad = r.bottom * 0.5f;
    COLORREF track = style.high ? style.paper : tone(bg, style.ink, style.dark ? 28 : 16);
    if (style.high) {
        px_round(0.f, 0.f, (float)r.right, (float)r.bottom, rad, style.ink);
        px_round(1.f, 1.f, (float)r.right - 1.f, (float)r.bottom - 1.f, MAXI(0.f, rad - 1.f), track);
    } else {
        px_round(0.f, 0.f, (float)r.right, (float)r.bottom, rad, track);
    }
    PBRANGE range = {0, 100};
    SendMessageW(h, PBM_GETRANGE, FALSE, (LPARAM)&range);
    int pos = (int)SendMessageW(h, PBM_GETPOS, 0, 0);
    int span = range.iHigh - range.iLow;
    if (span > 0 && pos > range.iLow) {
        float ratio = CLAMPI((float)(pos - range.iLow) / (float)span, 0.f, 1.f);
        int fill_w = CLAMPI(MAXI(r.bottom, (int)lroundf((float)r.right * ratio)), 0, r.right);
        if (fill_w > 0)
            px_round(0.f, 0.f, (float)fill_w, (float)r.bottom, rad, style.accent);
    }
}

static LRESULT CALLBACK pref_progress_proc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data)
{
    if (m == WM_ERASEBKGND)
        return 1;
    if (m == WM_PAINT || m == WM_PRINTCLIENT || (m == WM_PRINT && (l & PRF_CLIENT))) {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)w;
        paint_control(h, dc, draw_pref_progress);
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    LRESULT result = S.subclass_default(h, m, w, l);
    if (m == PBM_SETPOS || m == PBM_SETRANGE || m == PBM_SETRANGE32 || m == PBM_DELTAPOS || m == PBM_STEPIT)
        InvalidateRect(h, NULL, FALSE);
    return result;
}
