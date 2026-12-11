/* Folded toolbar overflow popup: shows overflow annotation tools and secondary capture actions. */
#include "ov_more.h"
#include "ui_chrome.h"
#include "config.h"
#include "ov_layout.inc"
#include "draw.h"
#include "image.h"
#include "lang.h"
#include <math.h>
#include <windowsx.h>

extern unsigned char O[OV_BYTES];
extern const uint32_t *ui_pal;
extern int tb_more_tools[T_LAST], tb_more_tools_count;
extern int tb_more_actions[], tb_more_actions_count;

typedef struct { int id; RECT rc; } OvItem;
_Static_assert(sizeof(OvItem) == ITEM_BYTES, "item layout");

extern int tb_items(const void *vis, OvItem *it);
extern const WCHAR *tip_text(int id, int tool);
extern void on_button(int id);
extern void ensure_ui_font(void);

#define MORE_MAX (T_LAST + TB_ACT_COUNT + 1)
#define MORE_CLASS L"CapGo.more"

typedef struct {
    int id;
    RECT rc;
} MoreEntry;

static struct {
    HWND hwnd, owner;
    Img canvas;
    MoreEntry entries[MORE_MAX];
    int count;
    int split_y; /* > 0 when a separator separates tools and actions */
    int w, h;
    int hover, down;
    float s;
} M;

static int get_int(int at) { int v; memcpy(&v, O + at, sizeof v); return v; }
static float get_float(int at) { float v; memcpy(&v, O + at, sizeof v); return v; }
static HWND get_hwnd(int at) { HWND h; memcpy(&h, O + at, sizeof h); return h; }
static HFONT get_font(int at) { HFONT f; memcpy(&f, O + at, sizeof f); return f; }
static int ms(int v) { return MAXI(1, (int)lroundf((float)v * M.s)); }
static COLORREF cref(uint32_t c) { return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255); }

bool ov_more_visible(void)
{
    return M.hwnd && IsWindowVisible(M.hwnd);
}

bool ov_more_has_tool(int tool)
{
    for (int i = 0; i < tb_more_tools_count; i++)
        if (tb_more_tools[i] == tool)
            return true;
    return false;
}

void ov_more_hide(void)
{
    if (!M.hwnd)
        return;
    M.hover = M.down = -1;
    if (GetCapture() == M.hwnd)
        ReleaseCapture();
    if (IsWindowVisible(M.hwnd))
        ShowWindow(M.hwnd, SW_HIDE);
}

static void split_tip(const WCHAR *txt, const WCHAR **name, int *name_len, const WCHAR **sc)
{
    *name = txt ? txt : L"";
    const WCHAR *gap = txt ? wcsstr(txt, L"  ") : NULL;
    if (gap) {
        *name_len = (int)(gap - txt);
        const WCHAR *p = gap;
        while (*p == L' ')
            p++;
        *sc = *p ? p : NULL;
    } else {
        *name_len = lstrlenW(*name);
        *sc = NULL;
    }
}

static int entry_icon(int id)
{
    _Static_assert(IC_LENS - IC_RECT == T_LENS - T_RECT, "tool icons");
    _Static_assert(IC_PRIVACY - IC_UNDO == B_PRIVACY - B_UNDO, "action icons");
    if (id >= T_RECT && id <= T_LAST)
        return IC_RECT + (id - T_RECT);
    if (id >= B_UNDO && id <= B_LAST)
        return IC_UNDO + (id - B_UNDO);
    return -1;
}

static int hit_entry(POINT p)
{
    for (int i = 0; i < M.count; i++)
        if (PtInRect(&M.entries[i].rc, p))
            return i;
    return -1;
}

static bool entry_disabled(int id)
{
    return id == B_REDO && get_int(OV_NOPS) >= get_int(OV_NOPS_ALL);
}

static void render_menu(const POINT *pos)
{
    if (!M.hwnd || M.w <= 0 || M.h <= 0)
        return;
    if (M.canvas.w != M.w || M.canvas.h != M.h) {
        img_destroy(&M.canvas);
        img_create(&M.canvas, M.w, M.h);
    }
    if (!M.canvas.px)
        return;
    RECT rc = {0, 0, M.w, M.h};
    Surf s = surf_img(&M.canvas, 0, 0);
    float card_rad = 10.f * M.s, row_rad = 7.f * M.s;
    ui_round_panel(&s, rc, card_rad, ui_pal[P_BG], ui_pal[P_EDGE], true);
    if (M.split_y > 0) {
        int pad = ms(12);
        d_fill(&s, (RECT){pad, M.split_y, rc.right - pad, M.split_y + 1}, ui_pal[P_SEP]);
    }
    int cur_tool = get_int(OV_TOOL);
    int icon_sz = ms(17), pad_x = ms(10), text_gap = ms(8);
    HFONT font = get_font(OV_FONT_UI);
    if (!font)
        font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HGDIOBJ old_font = SelectObject(M.canvas.dc, font);
    SetBkMode(M.canvas.dc, TRANSPARENT);
    for (int i = 0; i < M.count; i++) {
        int id = M.entries[i].id;
        RECT r = M.entries[i].rc;
        bool active = (id >= T_RECT && id <= T_LAST && id == cur_tool);
        bool disabled = entry_disabled(id);
        bool hovered = M.hover == i && !disabled;
        bool pressed = M.down == i && hovered;
        if (active || hovered || pressed) {
            uint32_t bg = active ? ui_pal[P_ON] : pressed ? ui_pal[P_DOWN] : ui_pal[P_HOVER];
            ui_round_fill(&s, r, row_rad, bg, 255);
        }
        uint32_t fg = disabled ? ui_pal[P_ICON_OFF] : active ? ui_pal[P_ICON_ON] : ui_pal[P_ICON];
        int ic = entry_icon(id);
        if (ic >= 0) {
            float ix = (float)(r.left + pad_x);
            float iy = (float)r.top + (float)(r.bottom - r.top - icon_sz) * 0.5f;
            d_icon(&s, ic, ix, iy, (float)icon_sz, fg);
        }
        const WCHAR *name, *sc;
        int nlen;
        split_tip(tip_text(id, 0), &name, &nlen, &sc);
        int sc_w = 0;
        if (sc) {
            SIZE sz = {0};
            GetTextExtentPoint32W(M.canvas.dc, sc, lstrlenW(sc), &sz);
            sc_w = sz.cx;
        }
        RECT nr = {r.left + pad_x + icon_sz + text_gap, r.top,
                   r.right - pad_x - (sc ? sc_w + ms(10) : 0), r.bottom};
        SetTextColor(M.canvas.dc, cref(fg));
        DrawTextW(M.canvas.dc, name, nlen, &nr,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        if (sc) {
            RECT sr = {r.right - pad_x - sc_w, r.top, r.right - pad_x, r.bottom};
            SetTextColor(M.canvas.dc, cref(active ? ui_pal[P_ICON_ON] : ui_pal[P_ICON_OFF]));
            DrawTextW(M.canvas.dc, sc, -1, &sr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }
    GdiFlush();
    SelectObject(M.canvas.dc, old_font);
    ui_round_mask_alpha(&s, rc, card_rad, 255);
    SIZE sz = {M.w, M.h};
    POINT src = {0, 0};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(M.hwnd, NULL, (POINT *)pos, &sz, M.canvas.dc, &src, 0, &bf, ULW_ALPHA);
}

static LRESULT CALLBACK more_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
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
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int at = hit_entry(p);
        if (at != M.hover) {
            M.hover = at;
            render_menu(NULL);
        }
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (M.hover != -1) {
            M.hover = -1;
            render_menu(NULL);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        M.down = hit_entry(p);
        if (M.down >= 0 && entry_disabled(M.entries[M.down].id))
            M.down = -1;
        if (M.down >= 0)
            SetCapture(h);
        render_menu(NULL);
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int was = M.down, at = hit_entry(p);
        M.down = -1;
        if (GetCapture() == h)
            ReleaseCapture();
        if (was >= 0 && was == at) {
            int id = M.entries[at].id;
            ov_more_hide();
            on_button(id);
        } else {
            render_menu(NULL);
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        M.down = -1;
        render_menu(NULL);
        return 0;
    case WM_DESTROY:
        M.hwnd = NULL;
        M.owner = NULL;
        img_destroy(&M.canvas);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static bool build_layout(void)
{
    M.s = get_float(OV_S);
    if (M.s <= 0.f)
        M.s = 1.f;
    ensure_ui_font();
    HFONT font = get_font(OV_FONT_UI);
    if (!font)
        font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HDC dc = GetDC(NULL);
    HGDIOBJ old = dc ? SelectObject(dc, font) : NULL;

    M.count = 0;
    int max_text = ms(90);
    for (int i = 0; i < tb_more_tools_count + tb_more_actions_count; i++) {
        int id = i < tb_more_tools_count ? tb_more_tools[i] : tb_more_actions[i - tb_more_tools_count];
        M.entries[M.count++].id = id;
        const WCHAR *name, *sc;
        int nlen;
        split_tip(tip_text(id, 0), &name, &nlen, &sc);
        int nw = 0, sw = 0;
        if (dc) {
            SIZE sz = {0};
            if (nlen > 0 && GetTextExtentPoint32W(dc, name, nlen, &sz))
                nw = sz.cx;
            if (sc && GetTextExtentPoint32W(dc, sc, lstrlenW(sc), &sz))
                sw = sz.cx;
        }
        int row_text = nw + (sw ? ms(14) + sw : 0);
        if (row_text > max_text)
            max_text = row_text;
    }
    if (dc) {
        SelectObject(dc, old);
        ReleaseDC(NULL, dc);
    }
    if (!M.count)
        return false;

    int pad = ms(6), row_h = ms(30), sep_h = ms(9);
    int icon_sz = ms(17), pad_x = ms(10), text_gap = ms(8);
    M.w = MAXI(ms(176), pad * 2 + pad_x * 2 + icon_sz + text_gap + max_text);
    M.w = MINI(M.w, ms(316));
    int y = pad;
    M.split_y = 0;
    for (int i = 0; i < M.count; i++) {
        if (tb_more_tools_count > 0 && tb_more_actions_count > 0 && i == tb_more_tools_count) {
            M.split_y = y + sep_h / 2;
            y += sep_h;
        }
        M.entries[i].rc = (RECT){pad, y, M.w - pad, y + row_h};
        y += row_h;
    }
    M.h = y + pad;
    return true;
}

static bool overlaps_any(RECT r, RECT a, RECT b)
{
    RECT tmp;
    if (!IsRectEmpty(&a) && IntersectRect(&tmp, &r, &a))
        return true;
    if (!IsRectEmpty(&b) && IntersectRect(&tmp, &r, &b))
        return true;
    return false;
}

void ov_more_toggle(void)
{
    if (ov_more_visible()) {
        ov_more_hide();
        return;
    }
    HWND owner = get_hwnd(OV_HWND);
    if (!owner || !build_layout())
        return;
    if (M.hwnd && M.owner != owner)
        DestroyWindow(M.hwnd);
    if (!M.hwnd) {
        HINSTANCE inst = GetModuleHandleW(NULL);
        WNDCLASSW wc = {0};
        wc.lpfnWndProc = more_proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.lpszClassName = MORE_CLASS;
        RegisterClassW(&wc);
        M.hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, MORE_CLASS, NULL,
                                 WS_POPUP, 0, 0, 0, 0, owner, NULL, inst, NULL);
        if (!M.hwnd)
            return;
        M.owner = owner;
    }

    OvItem items[TB_ITEMS + 20];
    int n = tb_items(O + OV_VIS, items);
    RECT btn = {0}, tb = {0}, pb = {0};
    memcpy(&tb, O + OV_VIS + VIS_TB, sizeof tb);
    memcpy(&pb, O + OV_VIS + VIS_PB, sizeof pb);
    for (int i = 0; i < n; i++) {
        if (items[i].id == B_MORE) {
            btn = items[i].rc;
            break;
        }
    }
    if (IsRectEmpty(&btn))
        btn = tb;
    int vx = get_int(OV_SHOT + SHOT_VX), vy = get_int(OV_SHOT + SHOT_VY);
    OffsetRect(&btn, vx, vy);
    OffsetRect(&tb, vx, vy);
    if (!IsRectEmpty(&pb))
        OffsetRect(&pb, vx, vy);

    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromRect(&tb, MONITOR_DEFAULTTONEAREST), &mi);
    RECT work = mi.rcWork;
    int gap = ms(6);
    int x = CLAMPI(btn.left, work.left + gap, MAXI(work.left + gap, work.right - gap - M.w));
    int cand_y[4], nc = 0;
    if (!IsRectEmpty(&pb) && pb.top >= tb.bottom) {
        cand_y[nc++] = pb.bottom + gap;
        cand_y[nc++] = tb.bottom + gap;
        cand_y[nc++] = tb.top - gap - M.h;
    } else if (!IsRectEmpty(&pb) && pb.bottom <= tb.top) {
        cand_y[nc++] = tb.bottom + gap;
        cand_y[nc++] = pb.top - gap - M.h;
        cand_y[nc++] = tb.top - gap - M.h;
    } else {
        cand_y[nc++] = tb.bottom + gap;
        cand_y[nc++] = tb.top - gap - M.h;
    }
    int y = CLAMPI(cand_y[0], work.top + gap, MAXI(work.top + gap, work.bottom - gap - M.h));
    for (int i = 0; i < nc; i++) {
        RECT r = {x, cand_y[i], x + M.w, cand_y[i] + M.h};
        if (r.top >= work.top + gap && r.bottom <= work.bottom - gap && !overlaps_any(r, tb, pb)) {
            y = r.top;
            break;
        }
    }
    M.hover = M.down = -1;
    POINT pos = {x, y};
    render_menu(&pos);
    SetWindowPos(M.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
