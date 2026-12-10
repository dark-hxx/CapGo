/* Pin windows: drag to move, wheel to zoom, Ctrl+wheel for opacity,
 * double-click or Esc to close, right-click for a menu. */
#include "pin.h"
#include "image.h"
#include "lang.h"
#include "ocr.h"
#include "overlay.h"
#include "config.h"
#include "settings.h"
#include "shelf/shelf.h"
#include <dwmapi.h>
#include <math.h>
#include <windowsx.h>

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif

#define TIMER_LABEL 1
#define TIMER_REST 2 /* the wheel has stopped zooming */
#define WM_APP_OUTLINE (WM_APP + 7)
enum { CM_COPY = 1, CM_SAVE, CM_OCR, CM_TO_SHELF, CM_RESET, CM_TOP_ALL, CM_TOP, CM_CLOSE, CM_CLOSE_ALL, CM_SETTINGS };

typedef struct Pin {
    int id;
    HWND hwnd; /* NULL: the window is gone, a save still holds the picture */
    Img img;
    float zoom;
    int alpha; /* percent, 10..100 */
    bool top;  /* this pin above other windows, whatever the setting for all of them says */
    bool drag;
    int resize_edge; /* bitmask of PIN_EDGE_* during edge/corner resize */
    POINT drag_pt, win_pt;
    RECT win_rc;
    bool esc_down;
    bool rough;    /* shrunk while the wheel turns: stretched the fast way until it rests */
    bool shelf_over;
    int saving;    /* save dialogs open for this pin */
    RECT label_rc; /* what the label covers; empty: none shows */
    float label_s; /* the scale label_rc was measured at */
    WCHAR label[32];
    struct Pin *next;
} Pin;

enum { PIN_EDGE_L = 1, PIN_EDGE_R = 2, PIN_EDGE_T = 4, PIN_EDGE_B = 8 };

static struct {
    HINSTANCE inst;
    HWND daemon;
    Pin *list;
    int count;
    int next_id;
    bool top_all; /* the setting: every pin above other windows */
    bool shelf_enabled;
    int shelf_max;
    int shelf_theme;
} P;

/* Paint while cloaked. WM_PAINT can finish before DWM picks up the GDI
 * surface, leaving a white frame if the cloak comes off immediately. */
static void pin_reveal(Pin *first, Pin *end)
{
    BOOL on = TRUE, off = FALSE;
    for (Pin *p = first; p != end; p = p->next) {
        DwmSetWindowAttribute(p->hwnd, DWMWA_CLOAK, &on, sizeof on);
        ShowWindow(p->hwnd, SW_SHOWNOACTIVATE);
        RedrawWindow(p->hwnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    }
    GdiFlush();
    DwmFlush(); /* one composition wait even when restoring several pins */
    for (Pin *p = first; p != end; p = p->next)
        DwmSetWindowAttribute(p->hwnd, DWMWA_CLOAK, &off, sizeof off);
}

/* A pin is above other windows when all pins are, or when it was told to be itself. */
static void pin_layer(Pin *p)
{
    SetWindowPos(p->hwnd, P.top_all || p->top ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void pin_top_all(bool on)
{
    P.top_all = on;
    for (Pin *p = P.list; p; p = p->next)
        pin_layer(p);
}

void pin_set_shelf(bool enabled, int max_items, int theme)
{
    P.shelf_enabled = enabled;
    P.shelf_max = max_items;
    P.shelf_theme = theme;
}

static Pin *pin_of(HWND h) { return (Pin *)GetWindowLongPtrW(h, GWLP_USERDATA); }

static float pin_scale(Pin *p) { return (float)GetDpiForWindow(p->hwnd) / 96.f; }

static HFONT label_font(float s)
{
    return CreateFontW(-(int)lroundf(12.f * s), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, T(FONT));
}

/* Stretched the fast way, which gives other pixels straight onto the window than into a bitmap. */
static bool enlarged(Pin *p, const RECT *rc)
{
    return rc->right >= p->img.w && (rc->right != p->img.w || rc->bottom != p->img.h);
}

static void label_changed(Pin *p, RECT place)
{
    RECT rc;
    GetClientRect(p->hwnd, &rc);
    InvalidateRect(p->hwnd, enlarged(p, &rc) ? NULL : &place, FALSE);
}

static void flash_label(Pin *p, const WCHAR *text)
{
    lstrcpynW(p->label, text, COUNTOF(p->label));
    float s = pin_scale(p);
    int pad = (int)lroundf(6.f * s);
    HDC dc = GetDC(p->hwnd);
    HFONT f = label_font(s);
    HGDIOBJ of = SelectObject(dc, f);
    SIZE sz = {0, 0};
    GetTextExtentPoint32W(dc, p->label, lstrlenW(p->label), &sz);
    SelectObject(dc, of);
    DeleteObject(f);
    ReleaseDC(p->hwnd, dc);
    RECT was = p->label_rc;
    p->label_rc = (RECT){0, 0, sz.cx + pad * 2, sz.cy + pad};
    p->label_s = s;
    SetTimer(p->hwnd, TIMER_LABEL, 900, NULL);
    label_changed(p, rect_union(was, p->label_rc));
}

static void set_zoom(Pin *p, float z, POINT anchor)
{
    float maxz = fminf(16.f, 16000.f / (float)MAXI(p->img.w, p->img.h));
    z = fmaxf(0.05f, fminf(z, maxz));
    RECT wr;
    GetWindowRect(p->hwnd, &wr);
    float fx = (float)(anchor.x - wr.left) / (float)MAXI(1, wr.right - wr.left);
    float fy = (float)(anchor.y - wr.top) / (float)MAXI(1, wr.bottom - wr.top);
    int nw = MAXI(8, (int)lroundf((float)p->img.w * z)), nh = MAXI(8, (int)lroundf((float)p->img.h * z));
    int nx = anchor.x - (int)lroundf(fx * (float)nw), ny = anchor.y - (int)lroundf(fy * (float)nh);
    p->zoom = z;
    SetWindowPos(p->hwnd, NULL, nx, ny, nw, nh, SWP_NOZORDER | SWP_NOACTIVATE);
    if (nw != wr.right - wr.left || nh != wr.bottom - wr.top) {
        p->rough = nw < p->img.w && SetTimer(p->hwnd, TIMER_REST, 120, NULL);
        InvalidateRect(p->hwnd, NULL, FALSE);
    }
    WCHAR t[16];
    wsprintfW(t, L"%d%%", (int)lroundf(z * 100.f));
    flash_label(p, t);
}

static void set_alpha(Pin *p, int pct)
{
    p->alpha = CLAMPI(pct, 10, 100);
    LONG ex = GetWindowLongW(p->hwnd, GWL_EXSTYLE);
    if (p->alpha < 100) {
        if (!(ex & WS_EX_LAYERED))
            SetWindowLongW(p->hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
        SetLayeredWindowAttributes(p->hwnd, 0, (BYTE)(p->alpha * 255 / 100), LWA_ALPHA);
    } else if (ex & WS_EX_LAYERED) {
        /* fully opaque again: drop the layered style, it costs composition work */
        SetWindowLongW(p->hwnd, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
        RedrawWindow(p->hwnd, NULL, NULL, RDW_INVALIDATE | RDW_FRAME);
    }
    WCHAR t[24];
    wsprintfW(t, T(PIN_OPACITY), p->alpha);
    flash_label(p, t);
}

static void pin_copy(Pin *p)
{
    clip_put_image(P.daemon, p->img.px, p->img.w, p->img.w, p->img.h);
    flash_label(p, T(PIN_COPIED));
}

static void pin_free(Pin *p)
{
    img_destroy(&p->img);
    mem_free(p);
}

static void pin_save(Pin *p)
{
    /* The dialog runs a nested message loop in which this pin may be closed: while a save
     * is under way, WM_NCDESTROY leaves the picture and the Pin to it. */
    WCHAR path[MAX_PATH * 2];
    RECT r;
    GetWindowRect(p->hwnd, &r);
    p->saving++;
    bool named = save_dialog(path, COUNTOF(path), (r.left + r.right) / 2, (r.top + r.bottom) / 2); /* by what lies beneath */
    bool ok = named && image_save(path, p->img.px, p->img.w, p->img.w, p->img.h);
    p->saving--;
    if (!p->hwnd) {
        if (!p->saving)
            pin_free(p);
    } else if (named) {
        flash_label(p, ok ? T(PIN_SAVED) : T(PIN_SAVE_FAILED));
    }
}

static void pin_menu(Pin *p, POINT at)
{
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, CM_COPY, T(PM_COPY));
    AppendMenuW(m, MF_STRING, CM_SAVE, T(PM_SAVE));
    if (ocr_there)
        AppendMenuW(m, MF_STRING, CM_OCR, T(PM_OCR));
    if (P.shelf_enabled)
        AppendMenuW(m, MF_STRING, CM_TO_SHELF, T(PM_TO_SHELF));
    AppendMenuW(m, MF_STRING | (p->zoom == 1.f && p->alpha == 100 ? MF_GRAYED : 0), CM_RESET, T(PM_RESET));
    AppendMenuW(m, MF_STRING | (P.top_all ? MF_CHECKED : 0), CM_TOP_ALL, T(PM_TOP_ALL));
    AppendMenuW(m, MF_STRING | (p->top ? MF_CHECKED : 0), CM_TOP, T(PM_TOP));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, CM_CLOSE, T(PM_CLOSE));
    AppendMenuW(m, MF_STRING, CM_CLOSE_ALL, T(M_CLOSE_PINS));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, CM_SETTINGS, T(M_SETTINGS)); /* a way in that does not need the tray icon */
    HWND h = p->hwnd;
    SetForegroundWindow(h);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, at.x, at.y, 0, h, NULL);
    DestroyMenu(m);
    PostMessageW(h, WM_NULL, 0, 0);
    if (!IsWindow(h))
        return;
    switch (cmd) {
    case CM_COPY: pin_copy(p); break;
    case CM_SAVE: pin_save(p); break;
    case CM_OCR: { /* the text of the picture as it was pinned, to the clipboard */
        RECT wr;
        GetWindowRect(h, &wr);
        ocr_picture(p->img.px, p->img.w, p->img.h, wr, NULL);
        break;
    }
    case CM_TO_SHELF:
        if (shelf_add_pixels(p->img.px, p->img.w, p->img.w, p->img.h, true,
                             P.shelf_enabled, P.shelf_max, P.shelf_theme))
            DestroyWindow(h);
        break;
    case CM_RESET: {
        RECT wr;
        GetWindowRect(h, &wr);
        POINT tl = {wr.left, wr.top};
        set_alpha(p, 100);
        set_zoom(p, 1.f, tl);
        break;
    }
    case CM_TOP_ALL: /* the setting of the preferences, from here */
        pin_top_all(!P.top_all);
        config_set_pin_top(P.top_all);
        break;
    case CM_TOP:
        p->top = !p->top;
        pin_layer(p);
        break;
    case CM_CLOSE: DestroyWindow(h); break;
    case CM_CLOSE_ALL: pin_close_all(); break;
    case CM_SETTINGS: settings_open(NULL); break;
    }
}

static void paint_picture(Pin *p, HDC dc, const RECT *rc)
{
    if (rc->right == p->img.w && rc->bottom == p->img.h) {
        BitBlt(dc, 0, 0, rc->right, rc->bottom, p->img.dc, 0, 0, SRCCOPY);
    } else {
        SetStretchBltMode(dc, enlarged(p, rc) || p->rough ? COLORONCOLOR : HALFTONE);
        SetBrushOrgEx(dc, 0, 0, NULL);
        StretchBlt(dc, 0, 0, rc->right, rc->bottom, p->img.dc, 0, 0, p->img.w, p->img.h, SRCCOPY);
    }
}

/* An outline, so a pin stands out from what is behind it: the accent color on the pin in use. Its last row
 * is where the frame reaches into the window (for the shadow). DWM shows the frame through pixels without
 * alpha, which is how GDI paints, so that row is drawn from a pixel that has it. */
static void paint_outline(Pin *p, HDC dc, const RECT *rc)
{
    uint32_t c = GetForegroundWindow() == p->hwnd ? 0xFF1A8CFF : 0xFF808080;
    HBRUSH edge = CreateSolidBrush(RGB(c >> 16 & 0xFF, c >> 8 & 0xFF, c & 0xFF));
    FrameRect(dc, rc, edge);
    DeleteObject(edge);
    BITMAPINFO bi = {{sizeof(BITMAPINFOHEADER), 1, 1, 1, 32, BI_RGB}};
    SetStretchBltMode(dc, COLORONCOLOR); /* HALFTONE drops the alpha */
    StretchDIBits(dc, 0, rc->bottom - 1, rc->right, 1, 0, 0, 1, 1, &c, &bi, DIB_RGB_COLORS, SRCCOPY);
}

/* The label, composed off-screen so it never flickers: by itself, or with all of an enlarged pin.
 * What is painted afterwards goes around what was composed; false when nothing is left for it. */
static bool compose_label(Pin *p, HDC dc, const RECT *rc)
{
    bool all = enlarged(p, rc), more = true;
    RECT part = all ? *rc : p->label_rc;
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, part.right, part.bottom);
    if (mem && bmp) {
        HGDIOBJ old = SelectObject(mem, bmp);
        if (all) {
            paint_picture(p, mem, rc);
            paint_outline(p, mem, rc);
        }
        HFONT f = label_font(p->label_s);
        HGDIOBJ of = SelectObject(mem, f);
        HBRUSH br = CreateSolidBrush(RGB(32, 32, 32));
        FillRect(mem, &p->label_rc, br);
        DeleteObject(br);
        SetBkMode(mem, TRANSPARENT);
        SetTextColor(mem, RGB(255, 255, 255));
        DrawTextW(mem, p->label, -1, &p->label_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(mem, of);
        DeleteObject(f);
        BitBlt(dc, 0, 0, part.right, part.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        more = ExcludeClipRect(dc, 0, 0, part.right, part.bottom) != NULLREGION;
    }
    if (mem)
        DeleteDC(mem);
    if (bmp)
        DeleteObject(bmp);
    return more;
}

static void paint(Pin *p)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(p->hwnd, &ps);
    RECT rc;
    GetClientRect(p->hwnd, &rc);
    if (rect_empty(&p->label_rc) || compose_label(p, dc, &rc)) {
        paint_picture(p, dc, &rc);
        paint_outline(p, dc, &rc);
    }
    EndPaint(p->hwnd, &ps);
}

static int pin_edge_hit(Pin *p, POINT pt)
{
    RECT rc;
    GetClientRect(p->hwnd, &rc);
    int b = MAXI(5, (int)lroundf(6.f * pin_scale(p)));
    int bx = MINI(b, MAXI(0, (rc.right - 8) / 2));
    int by = MINI(b, MAXI(0, (rc.bottom - 8) / 2));
    int cx = MINI(b * 2, MAXI(0, (rc.right - 8) / 2));
    int cy = MINI(b * 2, MAXI(0, (rc.bottom - 8) / 2));
    int e = 0;
    if (bx > 0) {
        if (pt.x < bx) e |= PIN_EDGE_L;
        else if (pt.x >= rc.right - bx) e |= PIN_EDGE_R;
    }
    if (by > 0) {
        if (pt.y < by) e |= PIN_EDGE_T;
        else if (pt.y >= rc.bottom - by) e |= PIN_EDGE_B;
    }
    if ((e & (PIN_EDGE_L | PIN_EDGE_R)) && !(e & (PIN_EDGE_T | PIN_EDGE_B)) && cy > 0) {
        if (pt.y < cy) e |= PIN_EDGE_T;
        else if (pt.y >= rc.bottom - cy) e |= PIN_EDGE_B;
    } else if ((e & (PIN_EDGE_T | PIN_EDGE_B)) && !(e & (PIN_EDGE_L | PIN_EDGE_R)) && cx > 0) {
        if (pt.x < cx) e |= PIN_EDGE_L;
        else if (pt.x >= rc.right - cx) e |= PIN_EDGE_R;
    }
    return e;
}

static const WCHAR *pin_edge_cursor(int e)
{
    if (e == (PIN_EDGE_L | PIN_EDGE_T) || e == (PIN_EDGE_R | PIN_EDGE_B))
        return IDC_SIZENWSE;
    if (e == (PIN_EDGE_R | PIN_EDGE_T) || e == (PIN_EDGE_L | PIN_EDGE_B))
        return IDC_SIZENESW;
    if (e & (PIN_EDGE_L | PIN_EDGE_R))
        return IDC_SIZEWE;
    if (e & (PIN_EDGE_T | PIN_EDGE_B))
        return IDC_SIZENS;
    return IDC_SIZEALL;
}

static LRESULT CALLBACK pin_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_NCCREATE) {
        Pin *np = ((CREATESTRUCTW *)lp)->lpCreateParams;
        np->hwnd = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)np);
    }
    Pin *p = pin_of(h);
    if (!p)
        return DefWindowProcW(h, m, wp, lp);
    switch (m) {
    case WM_NCCALCSIZE:
        if (wp)
            return 0; /* no non-client area: the image is the whole window */
        break;
    case WM_NCHITTEST:
        return HTCLIENT;
    case WM_NCACTIVATE:
        return DefWindowProcW(h, m, wp, -1); /* do not repaint a frame we do not have */
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = mm->ptMinTrackSize.y = 1;
        mm->ptMaxTrackSize.x = mm->ptMaxTrackSize.y = 32000;
        return 0;
    }
    case WM_SYSCOMMAND: {
        UINT c = (UINT)(wp & 0xFFF0);
        if (c == SC_MAXIMIZE || c == SC_MINIMIZE || c == SC_SIZE || c == SC_RESTORE)
            return 0;
        break;
    }
    case WM_DPICHANGED:
        return 0; /* keep physical pixel size across monitors */
    case WM_ERASEBKGND:
        return 1;
    case WM_ACTIVATE: /* the outline changes color; posted, as GetForegroundWindow is right only after the activation */
        PostMessageW(h, WM_APP_OUTLINE, 0, 0);
        break;
    case WM_APP_OUTLINE: { /* straight onto the window: nothing else is painted for it */
        RECT rc;
        GetClientRect(h, &rc);
        HDC dc = GetDC(h);
        ExcludeClipRect(dc, 0, 0, p->label_rc.right, p->label_rc.bottom);
        paint_outline(p, dc, &rc);
        ReleaseDC(h, dc);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && (HWND)wp == h) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(h, &pt);
            int e = p->drag ? p->resize_edge : pin_edge_hit(p, pt);
            SetCursor(LoadCursorW(NULL, pin_edge_cursor(e)));
            return TRUE;
        }
        break;
    case WM_PAINT:
        paint(p);
        return 0;
    case WM_LBUTTONDOWN: {
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        p->resize_edge = pin_edge_hit(p, pt);
        SetCapture(h);
        p->drag = true;
        GetCursorPos(&p->drag_pt);
        GetWindowRect(h, &p->win_rc);
        p->win_pt.x = p->win_rc.left;
        p->win_pt.y = p->win_rc.top;
        SetCursor(LoadCursorW(NULL, pin_edge_cursor(p->resize_edge)));
        return 0;
    }
    case WM_MOUSEMOVE:
        if (p->drag) {
            POINT c;
            GetCursorPos(&c);
            if (!p->resize_edge) {
                int nx = p->win_pt.x + c.x - p->drag_pt.x;
                int ny = p->win_pt.y + c.y - p->drag_pt.y;
                SetWindowPos(h, NULL, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                if (P.shelf_enabled) {
                    RECT cur_rc = {nx, ny, nx + (p->win_rc.right - p->win_rc.left),
                                   ny + (p->win_rc.bottom - p->win_rc.top)};
                    bool over = shelf_pin_drag_check(c, &cur_rc, true, true);
                    if (over && !p->shelf_over) {
                        flash_label(p, T(SH_DROP_HINT));
                    } else if (!over && p->shelf_over) {
                        KillTimer(h, TIMER_LABEL);
                        label_changed(p, p->label_rc);
                        p->label_rc = (RECT){0};
                    }
                    p->shelf_over = over;
                }
            } else {
                int e = p->resize_edge;
                int dx = c.x - p->drag_pt.x, dy = c.y - p->drag_pt.y;
                int w0 = p->win_rc.right - p->win_rc.left;
                int h0 = p->win_rc.bottom - p->win_rc.top;
                int cw = (e & PIN_EDGE_L) ? w0 - dx : (e & PIN_EDGE_R) ? w0 + dx : w0;
                int ch = (e & PIN_EDGE_T) ? h0 - dy : (e & PIN_EDGE_B) ? h0 + dy : h0;
                bool has_h = (e & (PIN_EDGE_L | PIN_EDGE_R)) != 0;
                bool has_v = (e & (PIN_EDGE_T | PIN_EDGE_B)) != 0;
                float z;
                if (has_h && has_v) {
                    double iw = (double)p->img.w, ih = (double)p->img.h;
                    z = (float)(((double)cw * iw + (double)ch * ih) / (iw * iw + ih * ih));
                } else if (has_h) {
                    z = (float)cw / (float)p->img.w;
                } else {
                    z = (float)ch / (float)p->img.h;
                }
                float maxz = fminf(16.f, 16000.f / (float)MAXI(p->img.w, p->img.h));
                z = fmaxf(0.05f, fminf(z, maxz));
                int nw = MAXI(8, (int)lroundf((float)p->img.w * z));
                int nh = MAXI(8, (int)lroundf((float)p->img.h * z));
                int nx = (e & PIN_EDGE_L) ? p->win_rc.right - nw
                       : (e & PIN_EDGE_R) ? p->win_rc.left
                                          : (p->win_rc.left + p->win_rc.right - nw) / 2;
                int ny = (e & PIN_EDGE_T) ? p->win_rc.bottom - nh
                       : (e & PIN_EDGE_B) ? p->win_rc.top
                                          : (p->win_rc.top + p->win_rc.bottom - nh) / 2;
                p->zoom = z;
                SetWindowPos(h, NULL, nx, ny, nw, nh, SWP_NOZORDER | SWP_NOACTIVATE);
                p->rough = nw < p->img.w;
                InvalidateRect(h, NULL, FALSE);
                WCHAR t[16];
                wsprintfW(t, L"%d%%", (int)lroundf(z * 100.f));
                flash_label(p, t);
            }
        }
        return 0;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (p->drag) {
            bool was_rough = p->rough;
            bool drop_shelf = p->shelf_over;
            p->drag = false;
            p->resize_edge = 0;
            p->shelf_over = false;
            if (drop_shelf)
                shelf_pin_drag_check((POINT){0, 0}, NULL, false, true);
            if (m == WM_LBUTTONUP)
                ReleaseCapture();
            if (m == WM_LBUTTONUP && drop_shelf && P.shelf_enabled &&
                shelf_add_pixels(p->img.px, p->img.w, p->img.w, p->img.h, true,
                                 P.shelf_enabled, P.shelf_max, P.shelf_theme)) {
                DestroyWindow(h);
                return 0;
            }
            if (was_rough) {
                p->rough = false;
                KillTimer(h, TIMER_REST);
                InvalidateRect(h, NULL, FALSE);
            }
        } else {
            p->resize_edge = 0;
            p->shelf_over = false;
        }
        return 0;
    case WM_LBUTTONDBLCLK:
        DestroyWindow(h);
        return 0;
    case WM_MOUSEWHEEL: {
        int d = GET_WHEEL_DELTA_WPARAM(wp);
        if (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) {
            set_alpha(p, p->alpha + (d > 0 ? 10 : -10));
        } else {
            POINT c = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            float z = p->zoom * (d > 0 ? 1.1f : 1.f / 1.1f);
            if ((p->zoom < 1.f && z > 1.f) || (p->zoom > 1.f && z < 1.f) || fabsf(z - 1.f) < 0.02f)
                z = 1.f; /* always stop at 100% on the way through */
            set_zoom(p, z, c);
        }
        return 0;
    }
    case WM_KILLFOCUS:
        p->esc_down = false;
        break;
    case WM_KEYDOWN: {
        bool ctrl = GetKeyState(VK_CONTROL) < 0;
        if (wp == VK_ESCAPE) {
            if (!(lp & (1L << 30)))
                p->esc_down = true;
        } else if (ctrl && wp == 'C')
            pin_copy(p);
        else if (ctrl && wp == 'S')
            pin_save(p);
        return 0;
    }
    case WM_KEYUP:
        if (wp == VK_ESCAPE && p->esc_down) {
            p->esc_down = false;
            DestroyWindow(h);
        }
        return 0;
    case WM_CONTEXTMENU: {
        POINT at = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (at.x == -1 && at.y == -1) {
            RECT wr;
            GetWindowRect(h, &wr);
            at.x = wr.left;
            at.y = wr.top;
        }
        pin_menu(p, at);
        return 0;
    }
    case WM_TIMER:
        if (wp == TIMER_LABEL) {
            KillTimer(h, TIMER_LABEL);
            label_changed(p, p->label_rc);
            p->label_rc = (RECT){0};
        } else if (wp == TIMER_REST) {
            KillTimer(h, TIMER_REST);
            if (p->rough) {
                p->rough = false;
                InvalidateRect(h, NULL, FALSE);
            }
        }
        return 0;
    case WM_NCDESTROY: {
        RemovePropW(h, L"NonRudeHWND");
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        Pin **pp = &P.list;
        while (*pp && *pp != p)
            pp = &(*pp)->next;
        if (*pp) { /* not listed yet = creation failed; pin_add frees it */
            *pp = p->next;
            P.count--;
            p->hwnd = NULL;
            if (!p->saving)
                pin_free(p);
            PostMessageW(P.daemon, WM_APP_CAPTURE_END, 1, 0); /* a once process may quit with its last pin */
        }
        return 0;
    }
    }
    return DefWindowProcW(h, m, wp, lp);
}

bool pin_init(HINSTANCE inst, HWND daemon)
{
    P.inst = inst;
    P.daemon = daemon;
    P.top_all = true; /* until the settings say otherwise */
    WNDCLASSW wc = {0};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = pin_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, IDC_SIZEALL);
    wc.lpszClassName = L"CapGo.pin";
    return RegisterClassW(&wc) != 0;
}

int pin_add_id(Img *img, int x, int y, bool at_cursor, RECT *out_rc)
{
    Pin *p = mem_alloc(sizeof *p);
    if (!p) {
        img_destroy(img);
        return 0;
    }
    p->img = *img;
    memset(img, 0, sizeof *img);
    p->zoom = 1.f;
    p->alpha = 100;
    int w = p->img.w, h = p->img.h;
    if (at_cursor) {
        POINT c = {0, 0};
        GetCursorPos(&c);
        MONITORINFO mi = {sizeof mi};
        GetMonitorInfoW(MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST), &mi);
        RECT wa = mi.rcWork;
        float fit = fminf(0.9f * (float)(wa.right - wa.left) / (float)w, 0.9f * (float)(wa.bottom - wa.top) / (float)h);
        if (fit < 1.f) {
            p->zoom = fit;
            w = MAXI(8, (int)lroundf((float)w * fit));
            h = MAXI(8, (int)lroundf((float)h * fit));
        }
        x = CLAMPI((int)c.x - w / 2, (int)wa.left, (int)wa.right - w);
        y = CLAMPI((int)c.y - h / 2, (int)wa.top, (int)wa.bottom - h);
    }
    /* WS_CAPTION (non-client area removed in WM_NCCALCSIZE) gives the native DWM shadow. */
    HWND hw = CreateWindowExW((P.top_all ? WS_EX_TOPMOST : 0) | WS_EX_TOOLWINDOW, L"CapGo.pin", L"CapGo", WS_POPUP | WS_CAPTION, x, y, w,
                              h, NULL, NULL, P.inst, p);
    if (!hw) {
        pin_free(p);
        return 0;
    }
    p->id = ++P.next_id;
    p->next = P.list;
    P.list = p;
    P.count++;
    MARGINS mg = {0, 0, 0, 1};
    DwmExtendFrameIntoClientArea(hw, &mg);
    DWORD corner = 1; /* DWMWCP_DONOTROUND */
    DwmSetWindowAttribute(hw, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    BOOL still = TRUE; /* it is there at once: no opening or closing animation */
    DwmSetWindowAttribute(hw, DWMWA_TRANSITIONS_FORCEDISABLED, &still, sizeof still);
    SetPropW(hw, L"NonRudeHWND", (HANDLE)1);
    SetWindowPos(hw, P.top_all ? HWND_TOPMOST : HWND_TOP, x, y, w, h, SWP_FRAMECHANGED | SWP_NOACTIVATE);
    pin_reveal(p, p->next);
    SetForegroundWindow(hw);
    if (out_rc)
        SetRect(out_rc, x, y, x + w, y + h);
    return p->id;
}

bool pin_add(Img *img, int x, int y, bool at_cursor)
{
    return pin_add_id(img, x, y, at_cursor, NULL) != 0;
}

bool pin_close_id(int id)
{
    for (Pin *p = P.list; p; p = p->next)
        if (p->id == id) {
            DestroyWindow(p->hwnd);
            return true;
        }
    return false;
}

void pin_list(bool json, Str *out)
{
    if (json)
        str_add(out, L"{\"ok\":true,\"pins\":[");
    bool first = true;
    for (Pin *p = P.list; p; p = p->next) {
        RECT r = {0};
        GetWindowRect(p->hwnd, &r);
        bool vis = IsWindowVisible(p->hwnd) != 0;
        int pct = (int)(p->zoom * 100.0f + 0.5f);
        if (json) {
            if (!first)
                str_add(out, L",");
            str_addf(out,
                     L"{\"id\":%d,\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d,\"visible\":%s,\"zoom\":%d.%02d}",
                     p->id, (int)r.left, (int)r.top, (int)(r.right - r.left), (int)(r.bottom - r.top),
                     vis ? L"true" : L"false", pct / 100, pct % 100);
        } else {
            str_addf(out, L"#%d\t%dx%d at (%d,%d)\t%d%%%s\n", p->id, (int)(r.right - r.left),
                     (int)(r.bottom - r.top), (int)r.left, (int)r.top, pct, vis ? L"" : L" [hidden]");
        }
        first = false;
    }
    if (json)
        str_add(out, L"]}\n");
    else if (first)
        str_addf(out, L"%s: 0\n", T(ST_PINS));
}

void pin_also_save(int x, int y) /* pin_add puts the newest first */
{
    const Img *im = &P.list->img;
    also_save(im->px, im->w, im->h, x + im->w / 2, y + im->h / 2);
}

bool pin_any_visible(void)
{
    for (Pin *p = P.list; p; p = p->next)
        if (IsWindowVisible(p->hwnd))
            return true;
    return false;
}

void pin_toggle_all(void)
{
    if (pin_any_visible()) {
        for (Pin *p = P.list; p; p = p->next)
            ShowWindow(p->hwnd, SW_HIDE);
    } else if (P.list) {
        pin_reveal(P.list, NULL);
    }
}

void pin_close_all(void)
{
    while (P.list)
        DestroyWindow(P.list->hwnd);
}

int pin_count(void) { return P.count; }

typedef struct { int32_t w, h, x, y, placed; uint32_t pixels[]; } PinWire; /* placed: top-left at (x, y), else at the cursor */
#define PIN_WIRE_LIMIT (256u * 1024 * 1024)
bool pin_send(const Img *image, const POINT *at)
{
    HWND daemon = ipc_find(); if (!daemon) return false;
    uint64_t size = sizeof(PinWire) + (uint64_t)image->w * image->h * 4;
    if (size > PIN_WIRE_LIMIT) return false;
    PinWire *wire = mem_alloc((size_t)size); if (!wire) return false;
    wire->w = image->w; wire->h = image->h;
    if (at) wire->x = at->x, wire->y = at->y, wire->placed = 1;
    memcpy(wire->pixels, image->px, (size_t)size - sizeof *wire);
    COPYDATASTRUCT data = {IPC_PIN, (DWORD)size, wire}; DWORD_PTR result = 0;
    bool ok = SendMessageTimeoutW(daemon, WM_COPYDATA, 0, (LPARAM)&data, SMTO_ABORTIFHUNG, 5000, &result) && result == IPC_BASE + EXIT_OK;
    mem_free(wire); return ok;
}
bool pin_receive(const COPYDATASTRUCT *data)
{
    if (!data->lpData || data->cbData < sizeof(PinWire) || data->cbData > PIN_WIRE_LIMIT) return false;
    const PinWire *wire = data->lpData;
    if (wire->w <= 0 || wire->h <= 0 || sizeof *wire + (uint64_t)wire->w * wire->h * 4 != data->cbData) return false;
    Img image = {0}; if (!img_create(&image, wire->w, wire->h)) return false;
    memcpy(image.px, wire->pixels, data->cbData - sizeof *wire);
    return pin_add(&image, wire->x, wire->y, !wire->placed);
}
