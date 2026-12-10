/* Exercise the CLI loop with synthetic pixels and Win32 boundaries: no desktop/input access. */
#include "../src/common.h"
#include <stdio.h>

bool img_create(Img *im, int w, int h);
void img_destroy(Img *im);

static int live_imgs;
static bool track_img_create(Img *im, int w, int h)
{
    bool ok = img_create(im, w, h);
    if (ok)
        live_imgs++;
    return ok;
}
static void track_img_destroy(Img *im)
{
    if (im && (im->bmp || im->dc || im->px))
        live_imgs--;
    img_destroy(im);
}

static HDC fake_dc(HWND w);
static int fake_release(HWND w, HDC dc);
static BOOL fake_blit(HDC dst, int dx, int dy, int w, int h, HDC src, int sx, int sy, DWORD rop);
static BOOL fake_print_window(HWND w, HDC dc, UINT flags);
static BOOL fake_screen_to_client(HWND w, LPPOINT pt);
static HWND fake_child_from_point(HWND parent, POINT pt, UINT flags);
static BOOL fake_monitor(HMONITOR m, LPMONITORINFO mi);
static HWND fake_hit(POINT pt);
static HWND fake_ancestor(HWND w, UINT flags);
static HWND forbidden_foreground(void);
static BOOL fake_rect(HWND w, LPRECT rc);
static BOOL fake_window(HWND w);
static BOOL fake_visible(HWND w);
static BOOL fake_iconic(HWND w);
static LRESULT fake_wheel(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT flags, UINT timeout, PDWORD_PTR result);
static void fake_sleep(DWORD ms);
static BOOL fake_write(HANDLE h, LPCVOID p, DWORD n, LPDWORD written, LPOVERLAPPED overlapped);
static BOOL forbidden_cursor(int x, int y);
static UINT forbidden_input(UINT n, LPINPUT input, int size);
static BOOL forbidden_focus(HWND w);

#define img_create track_img_create
#define img_destroy track_img_destroy
#define GetDC fake_dc
#define ReleaseDC fake_release
#define BitBlt fake_blit
#define PrintWindow fake_print_window
#define ScreenToClient fake_screen_to_client
#define ChildWindowFromPointEx fake_child_from_point
#define GetMonitorInfoW fake_monitor
#define WindowFromPoint fake_hit
#define GetAncestor fake_ancestor
#define GetForegroundWindow forbidden_foreground
#define GetWindowRect fake_rect
#define IsWindow fake_window
#define IsWindowVisible fake_visible
#define IsIconic fake_iconic
#define SendMessageTimeoutW fake_wheel
#define Sleep fake_sleep
#define WriteFile fake_write
#define SetCursorPos forbidden_cursor
#define SendInput forbidden_input
#define SetForegroundWindow forbidden_focus
#include "../src/scroll.c"
#undef img_create
#undef img_destroy
#undef GetDC
#undef ReleaseDC
#undef BitBlt
#undef PrintWindow
#undef ScreenToClient
#undef ChildWindowFromPointEx
#undef GetMonitorInfoW
#undef WindowFromPoint
#undef GetAncestor
#undef GetForegroundWindow
#undef GetWindowRect
#undef IsWindow
#undef IsWindowVisible
#undef IsIconic
#undef SendMessageTimeoutW
#undef Sleep
#undef WriteFile
#undef SetCursorPos
#undef SendInput
#undef SetForegroundWindow
#include "../src/util.c"
#include "../src/lang.c"

enum {
    WIN_NORMAL,
    WIN_CROP,
    WIN_BG_SWITCH,
    WIN_OCCLUDED,
    WIN_PW_FALLBACK,
    WIN_PW_FAIL,
    WIN_MOVE,
    WIN_CLOSE,
    WIN_MINIMIZE,
    WIN_STATIC,
    WIN_ANIMATION,
    WIN_LOST,
    WIN_LATE_LOST,
    WIN_INPUT_FAIL,
    RECT_NORMAL,
    RECT_SWITCH,
    RECT_COVER,
    RECT_GRAB_FAIL
};

static int mode, sent, saved, save_w, save_h, forbidden, failures, checks;
static int pw_calls, pw_fallback_seen, blit_calls, hit_calls, child_calls;
static char output[4096];
static DWORD output_len;
static const HWND root = (HWND)(uintptr_t)0x100, child = (HWND)(uintptr_t)0x101;
static const int child_origin_x = -30, child_origin_y = -25;

static void check(bool ok, const char *what)
{
    checks++;
    if (!ok) {
        fprintf(stderr, "FAIL: %s (mode %d, output %s)\n", what, mode, output);
        failures++;
    }
}

static bool is_window_mode(void) { return mode < RECT_NORMAL; }

static RECT current_bounds(void)
{
    if (mode == WIN_CROP)
        return (RECT){-49, -45, 29, 29};
    return (RECT){-42, -42, 22, 22};
}

static uint32_t expected_color(int y, int offset)
{
    return (uint32_t)(y + offset + 1) * 2654435761u;
}

static int current_offset(void)
{
    if (mode == WIN_STATIC || mode == WIN_ANIMATION)
        return 0;
    if ((mode == WIN_LOST && sent) || (mode == WIN_LATE_LOST && sent >= 2))
        return 500;
    return sent * 16;
}

static HDC fake_dc(HWND w) { (void)w; return (HDC)(uintptr_t)1; }
static int fake_release(HWND w, HDC dc) { (void)w; (void)dc; return 1; }
static BOOL fake_monitor(HMONITOR m, LPMONITORINFO mi)
{
    (void)m;
    mi->rcMonitor = (RECT){-100, -100, 200, 200};
    return TRUE;
}
static HWND fake_hit(POINT pt)
{
    (void)pt;
    hit_calls++;
    if (mode == WIN_OCCLUDED)
        return (HWND)(uintptr_t)0x200;
    return mode == RECT_COVER && sent ? (HWND)(uintptr_t)0x200 : child;
}
static HWND fake_ancestor(HWND w, UINT flags)
{
    (void)flags;
    return w == child || w == root ? root : w;
}
static HWND forbidden_foreground(void) { forbidden++; return root; }
static BOOL fake_rect(HWND w, LPRECT rc)
{
    (void)w;
    *rc = current_bounds();
    if (mode == WIN_MOVE && sent) {
        rc->top += 1;
        rc->bottom += 1;
    }
    return TRUE;
}
static BOOL fake_window(HWND w)
{
    if (w != child && w != root)
        return FALSE;
    return !(mode == WIN_CLOSE && sent);
}
static BOOL fake_visible(HWND w) { return w == root; }
static BOOL fake_iconic(HWND w)
{
    (void)w;
    return mode == WIN_MINIMIZE && sent;
}
static void fake_sleep(DWORD ms) { (void)ms; }
static BOOL forbidden_cursor(int x, int y) { (void)x; (void)y; forbidden++; return FALSE; }
static UINT forbidden_input(UINT n, LPINPUT input, int size) { (void)n; (void)input; (void)size; forbidden++; return 0; }
static BOOL forbidden_focus(HWND w) { (void)w; forbidden++; return FALSE; }

static BOOL fake_screen_to_client(HWND w, LPPOINT pt)
{
    check(w == root || w == child, "ScreenToClient only queries target hierarchy");
    if (w == root) {
        RECT b = current_bounds();
        pt->x -= b.left;
        pt->y -= b.top;
    } else {
        pt->x -= child_origin_x;
        pt->y -= child_origin_y;
    }
    return TRUE;
}

static HWND fake_child_from_point(HWND parent, POINT pt, UINT flags)
{
    child_calls++;
    check(flags == (CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT),
          "ChildWindowFromPointEx skips invisible, disabled, and transparent children");
    if (parent == root) {
        RECT b = current_bounds();
        check(pt.x == -10 - b.left && pt.y == -10 - b.top, "root client coordinates match screen scroll point");
        return child;
    }
    if (parent == child) {
        check(pt.x == -10 - child_origin_x && pt.y == -10 - child_origin_y,
              "child client coordinates reset from screen scroll point");
        return child;
    }
    return NULL;
}

static BOOL fake_print_window(HWND w, HDC dc, UINT flags)
{
    pw_calls++;
    check(w == root, "PrintWindow targets the root window");
    check(flags == PW_RENDERFULLCONTENT || flags == 0, "PrintWindow uses expected flags");
    if (mode == WIN_PW_FALLBACK && flags == PW_RENDERFULLCONTENT) {
        pw_fallback_seen = 1;
        return FALSE;
    }
    if (mode == WIN_PW_FAIL)
        return FALSE;

    HBITMAP bmp = (HBITMAP)GetCurrentObject(dc, OBJ_BITMAP);
    DIBSECTION ds = {0};
    int got = bmp ? GetObjectW(bmp, sizeof ds, &ds) : 0;
    check(got == (int)sizeof ds && ds.dsBm.bmBits != NULL, "PrintWindow DC has a backing DIB section");
    if (got != (int)sizeof ds || !ds.dsBm.bmBits)
        return FALSE;

    int bw = ds.dsBm.bmWidth;
    int bh = ds.dsBm.bmHeight;
    RECT b = current_bounds();
    int cx = -42 - b.left, cy = -42 - b.top;
    check(bw == b.right - b.left && bh == b.bottom - b.top, "PrintWindow target bitmap matches GetWindowRect size");

    uint32_t *px = (uint32_t *)ds.dsBm.bmBits;
    for (int i = 0; i < bw * bh; i++)
        px[i] = 0xAA112233u; /* sentinel margin value outside cropped region */

    int offset = current_offset();
    for (int y = 0; y < 64; y++) {
        uint32_t c = expected_color(y, offset) & 0x00FFFFFFu; /* leave alpha 0 to verify normalization */
        for (int x = 0; x < 64; x++)
            px[(size_t)(cy + y) * bw + (cx + x)] = c;
    }
    if (mode == WIN_ANIMATION && sent)
        px[(size_t)(cy + 32) * bw + (cx + 32)] ^= (uint32_t)sent;
    return TRUE;
}

static LRESULT fake_wheel(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT flags, UINT timeout, PDWORD_PTR result)
{
    check(w == child && msg == WM_MOUSEWHEEL, "wheel is sent to the fixed child HWND");
    check((short)HIWORD(wp) == -3 * WHEEL_DELTA && LOWORD(wp) == 0, "wheel delta and modifiers");
    check((short)LOWORD(lp) == -10 && (short)HIWORD(lp) == -10, "signed screen coordinates");
    check((flags & SMTO_ABORTIFHUNG) && timeout <= 200, "wheel dispatch has a bounded timeout");
    if (mode == WIN_INPUT_FAIL)
        return 0;
    sent++;
    *result = 0;
    return 1;
}

static BOOL fake_blit(HDC dst, int dx, int dy, int w, int h, HDC src, int sx, int sy, DWORD rop)
{
    (void)dst; (void)dx; (void)dy; (void)src; (void)sx; (void)sy; (void)rop;
    blit_calls++;
    if (mode == RECT_GRAB_FAIL && sent)
        return FALSE;
    int offset = current_offset();
    for (int y = 0; y < h; y++) {
        uint32_t color = expected_color(y, offset);
        for (int x = 0; x < w; x++)
            L.shot.px[(size_t)y * w + x] = color;
    }
    return TRUE;
}

bool image_save(const WCHAR *path, const uint32_t *pixels, int stride, int w, int h)
{
    (void)path;
    saved++;
    save_w = w;
    save_h = h;
    if (mode == WIN_CROP && w == 64 && h == 96) {
        for (int y = 0; y < h; y++) {
            uint32_t want = expected_color(y, 0) | 0xFF000000u;
            for (int x = 0; x < w; x++) {
                uint32_t got = pixels[(size_t)y * stride + x];
                if (got == 0xFF112233u || got != want) {
                    check(false, "WIN_CROP output excludes shadow margins and matches expected rows");
                    return true;
                }
            }
        }
    } else if (is_window_mode() && w == 64) {
        for (int y = 0; y < h; y++) {
            if ((pixels[(size_t)y * stride] >> 24) != 0xFFu) {
                check(false, "window-mode output normalizes pixel alpha to opaque");
                break;
            }
        }
    }
    return true;
}

static BOOL fake_write(HANDLE h, LPCVOID p, DWORD n, LPDWORD written, LPOVERLAPPED overlapped)
{
    (void)h; (void)overlapped;
    DWORD copy = MINI(n, sizeof output - output_len - 1);
    memcpy(output + output_len, p, copy);
    output_len += copy;
    output[output_len] = 0;
    *written = n;
    return TRUE;
}

static void run(int scenario, const char *error, bool scale)
{
    mode = scenario;
    sent = saved = forbidden = 0;
    pw_calls = pw_fallback_seen = blit_calls = hit_calls = child_calls = 0;
    live_imgs = 0;
    output_len = 0;
    output[0] = 0;
    WCHAR handle[32];
    wsprintfW(handle, L"%p", is_window_mode() ? root : NULL);
    WCHAR *argv[] = {L"CapGo.exe", L"--scroll-cli", L"-42", L"-42", L"64", L"64", L"-10", L"-10",
                     L"8", L"-3", L"50", L"96", scale ? L"32" : L"0", L"10", L"unused.png", handle, L"--json"};
    if (mode == WIN_STATIC)
        argv[8] = L"2"; /* Even a short run must not report a single viewport as success. */
    int rc = scroll_cli_main(COUNTOF(argv), argv);
    check(forbidden == 0, "never move cursor, inject input, activate window, or check foreground focus");
    check(!L.canvas && !L.shot.px && !L.chash && !L.vote && live_imgs == 0, "all stitch and Img resources released");
    if (is_window_mode()) {
        check(blit_calls == 0 && hit_calls == 0, "window mode uses PrintWindow + child hierarchy, never BitBlt or WindowFromPoint");
        check(child_calls >= 2 && pw_calls >= 1, "window mode traverses child hierarchy and calls PrintWindow");
        if (mode == WIN_PW_FALLBACK)
            check(pw_fallback_seen == 1, "PrintWindow falls back to flags=0 when PW_RENDERFULLCONTENT fails");
    } else {
        check(pw_calls == 0 && child_calls == 0, "screen mode never calls PrintWindow or ChildWindowFromPointEx");
        check(hit_calls >= 1, "screen mode checks WindowFromPoint");
    }
    if (error) {
        check(rc == EXIT_FAIL && strstr(output, "\"ok\":false"), "failure has nonzero exit and ok:false");
        check(strstr(output, error) != NULL, "specific error reported");
        check(saved == 0, "failure never saves an incomplete image");
    } else {
        check(rc == EXIT_OK && strstr(output, "\"ok\":true") && strstr(output, "\"lost\":false"), "successful result");
        check(saved == 1 && save_w == (scale ? 32 : 64) && save_h == (scale ? 48 : 96), "actual stitched growth and optional scaling");
        check(sent == 2, "height limit stops after two steps");
    }
}

int main(void)
{
    run(WIN_NORMAL, NULL, false);
    run(WIN_NORMAL, NULL, true);
    run(WIN_CROP, NULL, false);
    run(WIN_BG_SWITCH, NULL, false);
    run(WIN_OCCLUDED, NULL, false);
    run(WIN_PW_FALLBACK, NULL, false);
    run(WIN_PW_FAIL, "scroll_failed", false);
    run(WIN_MOVE, "scroll_target_changed", false);
    run(WIN_CLOSE, "scroll_target_changed", false);
    run(WIN_MINIMIZE, "scroll_target_changed", false);
    run(WIN_STATIC, "scroll_no_progress", false);
    run(WIN_ANIMATION, "scroll_no_progress", false);
    run(WIN_LOST, "scroll_lost", false);
    run(WIN_LATE_LOST, "scroll_lost", false);
    run(WIN_INPUT_FAIL, "scroll_input_failed", false);
    run(RECT_NORMAL, NULL, false);
    run(RECT_SWITCH, NULL, false);
    run(RECT_COVER, "scroll_target_changed", false);
    run(RECT_GRAB_FAIL, "scroll_failed", false);
    printf("Scroll CLI: %d checks, %d failures (synthetic pixels; no user input or desktop capture).\n", checks, failures);
    return failures ? 1 : 0;
}
