/* Text recognition as the user meets it.
 *
 * Everything the user sees of it lives in a helper process (CapGo.exe --ocr): the
 * module's 20 MB, the text panel with its edit control, the notice. The background
 * program only hands over pictures, so nothing of this is ever loaded into it, and
 * all of it is gone when the helper leaves.
 *
 * The background program's side (the first half of this file):
 *   ocr_warm()   the mouse is over a text button: start the helper, so the module
 *                is loaded by the click
 *   ocr_panel()  "recognize text": show the panel beside the selection, or hide it
 *   ocr_follow() called by the capture's refresh while the panel shows: a selection
 *                that changed is read again
 *   ocr_copy()   "copy text": the selection's text straight to the clipboard
 *   ocr_translate() "translate": the selection's picture translated where it is, with a
 *                card beside it (translate_picture.c); it follows the selection like the panel
 *   ocr_hide()   the capture ends, or does something else
 * Each is a small message down the pipe to the helper's standard input; a picture
 * travels as a file mapping.
 *
 * The helper's side (the second half): a thread reads the pipe, a thread reads the
 * text, the main thread owns the windows. The panel is owned by the capture window,
 * so it stays above it; it does not take the keyboard until it is clicked, so the
 * capture's own keys keep working. A helper with nothing on the screen and nothing
 * to do leaves after a while.
 *
 * CapGo.exe --ocr-file <picture> [--tab] prints a picture's text instead (UTF-8,
 * on standard output): for scripts. */
#include "ocr.h"
#include "privacy.h"
#include "draw.h"
#include "ov_style.h"
#include "translate.h"
#include "translate_picture.h"
#include "resource.h"
#include "draw.h"
#include "image.h"
#include "lang.h"
#include "overlay.h"
#include "settings.h"
#include "shot.h"
#include "ov_layout.inc"
_Static_assert(IC_PRIVACY - IC_UNDO == B_PRIVACY - B_UNDO, "toolbar command icons stay in ID order");
_Static_assert(S_TIP_PRIVACY - S_TIP_UNDO == B_PRIVACY - B_UNDO, "toolbar command tips stay in ID order");
#include <dwmapi.h>
#include <math.h>
#include <windowsx.h>

extern const uint32_t *ui_pal;

#define PANEL_CLASS L"CapGo.text"
#define NOTICE_CLASS L"CapGo.notice"
#define HUB_CLASS L"CapGo.ocr"
#define HELPER_IDLE_MS 30000 /* how long a helper with nothing to do stays */

enum { OP_PANEL = 1, OP_COPY, OP_HIDE, OP_TRANSLATE, OP_PAUSE, OP_RESUME, OP_PRIVACY };

typedef struct {
    uint32_t op;
    int32_t w, h;   /* the picture */
    uint64_t map;   /* its file mapping, a handle of the helper's own */
    RECT at;        /* what it shows, on the screen: the panel goes beside it, a notice into its middle */
    uint64_t owner; /* OP_PANEL, OP_TRANSLATE: the window the panel or the card belongs to */
    uint32_t serial;
    bool whole_line;
    HWND reply;     /* daemon that owns this capture, including a --once instance */
} Wire;

/* ---- the background program's side ------------------------------------------------- */

extern uint8_t O[]; /* the capture's state, laid out as ov_layout.inc says */
void enter_edit(const RECT *r);
void ov_cancel(void);
#define OV_I32(f) (*(int32_t *)(O + (f)))
#define OV_RC(f) ((RECT *)(O + (f)))

void finish(int act);
void refresh(void);
bool ov_begin(void);
bool ov_active(void);

uint8_t ocr_panel_on; /* read by refresh(): call ocr_follow() */
uint8_t ocr_there;

static struct {
    SRWLOCK lock;
    HANDLE proc, pipe; /* the helper and the pipe to its standard input */
    RECT sent;         /* the selection the panel was last given */
    bool seen;         /* the panel has been on the screen */
    bool paused;       /* the translated picture stepped aside while the selection is dragged */
    uint32_t mode;     /* OP_PANEL, OP_TRANSLATE or a pending OP_PRIVACY scan */
    uint32_t serial;   /* changes with every submitted privacy snapshot */
    int then;          /* 1 show text, 2 copy, 3 translate, 4 redact */
} H;

/* Whether the module is installed decides what the toolbar offers. Looked up when it
 * can have changed, never on the way to a capture. */
static bool pp_available, system_available, probe_pending, using_small;
static void helper_drop(void);
static DWORD WINAPI probe_thread(void *arg)
{
    WCHAR exe[MAX_PATH * 2];
    bool found = false;
    if (GetModuleFileNameW(NULL, exe, COUNTOF(exe))) {
        Str cmd = {0}; str_add_quoted(&cmd, exe); str_add(&cmd, L" --ocr-probe");
        STARTUPINFOW si = {.cb = sizeof si}; PROCESS_INFORMATION pi;
        if (cmd.p && CreateProcessW(exe, cmd.p, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            DWORD status = EXIT_FAIL;
            if (WaitForSingleObject(pi.hProcess, 15000) == WAIT_OBJECT_0)
                found = GetExitCodeProcess(pi.hProcess, &status) && status == EXIT_OK;
            else TerminateProcess(pi.hProcess, EXIT_FAIL);
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        }
        str_free(&cmd);
    }
    PostMessageW((HWND)arg, WM_APP_OCR_AVAILABLE, found, 0);
    return 0;
}
void ocr_refresh(HWND daemon)
{
    bool small = ocr_small_selected() && ocr_small_installed();
    if (small != using_small) {
        AcquireSRWLockExclusive(&H.lock);
        helper_drop();
        ReleaseSRWLockExclusive(&H.lock);
        using_small = small;
    }
    pp_available = ocr_installed() || ocr_packed();
    ocr_there = pp_available || system_available;
    if (!pp_available && !probe_pending) {
        HANDLE th = CreateThread(NULL, 0, probe_thread, daemon, 0, NULL);
        if (th) { probe_pending = true; CloseHandle(th); }
    }
}
bool ocr_probe_done(bool available)
{
    probe_pending = false;
    system_available = available;
    bool previous = ocr_there;
    ocr_there = pp_available || system_available;
    return previous != ocr_there;
}

static void helper_drop(void)
{
    if (H.proc) {
        CloseHandle(H.proc);
        CloseHandle(H.pipe);
        H.proc = H.pipe = NULL;
    }
}

static bool helper_start(void)
{
    if (H.proc && WaitForSingleObject(H.proc, 0) == WAIT_TIMEOUT)
        return true;
    helper_drop();
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE rd = NULL, wr = NULL;
    WCHAR exe[MAX_PATH * 2];
    if (!GetModuleFileNameW(NULL, exe, COUNTOF(exe)) || !CreatePipe(&rd, &wr, &sa, 0))
        return false;
    Str cmd = {0};
    str_add_quoted(&cmd, exe);
    str_add(&cmd, L" --ocr");
    STARTUPINFOW si = {sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_FORCEOFFFEEDBACK;
    si.hStdInput = rd;
    PROCESS_INFORMATION pi;
    AllowSetForegroundWindow(ASFW_ANY);
    bool ok = cmd.p && spawn_inheriting(exe, cmd.p, &si, &rd, 1, &pi);
    str_free(&cmd);
    CloseHandle(rd);
    if (!ok) {
        CloseHandle(wr);
        return false;
    }
    CloseHandle(pi.hThread);
    H.proc = pi.hProcess;
    H.pipe = wr;
    return true;
}

static DWORD WINAPI warm_thread(void *arg)
{
    (void)arg;
    AcquireSRWLockExclusive(&H.lock);
    if (ocr_there)
        helper_start();
    ReleaseSRWLockExclusive(&H.lock);
    return 0;
}

/* On a thread of its own: starting a process takes a few milliseconds, and the
 * caller is drawing a screenshot. */
void ocr_warm(void)
{
    HANDLE th = CreateThread(NULL, 0, warm_thread, NULL, 0, NULL);
    if (th)
        CloseHandle(th);
}

/* A picture for the helper: part of a screenshot, or pixels. */
typedef struct {
    const Shot *sh;
    RECT r; /* in the screenshot */
    const uint32_t *px;
    int w, h;
} Pic;

static bool job_send(uint32_t op, const Pic *pic, const RECT *at, HWND owner)
{
    Wire wire = {op, 0, 0, 0, {0, 0, 0, 0}, (uint64_t)(UINT_PTR)owner};
    HANDLE map = NULL;
    if (at)
        wire.at = *at;
    if (op == OP_PRIVACY) {
        wire.serial = ++H.serial;
        wire.whole_line = capture_privacy_whole_line();
        wire.reply = *(HWND *)(O + OV_DAEMON);
    }
    if (pic) {
        wire.w = pic->px ? pic->w : pic->r.right - pic->r.left;
        wire.h = pic->px ? pic->h : pic->r.bottom - pic->r.top;
        if (wire.w <= 0 || wire.h <= 0)
            return false;
        size_t bytes = (size_t)wire.w * wire.h * 4;
        map = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, (DWORD)((uint64_t)bytes >> 32), (DWORD)bytes, NULL);
        void *view = map ? MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, bytes) : NULL;
        if (!view) {
            if (map)
                CloseHandle(map);
            return false;
        }
        if (pic->px)
            memcpy(view, pic->px, bytes);
        else
            shot_copy(pic->sh, pic->r, view, wire.w);
        UnmapViewOfFile(view);
    }
    bool ok = false;
    AcquireSRWLockExclusive(&H.lock);
    for (int attempt = 0; attempt < 2 && !ok; attempt++) {
        if (op == OP_HIDE || op == OP_PAUSE || op == OP_RESUME ? !H.proc : !helper_start())
            break; /* nobody to tell, or no helper to be had */
        HANDLE theirs = NULL;
        DWORD wrote;
        if (map && !DuplicateHandle(GetCurrentProcess(), map, H.proc, &theirs, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
            helper_drop();
            continue;
        }
        wire.map = (uint64_t)(UINT_PTR)theirs;
        ok = WriteFile(H.pipe, &wire, sizeof wire, &wrote, NULL) && wrote == sizeof wire;
        if (!ok)
            helper_drop(); /* it had left: once more, with a new one */
    }
    ReleaseSRWLockExclusive(&H.lock);
    if (map)
        CloseHandle(map);
    return ok;
}

/* false once the panel or the card was closed from its own side (Esc, a button) */
static bool panel_alive(void)
{
    HWND p = FindWindowW(PANEL_CLASS, NULL), c = FindWindowW(TR_CARD_CLASS, NULL);
    bool shown = (p && IsWindowVisible(p)) || (c && IsWindowVisible(c)); /* the panel may have become the card */
    if (shown)
        H.seen = true;
    return shown || !H.seen;
}

void ocr_hide(void)
{
    if (!ocr_panel_on)
        return;
    ocr_panel_on = 0;
    H.then = 0;
    H.paused = false;
    job_send(OP_HIDE, NULL, NULL, NULL);
}

/* the selection: its pixels as they were on the screen (no annotations), and where */
static Pic selection(RECT *at)
{
    const Shot *sh = (const Shot *)(O + OV_SHOT);
    Pic pic = {sh, *OV_RC(OV_SEL), NULL, 0, 0};
    at->left = sh->vx + pic.r.left, at->top = sh->vy + pic.r.top;
    at->right = sh->vx + pic.r.right, at->bottom = sh->vy + pic.r.bottom;
    return pic;
}

void ocr_follow(void)
{
    if (H.then) { /* a text capture: once the selection is made, from the message loop (this is inside a repaint) */
        if (OV_I32(OV_PHASE) != PH_EDIT || OV_I32(OV_DRAG) != DR_NONE)
            return;
        if (H.then != 4) {
            PostMessageW(*(HWND *)(O + OV_DAEMON), WM_APP_OCR_THEN, (WPARAM)H.then, 0);
            H.then = 0;
            ocr_panel_on = 0;
            return;
        }
        /* Keep export gated from mouse-up until this snapshot is applied. */
        H.mode = OP_PRIVACY;
        H.then = 0;
        SetRectEmpty(&H.sent);
    }
    if (OV_I32(OV_PHASE) != PH_EDIT) {
        ocr_hide(); /* back to choosing: there is no selection to read */
        return;
    }
    RECT sel = *OV_RC(OV_SEL);
    int drag = OV_I32(OV_DRAG);
    if (drag != DR_NONE) { /* still being dragged: a translated picture would be in the wrong place */
        if (H.mode == OP_TRANSLATE && !H.paused && (drag == DR_MOVE || drag == DR_RESIZE) &&
            job_send(OP_PAUSE, NULL, NULL, NULL))
            H.paused = true;
        return;
    }
    if (rect_eq(&sel, &H.sent)) { /* read already */
        if (H.paused && job_send(OP_RESUME, NULL, NULL, NULL))
            H.paused = false;
        return;
    }
    if (H.mode != OP_PRIVACY && !panel_alive()) {
        ocr_panel_on = 0;
        return;
    }
    RECT at;
    Pic pic = selection(&at);
    if (job_send(H.mode, &pic, &at, *(HWND *)(O + OV_HWND))) {
        H.sent = sel;
        H.paused = false;
    } else {
        ocr_panel_on = 0;
        if (H.mode == OP_PRIVACY)
            MessageBoxW(*(HWND *)(O + OV_HWND), T(OCR_FAILED), T(PRIVACY_CAPTURE), MB_ICONERROR);
    }
}

static bool module_there(bool privacy)
{
    if (privacy ? pp_available : (ocr_there || probe_pending))
        return true;
    settings_open(L"ocr"); /* where it can be downloaded */
    return false;
}

/* The panel (OP_PANEL) or the translation (OP_TRANSLATE) beside the selection, following it.
 * Asked again for what shows, it goes. */
static void follow_begin(uint32_t mode)
{
    if (mode != OP_PRIVACY && ocr_panel_on && H.mode == mode && panel_alive()) {
        ocr_hide();
        return;
    }
    if (OV_I32(OV_PHASE) == PH_SELECT) { /* choosing: take the highlighted window first */
        RECT hl = *OV_RC(OV_HL);
        if (O[OV_LDOWN] || rect_empty(&hl))
            return;
        enter_edit(&hl);
    }
    if (OV_I32(OV_PHASE) != PH_EDIT || OV_I32(OV_DRAG) != DR_NONE)
        return;
    if (!module_there(mode == OP_PRIVACY)) {
        ov_cancel();
        return;
    }
    memset(&H.sent, 0, sizeof H.sent);
    H.seen = H.paused = false;
    H.mode = mode;
    ocr_panel_on = 1;
    ocr_follow();
    if (mode != OP_PRIVACY) capture_note(END_TEXT, NULL, true);
}

void ocr_panel(void) { follow_begin(OP_PANEL); }
void ocr_translate(void) { follow_begin(OP_TRANSLATE); }
void ocr_privacy(void) { follow_begin(OP_PRIVACY); }

bool privacy_waiting(void)
{
    return ocr_panel_on && (H.then == 4 || (!H.then && H.mode == OP_PRIVACY));
}

/* Only the current helper's result for this live selection can create annotations. */
int privacy_receive(HWND sender, const COPYDATASTRUCT *cd)
{
    if (!privacy_waiting() || H.then || !ov_active() || OV_I32(OV_PHASE) != PH_EDIT ||
        !cd->lpData || cd->cbData < sizeof(uint32_t) || cd->cbData > sizeof(PrivacyMasks) ||
        (cd->cbData - sizeof(uint32_t)) % sizeof(RECT)) return EXIT_CANCELLED;
    const PrivacyMasks *m = cd->lpData;
    DWORD pid = 0;
    GetWindowThreadProcessId(sender, &pid);
    AcquireSRWLockShared(&H.lock);
    bool ours = H.proc && pid && pid == GetProcessId(H.proc);
    ReleaseSRWLockShared(&H.lock);
    if (!ours || m->selection != H.serial) return EXIT_CANCELLED;
    if (OV_I32(OV_DRAG) != DR_NONE || !rect_eq(&H.sent, OV_RC(OV_SEL))) {
        SetRectEmpty(&H.sent); /* refresh resubmits once the drag ends */
        return EXIT_CANCELLED;
    }
    ocr_panel_on = 0;
    int count = (cd->cbData - sizeof(uint32_t)) / sizeof(RECT);
    RECT bounds = {0, 0, H.sent.right - H.sent.left, H.sent.bottom - H.sent.top};
    for (int i = 0; i < count; ++i) {
        RECT box = rect_isect(bounds, m->rect[i]);
        if (rect_empty(&box) || !rect_eq(&box, &m->rect[i])) return EXIT_FAIL;
    }
    if (!count) return EXIT_NOTHING;
    bool applied = ov_privacy_add(m->rect, count, H.sent);
    refresh();
    return applied ? EXIT_OK : EXIT_FAIL;
}

void ocr_copy(void)
{
    RECT at;
    Pic pic = selection(&at);
    if (module_there(false) && job_send(OP_COPY, &pic, &at, NULL))
        capture_note(END_TEXT, NULL, true);
}

void ocr_then(int mode)
{
    if (!ov_active() || OV_I32(OV_PHASE) != PH_EDIT)
        return;
    if (mode == 2) {
        finish(ACT_OCR);
    } else {
        follow_begin(mode == 4 ? OP_PRIVACY : mode == 3 ? OP_TRANSLATE : OP_PANEL);
        refresh();
    }
}

/* The text hotkeys and `CapGo ocr`. While capturing they act on the selection
 * there is; otherwise a capture begins that reads its selection as soon as it is made. */
void ocr_capture(bool copy) { ocr_capture_mode(copy ? 2 : 1); }

bool ocr_capture_mode(int mode)
{
    if (!module_there(mode == 4))
        return false;
    if (ov_active() && OV_I32(OV_PHASE) == PH_EDIT && OV_I32(OV_DRAG) == DR_NONE) {
        ocr_then(mode);
        return true;
    }
    H.then = mode;
    if (mode == 4) ov_auto_copy = 0;
    ocr_panel_on = 1;
    ocr_warm(); /* the module loads while the selection is being made */
    if (!ov_active() && !ov_begin()) {
        H.then = 0;
        ocr_panel_on = 0;
        return false;
    }
    return true;
}

bool ocr_picture(const uint32_t *px, int w, int h, RECT beside, HWND owner)
{
    Pic pic = {NULL, {0, 0, 0, 0}, px, w, h};
    if (!module_there(false))
        return false;
    H.seen = false;
    H.mode = OP_PANEL;
    return job_send(owner ? OP_PANEL : OP_COPY, &pic, &beside, owner);
}

bool ocr_picture_shown(void)
{
    if (!panel_alive())
        return false;
    if (H.seen)
        return true;
    AcquireSRWLockShared(&H.lock); /* not on the screen yet: only as long as the helper that was asked is there */
    bool lives = H.proc && WaitForSingleObject(H.proc, 0) == WAIT_TIMEOUT;
    ReleaseSRWLockShared(&H.lock);
    return lives;
}

void ocr_picture_hide(void) { job_send(OP_HIDE, NULL, NULL, NULL); }

/* ---- the helper process ------------------------------------------------------------ */

#define WM_APP_JOB (WM_APP + 1)  /* lParam = Wire*, from the pipe */
#define WM_APP_DONE (WM_APP + 2) /* lParam = Result*, from the reading thread */
#define WM_APP_EOF (WM_APP + 3)  /* the background program closed the pipe, or is gone */
#define TIMER_IDLE 1
#define TIMER_SLOW 2 /* reading takes long enough to say so */
#define TIMER_STAY 3
#define TIMER_FADE 4
#define ID_COPY 10
#define ID_TABLE 11
#define ID_EDIT 12
#define ID_MD 13
#define ID_CLOSE 14
#define PANEL_HEAD_H 46.f
#define PANEL_FOOT_H 52.f
#define PANEL_PAD 14.f

typedef struct {
    uint32_t bg, border, hair, well, well_border, md_bg, md_ink, ink, muted;
    uint32_t accent, accent_hover, accent_down, on_accent;
    uint32_t pill_bg, pill_border, pill_fg, sec_bg, sec_hover, sec_down;
} OcrPal;

static const OcrPal kOcrLight = {
    .bg = 0xFFFFFF, .border = 0xCBD5E1, .hair = 0xE5E5EA,
    .well = 0xF8FAFC, .well_border = 0xE2E8F0,
    .md_bg = 0x0F172A, .md_ink = 0xE2E8F0,
    .ink = 0x0F172A, .muted = 0x64748B,
    .accent = 0x2563EB, .accent_hover = 0x1D4ED8, .accent_down = 0x1E40AF, .on_accent = 0xFFFFFF,
    .pill_bg = 0xEFF6FF, .pill_border = 0xBFDBFE, .pill_fg = 0x1D4ED8,
    .sec_bg = 0xF2F2F7, .sec_hover = 0xE5E7EB, .sec_down = 0xD1D5DB,
};

static const OcrPal kOcrDark = {
    .bg = 0x1E293B, .border = 0x334155, .hair = 0x334155,
    .well = 0x0F172A, .well_border = 0x334155,
    .md_bg = 0x0F172A, .md_ink = 0xE2E8F0,
    .ink = 0xF8FAFC, .muted = 0x94A3B8,
    .accent = 0x3B82F6, .accent_hover = 0x60A5FA, .accent_down = 0x2563EB, .on_accent = 0xFFFFFF,
    .pill_bg = 0x1E3A5F, .pill_border = 0x2563EB, .pill_fg = 0x93C5FD,
    .sec_bg = 0x0F172A, .sec_hover = 0x334155, .sec_down = 0x475569,
};

typedef struct {
    Wire wire;
    bool good, table;
    Str plain, tab; /* the text line by line, and as a table when it is one */
    Img image; OcrOut layout;
    PrivacyMasks *masks;
    int mask_count;
    WCHAR why[160];
} Result;

static struct {
    HWND hub;
    HWND panel, edit, copy, table, translate, close_btn, hover_btn;
    WNDPROC btn_proc[5];
    HWND btn_hwnd[5];
    TrPicture *picture;
    HFONT font, font_bold, font_small, mono_font;
    HBRUSH bg_brush, well_brush, md_brush;
    OcrPal pal;
    bool dark, high_contrast;
    float s;
    HWND owner;
    RECT at;        /* the selection on the screen */
    RECT well_rc;
    Img canvas;
    Str plain, tab; /* what the panel shows, both ways */
    bool has_table;
    bool as_table;
    bool as_md;   /* the table written as Markdown: chosen by its button, and kept for the next table */
    HWND mark;    /* that button */
    Str md;
    int pw;       /* the width the panel wants: more for a table */
    int table_px; /* how wide the table's columns are together */
    const WCHAR *status; /* a line at the bottom left, or NULL */
    Wire *next;   /* the newest job not started; an older one waiting is dropped */
    bool running; /* the reading thread is at work */
    bool eof;
    DWORD idle; /* tick of the last sign of work */
} U;

static struct {
    HWND hwnd;
    POINT at;       /* its centre */
    WCHAR line[96];  /* what happened */
    WCHAR more[400]; /* the start of the text, why it failed, or a path */
    bool corner;     /* in the lower right corner of its monitor, and more is a path */
    int alpha;
} N;

static int px(float v) { return (int)lroundf(v * U.s); }
static COLORREF ocr_cref(uint32_t c) { return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255); }
static uint32_t ocr_sys_rgb(int idx)
{
    COLORREF sc = GetSysColor(idx);
    return ((uint32_t)GetRValue(sc) << 16) | ((uint32_t)GetGValue(sc) << 8) | GetBValue(sc);
}
static uint32_t ocr_mix_rgb(uint32_t bg, uint32_t fg, float t)
{
    if (t <= 0.f) return bg;
    if (t >= 1.f) return fg;
    int a = (int)(t * 255.f + 0.5f), ia = 255 - a;
    uint32_t r = (((bg >> 16) & 255) * ia + ((fg >> 16) & 255) * a + 127) / 255;
    uint32_t g = (((bg >> 8) & 255) * ia + ((fg >> 8) & 255) * a + 127) / 255;
    uint32_t b = ((bg & 255) * ia + (fg & 255) * a + 127) / 255;
    return (r << 16) | (g << 8) | b;
}
static void ocr_round_sdf(const Surf *s, RECT r, float radius, float border_w, uint32_t fill, uint32_t border,
                          bool stroke_only)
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
            if (stroke_only) {
                float ring = cov_out - cov_in;
                if (ring <= 0.002f)
                    continue;
                row[x] = 0xFF000000u | ocr_mix_rgb(bg, border, ring);
            } else {
                uint32_t target = border_w > 0.f ? ocr_mix_rgb(border, fill, cov_in / cov_out) : fill;
                row[x] = 0xFF000000u | ocr_mix_rgb(bg, target, cov_out);
            }
        }
    }
}
static void ocr_round_box(const Surf *s, RECT r, float radius, float border_w, uint32_t fill, uint32_t border)
{
    ocr_round_sdf(s, r, radius, border_w, fill, border, false);
}
static void ocr_round_ring(const Surf *s, RECT r, float radius, float width, uint32_t col)
{
    ocr_round_sdf(s, r, radius, width, 0, col, true);
}

/* ---- the notice: one or two lines where the picture was ---- */

static HFONT ui_font_w(float s, float size, int weight)
{
    return CreateFontW(-(int)lroundf(size * s), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, T(FONT));
}

static HFONT ui_font(float s, float size)
{
    return ui_font_w(s, size, FW_NORMAL);
}

static void notice_paint(HWND h)
{
    PAINTSTRUCT ps;
    HDC win = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    /* drawn off screen, shown at once: the second line's font can take a moment the first time */
    HDC mem = CreateCompatibleDC(win);
    HBITMAP bmp = mem ? CreateCompatibleBitmap(win, rc.right, rc.bottom) : NULL;
    HGDIOBJ oldbmp = bmp ? SelectObject(mem, bmp) : NULL;
    HDC dc = bmp ? mem : win;
    float s = dpi_scale_at(N.at);
    HBRUSH br = CreateSolidBrush(RGB(15, 23, 42));
    FillRect(dc, &rc, br);
    DeleteObject(br);
    SetBkMode(dc, TRANSPARENT);
    int pad_x = (int)lroundf(16.f * s), pad_y = (int)lroundf(10.f * s);
    HFONT f = ui_font_w(s, 13.f, FW_SEMIBOLD), f2 = ui_font_w(s, 11.5f, FW_NORMAL);
    HGDIOBJ old = SelectObject(dc, f);
    SIZE sz;
    GetTextExtentPoint32W(dc, N.line, lstrlenW(N.line), &sz);
    RECT r = {pad_x, pad_y, rc.right - pad_x, rc.bottom - pad_y};
    SetTextColor(dc, RGB(248, 250, 252));
    DrawTextW(dc, N.line, -1, &r, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (N.more[0]) {
        r.top += sz.cy + (int)lroundf(4.f * s);
        SelectObject(dc, f2);
        SetTextColor(dc, RGB(148, 163, 184));
        DrawTextW(dc, N.more, -1, &r, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX | (N.corner ? DT_PATH_ELLIPSIS : DT_END_ELLIPSIS));
    }
    SelectObject(dc, old);
    DeleteObject(f);
    DeleteObject(f2);
    if (bmp) {
        BitBlt(win, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldbmp);
        DeleteObject(bmp);
    }
    if (mem)
        DeleteDC(mem);
    EndPaint(h, &ps);
}

static LRESULT CALLBACK notice_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_PAINT: notice_paint(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: return HTTRANSPARENT; /* never in the way of a click */
    case WM_DESTROY: N.hwnd = NULL; return 0; /* closed by a newer one in the corner */
    case WM_TIMER:
        if (wp == TIMER_STAY) {
            KillTimer(h, TIMER_STAY);
            SetTimer(h, TIMER_FADE, 16, NULL);
        } else if ((N.alpha -= 20) > 0) {
            SetLayeredWindowAttributes(h, 0, (BYTE)N.alpha, LWA_ALPHA);
        } else {
            KillTimer(h, TIMER_FADE);
            ShowWindow(h, SW_HIDE);
        }
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

/* Show (or change) the notice, sized for its text and kept on its monitor; it fades
 * away after stay_ms. */
static void notice_show(const WCHAR *line, const WCHAR *more, int stay_ms)
{
    lstrcpynW(N.line, line, COUNTOF(N.line));
    lstrcpynW(N.more, more ? more : L"", COUNTOF(N.more));
    for (WCHAR *c = N.more; *c; c++) /* one line: the text's line breaks become spaces */
        if (*c == L'\r' || *c == L'\n' || *c == L'\t')
            *c = L' ';
    if (!N.hwnd) {
        WNDCLASSW wc = {0};
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = notice_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.lpszClassName = NOTICE_CLASS;
        RegisterClassW(&wc);
        N.hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                                 NOTICE_CLASS, L"CapGo", WS_POPUP, 0, 0, 0, 0, NULL, NULL, wc.hInstance, NULL);
        if (!N.hwnd)
            return;
        int round = 2; /* DWMWCP_ROUND, Windows 11; ignored before */
        DwmSetWindowAttribute(N.hwnd, 33, &round, sizeof round);
        BOOL use_dark = TRUE;
        DwmSetWindowAttribute(N.hwnd, 20, &use_dark, sizeof use_dark);
        COLORREF bcol = RGB(51, 65, 85); /* #334155 border */
        DwmSetWindowAttribute(N.hwnd, 34, &bcol, sizeof bcol);
        SetWindowDisplayAffinity(N.hwnd, 0x11); /* WDA_EXCLUDEFROMCAPTURE: never in the next screenshot */
    }
    float s = dpi_scale_at(N.at);
    HDC dc = GetDC(N.hwnd);
    HFONT f = ui_font_w(s, 13.f, FW_SEMIBOLD), f2 = ui_font_w(s, 11.5f, FW_NORMAL);
    HGDIOBJ old = SelectObject(dc, f);
    SIZE a, b = {0, 0};
    GetTextExtentPoint32W(dc, N.line, lstrlenW(N.line), &a);
    if (N.more[0]) {
        SelectObject(dc, f2);
        GetTextExtentPoint32W(dc, N.more, lstrlenW(N.more), &b);
    }
    SelectObject(dc, old);
    DeleteObject(f);
    DeleteObject(f2);
    ReleaseDC(N.hwnd, dc);
    int pad_x = (int)lroundf(16.f * s), pad_y = (int)lroundf(10.f * s), widest = (int)lroundf(380.f * s);
    int w = MINI(MAXI(a.cx, b.cx), widest) + pad_x * 2 + (int)lroundf(8.f * s);
    int h = a.cy + (N.more[0] ? b.cy + (int)lroundf(4.f * s) : 0) + pad_y * 2;
    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromPoint(N.at, MONITOR_DEFAULTTONEAREST), &mi);
    int x = CLAMPI(N.at.x - w / 2, mi.rcWork.left, MAXI(mi.rcWork.left, mi.rcWork.right - w));
    int y = CLAMPI(N.at.y - h / 2, mi.rcWork.top, MAXI(mi.rcWork.top, mi.rcWork.bottom - h));
    if (N.corner) {
        x = mi.rcWork.right - w - (int)lroundf(16.f * s);
        y = mi.rcWork.bottom - h - (int)lroundf(16.f * s);
    }
    N.alpha = 242;
    KillTimer(N.hwnd, TIMER_FADE);
    SetLayeredWindowAttributes(N.hwnd, 0, (BYTE)N.alpha, LWA_ALPHA);
    SetWindowPos(N.hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(N.hwnd, NULL, FALSE);
    UpdateWindow(N.hwnd);
    SetTimer(N.hwnd, TIMER_STAY, (UINT)stay_ms, NULL);
}

/* For the helper of a quick capture, and for "also save" when none started (main.c): saved or not, and where. */
void notice_corner(const WCHAR *line, const WCHAR *path, POINT on_monitor, int stay_ms)
{
    for (HWND w = NULL; (w = FindWindowExW(NULL, w, NOTICE_CLASS, NULL));)
        if (w != N.hwnd)
            PostMessageW(w, WM_CLOSE, 0, 0); /* one at a time: the one before, of another helper, goes */
    N.at = on_monitor;
    N.corner = true;
    notice_show(line, path, stay_ms);
}

/* ---- interactive post-recording corner card ------------------------------------- */

#define RCARD_CLASS L"CapGo.reccard"
enum { RCB_NONE = 0, RCB_COPY_FILE, RCB_OPEN_DIR, RCB_PLAY, RCB_COPY_PATH, RCB_CLOSE };

static struct {
    HWND hwnd;
    Img img;
    float s;
    POINT at;
    WCHAR path[2 * MAX_PATH];
    WCHAR name[MAX_PATH];
    WCHAR meta[64];
    WCHAR flash[32];
    int alpha;
    int hover, down;
    bool mouse_in;
    RECT btn[5]; /* RCB_COPY_FILE..RCB_CLOSE */
} RC;

static int rc_px(float v) { return (int)lroundf(v * RC.s); }

static int rc_hit(POINT p)
{
    for (int i = 0; i < 5; i++)
        if (PtInRect(&RC.btn[i], p))
            return i + 1;
    return RCB_NONE;
}

static void rc_paint(HWND h)
{
    PAINTSTRUCT ps;
    HDC win = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    if (RC.img.w != rc.right || RC.img.h != rc.bottom) {
        img_destroy(&RC.img);
        img_create(&RC.img, rc.right, rc.bottom);
    }
    if (RC.img.px) {
        Surf s = surf_img(&RC.img, 0, 0);
        d_fill(&s, rc, ui_pal[P_BG]);
        d_frame(&s, rc, 1, ui_pal[P_EDGE]);
        float isz = (float)rc_px(16);
        int pad = rc_px(12);

        /* Header: check icon + "Recording saved" (or copied flash) + close X */
        d_icon(&s, IC_OK, (float)pad, (float)rc_px(11), isz, ui_pal[P_OK]);
        HFONT f1 = ui_font(RC.s, 13.f), f2 = ui_font(RC.s, 11.f);
        HGDIOBJ old = SelectObject(RC.img.dc, f1);
        SetBkMode(RC.img.dc, TRANSPARENT);
        uint32_t fg = ui_pal[P_ICON], note = ui_pal[P_NOTE];
        SetTextColor(RC.img.dc, RGB(fg >> 16, fg >> 8 & 255, fg & 255));
        RECT tr = {pad + rc_px(22), rc_px(9), RC.btn[RCB_CLOSE - 1].left - rc_px(4), rc_px(29)};
        DrawTextW(RC.img.dc, RC.flash[0] ? RC.flash : T(REC_SAVED), -1, &tr,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

        /* Close button */
        RECT cb = RC.btn[RCB_CLOSE - 1];
        if (RC.hover == RCB_CLOSE)
            d_fill(&s, cb, ui_pal[RC.down == RCB_CLOSE ? P_DOWN : P_HOVER]);
        float csz = (float)rc_px(13);
        d_icon(&s, IC_CLOSE, (float)(cb.left + cb.right) * 0.5f - csz * 0.5f,
               (float)(cb.top + cb.bottom) * 0.5f - csz * 0.5f, csz, fg);

        /* Filename + metadata */
        SelectObject(RC.img.dc, f2);
        SetTextColor(RC.img.dc, RGB(note >> 16, note >> 8 & 255, note & 255));
        RECT nr = {pad, rc_px(32), rc.right - pad, rc_px(48)};
        DrawTextW(RC.img.dc, RC.name, -1, &nr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        RECT mr = {pad, rc_px(48), rc.right - pad, rc_px(64)};
        DrawTextW(RC.img.dc, RC.meta, -1, &mr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        /* 4 action buttons */
        const int icons[4] = {IC_COPY, IC_FOLDER, IC_PLAY, IC_COPY};
        const WCHAR *labels[4] = {T(REC_COPY_FILE), T(REC_OPEN_DIR), T(REC_PLAY), T(REC_COPY_PATH)};
        for (int i = 0; i < 4; i++) {
            int id = i + 1;
            RECT b = RC.btn[i];
            d_fill(&s, b, ui_pal[RC.hover == id ? (RC.down == id ? P_DOWN : P_HOVER) : P_BG]);
            d_frame(&s, b, 1, ui_pal[RC.hover == id ? P_ACCENT : P_SEP]);
            float bisz = (float)rc_px(13);
            d_icon(&s, icons[i], (float)(b.left + rc_px(6)),
                   (float)(b.top + b.bottom) * 0.5f - bisz * 0.5f, bisz,
                   ui_pal[RC.hover == id ? P_ICON_ON : P_ICON]);
            RECT lr = {b.left + rc_px(22), b.top, b.right - rc_px(4), b.bottom};
            SetTextColor(RC.img.dc, RGB(fg >> 16, fg >> 8 & 255, fg & 255));
            DrawTextW(RC.img.dc, labels[i], -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        }
        SelectObject(RC.img.dc, old);
        DeleteObject(f1);
        DeleteObject(f2);
        BitBlt(win, 0, 0, rc.right, rc.bottom, RC.img.dc, 0, 0, SRCCOPY);
    }
    EndPaint(h, &ps);
}

static LRESULT CALLBACK rc_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_PAINT: rc_paint(h); return 0;
    case WM_DESTROY:
        img_destroy(&RC.img);
        RC.hwnd = NULL;
        return 0;
    case WM_MOUSEMOVE: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (!RC.mouse_in) {
            RC.mouse_in = true;
            KillTimer(h, TIMER_STAY);
            KillTimer(h, TIMER_FADE);
            if (RC.alpha != 245) {
                RC.alpha = 245;
                SetLayeredWindowAttributes(h, 0, (BYTE)RC.alpha, LWA_ALPHA);
            }
        }
        int at = rc_hit(p);
        if (at != RC.hover) {
            RC.hover = at;
            InvalidateRect(h, NULL, FALSE);
        }
        SetCursor(LoadCursorW(NULL, at != RCB_NONE ? IDC_HAND : IDC_ARROW));
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE:
        RC.mouse_in = false;
        RC.hover = RC.down = RCB_NONE;
        InvalidateRect(h, NULL, FALSE);
        SetTimer(h, TIMER_STAY, 2000, NULL);
        return 0;
    case WM_LBUTTONDOWN: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        RC.down = rc_hit(p);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int at = rc_hit(p), was = RC.down;
        RC.down = RCB_NONE;
        InvalidateRect(h, NULL, FALSE);
        if (at != RCB_NONE && at == was) {
            if (at == RCB_COPY_FILE) {
                if (clip_put_file(h, RC.path))
                    lstrcpynW(RC.flash, T(PIN_COPIED), COUNTOF(RC.flash));
                InvalidateRect(h, NULL, FALSE);
            } else if (at == RCB_COPY_PATH) {
                if (clip_put_text(h, RC.path))
                    lstrcpynW(RC.flash, T(PIN_COPIED), COUNTOF(RC.flash));
                InvalidateRect(h, NULL, FALSE);
            } else if (at == RCB_OPEN_DIR) {
                shell_reveal_file(RC.path);
                ShowWindow(h, SW_HIDE);
            } else if (at == RCB_PLAY) {
                shell_open(RC.path, NULL);
                ShowWindow(h, SW_HIDE);
            } else if (at == RCB_CLOSE) {
                ShowWindow(h, SW_HIDE);
            }
        }
        return 0;
    }
    case WM_TIMER:
        if (wp == TIMER_STAY) {
            KillTimer(h, TIMER_STAY);
            SetTimer(h, TIMER_FADE, 16, NULL);
        } else if ((RC.alpha -= 20) > 0) {
            SetLayeredWindowAttributes(h, 0, (BYTE)RC.alpha, LWA_ALPHA);
        } else {
            KillTimer(h, TIMER_FADE);
            ShowWindow(h, SW_HIDE);
        }
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

void notice_record_saved(const WCHAR *path, int duration_ms, POINT on_monitor)
{
    if (!path || !path[0])
        return;
    lstrcpynW(RC.path, path, COUNTOF(RC.path));
    const WCHAR *base = wcsrchr(path, L'\\');
    lstrcpynW(RC.name, base ? base + 1 : path, COUNTOF(RC.name));
    RC.flash[0] = 0;
    RC.at = on_monitor;
    RC.s = dpi_scale_at(on_monitor);
    if (RC.s < 1.f)
        RC.s = 1.f;

    uint64_t bytes = 0;
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (GetFileAttributesExW(path, GetFileExInfoStandard, &fad))
        bytes = ((uint64_t)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
    WCHAR sz[24];
    if (bytes < 1024 * 1024)
        wsprintfW(sz, L"%u KB", (unsigned)((bytes + 512) / 1024));
    else {
        unsigned mb10 = (unsigned)((bytes * 10 + 524288) / 1048576);
        wsprintfW(sz, L"%u.%u MB", mb10 / 10, mb10 % 10);
    }
    int sec = duration_ms > 0 ? (duration_ms + 500) / 1000 : 0;
    if (sec >= 3600)
        wsprintfW(RC.meta, L"%d:%02d:%02d \x00B7 %s", sec / 3600, sec / 60 % 60, sec % 60, sz);
    else
        wsprintfW(RC.meta, L"%02d:%02d \x00B7 %s", sec / 60, sec % 60, sz);

    if (!RC.hwnd) {
        WNDCLASSW wc = {0};
        wc.lpfnWndProc = rc_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.lpszClassName = RCARD_CLASS;
        RegisterClassW(&wc);
        RC.hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                  RCARD_CLASS, L"CapGo", WS_POPUP, 0, 0, 0, 0, NULL, NULL, wc.hInstance, NULL);
        if (!RC.hwnd)
            return;
        int round = 2;
        DwmSetWindowAttribute(RC.hwnd, 33, &round, sizeof round);
        SetWindowDisplayAffinity(RC.hwnd, 0x11);
    }

    int pad = rc_px(12), gap = rc_px(6);
    int w = rc_px(372), h = rc_px(108);
    int bw = (w - pad * 2 - gap * 3) / 4, bh = rc_px(28), by = h - pad - bh;
    for (int i = 0; i < 4; i++)
        SetRect(&RC.btn[i], pad + i * (bw + gap), by, pad + i * (bw + gap) + bw, by + bh);
    int cs = rc_px(22);
    SetRect(&RC.btn[RCB_CLOSE - 1], w - rc_px(8) - cs, rc_px(8), w - rc_px(8), rc_px(8) + cs);

    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromPoint(on_monitor, MONITOR_DEFAULTTONEAREST), &mi);
    int x = mi.rcWork.right - w - rc_px(16);
    int y = mi.rcWork.bottom - h - rc_px(16);
    RC.alpha = 245;
    RC.hover = RC.down = RCB_NONE;
    RC.mouse_in = false;
    KillTimer(RC.hwnd, TIMER_FADE);
    SetLayeredWindowAttributes(RC.hwnd, 0, (BYTE)RC.alpha, LWA_ALPHA);
    SetWindowPos(RC.hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(RC.hwnd, NULL, FALSE);
    UpdateWindow(RC.hwnd);
    SetTimer(RC.hwnd, TIMER_STAY, 5500, NULL);
}

/* until it has faded */
void notice_wait(void)
{
    MSG m;
    while (((N.hwnd && IsWindowVisible(N.hwnd)) || (RC.hwnd && IsWindowVisible(RC.hwnd))) &&
           GetMessageW(&m, NULL, 0, 0) > 0)
        DispatchMessageW(&m);
}

/* ---- the panel: the text beside the selection ---- */

static int CALLBACK font_probe_cb(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD type, LPARAM lp)
{
    (void)lf;
    (void)tm;
    (void)type;
    *(bool *)lp = true;
    return 0;
}

static const WCHAR *mono_font_face(void)
{
    static const WCHAR *const try_faces[] = {L"Cascadia Mono", L"Cascadia Code", L"Consolas"};
    HDC dc = GetDC(NULL);
    if (!dc)
        return L"Consolas";
    for (int i = 0; i < COUNTOF(try_faces); i++) {
        LOGFONTW lf = {.lfCharSet = DEFAULT_CHARSET};
        lstrcpynW(lf.lfFaceName, try_faces[i], LF_FACESIZE);
        bool found = false;
        EnumFontFamiliesExW(dc, &lf, font_probe_cb, (LPARAM)&found, 0);
        if (found) {
            ReleaseDC(NULL, dc);
            return try_faces[i];
        }
    }
    ReleaseDC(NULL, dc);
    return L"Consolas";
}

static void apply_edit_theme(HWND edit, bool dark_surface)
{
    typedef HRESULT(WINAPI *PFN_SetWindowTheme)(HWND, LPCWSTR, LPCWSTR);
    static PFN_SetWindowTheme fn;
    static bool tried;
    if (!tried) {
        tried = true;
        HMODULE u = LoadLibraryW(L"uxtheme.dll");
        if (u)
            fn = (PFN_SetWindowTheme)(void *)GetProcAddress(u, "SetWindowTheme");
    }
    if (fn && !U.high_contrast)
        fn(edit, dark_surface ? L"DarkMode_Explorer" : L"Explorer", NULL);
}

static void panel_sync_theme(void)
{
    Config cfg;
    config_load(&cfg);
    HIGHCONTRASTW hc = {sizeof hc};
    U.high_contrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
    U.dark = !U.high_contrast && theme_is_dark(cfg.theme);
    if (U.high_contrast) {
        U.pal = (OcrPal){
            .bg = ocr_sys_rgb(COLOR_WINDOW), .border = ocr_sys_rgb(COLOR_WINDOWTEXT),
            .hair = ocr_sys_rgb(COLOR_WINDOWTEXT), .well = ocr_sys_rgb(COLOR_WINDOW),
            .well_border = ocr_sys_rgb(COLOR_WINDOWTEXT), .md_bg = ocr_sys_rgb(COLOR_WINDOW),
            .md_ink = ocr_sys_rgb(COLOR_WINDOWTEXT), .ink = ocr_sys_rgb(COLOR_WINDOWTEXT),
            .muted = ocr_sys_rgb(COLOR_GRAYTEXT), .accent = ocr_sys_rgb(COLOR_HIGHLIGHT),
            .accent_hover = ocr_sys_rgb(COLOR_HIGHLIGHT), .accent_down = ocr_sys_rgb(COLOR_HIGHLIGHT),
            .on_accent = ocr_sys_rgb(COLOR_HIGHLIGHTTEXT), .pill_bg = ocr_sys_rgb(COLOR_HIGHLIGHT),
            .pill_border = ocr_sys_rgb(COLOR_HIGHLIGHT), .pill_fg = ocr_sys_rgb(COLOR_HIGHLIGHTTEXT),
            .sec_bg = ocr_sys_rgb(COLOR_BTNFACE), .sec_hover = ocr_sys_rgb(COLOR_HIGHLIGHT),
            .sec_down = ocr_sys_rgb(COLOR_HIGHLIGHT),
        };
    } else {
        U.pal = U.dark ? kOcrDark : kOcrLight;
    }
    if (U.bg_brush) DeleteObject(U.bg_brush);
    if (U.well_brush) DeleteObject(U.well_brush);
    if (U.md_brush) DeleteObject(U.md_brush);
    U.bg_brush = CreateSolidBrush(ocr_cref(U.pal.bg));
    U.well_brush = CreateSolidBrush(ocr_cref(U.pal.well));
    U.md_brush = CreateSolidBrush(ocr_cref(U.pal.md_bg));
    if (U.panel) {
        int round = 2; /* DWMWCP_ROUND, Windows 11 */
        DwmSetWindowAttribute(U.panel, 33, &round, sizeof round);
        BOOL use_dark = U.dark;
        DwmSetWindowAttribute(U.panel, 20, &use_dark, sizeof use_dark);
        COLORREF bcol = U.high_contrast ? 0xFFFFFFFF : ocr_cref(U.pal.border);
        DwmSetWindowAttribute(U.panel, 34, &bcol, sizeof bcol);
    }
}

static int btn_text_w(HFONT font, const WCHAR *text)
{
    HDC dc = GetDC(U.panel ? U.panel : U.hub);
    HGDIOBJ old = SelectObject(dc, font);
    SIZE sz = {0, 0};
    GetTextExtentPoint32W(dc, text, lstrlenW(text), &sz);
    SelectObject(dc, old);
    ReleaseDC(U.panel ? U.panel : U.hub, dc);
    return sz.cx;
}

static void panel_status(const WCHAR *t)
{
    if (U.status == t)
        return;
    U.status = t;
    if (U.panel) {
        RECT rc;
        GetClientRect(U.panel, &rc);
        rc.top = rc.bottom - px(PANEL_FOOT_H);
        InvalidateRect(U.panel, &rc, FALSE);
    }
}

/* Tab stops that make the columns of a table line up: each column as wide as its
 * widest cell. An edit control counts them in quarters of a character's width. */
static void edit_tabs(void)
{
    enum { COLS = 64 };
    int wide[COLS] = {0}, ncol = 0;
    UINT stop[COLS];
    HDC dc = GetDC(U.edit);
    HGDIOBJ old = SelectObject(dc, U.font);
    TEXTMETRICW tm;
    SIZE letters = {0, 0};
    GetTextMetricsW(dc, &tm);
    GetTextExtentPoint32W(dc, L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", 52, &letters);
    for (const WCHAR *p = U.tab.p, *end = p + U.tab.n; p < end;) {
        int col = 0;
        for (;; col++) {
            const WCHAR *q = p;
            while (q < end && *q != L'\t' && *q != L'\r')
                q++;
            SIZE sz;
            if (col < COLS && q > p && GetTextExtentPoint32W(dc, p, (int)(q - p), &sz))
                wide[col] = MAXI(wide[col], sz.cx);
            p = q;
            if (p >= end || *p != L'\t')
                break;
            p++;
        }
        ncol = MAXI(ncol, MINI(col + 1, COLS));
        while (p < end && (*p == L'\r' || *p == L'\n'))
            p++;
    }
    SelectObject(dc, old);
    ReleaseDC(U.edit, dc);
    int unit = MAXI(tm.tmAveCharWidth, 1), at = 0;
    if (letters.cx > 0)
        unit = (letters.cx / 26 + 1) / 2; /* a character's width as dialogs count it */
    for (int c = 0; c < ncol; c++) {
        at += wide[c] + px(16);
        stop[c] = (UINT)((at * 4 + unit - 1) / unit);
    }
    U.table_px = at;
    SendMessageW(U.edit, EM_SETTABSTOPS, (WPARAM)ncol, (LPARAM)stop);
}

/* The table as Markdown: | a | b | for every row, the rule Markdown wants under the
 * first. Every row gets as many cells as the widest; a | inside a cell is escaped. */
static void md_build(void)
{
    const WCHAR *p = U.tab.p, *end = p + U.tab.n;
    int ncol = 1, col = 1;
    for (const WCHAR *c = p; c < end; c++)
        if (*c == L'\t') {
            col++;
        } else if (*c == L'\n') {
            ncol = MAXI(ncol, col);
            col = 1;
        }
    ncol = MAXI(ncol, col);
    U.md.n = 0;
    for (int row = 0; p < end; row++) {
        str_add(&U.md, L"|");
        for (int c = 0; c < ncol; c++) {
            str_add(&U.md, L" ");
            for (; p < end && *p != L'\t' && *p != L'\r' && *p != L'\n'; p++) {
                if (*p == L'|')
                    str_add(&U.md, L"\\");
                str_addn(&U.md, p, 1);
            }
            str_add(&U.md, L" |");
            if (p < end && *p == L'\t')
                p++;
        }
        while (p < end && (*p == L'\r' || *p == L'\n'))
            p++;
        if (row == 0) {
            str_add(&U.md, L"\r\n|");
            for (int c = 0; c < ncol; c++)
                str_add(&U.md, L" --- |");
        }
        if (p < end)
            str_add(&U.md, L"\r\n");
    }
}

static void panel_layout(void);

/* The edit control is made anew for each way of showing the text: lines wrap, a
 * table scrolls sideways, and a control cannot change between the two. */
static void edit_make(void)
{
    bool focus = U.edit && GetFocus() == U.edit;
    if (U.edit)
        DestroyWindow(U.edit);
    RECT rc;
    GetClientRect(U.panel, &rc);
    bool md_mode = U.as_table && U.as_md;
    /* shown only when its text is in it: a control that gets a scroll bar after its first paint leaves lines undrawn */
    DWORD style = WS_CHILD | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | ES_NOHIDESEL;
    if (U.as_table)
        style |= WS_HSCROLL | ES_AUTOHSCROLL;
    int pad = px(PANEL_PAD), head = px(PANEL_HEAD_H), foot = px(PANEL_FOOT_H);
    U.well_rc = (RECT){pad, head + px(10), rc.right - pad, rc.bottom - foot - px(10)};
    int ex = U.well_rc.left + px(10), ey = U.well_rc.top + px(8);
    int ew = MAXI(1, (U.well_rc.right - px(10)) - ex), eh = MAXI(1, (U.well_rc.bottom - px(8)) - ey);
    U.edit = CreateWindowExW(0, L"EDIT", NULL, style, ex, ey, ew, eh, U.panel,
                             (HMENU)(INT_PTR)ID_EDIT, GetModuleHandleW(NULL), NULL);
    HFONT use_font = (md_mode && U.mono_font) ? U.mono_font : U.font;
    SendMessageW(U.edit, WM_SETFONT, (WPARAM)use_font, 0);
    SendMessageW(U.edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    SendMessageW(U.edit, EM_SETLIMITTEXT, 0, 0);
    apply_edit_theme(U.edit, U.dark || md_mode);
    if (U.as_table && !U.as_md) {
        edit_tabs();
    } else if (U.as_table && U.as_md) {
        int widest = 0;
        HDC dc = GetDC(U.edit);
        if (dc) {
            HGDIOBJ old = SelectObject(dc, use_font);
            for (const WCHAR *p = U.md.p, *end = p + U.md.n; p < end;) {
                const WCHAR *q = p;
                while (q < end && *q != L'\r' && *q != L'\n')
                    q++;
                SIZE sz = {0, 0};
                if (q > p && GetTextExtentPoint32W(dc, p, (int)(q - p), &sz))
                    widest = MAXI(widest, sz.cx);
                p = q;
                while (p < end && (*p == L'\r' || *p == L'\n'))
                    p++;
            }
            SelectObject(dc, old);
            ReleaseDC(U.edit, dc);
        }
        U.table_px = widest + px(12);
    } else {
        U.table_px = 0;
    }
    const Str *t = !U.as_table ? &U.plain : U.as_md ? &U.md : &U.tab;
    SetWindowTextW(U.edit, t->n ? t->p : L"");
    SetWindowPos(U.edit, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    if (focus)
        SetFocus(U.edit);
    InvalidateRect(U.panel, &U.well_rc, FALSE);
}

static void panel_layout(void)
{
    RECT rc;
    GetClientRect(U.panel, &rc);
    int pad = px(PANEL_PAD), head = px(PANEL_HEAD_H), foot = px(PANEL_FOOT_H);
    int gap = px(8), hbh = px(26), hy = (head - hbh) / 2;
    int close_sz = px(26);
    int x = rc.right - px(10) - close_sz;
    SetWindowPos(U.close_btn, NULL, x, (head - close_sz) / 2, close_sz, close_sz, SWP_NOZORDER | SWP_NOACTIVATE);
    x -= px(6);
    if (U.has_table && U.as_table) {
        int mw = MAXI(px(76), btn_text_w(U.font_small, L"Markdown") + px(22));
        x -= mw;
        SetWindowPos(U.mark, NULL, x, hy, mw, hbh, SWP_NOZORDER | SWP_NOACTIVATE);
        x -= px(6);
    }
    if (U.has_table) {
        int tw = MAXI(px(58), btn_text_w(U.font_small, T(OCR_TABLE)) + px(22));
        x -= tw;
        SetWindowPos(U.table, NULL, x, hy, tw, hbh, SWP_NOZORDER | SWP_NOACTIVATE);
    }

    int bh = px(32), by = rc.bottom - foot + (foot - bh) / 2;
    int cw = MAXI(px(84), btn_text_w(U.font_bold, T(OCR_COPY)) + px(28));
    int trw = MAXI(px(84), btn_text_w(U.font_small, T(TR_TRANSLATE)) + px(24));
    SetWindowPos(U.copy, NULL, rc.right - pad - cw, by, cw, bh, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(U.translate, NULL, rc.right - pad - cw - gap - trw, by, trw, bh, SWP_NOZORDER | SWP_NOACTIVATE);

    U.well_rc = (RECT){pad, head + px(10), rc.right - pad, rc.bottom - foot - px(10)};
    if (U.edit) {
        int ex = U.well_rc.left + px(10), ey = U.well_rc.top + px(8);
        int ew = MAXI(1, (U.well_rc.right - px(10)) - ex), eh = MAXI(1, (U.well_rc.bottom - px(8)) - ey);
        SetWindowPos(U.edit, NULL, ex, ey, ew, eh, SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

static void draw_panel_btn(const DRAWITEMSTRUCT *item)
{
    HWND h = item->hwndItem;
    int id = (int)item->CtlID;
    RECT r = item->rcItem;
    int w = r.right - r.left, ht = r.bottom - r.top;
    if (w <= 0 || ht <= 0)
        return;
    Img im = {0};
    if (!img_create(&im, w, ht))
        return;
    Surf s = surf_img(&im, 0, 0);
    const OcrPal *p = &U.pal;
    bool in_head = (id == ID_TABLE || id == ID_MD || id == ID_CLOSE);
    uint32_t ground = p->bg;
    (void)in_head;
    d_fill(&s, (RECT){0, 0, w, ht}, ground);

    bool enabled = !(item->itemState & ODS_DISABLED);
    bool pressed = (item->itemState & ODS_SELECTED) != 0;
    bool hot = U.hover_btn == h && enabled;
    bool focus = (item->itemState & ODS_FOCUS) && !(item->itemState & ODS_NOFOCUSRECT);

    if (id == ID_CLOSE) {
        if (hot || pressed)
            ocr_round_box(&s, (RECT){0, 0, w, ht}, (float)MINI(w, ht) * 0.5f, 0.f,
                          pressed ? p->sec_down : p->sec_bg, p->border);
        float cs = (float)px(11);
        d_icon(&s, IC_CLOSE, (w - cs) * 0.5f, (ht - cs) * 0.5f, cs, hot ? p->ink : p->muted);
    } else if (id == ID_COPY) {
        uint32_t bg = !enabled ? p->sec_bg : pressed ? p->accent_down : hot ? p->accent_hover : p->accent;
        uint32_t fg = enabled ? p->on_accent : p->muted;
        ocr_round_box(&s, (RECT){0, 0, w, ht}, (float)px(8), U.high_contrast ? 1.f : 0.f, bg, p->ink);
        WCHAR txt[64];
        GetWindowTextW(h, txt, COUNTOF(txt));
        HGDIOBJ old = SelectObject(im.dc, U.font_bold);
        SetBkMode(im.dc, TRANSPARENT);
        SetTextColor(im.dc, ocr_cref(fg));
        RECT tr = {px(6), 0, w - px(6), ht};
        DrawTextW(im.dc, txt, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(im.dc, old);
    } else if (id == ID_TABLE || id == ID_MD) {
        bool active = (id == ID_TABLE && U.as_table) || (id == ID_MD && U.as_md);
        uint32_t bg = active ? (pressed ? ocr_mix_rgb(p->pill_bg, p->pill_fg, 0.16f)
                                        : hot ? ocr_mix_rgb(p->pill_bg, p->pill_fg, 0.08f) : p->pill_bg)
                             : (pressed ? p->sec_down : hot ? p->sec_hover : p->sec_bg);
        uint32_t bd = active ? p->pill_border : p->hair;
        uint32_t fg = !enabled ? p->muted : active ? p->pill_fg : p->muted;
        ocr_round_box(&s, (RECT){0, 0, w, ht}, (float)px(8), 1.f, bg, bd);
        WCHAR txt[64];
        GetWindowTextW(h, txt, COUNTOF(txt));
        HGDIOBJ old = SelectObject(im.dc, active ? U.font_bold : U.font_small);
        SetBkMode(im.dc, TRANSPARENT);
        SetTextColor(im.dc, ocr_cref(fg));
        RECT tr = {px(6), 0, w - px(6), ht};
        DrawTextW(im.dc, txt, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(im.dc, old);
    } else {
        uint32_t bg = !enabled ? p->sec_bg : pressed ? p->sec_down : hot ? p->sec_hover : p->sec_bg;
        uint32_t fg = enabled ? p->ink : p->muted;
        ocr_round_box(&s, (RECT){0, 0, w, ht}, (float)px(8), (U.dark || U.high_contrast) ? 1.f : 0.f, bg, p->hair);
        WCHAR txt[64];
        GetWindowTextW(h, txt, COUNTOF(txt));
        HGDIOBJ old = SelectObject(im.dc, U.font_small);
        SetBkMode(im.dc, TRANSPARENT);
        SetTextColor(im.dc, ocr_cref(fg));
        RECT tr = {px(6), 0, w - px(6), ht};
        DrawTextW(im.dc, txt, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(im.dc, old);
    }
    if (focus) {
        if (id == ID_COPY && enabled)
            ocr_round_ring(&s, (RECT){2, 2, w - 2, ht - 2}, (float)px(6), 1.5f, p->on_accent);
        else
            ocr_round_ring(&s, (RECT){1, 1, w - 1, ht - 1},
                           id == ID_CLOSE ? (float)MINI(w, ht) * 0.5f - 1.f : (float)px(7), 1.5f, p->accent);
    }
    GdiFlush();
    BitBlt(item->hDC, 0, 0, w, ht, im.dc, 0, 0, SRCCOPY);
    img_destroy(&im);
}

static LRESULT CALLBACK panel_btn_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    WNDPROC base = NULL;
    for (int i = 0; i < COUNTOF(U.btn_hwnd); i++)
        if (U.btn_hwnd[i] == h) {
            base = U.btn_proc[i];
            break;
        }
    if (m == WM_SETCURSOR && IsWindowEnabled(h)) {
        SetCursor(LoadCursorW(NULL, IDC_HAND));
        return TRUE;
    }
    if (m == WM_MOUSEMOVE && U.hover_btn != h) {
        HWND prev = U.hover_btn;
        U.hover_btn = h;
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        if (prev) InvalidateRect(prev, NULL, FALSE);
        InvalidateRect(h, NULL, FALSE);
    } else if (m == WM_MOUSELEAVE && U.hover_btn == h) {
        U.hover_btn = NULL;
        InvalidateRect(h, NULL, FALSE);
    } else if (m == WM_NCDESTROY) {
        if (U.hover_btn == h) U.hover_btn = NULL;
        for (int i = 0; i < COUNTOF(U.btn_hwnd); i++)
            if (U.btn_hwnd[i] == h) {
                U.btn_hwnd[i] = NULL;
                U.btn_proc[i] = NULL;
            }
    }
    LRESULT res = base ? CallWindowProcW(base, h, m, wp, lp) : DefWindowProcW(h, m, wp, lp);
    if (m == WM_ENABLE || m == WM_SETTEXT || m == WM_SETFOCUS || m == WM_KILLFOCUS || m == BM_SETSTATE)
        if (IsWindow(h))
            InvalidateRect(h, NULL, FALSE);
    return res;
}

static void hook_panel_btn(HWND h, int idx)
{
    if (!h || idx < 0 || idx >= COUNTOF(U.btn_hwnd))
        return;
    U.btn_hwnd[idx] = h;
    U.btn_proc[idx] = (WNDPROC)SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)panel_btn_proc);
}

static void panel_paint(HWND h)
{
    PAINTSTRUCT ps;
    HDC win = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    if (U.canvas.w != rc.right || U.canvas.h != rc.bottom) {
        img_destroy(&U.canvas);
        img_create(&U.canvas, rc.right, rc.bottom);
    }
    if (!U.canvas.px) {
        FillRect(win, &rc, U.bg_brush);
        EndPaint(h, &ps);
        return;
    }
    Surf s = surf_img(&U.canvas, 0, 0);
    const OcrPal *p = &U.pal;
    int pad = px(PANEL_PAD), head = px(PANEL_HEAD_H), foot = px(PANEL_FOOT_H);
    d_fill(&s, rc, p->bg);
    d_fill(&s, (RECT){0, head - 1, rc.right, head}, p->hair);
    d_fill(&s, (RECT){0, rc.bottom - foot, rc.right, rc.bottom - foot + 1}, p->hair);

    /* Rounded body well (dark slate code box for Markdown, subtle card well otherwise) */
    bool md_mode = U.as_table && U.as_md && !U.high_contrast;
    ocr_round_box(&s, U.well_rc, (float)px(10), 1.f, md_mode ? p->md_bg : p->well, md_mode ? p->border : p->well_border);

    /* Header title */
    int title_right = rc.right - px(44);
    if (U.has_table) {
        RECT tr;
        GetWindowRect(U.table, &tr);
        MapWindowPoints(NULL, h, (POINT *)&tr, 2);
        title_right = MINI(title_right, tr.left - px(8));
    }
    HGDIOBJ old = SelectObject(U.canvas.dc, U.font_bold);
    SetBkMode(U.canvas.dc, TRANSPARENT);
    SetTextColor(U.canvas.dc, ocr_cref(p->ink));
    RECT htr = {pad, 0, MAXI(pad + 1, title_right), head};
    DrawTextW(U.canvas.dc, T(SC_OCR), -1, &htr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    /* Footer status */
    if (U.status) {
        SelectObject(U.canvas.dc, U.font_small);
        SetTextColor(U.canvas.dc, ocr_cref(p->muted));
        RECT tr_rc;
        GetWindowRect(U.translate, &tr_rc);
        MapWindowPoints(NULL, h, (POINT *)&tr_rc, 2);
        RECT sr = {pad, rc.bottom - foot, MAXI(pad + 1, tr_rc.left - px(8)), rc.bottom};
        DrawTextW(U.canvas.dc, U.status, -1, &sr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    SelectObject(U.canvas.dc, old);
    GdiFlush();
    BitBlt(win, 0, 0, rc.right, rc.bottom, U.canvas.dc, 0, 0, SRCCOPY);
    EndPaint(h, &ps);
}

static void job_drop(Wire *w)
{
    if (w && w->map)
        CloseHandle((HANDLE)(UINT_PTR)w->map);
    mem_free(w);
}

static void panel_hide(bool by_user)
{
    if (U.next && U.next->op == OP_PANEL) {
        job_drop(U.next);
        U.next = NULL;
    }
    KillTimer(U.hub, TIMER_SLOW);
    if (!U.panel || !IsWindowVisible(U.panel))
        return;
    ShowWindow(U.panel, SW_HIDE);
    if (by_user && IsWindow(U.owner))
        SetForegroundWindow(U.owner); /* the keyboard back to the capture */
}

/* the whole text to the clipboard, and the capture is done. When the clipboard cannot be
 * had, the panel stays with its text for another try. */
static void panel_copy(void)
{
    int n = GetWindowTextLengthW(U.edit);
    WCHAR *t = mem_alloc(((size_t)n + 1) * sizeof(WCHAR));
    if (!t)
        return;
    GetWindowTextW(U.edit, t, n + 1);
    bool wanted = n > 0 && IsWindowEnabled(U.copy);
    N.at.x = (U.at.left + U.at.right) / 2, N.at.y = (U.at.top + U.at.bottom) / 2;
    if (wanted && !clip_put_text(U.panel, t)) {
        notice_show(T(COPY_FAILED), NULL, 3000);
        mem_free(t);
        return;
    }
    panel_hide(false);
    ocr_end_capture();
    if (wanted)
        notice_show(T(OCR_COPIED), t, 1300);
    mem_free(t);
}

/* A result was taken on the helper's side: the capture (or the long screenshot) is done. */
void ocr_end_capture(void)
{
    HWND d = ipc_find();
    if (d) {
        WCHAR *argv[1] = {L"_cancel"};
        Str reply = {0};
        ipc_call(d, 1, argv, &reply);
        str_free(&reply);
    }
}

void ocr_notice(const WCHAR *line, const WCHAR *more, RECT at)
{
    N.at.x = (at.left + at.right) / 2, N.at.y = (at.top + at.bottom) / 2;
    N.corner = false;
    notice_show(line, more, more ? 1500 : 1300);
}

static LRESULT CALLBACK panel_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_PAINT: panel_paint(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *item = (const DRAWITEMSTRUCT *)lp;
        if (item->CtlType == ODT_BUTTON) {
            draw_panel_btn(item);
            return TRUE;
        }
        break;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
        bool md_mode = U.as_table && U.as_md && !U.high_contrast;
        SetTextColor((HDC)wp, ocr_cref(md_mode ? U.pal.md_ink : U.pal.ink));
        SetBkColor((HDC)wp, ocr_cref(md_mode ? U.pal.md_bg : U.pal.well));
        return (LRESULT)(md_mode ? U.md_brush : U.well_brush);
    }
    case WM_NCHITTEST: { /* the empty header or footer moves the panel */
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        RECT rc;
        ScreenToClient(h, &p);
        GetClientRect(h, &rc);
        return (p.y < px(PANEL_HEAD_H) || p.y >= rc.bottom - px(PANEL_FOOT_H)) ? HTCAPTION : HTCLIENT;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == ID_EDIT && HIWORD(wp) == EN_CHANGE) {
            EnableWindow(U.translate, FALSE); /* what is translated is the picture, not what was typed */
        } else if (LOWORD(wp) == TR_SEND && U.picture) { /* the panel becomes the translation, in its place */
            TrPicture *picture = U.picture;
            InterlockedIncrement(&picture->refs);
            panel_hide(false);
            tr_card_picture(U.owner, U.at, picture);
            tr_picture_release(picture);
        } else if (LOWORD(wp) == ID_COPY) {
            panel_copy();
        } else if (LOWORD(wp) == ID_TABLE || LOWORD(wp) == ID_MD) {
            if (LOWORD(wp) == ID_TABLE)
                U.as_table = !U.as_table;
            else
                U.as_md = !U.as_md;
            ShowWindow(U.mark, (U.has_table && U.as_table) ? SW_SHOW : SW_HIDE);
            if (U.as_table && U.as_md)
                md_build();
            edit_make();
            panel_layout();
            InvalidateRect(U.table, NULL, FALSE);
            InvalidateRect(U.mark, NULL, FALSE);
        } else if (LOWORD(wp) == ID_CLOSE || LOWORD(wp) == IDCANCEL) {
            panel_hide(true);
        }
        return 0;
    case WM_DESTROY: /* the capture window took it along */
        tr_picture_release(U.picture); U.picture = NULL;
        img_destroy(&U.canvas);
        U.panel = U.edit = U.copy = U.table = U.mark = U.translate = U.close_btn = U.hover_btn = NULL;
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

/* Beside the selection: to its right, else to its left, else over its right part. As
 * wide as it wants to be where there is room for that, never in the selection's way. */
static void panel_move(void)
{
    const RECT *sel = &U.at;
    MONITORINFO mi = {sizeof mi};
    GetMonitorInfoW(MonitorFromRect(sel, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT *mon = &mi.rcMonitor;
    int head_need = btn_text_w(U.font_bold, T(SC_OCR)) + px(68);
    if (U.has_table)
        head_need += MAXI(px(58), btn_text_w(U.font_small, T(OCR_TABLE)) + px(22)) + px(6) +
                     MAXI(px(76), btn_text_w(U.font_small, L"Markdown") + px(22)) + px(6);
    int foot_need = MAXI(px(84), btn_text_w(U.font_bold, T(OCR_COPY)) + px(28)) +
                    MAXI(px(84), btn_text_w(U.font_small, T(TR_TRANSLATE)) + px(24)) + px(64);
    int gap = px(8), least = MAXI(px(360), MAXI(head_need, foot_need)), pw = MAXI(U.pw, least), x;
    int right = mon->right - gap - (sel->right + gap), left = sel->left - gap - (mon->left + gap);
    if (right >= least) {
        pw = MINI(pw, right);
        x = sel->right + gap;
    } else if (left >= least) {
        pw = MINI(pw, left);
        x = sel->left - gap - pw;
    } else {
        pw = MINI(least, mon->right - mon->left - 2 * gap);
        x = mon->right - gap - pw;
    }
    int ph = CLAMPI(sel->bottom - sel->top, px(240), MAXI(px(240), mon->bottom - mon->top - 2 * gap));
    ph = MINI(ph, mon->bottom - mon->top - 2 * gap);
    int y = CLAMPI(sel->top, mon->top + gap, MAXI(mon->top + gap, mon->bottom - gap - ph));
    SetWindowPos(U.panel, HWND_TOP, x, y, pw, ph, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    panel_layout();
}

static void panel_place(const Wire *w)
{
    RECT sel = w->at;
    POINT mid = {(sel.left + sel.right) / 2, (sel.top + sel.bottom) / 2};
    float s = dpi_scale_at(mid);
    HWND owner = (HWND)(UINT_PTR)w->owner;
    if (U.panel && (U.owner != owner || s != U.s)) {
        DestroyWindow(U.panel); /* another capture window or another scaling: begin again */
        U.panel = U.edit = NULL;
    }
    U.owner = owner, U.at = sel;
    if (!U.panel) {
        WNDCLASSW wc = {0};
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = panel_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.lpszClassName = PANEL_CLASS;
        RegisterClassW(&wc);
        U.s = s;
        if (U.font) DeleteObject(U.font);
        if (U.font_bold) DeleteObject(U.font_bold);
        if (U.font_small) DeleteObject(U.font_small);
        if (U.mono_font) DeleteObject(U.mono_font);
        U.font = ui_font_w(s, 13.5f, FW_NORMAL);
        U.font_bold = ui_font_w(s, 13.f, FW_SEMIBOLD);
        U.font_small = ui_font_w(s, 12.f, FW_NORMAL);
        U.mono_font = CreateFontW(-px(12.5f), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  FIXED_PITCH | FF_MODERN, mono_font_face());
        U.panel = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_CONTROLPARENT, PANEL_CLASS, L"CapGo",
                                  WS_POPUP | WS_CLIPCHILDREN, 0, 0, 0, 0, owner, NULL, wc.hInstance, NULL);
        if (!U.panel)
            return;
        panel_sync_theme();
        U.close_btn = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 0, 0, U.panel,
                                      (HMENU)(INT_PTR)ID_CLOSE, wc.hInstance, NULL);
        U.translate = CreateWindowExW(0, L"BUTTON", T(TR_TRANSLATE), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                      0, 0, 0, 0, U.panel, (HMENU)(INT_PTR)TR_SEND, wc.hInstance, NULL);
        U.copy = CreateWindowExW(0, L"BUTTON", T(OCR_COPY), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                 0, 0, 0, 0, U.panel, (HMENU)(INT_PTR)ID_COPY, wc.hInstance, NULL);
        U.table = CreateWindowExW(0, L"BUTTON", T(OCR_TABLE), WS_CHILD | WS_TABSTOP | BS_OWNERDRAW,
                                  0, 0, 0, 0, U.panel, (HMENU)(INT_PTR)ID_TABLE, wc.hInstance, NULL);
        U.mark = CreateWindowExW(0, L"BUTTON", L"Markdown", WS_CHILD | WS_TABSTOP | BS_OWNERDRAW,
                                 0, 0, 0, 0, U.panel, (HMENU)(INT_PTR)ID_MD, wc.hInstance, NULL);
        hook_panel_btn(U.close_btn, 0);
        hook_panel_btn(U.translate, 1);
        hook_panel_btn(U.copy, 2);
        hook_panel_btn(U.table, 3);
        hook_panel_btn(U.mark, 4);
        U.plain.n = U.tab.n = 0;
        U.has_table = U.as_table = false;
        U.status = NULL;
    }
    bool fresh = !IsWindowVisible(U.panel);
    if (fresh) {
        U.pw = 0;
        panel_sync_theme();
    }
    panel_move();
    if (fresh) { /* empty until this selection's text is here */
        U.plain.n = U.tab.n = 0;
        U.has_table = U.as_table = false;
        ShowWindow(U.table, SW_HIDE);
        ShowWindow(U.mark, SW_HIDE);
        edit_make();
        EnableWindow(U.copy, FALSE);
        EnableWindow(U.translate, FALSE);
        panel_status(NULL);
    }
    InvalidateRect(U.panel, NULL, FALSE);
    UpdateWindow(U.panel);
}

static void panel_fill(Result *r)
{
    tr_picture_release(U.picture); U.picture = NULL;
    if (r->image.px) U.picture = tr_picture_create(&r->image, &r->layout);
    str_free(&U.plain);
    str_free(&U.tab);
    U.plain = r->plain, U.tab = r->tab;
    memset(&r->plain, 0, sizeof r->plain);
    memset(&r->tab, 0, sizeof r->tab);
    U.has_table = r->table;
    U.as_table = r->table;
    ShowWindow(U.table, r->table ? SW_SHOW : SW_HIDE);
    ShowWindow(U.mark, r->table ? SW_SHOW : SW_HIDE);
    if (r->table && U.as_md)
        md_build();
    edit_make();
    if (!r->good)
        SetWindowTextW(U.edit, r->why); /* the reason, whole: the line at the bottom has no room for it */
    int want = r->table ? MINI(U.table_px + px(38) + GetSystemMetrics(SM_CXVSCROLL) + px(12), px(680)) : 0;
    if (want != U.pw) { /* a table: wide enough for its columns, if the screen has the room */
        U.pw = want;
        panel_move();
    } else {
        panel_layout();
    }
    EnableWindow(U.copy, U.plain.n > 0);
    EnableWindow(U.translate, U.plain.n > 0 && U.picture);
    panel_status(!r->good ? T(OCR_FAILED) : U.plain.n ? NULL : T(OCR_NONE));
    InvalidateRect(U.panel, NULL, FALSE);
}

/* ---- jobs ---- */

static DWORD WINAPI read_thread(void *arg)
{
    Result *r = arg;
    const Wire *w = &r->wire;
    HANDLE map = (HANDLE)(UINT_PTR)w->map;
    const uint32_t *pic = MapViewOfFile(map, FILE_MAP_READ, 0, 0, (SIZE_T)w->w * w->h * 4);
    OcrOut out;
    POINT mid = {(w->at.left + w->at.right) / 2, (w->at.top + w->at.bottom) / 2};
    bool system = w->op != OP_PRIVACY && !ocr_installed() && !ocr_packed();
    r->good = system ? pic && ocr_system_read(pic, w->w, w->w, w->h, &out) : pic && ocr_run(pic, w->w, w->w, w->h, dpi_scale_at(mid), w->op == OP_PRIVACY && !w->whole_line, &out);
    if (r->good && w->op == OP_PRIVACY) {
        Img im = {.px = (uint32_t *)pic, .w = w->w, .h = w->h};
        r->masks = mem_alloc(sizeof *r->masks);
        r->mask_count = r->masks ? privacy_detect(&im, &out, w->whole_line, r->masks) : -1;
        r->good = r->mask_count >= 0;
        ocr_free(&out);
    } else if (r->good) {
        ocr_text(&out, L' ', &r->plain);
        r->table = ocr_table(&out, pic, w->w, w->w, w->h, &r->tab);
        if ((w->op == OP_TRANSLATE || w->op == OP_PANEL) && img_create(&r->image, w->w, w->h)) {
            memcpy(r->image.px, pic, (size_t)w->w * w->h * 4); r->layout = out; memset(&out, 0, sizeof out);
        }
        ocr_free(&out);
    } else {
        lstrcpynW(r->why, system ? T(O_SYSTEM_ERROR) : pic ? ocr_error() : L"", COUNTOF(r->why));
    }
    if (pic)
        UnmapViewOfFile(pic);
    CloseHandle(map);
    PostMessageW(U.hub, WM_APP_DONE, 0, (LPARAM)r);
    return 0;
}

static void privacy_reply(const Wire *wire, PrivacyMasks *masks, int count)
{
    uint32_t serial = wire->serial;
    COPYDATASTRUCT cd = {IPC_PRIVACY, sizeof serial, &serial};
    if (count > 0) {
        masks->selection = serial;
        cd.lpData = masks;
        cd.cbData += count * sizeof(RECT);
    }
    LRESULT rc = SendMessageW(wire->reply, WM_COPYDATA, (WPARAM)U.hub, (LPARAM)&cd);
    if (rc == IPC_BASE + EXIT_CANCELLED) {
        if (N.hwnd) ShowWindow(N.hwnd, SW_HIDE);
        return;
    }
    const WCHAR *line = T(OCR_FAILED);
    if (count >= 0 && rc == IPC_BASE + EXIT_OK) line = T(PRIVACY_REVIEW);
    if (count == 0 && rc == IPC_BASE + EXIT_NOTHING) line = T(PRIVACY_NONE);
    notice_show(line, NULL, 2500);
}

static void job_pump(void)
{
    if (U.running || !U.next)
        return;
    Result *r = mem_alloc(sizeof *r);
    HANDLE th = NULL;
    if (r) {
        r->wire = *U.next;
        th = CreateThread(NULL, 0, read_thread, r, 0, NULL);
    }
    if (th) {
        CloseHandle(th);
        mem_free(U.next);
        U.running = true;
        SetTimer(U.hub, TIMER_SLOW, 350, NULL);
    } else {
        if (U.next->op == OP_PRIVACY) privacy_reply(U.next, NULL, -1);
        mem_free(r);
        job_drop(U.next);
    }
    U.next = NULL;
}

static void job_take(Wire *w)
{
    if (w->op == OP_PAUSE || w->op == OP_RESUME) {
        tr_card_pause(w->op == OP_PAUSE);
        mem_free(w);
        return;
    }
    tr_picture_release(U.picture); U.picture = NULL;
    if (U.translate) EnableWindow(U.translate, FALSE);
    if (w->op == OP_HIDE) {
        if (U.next && (U.next->op == OP_TRANSLATE || U.next->op == OP_PRIVACY)) {
            job_drop(U.next);
            U.next = NULL;
        }
        panel_hide(false);
        tr_card_hide();
        mem_free(w);
        return;
    }
    if (w->op == OP_PANEL) {
        tr_card_hide();
        panel_place(w);
    } else if (w->op == OP_TRANSLATE) {
        panel_hide(false);
        tr_card_place((HWND)(UINT_PTR)w->owner, w->at);
    } else {
        if (w->op == OP_PRIVACY) {
            panel_hide(false);
            tr_card_hide();
        }
        N.at.x = (w->at.left + w->at.right) / 2, N.at.y = (w->at.top + w->at.bottom) / 2;
    }
    job_drop(U.next);
    U.next = w;
    job_pump();
}

static void job_done(Result *r)
{
    U.running = false;
    KillTimer(U.hub, TIMER_SLOW);
    if (r->wire.op == OP_PRIVACY) {
        privacy_reply(&r->wire, r->masks, r->good ? r->mask_count : -1);
        mem_free(r->masks);
    } else if (r->wire.op == OP_PANEL) {
        bool newer = U.next && U.next->op == OP_PANEL;
        if (!newer && U.panel && IsWindowVisible(U.panel))
            panel_fill(r);
    } else if (r->wire.op == OP_TRANSLATE) {
        bool newer = U.next && U.next->op == OP_TRANSLATE; /* another selection is on its way */
        if (newer)
            ;
        else if (!r->good)
            tr_card_status(T(OCR_FAILED), r->why);
        else if (!r->plain.n || !r->image.px)
            tr_card_status(T(OCR_NONE), NULL);
        else
            tr_card_start(&r->image, &r->layout);
    } else if (!r->good) {
        notice_show(T(OCR_FAILED), r->why, 3000);
    } else if (!r->plain.n) {
        notice_show(T(OCR_NONE), NULL, 1300);
    } else {
        const Str *t = r->table ? &r->tab : &r->plain;
        if (clip_put_text(U.hub, t->p))
            notice_show(T(OCR_COPIED), r->plain.p, 1500);
        else
            notice_show(T(COPY_FAILED), NULL, 3000);
    }
    img_destroy(&r->image); ocr_free(&r->layout);
    str_free(&r->plain);
    str_free(&r->tab);
    mem_free(r);
    job_pump();
}

/* Anything on the screen or being read. A job that has just arrived is no concern
 * here: the pipe's thread posts it, and posted messages come before timers. */
static bool at_work(void)
{
    return translate_busy() || tr_card_busy() || U.running || U.next || (U.panel && IsWindowVisible(U.panel)) ||
           (N.hwnd && IsWindowVisible(N.hwnd));
}

static LRESULT CALLBACK hub_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_APP_JOB: job_take((Wire *)lp); return 0;
    case WM_APP_DONE: job_done((Result *)lp); return 0;
    case WM_APP_EOF: U.eof = true; return 0;
    case WM_TIMER:
        if (wp == TIMER_SLOW) { /* long enough to wonder: say that it is being read */
            KillTimer(h, TIMER_SLOW);
            if (U.panel && IsWindowVisible(U.panel))
                panel_status(T(OCR_WORKING));
            else if (U.running && !tr_card_busy()) /* the card says so itself */
                notice_show(T(OCR_WORKING), NULL, 60000);
        } else if (at_work()) {
            U.idle = GetTickCount();
        } else if (U.eof || GetTickCount() - U.idle > HELPER_IDLE_MS) {
            PostQuitMessage(0);
        }
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static DWORD WINAPI pipe_thread(void *arg)
{
    (void)arg;
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    for (;;) {
        Wire *w = mem_alloc(sizeof *w);
        DWORD got = 0;
        if (!w || !ReadFile(in, w, sizeof *w, &got, NULL) || got != sizeof *w)
            break;
        PostMessageW(U.hub, WM_APP_JOB, 0, (LPARAM)w);
    }
    PostMessageW(U.hub, WM_APP_EOF, 0, 0);
    return 0;
}

static void write_utf8_out(const WCHAR *p, int len)
{
    if (!p || len <= 0)
        return;
    int n = WideCharToMultiByte(CP_UTF8, 0, p, len, NULL, 0, NULL, NULL);
    char *u = n > 0 ? mem_alloc((size_t)n + 1) : NULL;
    DWORD wrote;
    if (u) {
        WideCharToMultiByte(CP_UTF8, 0, p, len, u, n, NULL, NULL);
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), u, (DWORD)n, &wrote, NULL);
        mem_free(u);
    }
}

static void ocr_file_err(bool json, int code, const WCHAR *kind, const WCHAR *msg)
{
    if (!json) {
        if (msg && *msg)
            write_utf8_out(msg, lstrlenW(msg));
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
    write_utf8_out(j.p, j.n);
    str_free(&clean);
    str_free(&j);
}

/* CapGo.exe --ocr-file <picture> [--tab] [--json]: the text or JSON on standard output */
static int ocr_file(int argc, WCHAR **argv)
{
    bool tab = false, json = false, bad = argc < 3;
    for (int i = 3; i < argc; i++) {
        if (arg_eq(argv[i], L"--tab") && !tab)
            tab = true;
        else if (arg_eq(argv[i], L"--json") && !json)
            json = true;
        else
            bad = true;
    }
    if (bad) {
        ocr_file_err(json, EXIT_USAGE, L"usage", L"Invalid --ocr-file arguments\n");
        return EXIT_USAGE;
    }
    bool system = !ocr_installed() && !ocr_packed();
    if (system && !ocr_system_probe()) {
        ocr_file_err(json, EXIT_FAIL, L"ocr_missing", T(ERR_OCR_MISSING));
        return EXIT_FAIL;
    }
    Img img;
    if (!image_load(argv[2], &img)) {
        Str msg = {0};
        str_addf(&msg, T(ERR_READ_IMAGE), argv[2]);
        ocr_file_err(json, EXIT_FAIL, L"read_image", msg.p ? msg.p : L"");
        str_free(&msg);
        return EXIT_FAIL;
    }
    OcrOut out = {0};
    Str text = {0};
    int iw = img.w, ih = img.h;
    bool good = system ? ocr_system_read(img.px, img.w, img.w, img.h, &out)
                       : ocr_run(img.px, img.w, img.w, img.h, 1.0f, false, &out);
    if (good && !(tab && ocr_table(&out, img.px, img.w, img.w, img.h, &text)))
        ocr_text(&out, L' ', &text);
    img_destroy(&img);
    if (!good) {
        const WCHAR *err = ocr_error();
        ocr_file_err(json, EXIT_FAIL, L"ocr_failed", (err && *err) ? err : L"OCR failed\n");
        str_free(&text);
        return EXIT_FAIL;
    }
    if (json) {
        Str j = {0};
        str_add(&j, L"{\"ok\":true,\"text\":");
        str_add_json(&j, text.p ? text.p : L"");
        str_add(&j, L",\"blocks\":[");
        for (int i = 0; i < out.n; i++) {
            const OcrLine *l = &out.line[i];
            if (i)
                str_add(&j, L",");
            str_add(&j, L"{\"text\":");
            Str lt = {0};
            if (out.chars.p && l->len > 0)
                str_addn(&lt, out.chars.p + l->text, l->len);
            str_add_json(&j, lt.p ? lt.p : L"");
            str_free(&lt);
            int sc = CLAMPI((int)(l->score * 100.0f + 0.5f), 0, 100);
            str_addf(&j, L",\"score\":%d.%02d,\"row\":%d,\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d}",
                     sc / 100, sc % 100, l->row, (int)l->rc.left, (int)l->rc.top,
                     (int)(l->rc.right - l->rc.left), (int)(l->rc.bottom - l->rc.top));
        }
        str_addf(&j, L"],\"width\":%d,\"height\":%d,\"find_ms\":", iw, ih);
        str_add_ms(&j, out.ms_find);
        str_add(&j, L",\"read_ms\":");
        str_add_ms(&j, out.ms_read);
        str_add(&j, L"}\n");
        write_utf8_out(j.p, j.n);
        str_free(&j);
        str_free(&text);
        ocr_free(&out);
        return EXIT_OK;
    }
    str_add(&text, L"\r\n");
    write_utf8_out(text.p, text.n);
    int lines = out.n;
    str_free(&text);
    ocr_free(&out);
    return lines ? EXIT_OK : EXIT_NOTHING;
}

/* CapGo.exe --privacy-file <in> <out> [--whole-line] [--blur] [--json]: mask sensitive text/avatars. */
static int privacy_file(int argc, WCHAR **argv)
{
    bool whole_line = false, blur = false, json = false, bad = argc < 4;
    for (int i = 4; i < argc; i++) {
        if (arg_eq(argv[i], L"--whole-line") && !whole_line)
            whole_line = true;
        else if (arg_eq(argv[i], L"--blur") && !blur)
            blur = true;
        else if (arg_eq(argv[i], L"--json") && !json)
            json = true;
        else
            bad = true;
    }
    if (bad) {
        ocr_file_err(json, EXIT_USAGE, L"usage", L"Invalid --privacy-file arguments\n");
        return EXIT_USAGE;
    }
    if (!ocr_installed() && !ocr_packed()) {
        ocr_file_err(json, EXIT_FAIL, L"ocr_missing", T(ERR_OCR_MISSING));
        return EXIT_FAIL;
    }
    Img img;
    if (!image_load(argv[2], &img)) {
        Str msg = {0};
        str_addf(&msg, T(ERR_READ_IMAGE), argv[2]);
        ocr_file_err(json, EXIT_FAIL, L"read_image", msg.p ? msg.p : L"");
        str_free(&msg);
        return EXIT_FAIL;
    }
    OcrOut out = {0};
    int iw = img.w, ih = img.h;
    bool good = ocr_run(img.px, img.w, img.w, img.h, 1.0f, !whole_line, &out);
    if (!good) {
        const WCHAR *err = ocr_error();
        img_destroy(&img);
        ocr_file_err(json, EXIT_FAIL, L"ocr_failed", (err && *err) ? err : L"OCR failed\n");
        return EXIT_FAIL;
    }
    PrivacyMasks *masks = mem_alloc(sizeof *masks);
    int nmasks = masks ? privacy_detect(&img, &out, whole_line, masks) : -1;
    ocr_free(&out);
    if (nmasks < 0) {
        mem_free(masks);
        img_destroy(&img);
        ocr_file_err(json, EXIT_FAIL, L"privacy_failed", L"Privacy detection failed\n");
        return EXIT_FAIL;
    }
    size_t npx = (size_t)iw * (size_t)ih;
    uint32_t *orig_px = mem_alloc(npx * 4);
    if (orig_px)
        memcpy(orig_px, img.px, npx * 4);
    Surf dst = surf_img(&img, 0, 0);
    Surf src = orig_px ? (Surf){orig_px, iw, 0, 0, {0, 0, iw, ih}} : dst;
    for (int i = 0; i < nmasks; i++) {
        RECT r = masks->rect[i];
        int blk = privacy_block(r);
        if (blur)
            d_gaussian_blur(&dst, &src, r, blk);
        else
            d_mosaic(&dst, &src, r, blk);
    }
    mem_free(orig_px);
    for (size_t i = 0; i < npx; i++)
        img.px[i] |= 0xFF000000u;
    bool saved = image_save(argv[3], img.px, iw, iw, ih);
    img_destroy(&img);
    if (!saved) {
        mem_free(masks);
        Str msg = {0};
        str_addf(&msg, T(SAVE_FAILED), argv[3]);
        ocr_file_err(json, EXIT_FAIL, L"save_failed", msg.p ? msg.p : L"");
        str_free(&msg);
        return EXIT_FAIL;
    }
    if (json) {
        Str j = {0};
        str_add(&j, L"{\"ok\":true,\"path\":");
        str_add_json(&j, argv[3]);
        str_addf(&j, L",\"masks\":%d,\"blur\":%s,\"whole_line\":%s,\"width\":%d,\"height\":%d,\"boxes\":[",
                 nmasks, blur ? L"true" : L"false", whole_line ? L"true" : L"false", iw, ih);
        for (int i = 0; i < nmasks; i++) {
            RECT r = masks->rect[i];
            if (i) str_add(&j, L",");
            str_addf(&j, L"{\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d}",
                     (int)r.left, (int)r.top, (int)(r.right - r.left), (int)(r.bottom - r.top));
        }
        str_add(&j, L"]}\n");
        write_utf8_out(j.p, j.n);
        str_free(&j);
    } else {
        Str m = {0};
        str_addf(&m, T(PRIVACY_DONE), nmasks, argv[3]);
        write_utf8_out(m.p, m.n);
        str_free(&m);
    }
    mem_free(masks);
    return EXIT_OK;
}

/* CapGo.exe --ocr: load the module, then do what comes down the pipe */
int ocr_helper(int argc, WCHAR **argv)
{
    if (argc > 1 && arg_eq(argv[1], L"--ocr-check"))
        return (ocr_installed() || ocr_packed()) ? EXIT_OK : EXIT_FAIL;
    if (argc > 1 && arg_eq(argv[1], L"--ocr-file"))
        return ocr_file(argc, argv);
    if (argc > 1 && arg_eq(argv[1], L"--privacy-file"))
        return privacy_file(argc, argv);
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = hub_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = HUB_CLASS;
    RegisterClassW(&wc);
    U.hub = CreateWindowExW(0, HUB_CLASS, NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, wc.hInstance, NULL);
    if (!U.hub)
        return EXIT_FAIL;
    U.idle = GetTickCount();
    HANDLE th = CreateThread(NULL, 0, pipe_thread, NULL, 0, NULL);
    if (!th)
        return EXIT_FAIL;
    CloseHandle(th);
    if (ocr_installed() || ocr_packed()) ocr_load(NULL, 0); /* jobs that came meanwhile wait in the queue; a failure is told with the first */
    SetTimer(U.hub, TIMER_IDLE, 2000, NULL);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (translate_message(&m) || tr_card_message(&m)) continue;
        if (U.panel && (m.hwnd == U.panel || IsChild(U.panel, m.hwnd))) {
            if (m.message == WM_KEYDOWN && GetKeyState(VK_CONTROL) < 0 && m.wParam == VK_RETURN) {
                panel_copy(); /* Ctrl+Enter: like the copy button */
                continue;
            }
            if (m.message == WM_KEYDOWN && GetKeyState(VK_CONTROL) < 0 && m.wParam == 'A' && m.hwnd == U.edit) {
                SendMessageW(U.edit, EM_SETSEL, 0, -1);
                continue;
            }
            if (IsDialogMessageW(U.panel, &m)) /* Tab between the controls, Esc closes */
                continue;
        }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return EXIT_OK;
}
