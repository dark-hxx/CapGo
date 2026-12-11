/* CapGo.exe: the background process (hotkeys, tray icon, capture overlay, pins, IPC),
 * plus the internal helper modes (--save-dialog, --settings, --shortcuts,
 * --update-check, --ocr, --quick-save, --record, --record-test, --uninstall), each its own
 * short-lived process. */
#include "common.h"
#include "annotate.h"
#include "config.h"
#include "image.h"
#include "install.h"
#include "lang.h"
#include "ocr.h"
#include "overlay.h"
#include "pin.h"
#include "rec.h"
#include "ruler_win.h"
#include "settings.h"
#include "shelf/shelf.h"
#include "translate.h"
#include "translate_offline.h"
#include "shot.h"
#include "update.h"
#include "resource.h"
#include "ov_layout.inc"
#include <dwmapi.h>
#include <emmintrin.h>
#include <math.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windowsx.h>

#define WM_APP_TRAY (WM_APP + 2)
#define WM_APP_SETTINGS_DONE (WM_APP + 3)
#define WM_APP_ALSO_FAILED (WM_APP + 6)
#define EXIT_PENDING (IPC_PENDING - IPC_BASE) /* cmd_run: the answer comes when the capture is over */
#define WM_APP_REC_DONE (WM_APP + 7) /* wParam 1: the helper could not be started; else lParam = RecDone* */
#define TIMER_MENU_CAPTURE 1
#define TIMER_MENU_PRIVACY 9
#define TIMER_UPDATE 2
#define TIMER_THEME 3 /* a theme that changed during a capture waits for its end */
#define TIMER_FRONT 4 /* the window in front, looked at again (front_check) */
#define UPDATE_FIRST_MS (60 * 1000)           /* first check a minute after start */
#define UPDATE_EVERY_MS (24 * 60 * 60 * 1000) /* then once a day */

typedef struct {
    UINT mod, vk;
    bool ok;
    WCHAR text[40];
} Hotkey;

typedef struct {
    UINT mod[HK_COUNT], vk[HK_COUNT];
    bool set[HK_COUNT];
    int backend; /* 0 keep, 1 dxgi, 2 gdi */
} StartOpts;

typedef BOOL(WINAPI *PFN_ShellNotify)(DWORD, PNOTIFYICONDATAW);

static struct {
    HINSTANCE inst;
    HWND hwnd;
    Hotkey hk[HK_COUNT];
    Config cfg;          /* effective settings (ini, then command-line overrides) */
    bool tray_on;
    NOTIFYICONDATAW nid;
    HICON icon;
    UINT wm_taskbar;     /* "TaskbarCreated": Explorer restarted */
    PFN_ShellNotify notify;
    HANDLE settings;     /* the preferences helper process while it is open */
    bool update_timer;   /* the daily update check is scheduled */
    WCHAR update_tag[32]; /* newer release already announced in a balloon */
    bool asking;         /* the question before a capture is left is on the screen */
    HWINEVENTHOOK watch[2]; /* the window in front changed (watch_apply) */
    HWND front;          /* that window, as last seen */
    int aside;           /* the hotkeys are released for it: 1 its program is listed, 2 it fills its screen */
    bool hk_disabled;    /* user paused all global hotkeys from the tray menu */
    bool once;           /* opened for one capture: no hotkeys, no tray icon, and it quits when all is done (once_check) */
    volatile LONG helpers; /* files of also_save whose helper process is not started yet */
} D;

uint8_t ov_auto_copy;
bool capture_privacy_whole_line(void) { return D.cfg.privacy_whole_line != 0; }
extern uint8_t O[];                          /* the capture's state, laid out as ov_layout.inc says */
extern const uint32_t kPalLight[], kPalDark[]; /* the colors of the capture's bars (ov_base.S), by P_* */
extern const uint32_t *ui_pal;

/* Snapshot once per capture. A settings reload cannot change which button is
 * under a pressed mouse or disable a tool halfway through drawing an annotation. */
int tb_order[TB_ITEMS], tb_count;
unsigned tb_enabled;
int tb_more_tools[T_LAST], tb_more_tools_count;
int tb_more_actions[TB_ACT_COUNT + 1], tb_more_actions_count;
uint32_t tb_tip_gen;
static ToolbarKeys tb_keys;
static WCHAR tb_tool_tips[T_COUNT][96];
static WCHAR tb_act_tips[TB_ACT_COUNT][96];
static const int kTbActionBtn[TB_ACT_COUNT] = {
    [TB_ACT_PIN] = B_PIN,       [TB_ACT_SAVE] = B_SAVE,   [TB_ACT_TRANSLATE] = B_TRANSLATE,
    [TB_ACT_OCR] = B_OCR,       [TB_ACT_OCRCOPY] = B_OCRCOPY, [TB_ACT_LONG] = B_LONG,
    [TB_ACT_REC] = B_REC,       [TB_ACT_GIF] = B_GIF,       [TB_ACT_PRIVACY] = B_PRIVACY,
};
extern uint32_t ovp_scale_key;

static void format_tb_tip(WCHAR *dst, int cap, const WCHAR *raw, TbKey key, const WCHAR *extra_sc)
{
    dst[0] = 0;
    if (!raw || cap <= 1)
        return;
    const WCHAR *gap = wcsstr(raw, L"  ");
    int nlen = gap ? (int)(gap - raw) : lstrlenW(raw);
    if (nlen >= cap)
        nlen = cap - 1;
    memcpy(dst, raw, (size_t)nlen * sizeof(WCHAR));
    dst[nlen] = 0;

    WCHAR kbuf[40] = {0};
    if (key.vk)
        hotkey_format(key.mod, key.vk, kbuf);
    bool has_k = kbuf[0] != 0;
    bool has_ex = extra_sc && extra_sc[0] && (!has_k || lstrcmpiW(kbuf, extra_sc) != 0);
    if (!has_k && !has_ex)
        return;
    int pos = nlen;
    if (pos + 2 < cap) {
        dst[pos++] = L' ';
        dst[pos++] = L' ';
        dst[pos] = 0;
    }
    if (has_k) {
        lstrcpynW(dst + pos, kbuf, cap - pos);
        pos = lstrlenW(dst);
    }
    if (has_ex) {
        if (has_k && pos + 3 < cap) {
            dst[pos++] = L' ';
            dst[pos++] = L'/';
            dst[pos++] = L' ';
            dst[pos] = 0;
        }
        lstrcpynW(dst + pos, extra_sc, cap - pos);
    }
}

const WCHAR *ov_toolbar_tip(int id)
{
    if (id >= T_RECT && id <= T_LAST)
        return tb_tool_tips[id][0] ? tb_tool_tips[id] : g_tr[S_TIP_TOOL1 + id - T_RECT];
    if (id >= B_UNDO && id <= B_LAST) {
        for (int act = 0; act < TB_ACT_COUNT; act++)
            if (kTbActionBtn[act] == id)
                return tb_act_tips[act][0] ? tb_act_tips[act] : g_tr[S_TIP_UNDO + (id - B_UNDO)];
        return g_tr[S_TIP_UNDO + (id - B_UNDO)];
    }
    return L"";
}

int ov_toolbar_hotkey(UINT vk, UINT mods)
{
    if (!vk || vk > 0xFFu)
        return 0;
    mods &= MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_WIN;
    for (int tool = T_RECT; tool <= T_LAST; tool++) {
        if (!(tb_enabled & (1u << tool)))
            continue;
        if (tb_keys.tool[tool].vk == vk && tb_keys.tool[tool].mod == mods)
            return tool;
    }
    for (int act = 0; act < TB_ACT_COUNT; act++) {
        if (tb_keys.action[act].vk == vk && tb_keys.action[act].mod == mods)
            return kTbActionBtn[act];
    }
    return 0;
}

void ov_toolbar_begin(void)
{
    _Static_assert(T_LAST + 1 + 2 + 1 + TB_ACT_COUNT + 2 <= TB_ITEMS, "toolbar capacity");
    tb_count = 0;
    tb_more_tools_count = 0;
    tb_more_actions_count = 0;
    tb_enabled = D.cfg.toolbar.enabled;
    toolbar_resolve_keys(&D.cfg.toolbar, &tb_keys);
    for (int tool = T_RECT; tool <= T_LAST; tool++)
        format_tb_tip(tb_tool_tips[tool], COUNTOF(tb_tool_tips[tool]), g_tr[S_TIP_TOOL1 + tool - T_RECT],
                      tb_keys.tool[tool], NULL);
    const WCHAR *pin_extra = (!D.once && !D.hk_disabled && D.hk[HK_PIN].vk) ? D.hk[HK_PIN].text : NULL;
    for (int act = 0; act < TB_ACT_COUNT; act++)
        format_tb_tip(tb_act_tips[act], COUNTOF(tb_act_tips[act]), g_tr[S_TIP_UNDO + (kTbActionBtn[act] - B_UNDO)],
                      tb_keys.action[act], act == TB_ACT_PIN ? pin_extra : NULL);
    tb_tip_gen++;
    if (D.cfg.toolbar.fold) {
        for (int i = 0; i < COUNTOF(D.cfg.toolbar.order); i++) {
            int tool = D.cfg.toolbar.order[i];
            unsigned bit = 1u << tool;
            if (!(tb_enabled & bit))
                continue;
            if (D.cfg.toolbar.folded & bit)
                tb_more_tools[tb_more_tools_count++] = tool;
            else
                tb_order[tb_count++] = tool;
        }
        if (tb_count)
            tb_order[tb_count++] = -1;
        tb_order[tb_count++] = B_UNDO;
        tb_order[tb_count++] = -1;
        tb_more_actions[tb_more_actions_count++] = B_REDO;
        bool pin = false, save = false;
        for (int i = 0; i < TB_ACT_COUNT; i++) {
            int act = D.cfg.toolbar.action_order[i];
            unsigned bit = 1u << act;
            int id = kTbActionBtn[act];
            if (!(D.cfg.toolbar.action_enabled & bit))
                continue;
            if (!ocr_there && (id == B_OCR || id == B_OCRCOPY))
                continue;
            if (D.cfg.toolbar.action_folded & bit)
                tb_more_actions[tb_more_actions_count++] = id;
            else if (id == B_PIN)
                pin = true;
            else if (id == B_SAVE)
                save = true;
            else
                tb_order[tb_count++] = id;
        }
        tb_order[tb_count++] = B_MORE; /* redo remains available even without other folded items */
        if (pin)
            tb_order[tb_count++] = B_PIN;
        if (save)
            tb_order[tb_count++] = B_SAVE;
        tb_order[tb_count++] = B_CLOSE;
        tb_order[tb_count++] = B_OK;
    } else {
        for (int i = 0; i < COUNTOF(D.cfg.toolbar.order); i++) {
            int tool = D.cfg.toolbar.order[i];
            if (tb_enabled & (1u << tool))
                tb_order[tb_count++] = tool;
        }
        if (tb_count)
            tb_order[tb_count++] = -1;
        tb_order[tb_count++] = B_UNDO;
        tb_order[tb_count++] = B_REDO;
        tb_order[tb_count++] = -1;
        bool pin = false, save = false;
        for (int i = 0; i < TB_ACT_COUNT; i++) {
            int act = D.cfg.toolbar.action_order[i];
            int id = kTbActionBtn[act];
            if (!(D.cfg.toolbar.action_enabled & (1u << act)))
                continue;
            if (id == B_PIN)
                pin = true;
            else if (id == B_SAVE)
                save = true;
            else if (ocr_there || (id != B_OCR && id != B_OCRCOPY))
                tb_order[tb_count++] = id;
        }
        if (pin)
            tb_order[tb_count++] = B_PIN;
        if (save)
            tb_order[tb_count++] = B_SAVE;
        tb_order[tb_count++] = B_CLOSE;
        tb_order[tb_count++] = B_OK;
    }
    ovp_scale_key = ~0u; /* toolbar width is cached with the DPI-scaled metrics */
}

/* ---- hotkeys --------------------------------------------------------------------- */

static void hotkey_apply(int id, UINT mod, UINT vk)
{
    Hotkey *k = &D.hk[id];
    UnregisterHotKey(D.hwnd, id);
    k->mod = mod;
    k->vk = vk;
    hotkey_format(mod, vk, k->text);
    /* OCR actions only while there is a module to read text: otherwise they would take keys for nothing.
     * None while they step aside for the program in front: its own keys reach it. */
    bool wanted = vk && (!(id == HK_OCR || id == HK_OCRCOPY || id == HK_TRANSLATE_CAPTURE) || ocr_there) &&
                  (!(id == HK_SHELF_TOGGLE || id == HK_SHELF_ADD) || D.cfg.shelf_enabled);
    k->ok = !wanted || D.aside || D.hk_disabled || RegisterHotKey(D.hwnd, id, mod | MOD_NOREPEAT, vk);
}

static bool hotkeys_ok(void)
{
    for (int i = 1; i < HK_COUNT; i++)
        if (!D.hk[i].ok)
            return false;
    return true;
}

static void hotkeys_retry(void);
static void tray_refresh_tip(void);
static void once_check(void);

static bool app_listed(DWORD pid)
{
    WCHAR path[MAX_PATH];
    DWORD n = MAX_PATH;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    bool known = p && QueryFullProcessImageNameW(p, 0, path, &n);
    if (p)
        CloseHandle(p);
    if (!known)
        return false;
    const WCHAR *name = wcsrchr(path, L'\\');
    name = name ? name + 1 : path;
    for (const WCHAR *s = D.cfg.block_apps, *e; *s; s = *e ? e + 1 : e) {
        while (*s == L' ')
            s++;
        for (e = s; *e && *e != L'|'; e++) {
        }
        int len = (int)(e - s);
        while (len && s[len - 1] == L' ')
            len--;
        if (CompareStringOrdinal(s, len, name, -1, TRUE) == CSTR_EQUAL)
            return true;
    }
    return false;
}

/* Does the inside of w cover its whole screen, as a game's does? Not a maximized window, with a title
 * bar or one it draws itself (Obsidian, Windows Terminal): its inside is the work area, which is the
 * whole screen where there is no taskbar or it hides itself. A game or a video in full screen is not a
 * maximized window. Not a tool window (the overlay of a program like this one), nor what is part of
 * Windows: the desktop, Alt+Tab, the panels that are core windows. */
static bool fills_screen(HWND w, DWORD pid)
{
    RECT r;
    MONITORINFO mi = {sizeof mi};
    WCHAR cls[32];
    DWORD shell = 0;
    GetWindowThreadProcessId(GetShellWindow(), &shell);
    if (pid == shell || (GetWindowLongW(w, GWL_STYLE) & WS_MAXIMIZE) ||
        (GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) || !GetClassNameW(w, cls, COUNTOF(cls)) ||
        !lstrcmpW(cls, L"Windows.UI.Core.CoreWindow") || !GetClientRect(w, &r) ||
        !GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi))
        return false;
    MapWindowPoints(w, NULL, (POINT *)&r, 2);
    return r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top && r.right >= mi.rcMonitor.right &&
           r.bottom >= mi.rcMonitor.bottom;
}

/* Release the hotkeys, or take them back, by the window in front: w when Windows names none this
 * moment, else the one last seen (between two windows, or while the lock screen has the keyboard).
 * The list goes first: a listed program needs no look each second. */
static void front_look(HWND w)
{
    HWND f = GetForegroundWindow();
    DWORD pid = 0;
    int aside = 0;
    if (f || w)
        D.front = f ? f : w;
    if (GetWindowThreadProcessId(D.front, &pid) && pid != GetCurrentProcessId())
        aside = D.cfg.block_apps[0] && app_listed(pid)                 ? 1
                : D.cfg.block_fullscreen && fills_screen(D.front, pid) ? 2
                                                                       : 0;
    bool flip = !aside != !D.aside;
    D.aside = aside;
    for (int id = 1; flip && id < HK_COUNT; id++)
        hotkey_apply(id, D.hk[id].mod, D.hk[id].vk);
    if (flip)
        tray_refresh_tip();
}

/* With the switch for full-screen programs, one more look a second later, then each second for as
 * long as it fills its screen and is not listed (WM_TIMER): a game takes its screen a moment after it
 * comes to front, and nothing tells when a window leaves full screen. */
static void front_check(HWND w)
{
    front_look(w);
    if (D.cfg.block_fullscreen && !ov_active()) /* in front is the capture itself: nothing to wait for */
        SetTimer(D.hwnd, TIMER_FRONT, 1000, NULL);
}

static void CALLBACK front_event(HWINEVENTHOOK hook, DWORD event, HWND w, LONG object, LONG child, DWORD thread, DWORD time)
{
    front_check(w);
    hotkeys_retry();
}

/* The window in front is watched while the settings name something to step aside for, and while a
 * hotkey failed to register (the first event only: hotkeys_retry). The second event: a window back
 * from the taskbar is in front before it has its size. The look first: it may take keys back. */
static void watch_apply(void)
{
    static const DWORD events[2] = {EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_MINIMIZEEND};
    bool want = D.cfg.block_fullscreen || D.cfg.block_apps[0];
    if (D.watch[0] && !D.cfg.block_fullscreen) /* without the switch, no look a second later nor each second */
        KillTimer(D.hwnd, TIMER_FRONT);
    if (want || D.aside)
        front_check(NULL);
    for (int i = 0; i < 2; i++) {
        bool on = want || (!i && !hotkeys_ok());
        if (on && !D.watch[i]) {
            D.watch[i] = SetWinEventHook(events[i], events[i], NULL, front_event, 0, 0, WINEVENT_OUTOFCONTEXT);
        } else if (!on && D.watch[i]) {
            UnhookWinEvent(D.watch[i]);
            D.watch[i] = NULL;
        }
    }
}

/* ---- command helpers ---------------------------------------------------------------- */

static const WCHAR *opt_val(int argc, WCHAR **argv, const WCHAR *name)
{
    for (int i = 1; i + 1 < argc; i++)
        if (arg_eq(argv[i], name))
            return argv[i + 1];
    return NULL;
}

static bool opt_has(int argc, WCHAR **argv, const WCHAR *name)
{
    for (int i = 1; i < argc; i++)
        if (arg_eq(argv[i], name))
            return true;
    return false;
}

/* Every token after the command must be a known flag, a known option + value,
 * or (when allowed) the single positional argument. */
static bool args_valid(int argc, WCHAR **argv, const WCHAR *const *flags, const WCHAR *const *opts, int positional,
                       Str *out)
{
    int pos = 0;
    for (int i = 1; i < argc; i++) {
        bool known = false;
        for (int k = 0; flags[k] && !known; k++)
            known = arg_eq(argv[i], flags[k]);
        for (int k = 0; opts[k] && !known; k++)
            if (arg_eq(argv[i], opts[k])) {
                if (i + 1 >= argc) {
                    str_addf(out, T(ERR_MISSING_VALUE), argv[i]);
                    return false;
                }
                i++;
                known = true;
            }
        if (!known && argv[i][0] != L'-' && pos < positional) {
            pos++;
            known = true;
        }
        if (!known) {
            str_addf(out, T(ERR_UNKNOWN_ARG), argv[i]);
            return false;
        }
    }
    return true;
}

static bool parse_ints(const WCHAR *s, int *v, int n)
{
    for (int i = 0; i < n; i++) {
        bool neg = *s == L'-';
        if (neg)
            s++;
        if (*s < L'0' || *s > L'9')
            return false;
        long long x = 0;
        while (*s >= L'0' && *s <= L'9') {
            x = x * 10 + (*s++ - L'0');
            if (x > 1000000)
                return false;
        }
        v[i] = (int)(neg ? -x : x);
        if (i + 1 < n && *s++ != L',')
            return false;
    }
    return *s == 0;
}

/* The caller's file as a full path. False when it cannot be told or does not fit: out is then the file as
 * given, for the message. */
static bool resolve_path(const WCHAR *cwd, const WCHAR *file, WCHAR *out, int cap)
{
    WCHAR tmp[1025]; /* the 1024 characters wsprintfW can write, and the 0 */
    const WCHAR *p = file;
    bool drive = cwd[0] && cwd[1] == L':';
    int n;
    if (drive && p[0] && p[1] == L':' && p[2] != L'\\' && p[2] != L'/' && (p[0] | 32) == (cwd[0] | 32))
        p += 2; /* "C:a.png" on the caller's drive: in the caller's folder */
    if ((p[0] && p[1] == L':') || (p[0] == L'\\' && p[1] == L'\\') || !cwd[0])
        n = wsprintfW(tmp, L"%s", p);
    else if (p[0] == L'\\' || p[0] == L'/') /* root of the caller's drive; that of a share is not looked for */
        n = drive ? wsprintfW(tmp, L"%c:%s", cwd[0], p) : 0;
    else
        n = wsprintfW(tmp, L"%s\\%s", cwd, p);
    DWORD m = n > 0 && n < 1024 ? GetFullPathNameW(tmp, (DWORD)cap, out, NULL) : 0; /* 1024: cut */
    if (m && m < (DWORD)cap)
        return true;
    lstrcpynW(out, file, cap);
    return false;
}

/* --out: the caller's file or folder as a full path (resolve_path). A folder is one that is there, or a name that ends
 * with \ or /. */
static bool out_path(const WCHAR *cwd, const WCHAR *file, WCHAR *out, int cap, bool *folder)
{
    int n = lstrlenW(file);
    if (!resolve_path(cwd, file, out, cap))
        return false;
    DWORD a = GetFileAttributesW(out);
    *folder = (n && (file[n - 1] == L'\\' || file[n - 1] == L'/')) || (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY));
    return true;
}

/* the options that set a hotkey, by HK_*, and the NULL that ends a list for args_valid */
static const WCHAR *kHkOpts[HK_COUNT + 1] = {NULL,           L"--hotkey",        L"--copy-hotkey",
                                             L"--quick-hotkey", L"--pin-hotkey",    L"--toggle-hotkey",
                                             L"--pick-hotkey",  L"--record-hotkey", L"--ocr-hotkey",
                                             L"--ocr-copy-hotkey", L"--translate-hotkey", L"--translate-clipboard-hotkey",
                                             L"--translate-capture-hotkey", L"--shelf-toggle-hotkey",
                                             L"--shelf-add-hotkey"};

static bool start_opts_parse(int argc, WCHAR **argv, StartOpts *so, Str *err)
{
    memset(so, 0, sizeof *so);
    for (int id = 1; id < HK_COUNT; id++) {
        const WCHAR *v = opt_val(argc, argv, kHkOpts[id]);
        if (!v)
            continue;
        if (!hotkey_parse(v, &so->mod[id], &so->vk[id])) {
            if (err)
                str_addf(err, T(ERR_BAD_HOTKEY), v);
            return false;
        }
        so->set[id] = true;
    }
    bool gdi = opt_has(argc, argv, L"--gdi"), dxgi = opt_has(argc, argv, L"--dxgi");
    if (gdi && dxgi) {
        if (err)
            str_add(err, T(ERR_GDI_DXGI));
        return false;
    }
    so->backend = dxgi ? 1 : gdi ? 2 : 0;
    return true;
}

/* ---- commands ---------------------------------------------------------------------- */

/* "  label" padded to column 16 (Chinese, Japanese and Korean characters take two
 * columns), with at least one space after a longer one. */
static void add_label(Str *out, const WCHAR *label)
{
    int w = 0;
    for (const WCHAR *p = label; *p; p++)
        w += *p >= 0x1100 ? 2 : 1;
    str_add(out, L"  ");
    str_add(out, label);
    do
        str_add(out, L" ");
    while (++w < 16);
}

static void status_text(Str *out)
{
    static const int labels[HK_COUNT] = {
        [HK_CAPTURE] = S_ST_HK_CAPTURE, [HK_COPY] = S_ST_HK_COPY, [HK_QUICK] = S_ST_HK_QUICK,
        [HK_PIN] = S_ST_HK_PIN, [HK_TOGGLE] = S_ST_HK_TOGGLE, [HK_PICK] = S_ST_HK_PICK,
        [HK_RECORD] = S_ST_HK_RECORD, [HK_OCR] = S_ST_HK_OCR, [HK_OCRCOPY] = S_ST_HK_OCRCOPY,
        [HK_TRANSLATE] = S_TR_TRANSLATE, [HK_TRANSLATE_CLIP] = S_TR_CLIPBOARD,
        [HK_TRANSLATE_CAPTURE] = S_TR_CAPTURE, [HK_SHELF_TOGGLE] = S_ST_HK_SHELF_TOGGLE,
        [HK_SHELF_ADD] = S_ST_HK_SHELF_ADD};
    str_addf(out, T(ST_RUNNING), CAPGO_VERSION, GetCurrentProcessId());
    for (int id = 1; id < HK_COUNT; id++) {
        const Hotkey *k = &D.hk[id];
        add_label(out, g_tr[labels[id]]);
        str_addf(out, L"%s%s\n", k->vk ? k->text : T(UNSET), k->ok ? L"" : T(ST_HK_FAILED));
    }
    const WCHAR *b = shot_backend();
    add_label(out, T(ST_BACKEND));
    str_addf(out, L"%s\n", !lstrcmpW(b, L"dxgi") ? T(ST_DXGI) : !lstrcmpW(b, L"starting") ? T(ST_DXGI_STARTING) : L"GDI");
    add_label(out, T(ST_PINS));
    str_addf(out, L"%d\n", pin_count());
    OvTiming t;
    if (ov_last_timing(&t)) {
        add_label(out, T(ST_LAST));
        str_add(out, T(ST_LAST_1));
        str_add_ms(out, t.total);
        str_add(out, T(ST_LAST_2));
        str_add_ms(out, t.grab);
        str_add(out, T(ST_LAST_3));
        str_add_ms(out, t.paint);
        str_add(out, T(ST_LAST_4));
    }
}

static void json_err(Str *out, int code, const WCHAR *kind, const WCHAR *msg)
{
    Str clean = {0};
    if (msg) {
        int n = lstrlenW(msg);
        while (n > 0 && (msg[n - 1] == L'\n' || msg[n - 1] == L'\r'))
            n--;
        str_addn(&clean, msg, n);
    }
    str_addf(out, L"{\"ok\":false,\"code\":%d,\"error\":", code);
    str_add_json(out, kind ? kind : L"failed");
    str_add(out, L",\"message\":");
    str_add_json(out, clean.p ? clean.p : L"");
    str_add(out, L"}\n");
    str_free(&clean);
}

static void status_json(Str *out)
{
    static const WCHAR *keys[HK_COUNT] = {NULL,      L"capture",     L"copy",   L"quick", L"pin",
                                          L"toggle_pins", L"picker", L"record", L"ocr",   L"ocr_copy",
                                          L"translate", L"translate_clipboard", L"translate_capture",
                                          L"shelf_toggle", L"shelf_add"};
    WCHAR exe[MAX_PATH];
    DWORD exen = GetModuleFileNameW(NULL, exe, COUNTOF(exe));
    str_addf(out,
             L"{\"running\":true,\"version\":\"%s\",\"pid\":%lu,\"backend\":\"%s\",\"capturing\":%s,"
             L"\"pins\":%d,\"ocr_installed\":%s,\"cli_capture\":%s,\"exe\":",
             CAPGO_VERSION, GetCurrentProcessId(), shot_backend(), ov_active() ? L"true" : L"false", pin_count(),
             ocr_there ? L"true" : L"false", D.cfg.cli_capture ? L"true" : L"false");
    str_add_json(out, exen && exen < COUNTOF(exe) ? exe : L"");
    str_add(out, L",\"hotkeys\":{");
    for (int id = 1; id < HK_COUNT; id++)
        str_addf(out, L"%s\"%s\":{\"key\":\"%s\",\"ok\":%s}", id > 1 ? L"," : L"", keys[id], D.hk[id].text,
                 D.hk[id].ok ? L"true" : L"false");
    str_addf(out, L"},\"hotkeys_released\":%s,\"last_capture\":", (D.aside || D.hk_disabled) ? L"true" : L"false");
    OvTiming t;
    if (ov_last_timing(&t)) {
        const double v[] = {t.total, t.grab, t.windows, t.paint, t.focus};
        const WCHAR *k[] = {L"total_ms", L"grab_ms", L"windows_ms", L"paint_ms", L"focus_ms"};
        for (int i = 0; i < COUNTOF(v); i++) {
            str_addf(out, L"%s\"%s\":", i ? L"," : L"{", k[i]);
            str_add_ms(out, v[i]);
        }
        str_add(out, L"}");
    } else {
        str_add(out, L"null");
    }
    str_add(out, L"}\n");
}

/* ---- tray icon --------------------------------------------------------------------- */

/* The two main hotkeys, each with the words of the status when it is not registered */
static void tray_tip(WCHAR *tip, int cap)
{
    WCHAR t[256];
    lstrcpyW(t, L"CapGo");
    if (D.hk_disabled) {
        wsprintfW(t + lstrlenW(t), L"\n%s", T(M_DISABLE_HK));
    } else {
        for (int i = 0; i < 2; i++) {
            const Hotkey *k = &D.hk[i ? HK_PIN : HK_CAPTURE];
            if (k->vk)
                wsprintfW(t + lstrlenW(t), i ? T(TRAY_PIN) : T(TRAY_CAPTURE), k->text);
            if (!k->ok)
                lstrcatW(t, T(ST_HK_FAILED));
        }
    }
    lstrcpynW(tip, t, cap);
}

static void tray_add(void)
{
    if (D.tray_on)
        return;
    if (!D.notify) { /* shell32 only gets loaded when the icon is wanted */
        HMODULE h = LoadLibraryW(L"shell32.dll");
        D.notify = h ? (PFN_ShellNotify)(void *)GetProcAddress(h, "Shell_NotifyIconW") : NULL;
        if (!D.notify)
            return;
    }
    if (!D.icon) {
        int sz = GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForSystem());
        D.icon = LoadImageW(D.inst, MAKEINTRESOURCEW(1), IMAGE_ICON, sz, sz, 0);
    }
    NOTIFYICONDATAW *n = &D.nid;
    memset(n, 0, sizeof *n);
    n->cbSize = sizeof *n;
    n->hWnd = D.hwnd;
    n->uID = 1;
    n->uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    n->uCallbackMessage = WM_APP_TRAY;
    n->hIcon = D.icon;
    tray_tip(n->szTip, COUNTOF(n->szTip));
    if (D.notify(NIM_ADD, n)) {
        n->uVersion = NOTIFYICON_VERSION_4;
        D.notify(NIM_SETVERSION, n);
        D.tray_on = true;
    }
}

static void tray_remove(void)
{
    if (D.tray_on) {
        D.notify(NIM_DELETE, &D.nid);
        D.tray_on = false;
    }
}

static void tray_refresh_tip(void)
{
    if (!D.tray_on)
        return;
    tray_tip(D.nid.szTip, COUNTOF(D.nid.szTip));
    D.nid.uFlags = NIF_TIP | NIF_SHOWTIP;
    D.notify(NIM_MODIFY, &D.nid);
}

/* A hotkey that did not register (another program held it, as Snipaste and PixPin do F1) is tried
 * again at each change of the window in front, a hook watch_apply keeps only while one is missing,
 * and when the mouse comes over the tray icon, before its tooltip shows. Not while the preferences
 * window is open: it lets the keys through while a field records one, and takes them all back as it
 * closes (settings_done). */
static void hotkeys_retry(void)
{
    int got = 0;
    for (int id = 1; id < HK_COUNT && !D.settings; id++)
        if (!D.hk[id].ok) {
            hotkey_apply(id, D.hk[id].mod, D.hk[id].vk);
            got += D.hk[id].ok;
        }
    if (got) {
        tray_refresh_tip();
        watch_apply();
    }
}

/* The capture's bars, light or dark: as the settings say, or as Windows is set for apps
 * (where it keeps that; no other way is documented). Looked up when it can have changed,
 * never on the way to a capture. A capture that is open keeps its look to its end. */
/* A function of kernelbase.dll, which every process has. advapi32.dll, where these are documented, only
 * forwards to it, and would load two more modules. */
static FARPROC kernelbase(const char *name)
{
    HMODULE k = GetModuleHandleW(L"kernelbase.dll");
    return k ? GetProcAddress(k, name) : NULL;
}

static void theme_apply(void)
{
    if (ov_active()) {
        SetTimer(D.hwnd, TIMER_THEME, 500, NULL);
        return;
    }
    KillTimer(D.hwnd, TIMER_THEME);
    ui_pal = theme_is_dark(D.cfg.theme) ? kPalDark : kPalLight;
}

static void update_schedule(const Config *c)
{
    /* the result is shown as a tray balloon: without the icon there is no point checking,
     * nor in a portable copy, which the installer does not update */
    bool check = c->auto_update && c->tray && update_installed_copy();
    if (check && !D.update_timer) {
        D.update_timer = SetTimer(D.hwnd, TIMER_UPDATE, UPDATE_FIRST_MS, NULL) != 0;
    } else if (!check && D.update_timer) {
        KillTimer(D.hwnd, TIMER_UPDATE);
        D.update_timer = false;
    }
}

/* Apply settings. force_keys re-registers every hotkey (after the preferences window). */
static void log_sync(bool on)
{
    WCHAR p[MAX_PATH];
    config_log_path(p, COUNTOF(p));
    log_configure(p, on);
}

static void apply_config(const Config *in, bool force_keys)
{
    log_sync(in->debug_log);
    LOGF("cfg", "apply once=%d gdi=%d open_cap=%d tray=%d fold=%d ocr=%d", D.once, in->gdi, in->open_capture, in->tray,
         in->toolbar.fold, ocr_there);
    Config one;
    const Config *c = in;
    if (D.once) { /* no hotkeys and no tray icon, so nothing to watch for them nor an update check */
        one = *in;
        memset(one.vk, 0, sizeof one.vk);
        one.tray = one.block_fullscreen = false;
        one.block_apps[0] = 0;
        c = &one;
    }
    O[OV_DETECT] = (uint8_t)c->detect;
    O[OV_HEX] = c->color_hex ? 1 : 0;
    edge_ruler_set_color(c->cross_color);
    bool shelf_changed = D.cfg.shelf_enabled != c->shelf_enabled;
    D.cfg.shelf_enabled = c->shelf_enabled;
    for (int id = 1; id < HK_COUNT; id++)
        if (force_keys || c->mod[id] != D.hk[id].mod || c->vk[id] != D.hk[id].vk || !D.hk[id].ok ||
            (shelf_changed && (id == HK_SHELF_TOGGLE || id == HK_SHELF_ADD)))
            hotkey_apply(id, c->mod[id], c->vk[id]);
    pin_top_all(c->pin_top);
    pin_set_frame(c->pin_frame);
    pin_set_shelf(c->shelf_enabled, c->shelf_max_items, c->theme);
    shelf_sync_config(c->shelf_enabled, c->shelf_max_items, c->theme, D.once);
    if (c->gdi && gpu_enabled())
        gpu_stop();
    else if (!c->gdi && !gpu_enabled())
        gpu_start(D.hwnd);
    if (c->tray)
        tray_add();
    else
        tray_remove();
    update_schedule(c);
    D.cfg = *c;
    tray_refresh_tip();
    theme_apply();
    watch_apply();
}

/* The picker toggles HEX / RGB with Shift: the choice goes into the file as the other settings changed
 * outside the preferences do (config_set_*), so nothing newer in the file is written over. */
void color_hex_set(int on)
{
    on = !!on;
    if (D.cfg.color_hex == on)
        return;
    D.cfg.color_hex = on;
    config_set_color_hex(on);
}

/* A newer release was found by `--update-check`: say so once, in a balloon. */
static void update_notify(const WCHAR *tag)
{
    for (const WCHAR *p = tag; *p; p++)
        if (!((*p >= L'0' && *p <= L'9') || (*p >= L'a' && *p <= L'z') || (*p >= L'A' && *p <= L'Z') || *p == L'.' ||
              *p == L'-' || *p == L'_'))
            return;
    if (!*tag || lstrlenW(tag) >= COUNTOF(D.update_tag) || !lstrcmpW(tag, D.update_tag) || !D.tray_on)
        return;
    lstrcpyW(D.update_tag, tag);
    NOTIFYICONDATAW n = D.nid;
    n.uFlags = NIF_INFO | NIF_SHOWTIP; /* without NIF_SHOWTIP the tooltip would go away */
    n.dwInfoFlags = NIIF_INFO;
    lstrcpynW(n.szInfoTitle, T(UPD_BALLOON_TITLE), COUNTOF(n.szInfoTitle));
    wsprintfW(n.szInfo, T(UPD_BALLOON_TEXT), tag);
    D.notify(NIM_MODIFY, &n);
}

static void apply_start(const StartOpts *so)
{
    Config c = D.cfg;
    for (int id = 1; id < HK_COUNT; id++)
        if (so->set[id]) {
            c.mod[id] = so->mod[id];
            c.vk[id] = so->vk[id];
        }
    if (so->backend)
        c.gdi = so->backend == 2;
    apply_config(&c, false);
}

/* ---- preferences window (separate short-lived process) -------------------------------- */

static DWORD WINAPI settings_wait(void *proc)
{
    WaitForSingleObject((HANDLE)proc, INFINITE);
    PostMessageW(D.hwnd, WM_APP_SETTINGS_DONE, 0, 0);
    return 0;
}

/* Start CapGo.exe with a helper switch (its own short-lived process). quiet: a
 * background job, so no busy cursor while it starts. */
static bool run_helper(const WCHAR *args, bool quiet)
{
    WCHAR exe[MAX_PATH];
    if (!GetModuleFileNameW(NULL, exe, MAX_PATH))
        return false;
    Str cmd = {0};
    str_add_quoted(&cmd, exe);
    str_add(&cmd, args);
    STARTUPINFOW si = {sizeof si};
    if (quiet)
        si.dwFlags = STARTF_FORCEOFFFEEDBACK;
    PROCESS_INFORMATION pi;
    AllowSetForegroundWindow(ASFW_ANY);
    bool ok = cmd.p && CreateProcessW(exe, cmd.p, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
    str_free(&cmd);
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    return ok;
}

/* page: NULL, or the tab to open the window on: "update", "ocr" (an open window switches) */
bool settings_open(const WCHAR *page)
{
    WCHAR args[40] = L" --settings ";
    lstrcpynW(args + 12, page ? page : L"", COUNTOF(args) - 12);
    if (D.settings) {
        if (page)
            return run_helper(args, false); /* finds the open window and tells it */
        HWND w = ipc_find_dialog(SETTINGS_MARK);
        if (w) {
            ShowWindow(w, SW_RESTORE);
            SetForegroundWindow(w);
        }
        return true;
    }
    WCHAR exe[MAX_PATH];
    if (!GetModuleFileNameW(NULL, exe, MAX_PATH))
        return false;
    Str cmd = {0};
    str_add_quoted(&cmd, exe);
    str_add(&cmd, args);
    STARTUPINFOW si = {sizeof si};
    PROCESS_INFORMATION pi;
    AllowSetForegroundWindow(ASFW_ANY);
    bool ok = cmd.p && CreateProcessW(exe, cmd.p, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
    str_free(&cmd);
    HANDLE th = NULL;
    if (ok) {
        CloseHandle(pi.hThread);
        D.settings = pi.hProcess;
        th = CreateThread(NULL, 0, settings_wait, pi.hProcess, 0, NULL);
    }
    if (!th) { /* without a watcher a crash mid-recording could leave hotkeys off */
        if (ok) {
            TerminateProcess(pi.hProcess, 1);
            CloseHandle(pi.hProcess);
            D.settings = NULL;
        }
        return false;
    }
    CloseHandle(th);
    return true;
}

/* CapGo.ini again: the preferences window saves every change, the language too. */
static void reload(void)
{
    lang_init(NULL);
    Config c;
    config_load(&c);
    ocr_refresh(D.hwnd); /* the module may have been installed or removed there: its buttons and hotkeys follow */
    apply_config(&c, true);
}

static void release_hotkeys(void)
{
    for (int id = 1; id < HK_COUNT; id++)
        UnregisterHotKey(D.hwnd, id);
}

static int hotkey_state(int id)
{
    if (!D.hk[id].vk || ((id == HK_OCR || id == HK_OCRCOPY || id == HK_TRANSLATE_CAPTURE) && !ocr_there) ||
        ((id == HK_SHELF_TOGGLE || id == HK_SHELF_ADD) && !D.cfg.shelf_enabled))
        return 2;
    return D.hk[id].ok ? 1 : 0;
}

static void settings_done(void)
{
    if (D.settings) {
        CloseHandle(D.settings);
        D.settings = NULL;
    }
    reload(); /* also restores the hotkeys if the window died while recording one */
    once_check();
}

static int cmd_start(int argc, WCHAR **argv, bool json, Str *out)
{
    static const WCHAR *flags[] = {L"--json", L"--gdi", L"--dxgi", NULL};
    StartOpts so;
    if (!args_valid(argc, argv, flags, kHkOpts + 1, 0, out) || !start_opts_parse(argc, argv, &so, out))
        return EXIT_USAGE;
    apply_start(&so);
    if (json)
        status_json(out);
    else
        status_text(out);
    return hotkeys_ok() ? EXIT_OK : EXIT_HOTKEY;
}

/* One capture opened by `capture` without --rect/--full/--window, from then until it and what it began
 * (a save dialog, a long screenshot) are over: phase is CAP_NONE again then. */
enum { CAP_NONE, CAP_OPEN, CAP_CLOSED, CAP_LONG };
static struct {
    int phase;
    int how;                  /* END_*: what came of it so far */
    RECT r;                   /* the selection on the screen; empty when none was made */
    bool clip, pin, folder;   /* the outputs asked for in place of the copy: also out, a file or a folder */
    bool json;
    bool saved, copied, pinned;
    int max_width;
    WCHAR out[MAX_PATH * 2];
    WCHAR file[MAX_PATH * 2]; /* the file written, or that could not be */
    HWND waiter;              /* the reply window of `capture --wait` */
} K;

static struct {
    HWND waiter;
    bool json;
    bool pending;
} PK;

static bool folder_file(WCHAR *path, POINT at);
static void capture_end(int how, const uint32_t *px, int w, int h);

static bool parse_pos_int(const WCHAR *s, int lo, int hi, int *out)
{
    if (!s || !*s)
        return false;
    long long v = 0;
    for (; *s; s++) {
        if (*s < L'0' || *s > L'9' || v > hi)
            return false;
        v = v * 10 + (*s - L'0');
    }
    if (v < lo || v > hi)
        return false;
    *out = (int)v;
    return true;
}

static bool make_temp_png(WCHAR *out, int cap)
{
    WCHAR tmp[MAX_PATH];
    DWORD n = GetTempPathW(COUNTOF(tmp), tmp);
    if (!n || n + 48 >= (DWORD)cap)
        return false;
    WCHAR dir[MAX_PATH + 16];
    wsprintfW(dir, L"%sCapGo", tmp);
    CreateDirectoryW(dir, NULL);
    SYSTEMTIME st;
    GetLocalTime(&st);
    static LONG seq;
    LONG id = InterlockedIncrement(&seq);
    for (int tries = 0; tries < 100; tries++) {
        wsprintfW(out, L"%s\\cap_%04u%02u%02u_%02u%02u%02u_%03u_%lu.png", dir, st.wYear, st.wMonth, st.wDay, st.wHour,
                  st.wMinute, st.wSecond, st.wMilliseconds,
                  (unsigned long)((GetCurrentProcessId() ^ (DWORD)(id + tries)) & 0xFFFFu));
        if (GetFileAttributesW(out) == INVALID_FILE_ATTRIBUTES)
            return true;
    }
    return false;
}

static bool img_scale_max_width(Img *im, int max_w)
{
    if (max_w <= 0 || im->w <= max_w)
        return true;
    int nw = max_w;
    int nh = MAXI(1, (int)(((long long)im->h * nw + im->w / 2) / im->w));
    Img dst;
    if (!img_create(&dst, nw, nh))
        return false;
    SetStretchBltMode(dst.dc, HALFTONE);
    SetBrushOrgEx(dst.dc, 0, 0, NULL);
    BOOL ok = StretchBlt(dst.dc, 0, 0, nw, nh, im->dc, 0, 0, im->w, im->h, SRCCOPY);
    GdiFlush();
    if (!ok) {
        img_destroy(&dst);
        return false;
    }
    size_t total = (size_t)nw * (size_t)nh;
    for (size_t i = 0; i < total; i++)
        dst.px[i] |= 0xFF000000u;
    img_destroy(im);
    *im = dst;
    return true;
}

typedef struct {
    int want, cur;
    bool found;
    RECT rc;
} MonFind;

static BOOL CALLBACK find_mon_cb(HMONITOR hm, HDC hdc, LPRECT lprc, LPARAM data)
{
    (void)hdc;
    (void)lprc;
    MonFind *f = (MonFind *)data;
    MONITORINFO mi = {sizeof mi};
    if (!GetMonitorInfoW(hm, &mi))
        return TRUE;
    f->cur++;
    if (f->cur == f->want) {
        f->found = true;
        f->rc = mi.rcMonitor;
        return FALSE;
    }
    return TRUE;
}

static bool monitor_rect(int idx, RECT *rc)
{
    MonFind f = {idx, 0, false, {0}};
    EnumDisplayMonitors(NULL, NULL, find_mon_cb, (LPARAM)&f);
    if (f.found)
        *rc = f.rc;
    return f.found;
}

static bool parse_hwnd_spec(const WCHAR *s, HWND *out, bool *explicit_hex)
{
    *explicit_hex = false;
    if (!s || !*s)
        return false;
    uintptr_t v = 0;
    if (s[0] == L'0' && (s[1] == L'x' || s[1] == L'X')) {
        *explicit_hex = true;
        s += 2;
        if (!*s)
            return false;
        for (; *s; s++) {
            int d = (*s >= L'0' && *s <= L'9')   ? *s - L'0'
                    : (*s >= L'a' && *s <= L'f') ? *s - L'a' + 10
                    : (*s >= L'A' && *s <= L'F') ? *s - L'A' + 10
                                                 : -1;
            if (d < 0 || v > (UINTPTR_MAX >> 4))
                return false;
            v = (v << 4) | (uintptr_t)d;
        }
        *out = (HWND)v;
        return true;
    }
    for (; *s; s++) {
        if (*s < L'0' || *s > L'9' || v > (UINTPTR_MAX - 9) / 10)
            return false;
        v = v * 10 + (uintptr_t)(*s - L'0');
    }
    *out = (HWND)v;
    return true;
}

static bool proc_stem_eq(const WCHAR *proc, const WCHAR *spec)
{
    if (!proc || !proc[0])
        return false;
    if (arg_eq(proc, spec))
        return true;
    int pn = lstrlenW(proc);
    if (pn > 4 && arg_eq(proc + pn - 4, L".exe")) {
        WCHAR stem[MAX_PATH];
        lstrcpynW(stem, proc, MINI(COUNTOF(stem), pn - 3));
        return arg_eq(stem, spec);
    }
    return false;
}

static int resolve_window(const WCHAR *spec, bool json, Str *out, RECT *rc)
{
    if (arg_eq(spec, L"active")) {
        HWND fg = GetForegroundWindow();
        if (!fg || fg == D.hwnd || !IsWindowVisible(fg)) {
            if (json)
                json_err(out, EXIT_FAIL, L"window_not_found", T(ERR_WINDOW_NOT_FOUND));
            else
                str_addf(out, T(ERR_WINDOW_NOT_FOUND), spec);
            return EXIT_FAIL;
        }
        if (IsIconic(fg)) {
            if (json)
                json_err(out, EXIT_FAIL, L"window_minimized", T(ERR_WINDOW_MINIMIZED));
            else
                str_add(out, T(ERR_WINDOW_MINIMIZED));
            return EXIT_FAIL;
        }
        if (!win_rect(fg, rc) || rect_empty(rc)) {
            if (json)
                json_err(out, EXIT_FAIL, L"window_not_found", T(ERR_WINDOW_NOT_FOUND));
            else
                str_addf(out, T(ERR_WINDOW_NOT_FOUND), spec);
            return EXIT_FAIL;
        }
        return EXIT_OK;
    }
    HWND hw = NULL;
    bool hex = false;
    if (parse_hwnd_spec(spec, &hw, &hex)) {
        if (hw && IsWindow(hw) && IsWindowVisible(hw)) {
            if (IsIconic(hw)) {
                if (json)
                    json_err(out, EXIT_FAIL, L"window_minimized", T(ERR_WINDOW_MINIMIZED));
                else
                    str_add(out, T(ERR_WINDOW_MINIMIZED));
                return EXIT_FAIL;
            }
            if (win_rect(hw, rc) && !rect_empty(rc))
                return EXIT_OK;
        }
        if (hex) {
            Str msg = {0};
            str_addf(&msg, T(ERR_WINDOW_NOT_FOUND), spec);
            if (json)
                json_err(out, EXIT_FAIL, L"window_not_found", msg.p ? msg.p : L"");
            else if (msg.p)
                str_add(out, msg.p);
            str_free(&msg);
            return EXIT_FAIL;
        }
    }
    WinInfo *list = NULL;
    int n = win_enum(&list);
    int match = -1;
    for (int i = 0; i < n && match < 0; i++)
        if (arg_eq(list[i].title, spec) || proc_stem_eq(list[i].process, spec))
            match = i;
    for (int i = 0; i < n && match < 0; i++)
        if (wcs_icontains(list[i].title, spec) || wcs_icontains(list[i].process, spec))
            match = i;
    int code = EXIT_OK;
    if (match < 0) {
        Str msg = {0};
        str_addf(&msg, T(ERR_WINDOW_NOT_FOUND), spec);
        if (json)
            json_err(out, EXIT_FAIL, L"window_not_found", msg.p ? msg.p : L"");
        else if (msg.p)
            str_add(out, msg.p);
        str_free(&msg);
        code = EXIT_FAIL;
    } else if (list[match].minimized) {
        if (json)
            json_err(out, EXIT_FAIL, L"window_minimized", T(ERR_WINDOW_MINIMIZED));
        else
            str_add(out, T(ERR_WINDOW_MINIMIZED));
        code = EXIT_FAIL;
    } else {
        *rc = list[match].rc;
    }
    mem_free(list);
    return code;
}

static int capture_now(RECT sr, WCHAR *path, bool folder, bool clip, bool pin, int max_width, bool json, Str *out)
{
    Shot sh;
    if (!shot_take_in(&sh, &sr)) { /* only the monitors that meet sr */
        str_add(out, T(CAP_FAILED));
        return EXIT_FAIL;
    }
    RECT vs = {sh.vx, sh.vy, sh.vx + sh.vw, sh.vy + sh.vh};
    RECT r = rect_isect(sr, vs);
    if (rect_empty(&r)) {
        shot_free(&sh);
        str_add(out, T(CAP_OUTSIDE));
        return EXIT_USAGE;
    }
    RECT cr = {r.left - sh.vx, r.top - sh.vy, r.right - sh.vx, r.bottom - sh.vy};
    int w = r.right - r.left, h = r.bottom - r.top;
    double grab = sh.grab_ms;
    Img im;
    if (!img_create(&im, w, h)) {
        shot_free(&sh);
        str_add(out, T(NO_MEMORY));
        return EXIT_FAIL;
    }
    shot_copy(&sh, cr, im.px, w);
    shot_free(&sh);
    if (!img_scale_max_width(&im, max_width)) {
        img_destroy(&im);
        str_add(out, T(NO_MEMORY));
        return EXIT_FAIL;
    }
    w = im.w;
    h = im.h;
    bool saved = false, copied = false, pinned = false;
    if (path) /* a folder: the file's name is made for the middle of what was taken */
        saved = (!folder || folder_file(path, (POINT){(r.left + r.right) / 2, (r.top + r.bottom) / 2})) &&
                image_save(path, im.px, w, w, h);
    if (clip)
        copied = clip_put_image(D.hwnd, im.px, w, w, h);
    if (pin)
        pinned = pin_add(&im, r.left, r.top, false);
    else
        img_destroy(&im);
    bool ok = (!path || saved) && (!clip || copied) && (!pin || pinned);
    if (json) {
        str_addf(out, L"{\"ok\":%s,\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d,\"grab_ms\":", ok ? L"true" : L"false",
                 (int)r.left, (int)r.top, w, h);
        str_add_ms(out, grab);
        str_add(out, L",\"file\":");
        if (path)
            str_add_json(out, path);
        else
            str_add(out, L"null");
        str_addf(out, L",\"saved\":%s,\"clipboard\":%s,\"pinned\":%s}\n", saved ? L"true" : L"false",
                 copied ? L"true" : L"false", pinned ? L"true" : L"false");
    } else {
        str_addf(out, T(CAP_DONE_1), w, h);
        str_add_ms(out, grab);
        str_add(out, T(CAP_DONE_2));
        if (path)
            str_addf(out, saved ? T(SAVED) : T(SAVE_FAILED), path);
        if (clip)
            str_add(out, copied ? T(COPIED) : T(COPY_FAILED));
        if (pin)
            str_add(out, pinned ? T(PINNED) : T(PIN_FAILED));
    }
    return ok ? EXIT_OK : EXIT_FAIL;
}

static int cmd_capture(int argc, WCHAR **argv, const WCHAR *cwd, bool json, Str *out)
{
    static const WCHAR *flags[] = {L"--json", L"--full", L"--clip", L"--pin", L"--wait", L"--once", L"--temp", NULL};
    static const WCHAR *opts[] = {L"--rect", L"--out", L"--window", L"--monitor", L"--max-width", L"--timeout", NULL};
    if (!args_valid(argc, argv, flags, opts, 0, out))
        return EXIT_USAGE;
    const WCHAR *rect = opt_val(argc, argv, L"--rect"), *file = opt_val(argc, argv, L"--out");
    const WCHAR *win_spec = opt_val(argc, argv, L"--window"), *mon_spec = opt_val(argc, argv, L"--monitor");
    const WCHAR *maxw_spec = opt_val(argc, argv, L"--max-width"), *to_spec = opt_val(argc, argv, L"--timeout");
    bool full = opt_has(argc, argv, L"--full"), clip = opt_has(argc, argv, L"--clip"),
         pin = opt_has(argc, argv, L"--pin"), temp = opt_has(argc, argv, L"--temp"),
         wait = opt_has(argc, argv, L"--wait");

    if ((full ? 1 : 0) + (rect != NULL) + (win_spec != NULL) > 1 || (mon_spec && !full) || (temp && file) ||
        (to_spec && !wait)) {
        str_add(out, T(ERR_OPT_CONFLICT));
        return EXIT_USAGE;
    }
    int tv = 0, max_w = 0;
    if (to_spec && !parse_pos_int(to_spec, 1, 3600, &tv)) {
        str_add(out, T(ERR_TIMEOUT_VAL));
        return EXIT_USAGE;
    }
    if (maxw_spec && !parse_pos_int(maxw_spec, 16, 16384, &max_w)) {
        str_add(out, T(ERR_MAX_WIDTH));
        return EXIT_USAGE;
    }
    if ((full || rect || win_spec) && !D.cfg.cli_capture) {
        str_add(out, T(ERR_CLI_CAPTURE_OFF));
        return EXIT_FORBIDDEN;
    }

    WCHAR path[MAX_PATH * 2];
    bool folder = false;
    bool has_out = temp || file != NULL;
    if (ov_active()) {
        str_add(out, T(CAPTURING));
        return EXIT_FAIL;
    }
    if (!rect && !full && !win_spec) { /* the capture F1 opens */
        if (temp && !make_temp_png(path, COUNTOF(path))) {
            str_add(out, T(CAP_FAILED));
            return EXIT_FAIL;
        }
        if (file && !out_path(cwd, file, path, COUNTOF(path), &folder)) {
            str_addf(out, T(SAVE_FAILED), path);
            return EXIT_FAIL;
        }
        if (K.phase == CAP_CLOSED || K.phase == CAP_LONG) /* the one before is told first */
            capture_end(K.how, NULL, 0, 0);
        memset(&K, 0, sizeof K);
        K.phase = CAP_OPEN;
        K.clip = clip, K.pin = pin, K.folder = folder, K.json = json, K.max_width = max_w;
        if (has_out)
            lstrcpyW(K.out, path);
        if (!ov_begin()) {
            K.phase = CAP_NONE;
            str_add(out, T(CAP_CANNOT));
            return EXIT_FAIL;
        }
        return wait ? EXIT_PENDING : EXIT_OK;
    }
    RECT sr;
    if (rect) {
        int v[4];
        if (!parse_ints(rect, v, 4) || v[2] <= 0 || v[3] <= 0) {
            str_add(out, T(ERR_RECT));
            return EXIT_USAGE;
        }
        SetRect(&sr, v[0], v[1], v[0] + v[2], v[1] + v[3]);
    } else if (win_spec) {
        int rc = resolve_window(win_spec, json, out, &sr);
        if (rc != EXIT_OK)
            return rc;
    } else if (mon_spec) {
        int mon_idx = 0;
        if (!parse_pos_int(mon_spec, 1, 64, &mon_idx) || !monitor_rect(mon_idx, &sr)) {
            str_addf(out, T(ERR_MONITOR_RANGE), mon_spec);
            return EXIT_USAGE;
        }
    } else {
        int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
        SetRect(&sr, x, y, x + GetSystemMetrics(SM_CXVIRTUALSCREEN), y + GetSystemMetrics(SM_CYVIRTUALSCREEN));
    }
    if (temp && !make_temp_png(path, COUNTOF(path))) {
        str_add(out, T(CAP_FAILED));
        return EXIT_FAIL;
    }
    if (file && !out_path(cwd, file, path, COUNTOF(path), &folder)) {
        str_addf(out, T(SAVE_FAILED), path);
        return EXIT_FAIL;
    }
    if (!has_out && !pin)
        clip = true; /* the useful default */
    return capture_now(sr, has_out ? path : NULL, folder, clip, pin, max_w, json, out);
}

/* CapGo opened by hand with the setting on: the capture of `capture`, unless one is on the screen */
static void open_capture(void)
{
    WCHAR *argv[1] = {L"capture"};
    Str out = {0};
    if (!ov_active())
        cmd_capture(1, argv, L"", false, &out);
    str_free(&out);
}

static int cmd_clipboard(int argc, WCHAR **argv, const WCHAR *cwd, bool json, Str *out)
{
    static const WCHAR *flags[] = {L"--json", L"--temp", L"--text", L"--once", NULL};
    static const WCHAR *opts[] = {L"--save", NULL};
    if (!args_valid(argc, argv, flags, opts, 0, out))
        return EXIT_USAGE;
    const WCHAR *save = opt_val(argc, argv, L"--save");
    bool temp = opt_has(argc, argv, L"--temp"), text_mode = opt_has(argc, argv, L"--text");
    if ((save && temp) || (text_mode && (save || temp))) {
        str_add(out, T(ERR_OPT_CONFLICT));
        return EXIT_USAGE;
    }
    if (save || temp) {
        WCHAR path[MAX_PATH * 2];
        bool folder = false;
        if (temp && !make_temp_png(path, COUNTOF(path))) {
            str_add(out, T(CAP_FAILED));
            return EXIT_FAIL;
        }
        if (save && !out_path(cwd, save, path, COUNTOF(path), &folder)) {
            str_addf(out, T(SAVE_FAILED), path);
            return EXIT_FAIL;
        }
        Img im;
        int rc = clip_get_image(D.hwnd, &im, false);
        if (rc == EXIT_NOTHING) {
            if (json)
                json_err(out, EXIT_NOTHING, L"no_image", T(CLIP_NO_IMAGE));
            else
                str_add(out, T(CLIP_NO_IMAGE));
            return EXIT_NOTHING;
        }
        if (rc != EXIT_OK) {
            str_add(out, T(CLIP_FAILED));
            return EXIT_FAIL;
        }
        POINT mid = {0, 0};
        GetCursorPos(&mid);
        bool ok = (!folder || folder_file(path, mid)) && image_save(path, im.px, im.w, im.w, im.h);
        int w = im.w, h = im.h;
        img_destroy(&im);
        if (!ok) {
            str_addf(out, T(SAVE_FAILED), path);
            return EXIT_FAIL;
        }
        if (json) {
            str_add(out, L"{\"ok\":true,\"type\":\"image\",\"file\":");
            str_add_json(out, path);
            str_addf(out, L",\"width\":%d,\"height\":%d}\n", w, h);
        } else {
            str_addf(out, T(SAVED), path);
        }
        return EXIT_OK;
    }
    if (text_mode) {
        if (!OpenClipboard(D.hwnd)) {
            str_add(out, T(CLIP_FAILED));
            return EXIT_FAIL;
        }
        HANDLE h = GetClipboardData(CF_UNICODETEXT);
        const WCHAR *s = h ? GlobalLock(h) : NULL;
        Str txt = {0};
        if (s && *s)
            str_add(&txt, s);
        if (h && s)
            GlobalUnlock(h);
        CloseClipboard();
        if (!txt.n) {
            str_free(&txt);
            if (json)
                json_err(out, EXIT_NOTHING, L"no_text", T(CLIP_EMPTY_TEXT));
            else
                str_add(out, T(CLIP_EMPTY_TEXT));
            return EXIT_NOTHING;
        }
        if (json) {
            str_add(out, L"{\"ok\":true,\"type\":\"text\",\"text\":");
            str_add_json(out, txt.p);
            str_add(out, L"}\n");
        } else {
            str_add(out, txt.p);
            str_add(out, L"\n");
        }
        str_free(&txt);
        return EXIT_OK;
    }
    Img im;
    int rc = clip_get_image(D.hwnd, &im, false);
    if (rc == EXIT_OK) {
        int w = im.w, h = im.h;
        img_destroy(&im);
        if (json)
            str_addf(out, L"{\"ok\":true,\"type\":\"image\",\"width\":%d,\"height\":%d}\n", w, h);
        else
            str_addf(out, T(CLIP_TYPE_FMT), L"image");
        return EXIT_OK;
    }
    bool has_text = false;
    if (OpenClipboard(D.hwnd)) {
        HANDLE h = GetClipboardData(CF_UNICODETEXT);
        const WCHAR *s = h ? GlobalLock(h) : NULL;
        has_text = s && *s;
        if (h && s)
            GlobalUnlock(h);
        CloseClipboard();
    }
    const WCHAR *kind = has_text ? L"text" : L"empty";
    if (json)
        str_addf(out, L"{\"ok\":true,\"type\":\"%s\"}\n", kind);
    else
        str_addf(out, T(CLIP_TYPE_FMT), kind);
    return EXIT_OK;
}

static int cmd_pin(int argc, WCHAR **argv, const WCHAR *cwd, bool json, Str *out)
{
    static const WCHAR *flags[] = {L"--json", L"--list", L"--once", NULL};
    static const WCHAR *opts[] = {L"--pos", L"--close", NULL};
    if (!args_valid(argc, argv, flags, opts, 1, out))
        return EXIT_USAGE;
    bool list = opt_has(argc, argv, L"--list");
    const WCHAR *close_arg = opt_val(argc, argv, L"--close");
    const WCHAR *pos_arg = opt_val(argc, argv, L"--pos");
    const WCHAR *file = NULL;
    for (int i = 1; i < argc; i++) {
        if (arg_eq(argv[i], L"--pos") || arg_eq(argv[i], L"--close")) {
            i++;
            continue;
        }
        if (argv[i][0] != L'-')
            file = argv[i];
    }
    if ((list && close_arg) || ((list || close_arg) && (pos_arg || file))) {
        str_add(out, T(ERR_OPT_CONFLICT));
        return EXIT_USAGE;
    }
    if (list) {
        pin_list(json, out);
        return EXIT_OK;
    }
    if (close_arg) {
        if (arg_eq(close_arg, L"all")) {
            int n = pin_count();
            pin_close_all();
            if (json)
                str_addf(out, L"{\"ok\":true,\"closed\":%d}\n", n);
            else
                str_addf(out, T(PIN_CLOSED_ALL), n);
            return EXIT_OK;
        }
        int id = 0;
        if (!parse_pos_int(close_arg, 1, 1000000, &id)) {
            str_addf(out, T(ERR_PIN_NOT_FOUND), close_arg);
            return EXIT_USAGE;
        }
        if (!pin_close_id(id)) {
            Str msg = {0};
            str_addf(&msg, T(ERR_PIN_NOT_FOUND), close_arg);
            if (json)
                json_err(out, EXIT_NOTHING, L"pin_not_found", msg.p ? msg.p : L"");
            else if (msg.p)
                str_add(out, msg.p);
            str_free(&msg);
            return EXIT_NOTHING;
        }
        if (json)
            str_addf(out, L"{\"ok\":true,\"id\":%d,\"closed\":1}\n", id);
        else
            str_addf(out, T(PIN_CLOSED_ONE), id);
        return EXIT_OK;
    }
    int pos[2] = {0, 0};
    if (pos_arg && !parse_ints(pos_arg, pos, 2)) {
        str_add(out, T(ERR_PIN_POS));
        return EXIT_USAGE;
    }
    Img im;
    int rc;
    WCHAR path[MAX_PATH * 2];
    if (file) {
        rc = resolve_path(cwd, file, path, COUNTOF(path)) && image_load(path, &im) ? EXIT_OK : EXIT_FAIL;
        if (rc)
            str_addf(out, T(ERR_READ_IMAGE), path);
    } else {
        rc = clip_get_image(D.hwnd, &im, D.cfg.pin_text);
        if (rc == EXIT_NOTHING)
            str_add(out, D.cfg.pin_text ? T(CLIP_EMPTY) : T(CLIP_NO_IMAGE));
        else if (rc)
            str_add(out, T(CLIP_FAILED));
    }
    if (rc)
        return rc;
    int w = im.w, h = im.h;
    RECT prc = {0};
    int id = pin_add_id(&im, pos[0], pos[1], !pos_arg, &prc);
    if (!id) {
        str_add(out, T(PIN_FAILED));
        return EXIT_FAIL;
    }
    if (json)
        str_addf(out, L"{\"ok\":true,\"id\":%d,\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d}\n", id, (int)prc.left,
                 (int)prc.top, w, h);
    else
        str_addf(out, T(PIN_DONE), w, h);
    return EXIT_OK;
}

static int cmd_run_body(int argc, WCHAR **argv, const WCHAR *cwd, bool json, Str *out)
{
    const WCHAR *c = argv[0];
    if (arg_eq(c, L"start"))
        return cmd_start(argc, argv, json, out);
    if (arg_eq(c, L"capture"))
        return cmd_capture(argc, argv, cwd, json, out);
    if (arg_eq(c, L"clipboard"))
        return cmd_clipboard(argc, argv, cwd, json, out);
    if (arg_eq(c, L"pin"))
        return cmd_pin(argc, argv, cwd, json, out);
    if (arg_eq(c, L"pick")) { /* the color picker: the capture overlay without a selection */
        static const WCHAR *flags[] = {L"--json", L"--wait", L"--once", NULL};
        static const WCHAR *opts[] = {L"--timeout", NULL};
        if (!args_valid(argc, argv, flags, opts, 0, out))
            return EXIT_USAGE;
        bool wait = opt_has(argc, argv, L"--wait");
        const WCHAR *to_spec = opt_val(argc, argv, L"--timeout");
        int tv = 0;
        if (to_spec && !wait) {
            str_add(out, T(ERR_OPT_CONFLICT));
            return EXIT_USAGE;
        }
        if (to_spec && !parse_pos_int(to_spec, 1, 3600, &tv)) {
            str_add(out, T(ERR_TIMEOUT_VAL));
            return EXIT_USAGE;
        }
        if (ov_active()) {
            str_add(out, T(CAPTURING));
            return EXIT_FAIL;
        }
        if (wait) {
            PK.json = json;
            PK.pending = true;
            PK.waiter = NULL;
        }
        if (!ov_begin_pick()) {
            PK.pending = false;
            str_add(out, T(CAP_CANNOT));
            return EXIT_FAIL;
        }
        if (!wait && json)
            str_add(out, L"{\"ok\":true}\n");
        return wait ? EXIT_PENDING : EXIT_OK;
    }
    if (arg_eq(c, L"ruler")) { /* the screen ruler: the capture overlay without a selection */
        static const WCHAR *flags[] = {L"--json", L"--edge", L"--hide", L"--cross", L"--cross-hide", NULL};
        static const WCHAR *opts[] = {NULL};
        if (!args_valid(argc, argv, flags, opts, 0, out))
            return EXIT_USAGE;
        if (opt_has(argc, argv, L"--cross") || opt_has(argc, argv, L"--cross-hide")) {
            edge_ruler_cross_set(!opt_has(argc, argv, L"--cross-hide"));
            return EXIT_OK;
        }
        if (opt_has(argc, argv, L"--edge") || opt_has(argc, argv, L"--hide")) {
            if (opt_has(argc, argv, L"--hide"))
                edge_ruler_hide();
            else if (!edge_ruler_show()) {
                str_add(out, T(CAP_CANNOT));
                return EXIT_FAIL;
            }
            return EXIT_OK;
        }
        if (ov_active()) {
            str_add(out, T(CAPTURING));
            return EXIT_FAIL;
        }
        if (!ov_begin_ruler()) {
            str_add(out, T(CAP_CANNOT));
            return EXIT_FAIL;
        }
        return EXIT_OK;
    }
    if (arg_eq(c, L"translate")) {
        static const WCHAR *flags[] = {L"--json", L"--capture", L"--window", NULL};
        static const WCHAR *opts[] = {NULL};
        if (!args_valid(argc, argv, flags, opts, 0, out) ||
            (opt_has(argc, argv, L"--capture") && opt_has(argc, argv, L"--window")))
            return EXIT_USAGE;
        bool capture = opt_has(argc, argv, L"--capture");
        bool ok = capture ? ocr_capture_mode(3) : translate_launch(false);
        if (json) str_addf(out, L"{\"ok\":%s,\"mode\":\"%s\"}\n", ok ? L"true" : L"false", capture ? L"capture" : L"window");
        return ok ? EXIT_OK : EXIT_FAIL;
    }
    if (arg_eq(c, L"ocr")) { /* a capture for its text: shown beside the selection, or with --copy copied at once */
        ocr_capture(opt_has(argc, argv, L"--copy"));
        return EXIT_OK;
    }
    if (arg_eq(c, L"status")) {
        json ? status_json(out) : status_text(out);
        return EXIT_OK;
    }
    if (arg_eq(c, L"quit") || arg_eq(c, L"exit")) {
        PostMessageW(D.hwnd, WM_CLOSE, 0, 0);
        str_add(out, json ? L"{\"ok\":true}\n" : T(QUIT_DONE));
        return EXIT_OK;
    }
    if (arg_eq(c, L"_hotkeys")) { /* a hotkey field is recording: let the keys through */
        release_hotkeys();
        return EXIT_OK;
    }
    if (arg_eq(c, L"_reload") || arg_eq(c, L"_hkstate")) {
        if (arg_eq(c, L"_reload"))
            reload();
        for (int id = 1; id < HK_COUNT; id++) /* 1 registered or stepping aside, 0 failed, 2 none */
            str_addf(out, L"%d ", hotkey_state(id));
        return EXIT_OK;
    }
    if (arg_eq(c, L"_update")) { /* from `--update-check` */
        if (argc > 1)
            update_notify(argv[1]);
        return EXIT_OK;
    }
    if (arg_eq(c, L"_open")) { /* CapGo was opened by hand while it runs, with the setting on */
        open_capture();
        return EXIT_OK;
    }
    if (arg_eq(c, L"_cancel")) { /* from the text panel, or CLI wait timeout */
        ov_cancel();
        long_cancel();
        once_check();
        return EXIT_OK;
    }
    /* CapGo was started while it runs (_again), or `settings`; `settings update`, `settings ocr`,
     * `settings about`: on that tab */
    if (arg_eq(c, L"_again") || arg_eq(c, L"settings")) {
        static const WCHAR *pages[] = {L"update", L"ocr", L"about", L"hotkeys", L"capture", L"toolbar", L"pin", L"record", L"picker", L"translate", L"agent"};
        const WCHAR *page = NULL;
        for (int i = 0; argc > 1 && i < COUNTOF(pages); i++)
            if (arg_eq(argv[1], pages[i]))
                page = pages[i];
        if (!settings_open(page)) {
            str_add(out, T(ERR_SETTINGS));
            return EXIT_FAIL;
        }
        return EXIT_OK;
    }
    if (arg_eq(c, L"version") || arg_eq(c, L"--version")) {
        str_addf(out, L"CapGo %s\n", CAPGO_VERSION);
        return EXIT_OK;
    }
    str_addf(out, T(ERR_UNKNOWN_CMD), c);
    return EXIT_USAGE;
}

static int cmd_run(int argc, WCHAR **argv, const WCHAR *cwd, Str *out)
{
    WCHAR *tmp[66];
    if (argc == 0 || argv[0][0] == L'-') { /* no command or bare options mean "start" */
        int tc = 0;
        tmp[tc++] = L"start";
        for (int i = 0; i < argc && tc < COUNTOF(tmp); i++)
            tmp[tc++] = argv[i];
        argv = tmp;
        argc = tc;
    }
    bool json = opt_has(argc, argv, L"--json");
    int code = cmd_run_body(argc, argv, cwd, json, out);
    if (json && code != EXIT_OK && code != EXIT_PENDING && (!out->n || out->p[0] != L'{')) {
        const WCHAR *kind = code == EXIT_USAGE       ? L"usage"
                            : code == EXIT_NOT_RUNNING ? L"not_running"
                            : code == EXIT_NOTHING     ? L"nothing"
                            : code == EXIT_HOTKEY      ? L"hotkey"
                            : code == EXIT_CANCELLED   ? L"cancelled"
                            : code == EXIT_TIMEOUT     ? L"timeout"
                            : code == EXIT_FORBIDDEN   ? L"forbidden"
                                                       : L"failed";
        Str msg = {0};
        if (out->p && out->n)
            str_addn(&msg, out->p, out->n);
        out->n = 0;
        if (out->p)
            out->p[0] = 0;
        json_err(out, code, kind, msg.p ? msg.p : L"");
        str_free(&msg);
    }
    return code;
}

/* ---- daemon window ------------------------------------------------------------------- */

static LRESULT ipc_handle(HWND h, HWND reply, const COPYDATASTRUCT *cd)
{
    if (cd && cd->dwData == IPC_PRIVACY) return IPC_BASE + privacy_receive(reply, cd);
    if (cd && cd->dwData == IPC_PIN) return IPC_BASE + (pin_receive(cd) ? EXIT_OK : EXIT_FAIL);
    if (!cd || cd->dwData != IPC_REQ || cd->cbData < sizeof(WCHAR) || cd->cbData > 256 * 1024)
        return 0;
    int n = (int)(cd->cbData / sizeof(WCHAR));
    WCHAR *buf = mem_alloc(((size_t)n + 1) * sizeof(WCHAR));
    if (!buf)
        return 0;
    memcpy(buf, cd->lpData, (size_t)n * sizeof(WCHAR));
    buf[n] = 0;
    WCHAR *parts[64];
    int np = 0;
    parts[np++] = buf;
    for (WCHAR *p = buf; *p; p++)
        if (*p == IPC_SEP) {
            *p = 0;
            if (np < COUNTOF(parts))
                parts[np++] = p + 1;
        }
    Str out = {0};
    int code = cmd_run(np - 1, parts + 1, parts[0], &out);
    if (code == EXIT_PENDING) { /* `capture --wait` or `pick --wait` */
        if (PK.pending) {
            PK.pending = false;
            PK.waiter = reply;
        } else {
            K.waiter = reply;
        }
    } else if (reply && IsWindow(reply)) {
        COPYDATASTRUCT rc = {IPC_REPLY, (DWORD)((out.n + 1) * sizeof(WCHAR)), out.p ? out.p : (WCHAR *)L""};
        SendMessageTimeoutW(reply, WM_COPYDATA, (WPARAM)h, (LPARAM)&rc, SMTO_ABORTIFHUNG, 5000, NULL);
    }
    str_free(&out);
    mem_free(buf);
    once_check(); /* e.g. `capture --rect` done, or a command that failed */
    return IPC_BASE + code;
}

static void pin_clipboard(void)
{
    Img im;
    if (clip_get_image(D.hwnd, &im, D.cfg.pin_text) == EXIT_OK)
        pin_add(&im, 0, 0, true);
    else
        MessageBeep(MB_ICONWARNING);
}

/* The file name of the program whose window the user saw at that point of the screen (path: MAX_PATH characters);
 * NULL for the desktop, the taskbar, or none. With title (MAX_PATH characters), that window's title instead, unless
 * nothing of it would be left in a file's name. What cannot be seen there (hidden, cloaked, click-through or wholly
 * transparent windows) is looked through, and so is CapGo's own: a pin lies where its selection was, a capture
 * that has just ended may still be there. A Store app is a window of ApplicationFrameHost.exe with the app's own
 * window inside; its title is the frame's. Asked only when a file is named, so a capture never waits for it. */
static const WCHAR *app_at(POINT at, WCHAR *path, WCHAR *title)
{
    static const WCHAR *const shell[] = {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"};
    DWORD me = GetCurrentProcessId(), pid = 0;
    WCHAR cls[32] = L"";
    HWND w = GetTopWindow(NULL);
    for (; w; w = GetWindow(w, GW_HWNDNEXT)) {
        RECT r;
        BYTE alpha = 255;
        DWORD how = 0, cloaked = 0;
        LONG ex = GetWindowLongW(w, GWL_EXSTYLE);
        if (!IsWindowVisible(w) || (ex & WS_EX_TRANSPARENT) ||
            (FAILED(DwmGetWindowAttribute(w, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r)) && !GetWindowRect(w, &r)) ||
            !PtInRect(&r, at) || (SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked))
            continue;
        if ((ex & WS_EX_LAYERED) && GetLayeredWindowAttributes(w, NULL, &alpha, &how) && (how & LWA_ALPHA) && !alpha)
            continue;
        if (GetWindowThreadProcessId(w, &pid) && pid != me) {
            GetClassNameW(w, cls, COUNTOF(cls));
            if (!wcsncmp(cls, L"CapGo.shelf", 11))
                continue;
            break;
        }
    }
    if (!w)
        return NULL;
    GetClassNameW(w, cls, COUNTOF(cls));
    for (int i = 0; i < COUNTOF(shell); i++)
        if (!lstrcmpW(cls, shell[i]))
            return NULL;
    if (title && GetWindowTextW(w, title, MAX_PATH) && name_app(title, path)) /* not asked of another program */
        return title;
    HWND core = lstrcmpW(cls, L"ApplicationFrameWindow") ? NULL : FindWindowExW(w, NULL, L"Windows.UI.Core.CoreWindow", NULL);
    if (core)
        GetWindowThreadProcessId(core, &pid);
    DWORD n = MAX_PATH;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    bool known = p && QueryFullProcessImageNameW(p, 0, path, &n);
    if (p)
        CloseHandle(p);
    const WCHAR *name = known ? wcsrchr(path, L'\\') : NULL;
    return !known ? NULL : name ? name + 1 : path;
}

/* A file's name for this moment, as the settings say, without its ending; when they say so, with the name of the
 * program whose window is at that point of the screen, or that window's title, in front. Returns its length. */
static int file_name(WCHAR *out, POINT at)
{
    SYSTEMTIME now;
    WCHAR path[MAX_PATH], title[MAX_PATH];
    GetLocalTime(&now);
    return name_format(D.cfg.name, &now, D.cfg.app_name ? app_at(at, path, D.cfg.app_title ? title : NULL) : NULL, out);
}

/* A folder of the user's (CSIDL_*), through shell32, which is loaded for it */
static bool shell_folder(int csidl, WCHAR *dir)
{
    typedef HRESULT(WINAPI *PFN_SHGetFolderPathW)(HWND, int, HANDLE, DWORD, LPWSTR);
    HMODULE sh = LoadLibraryW(L"shell32.dll");
    PFN_SHGetFolderPathW get = sh ? (PFN_SHGetFolderPathW)(void *)GetProcAddress(sh, "SHGetFolderPathW") : NULL;
    return get && SUCCEEDED(get(NULL, csidl, NULL, 0, dir));
}

/* ---- the save dialog, in a process of its own (image.S) ---- */

/* What follows --save-dialog: the file it suggests, then the folders to open in, the one of the file last
 * saved through it and the default save location. Which of them is there is for the helper to find out: a
 * network folder that is gone can keep it waiting for seconds. x, y: the middle of the picture on the screen. */
void save_dialog_args(Str *cmd, int x, int y)
{
    WCHAR name[NAME_CAP + 4];
    lstrcpyW(name + file_name(name, (POINT){x, y}), L".png");
    str_add_quoted(cmd, name);
    str_add(cmd, L" ");
    str_add_quoted(cmd, D.cfg.last_dir);
    str_add(cmd, L" ");
    WCHAR dir[MAX_PATH];
    if (D.cfg.save_dir[0])
        lstrcpyW(dir, D.cfg.save_dir);
    else
        config_default_dir(false, true, dir); /* made, so that the dialog opens in it */
    str_add_quoted(cmd, dir);
}

/* path was chosen in the dialog: the next one opens in its folder, also after a restart. */
void save_dialog_done(const WCHAR *path)
{
    const WCHAR *sl = wcsrchr(path, L'\\');
    int n = !sl ? 0 : sl == path + 2 && path[1] == L':' ? 3 : (int)(sl - path); /* "C:\" keeps its backslash */
    WCHAR dir[MAX_PATH];
    if (!n || n >= MAX_PATH)
        return;
    lstrcpynW(dir, path, n + 1);
    if (lstrcmpiW(dir, D.cfg.last_dir)) {
        lstrcpyW(D.cfg.last_dir, dir);
        config_set_last_dir(dir);
    }
}

/* The helper: the file the dialog begins with (file: MAX_PATH * 2 characters), in the first of the folders
 * that is there, else in Pictures. The folder is part of the name: given apart, Windows opens where the
 * dialog was used last instead whenever it is the folder the dialog was first given. */
void save_dialog_file(int argc, WCHAR **argv, WCHAR *file)
{
    int n = 0;
    file[0] = 0;
    for (int i = 3; i < argc && !file[0]; i++) {
        DWORD a = GetFileAttributesW(argv[i]);
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY))
            lstrcpynW(file, argv[i], MAX_PATH);
    }
    if (file[0] || shell_folder(CSIDL_MYPICTURES, file))
        n = lstrlenW(file);
    if (n && file[n - 1] != L'\\')
        file[n++] = L'\\';
    lstrcpynW(file + n, argc > 2 ? argv[2] : L"CapGo.png", 2 * MAX_PATH - n);
}

/* ---- the quick capture: the screen the mouse is on, into a file, at once and without a window ---- */

/* What the helper is given: this at the start of a file mapping, the pixels a page further. */
typedef struct {
    int32_t w, h;
    POINT at;             /* the mouse: the notice goes to its monitor */
    int32_t quiet;        /* say nothing unless it failed */
    WCHAR name[NAME_CAP]; /* the file's name, without its ending */
    WCHAR dir[MAX_PATH];  /* the folder from the settings or the default one; empty: the desktop */
} Quick;
#define QUICK_PX 4096

/* The mapping for a picture w by h and the event "its pixels are in it", both for the helper to
 * inherit. Returns the mapping's view with all but the pixels filled in; NULL: no memory. mid: the
 * point of the screen whose window may name the file. */
static Quick *quick_open(int w, int h, POINT at, POINT mid, HANDLE give[2])
{
    uint64_t bytes = QUICK_PX + (uint64_t)w * h * 4;
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    give[0] = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, (DWORD)(bytes >> 32), (DWORD)bytes, NULL);
    give[1] = CreateEventW(&sa, TRUE, FALSE, NULL);
    Quick *q = give[0] && give[1] ? MapViewOfFile(give[0], FILE_MAP_WRITE, 0, 0, 0) : NULL;
    if (q) {
        q->w = w, q->h = h, q->at = at;
        file_name(q->name, mid);
        lstrcpynW(q->dir, D.cfg.save_dir, MAX_PATH);
        if (!q->dir[0])
            config_default_dir(false, true, q->dir);
    }
    return q;
}

static void quick_close(HANDLE give[2])
{
    for (int i = 0; i < 2; i++)
        if (give[i])
            CloseHandle(give[i]);
}

/* CapGo.exe --quick-save <mapping>,<event>, with those two handles inherited and no
 * other. A thread: it takes some milliseconds, and the pixels are copied meanwhile. */
static DWORD WINAPI quick_helper(void *give)
{
    WCHAR exe[MAX_PATH], cmd[MAX_PATH + 60];
    HANDLE *h = give;
    STARTUPINFOW si = {sizeof si};
    PROCESS_INFORMATION pi;
    if (!GetModuleFileNameW(NULL, exe, MAX_PATH))
        return 0;
    wsprintfW(cmd, L"\"%s\" --quick-save %d,%d", exe, (int)(INT_PTR)h[0], (int)(INT_PTR)h[1]);
    si.dwFlags = STARTF_FORCEOFFFEEDBACK;
    bool ok = spawn_inheriting(exe, cmd, &si, h, 2, &pi);
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    return (DWORD)ok;
}

/* A part of the mapping's pixels, read one byte a page so that its pages are there when the pixels come. */
typedef struct {
    const volatile uint8_t *p;
    size_t n;
} Touch;

static DWORD WINAPI quick_touch(void *part)
{
    const Touch *t = part;
    uint8_t s = 0;
    for (size_t k = 0; k < t->n; k += 4096)
        s += t->p[k];
    return s;
}

/* The quick capture's copy when one monitor holds all of r and the rows are whole 16-byte units: streaming
 * stores, which pass the cache by (the helper reads the pixels in another process, later). False: not so. */
static bool quick_stream(const Shot *sh, RECT r, uint8_t *px)
{
    int w = r.right - r.left;
    if ((w & 3) || ((uintptr_t)px & 15))
        return false;
    for (int i = 0; i < sh->ntile; i++) {
        const Tile *t = &sh->tile[i];
        if (!t->bits || t->rc.left > r.left || t->rc.top > r.top || t->rc.right < r.right || t->rc.bottom < r.bottom)
            continue;
        for (int y = r.top; y < r.bottom; y++, px += (size_t)w * 4) {
            const __m128i *s = (const __m128i *)tile_row(t, r.left, y);
            __m128i *d = (__m128i *)px;
            for (int k = 0; k < w / 4; k++)
                _mm_stream_si128(d + k, _mm_loadu_si128(s + k));
        }
        _mm_sfence();
        return true;
    }
    return false;
}

/* A quick capture's helper and view, handed to quick_run. */
typedef struct {
    HANDLE give[2]; /* the mapping, and an event: the pixels are in it */
    Quick *q;
} QuickRun;

/* Starts the helper, and lets the view go once the pixels are in it (unmapping a filled view takes
 * milliseconds): the capture waits for neither. Beeps when the helper could not be started. */
static DWORD WINAPI quick_run(void *run)
{
    QuickRun *k = run;
    bool started = quick_helper(k->give);
    WaitForSingleObject(k->give[1], INFINITE);
    UnmapViewOfFile(k->q);
    quick_close(k->give);
    mem_free(k);
    if (!started)
        MessageBeep(MB_ICONWARNING);
    return 0;
}

/* Only the screen is read here. Naming the file, encoding and writing it take far
 * longer, and a folder can be slow: all that, and the notice, is the helper's. The
 * mapping is made, the helper started and the mapping's pages touched before the
 * screen is read, while the capture waits for the GPU. */
static void quick_capture(void)
{
    POINT at = {0, 0};
    MONITORINFO mi = {sizeof mi};
    Shot sh;
    if (ov_active() || D.asking)
        return;
    GetCursorPos(&at);
    if (!GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &mi)) {
        MessageBeep(MB_ICONWARNING);
        return;
    }
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    RECT vs = {vx, vy, vx + GetSystemMetrics(SM_CXVIRTUALSCREEN), vy + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    RECT r = rect_isect(mi.rcMonitor, vs);
    int w = r.right - r.left, h = r.bottom - r.top;
    QuickRun *k = w > 0 && h > 0 ? mem_alloc(sizeof *k) : NULL;
    Quick *q = k ? quick_open(w, h, at, at, k->give) : NULL; /* the window under the mouse names it */
    HANDLE th = NULL, tt[2] = {NULL, NULL};
    bool ok = false;
    if (q) {
        k->q = q;
        th = CreateThread(NULL, 0, quick_run, k, 0, NULL);
    }
    if (th) { /* from here on the view and the handles are quick_run's once the event is set */
        uint8_t *px = (uint8_t *)q + QUICK_PX;
        size_t half = (size_t)w * h * 2;
        Touch t[2] = {{px, half}, {px + half, half}};
        for (int i = 0; i < 2; i++)
            tt[i] = CreateThread(NULL, 0, quick_touch, &t[i], 0, NULL);
        ok = shot_take_in(&sh, &r); /* only this monitor */
        if (ok) { /* the screen as it is now, should it have changed meanwhile: whatever no monitor covers stays black */
            OffsetRect(&r, -sh.vx, -sh.vy);
            if (!quick_stream(&sh, r, px))
                shot_copy(&sh, r, (uint32_t *)px, w);
            shot_free(&sh);
        } else {
            q->w = 0; /* the helper writes nothing */
        }
        for (int i = 0; i < 2; i++)
            if (tt[i]) {
                WaitForSingleObject(tt[i], INFINITE); /* done long ago as a rule; the view is theirs until then */
                CloseHandle(tt[i]);
            }
        SetEvent(k->give[1]);
        CloseHandle(th);
    } else {
        if (q)
            UnmapViewOfFile(q);
        if (k)
            quick_close(k->give);
        mem_free(k);
    }
    if (!ok)
        MessageBeep(MB_ICONWARNING);
}

/* ---- also save: a capture that was copied or pinned goes into a file as well ---- */

/* nothing was written, and no helper is there to say so */
static void also_failed(void)
{
    POINT at = {0, 0};
    GetCursorPos(&at);
    notice_corner(T(OV_SAVE_FAILED), D.cfg.save_dir, at, 4000);
}

/* the helper is started: the two handles are done with */
static DWORD WINAPI also_helper(void *give)
{
    if (!quick_helper(give))
        PostMessageW(D.hwnd, WM_APP_ALSO_FAILED, 0, 0);
    quick_close(give);
    mem_free(give);
    InterlockedDecrement(&D.helpers);
    once_check();
    return 0;
}

/* Called when the copy or the pin is done and the capture is gone, so nothing here delays them.
 * The file is written like a quick capture's, by the same helper, which speaks only when that failed.
 * x, y: the middle of where the capture was on the screen. */
void also_save(const uint32_t *px, int w, int h, int x, int y)
{
    HANDLE *give = D.cfg.also_save ? mem_alloc(2 * sizeof *give) : NULL, th = NULL;
    if (!give)
        return;
    POINT at = {0, 0};
    GetCursorPos(&at);
    Quick *q = quick_open(w, h, at, (POINT){x, y}, give);
    if (q) {
        q->quiet = 1;
        memcpy((uint8_t *)q + QUICK_PX, px, (size_t)w * h * 4);
        UnmapViewOfFile(q);
        SetEvent(give[1]);
        InterlockedIncrement(&D.helpers);
        th = CreateThread(NULL, 0, also_helper, give, 0, NULL); /* starting a process takes some milliseconds */
    }
    if (th) {
        CloseHandle(th);
        return;
    }
    if (q)
        InterlockedDecrement(&D.helpers);
    quick_close(give);
    mem_free(give);
    also_failed();
}

/* The helper: write the file under its name, and say so in the corner (when quiet, only a failure). */
static int quick_save(const WCHAR *arg)
{
    int v[2];
    if (!parse_ints(arg, v, 2))
        return EXIT_USAGE;
    HANDLE map = (HANDLE)(INT_PTR)v[0], ready = (HANDLE)(INT_PTR)v[1];
    const Quick *q = WaitForSingleObject(ready, 10000) == WAIT_OBJECT_0 ? MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (!q || q->w <= 0) /* no pixels: the capture failed, and said so */
        return EXIT_FAIL;
    WCHAR dir[MAX_PATH], path[MAX_PATH + 80] = L"";
    lstrcpynW(dir, q->dir, MAX_PATH);
    bool ok = dir[0] || shell_folder(CSIDL_DESKTOPDIRECTORY, dir);
    if (ok) {
        CreateDirectoryW(dir, NULL); /* a chosen folder that is gone comes back */
        int n = wsprintfW(path, L"%s\\%s", dir, q->name);
        lstrcpyW(path + n, L".png"); /* named like one saved by hand; a second one in the same second gets a number */
        HANDLE f = INVALID_HANDLE_VALUE;
        for (int k = 2; k < 100; k++) { /* CREATE_NEW: two helpers at once never take the same name */
            f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
            if (f != INVALID_HANDLE_VALUE || GetLastError() != ERROR_FILE_EXISTS)
                break;
            wsprintfW(path + n, L"_%d.png", k);
        }
        ok = f != INVALID_HANDLE_VALUE;
        if (ok) {
            CloseHandle(f);
            ok = image_save(path, (const uint32_t *)((const uint8_t *)q + QUICK_PX), q->w, q->w, q->h);
            if (!ok)
                DeleteFileW(path);
        }
    }
    if (!ok || !q->quiet)
        notice_corner(ok ? T(QUICK_SAVED) : T(OV_SAVE_FAILED), path, q->at, ok ? 2000 : 4000);
    UnmapViewOfFile(q);
    CloseHandle(map);
    notice_wait();
    return ok ? EXIT_OK : EXIT_FAIL;
}

/* ---- the end of a capture of `capture` ------------------------------------------------------ */

/* A capture's file in the folder path (made when it is not there, with the folders above it): path becomes the file,
 * named as the settings say, with ".png"; one of the same name gets a number, as a quick capture's does. at: the
 * middle of the capture on the screen. False when the name does not fit in MAX_PATH * 2 characters. */
static bool folder_file(WCHAR *path, POINT at)
{
    WCHAR name[NAME_CAP];
    int n = lstrlenW(path);
    if (n && path[n - 1] == L'\\')
        path[--n] = 0;
    for (WCHAR *p = path + 1; p <= path + n; p++) /* each folder in turn, the last one too */
        if (*p == L'\\' || !*p) {
            WCHAR c = *p;
            *p = 0;
            CreateDirectoryW(path, NULL);
            *p = c;
        }
    int k = file_name(name, at);
    if (n + k + 9 > MAX_PATH * 2) /* the backslash, the name, "_99.png" and the 0 */
        return false;
    n += wsprintfW(path + n, L"\\%s", name);
    lstrcpyW(path + n, L".png");
    for (int i = 2; i < 100 && GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES; i++)
        wsprintfW(path + n, L"_%d.png", i);
    return true;
}

/* Did `capture` ask for outputs in place of the copy? */
static bool capture_asked(void) { return K.out[0] || K.clip || K.pin; }

/* The one place where a capture of `capture` ends, once it is off the screen: how (END_*), with the picture when it
 * was confirmed the way that copies (px, w by h). What was asked for comes out in place of the copy, and the caller
 * of `capture --wait` is told what came out. */
static void capture_end(int how, const uint32_t *px, int w, int h)
{
    static const WCHAR *const kHow[] = {L"cancel", L"copy", L"pin", L"save", L"text", L"long"};
    if (K.phase == CAP_NONE)
        return;
    K.phase = CAP_NONE;
    K.how = how;
    bool asked = how == END_COPY && capture_asked();
    if (asked && px) {
        Img scaled = {0};
        if (K.max_width > 0 && w > K.max_width && img_create(&scaled, w, h)) {
            memcpy(scaled.px, px, (size_t)w * h * 4);
            if (img_scale_max_width(&scaled, K.max_width)) {
                px = scaled.px;
                w = scaled.w;
                h = scaled.h;
            } else {
                img_destroy(&scaled);
            }
        }
        Img im;
        if (K.out[0]) {
            lstrcpyW(K.file, K.out);
            K.saved = (!K.folder || folder_file(K.file, (POINT){(K.r.left + K.r.right) / 2, (K.r.top + K.r.bottom) / 2})) &&
                      image_save(K.file, px, w, w, h);
        }
        if (K.clip)
            K.copied = clip_put_image(D.hwnd, px, w, w, h);
        if (K.pin && img_create(&im, w, h)) {
            memcpy(im.px, px, (size_t)w * h * 4);
            K.pinned = pin_add(&im, K.r.left, K.r.top, false);
        }
        img_destroy(&scaled);
    }
    if (!K.waiter)
        return;
    /* what had to come out did: each output asked for, else what the button used gives */
    bool file = asked ? K.out[0] != 0 : how == END_SAVE, clip = asked ? K.clip : how == END_COPY, pin = asked ? K.pin : how == END_PIN;
    bool ok = (!file || K.saved) && (!clip || K.copied) && (!pin || K.pinned);
    int code = how == END_CANCEL || (how == END_LONG && !K.saved && !K.copied && !K.pinned) ? EXIT_CANCELLED
               : ok ? EXIT_OK : EXIT_FAIL;
    int rw = (asked && px && w > 0) ? w : (int)(K.r.right - K.r.left);
    int rh = (asked && px && h > 0) ? h : (int)(K.r.bottom - K.r.top);
    WCHAR c = (WCHAR)(L'0' + code);
    Str s = {0};
    str_addn(&s, &c, 1);
    if (K.json) {
        str_addf(&s, L"{\"ok\":%s,", code == EXIT_OK ? L"true" : L"false");
        if (code != EXIT_OK)
            str_addf(&s, L"\"code\":%d,\"error\":\"%s\",", code, code == EXIT_CANCELLED ? L"cancelled" : L"failed");
        str_addf(&s, L"\"action\":\"%s\",\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d,\"file\":",
                 kHow[how], (int)K.r.left, (int)K.r.top, rw, rh);
        if (K.file[0])
            str_add_json(&s, K.file);
        else
            str_add(&s, L"null");
        str_addf(&s, L",\"saved\":%s,\"clipboard\":%s,\"pinned\":%s}\n", K.saved ? L"true" : L"false",
                 K.copied ? L"true" : L"false", K.pinned ? L"true" : L"false");
    } else if (how == END_CANCEL) {
        str_add(&s, T(CAP_CANCELLED));
    } else {
        if (how == END_LONG)
            str_add(&s, T(CAP_LONG));
        else
            str_addf(&s, T(CAP_SEL), rw, rh);
        if (how == END_TEXT)
            str_add(&s, T(CAP_TEXT));
        if (K.file[0])
            str_addf(&s, K.saved ? T(SAVED) : T(SAVE_FAILED), K.file);
        if (clip || K.copied)
            str_add(&s, K.copied ? T(COPIED) : T(COPY_FAILED));
        if (pin || K.pinned)
            str_add(&s, K.pinned ? T(PINNED) : T(PIN_FAILED));
    }
    COPYDATASTRUCT cd = {IPC_DONE, (DWORD)((s.n + 1) * sizeof(WCHAR)), s.p};
    /* a caller that is gone (Ctrl+C, its window closed) fails at once, one that hangs is not waited for long */
    if (s.p && IsWindow(K.waiter))
        SendMessageTimeoutW(K.waiter, WM_COPYDATA, (WPARAM)D.hwnd, (LPARAM)&cd, SMTO_ABORTIFHUNG, 1000, NULL);
    K.waiter = NULL;
    str_free(&s);
}

void capture_note(int how, const WCHAR *file, bool ok)
{
    LOGF("cap", "note how=%d ok=%d K.phase=%d", how, ok, K.phase);
    if (K.phase == CAP_NONE)
        return;
    if (how == END_LONG_DONE) {
        if (K.phase == CAP_LONG)
            capture_end(END_LONG, NULL, 0, 0);
        once_check();
        return;
    }
    if (how == END_LONG)
        K.phase = CAP_LONG;
    if (K.how != END_LONG) /* what a long screenshot gives is told with it */
        K.how = how;
    if (how == END_SAVE) {
        K.saved = ok;
        lstrcpynW(K.file, file, COUNTOF(K.file));
    } else if (how == END_COPY) {
        K.copied = ok;
    } else if (how == END_PIN) {
        K.pinned = ok;
    }
}

int pick_picked(uint32_t rgb, int sx, int sy)
{
    if (!PK.waiter)
        return 0;
    HWND waiter = PK.waiter;
    bool json = PK.json;
    PK.waiter = NULL;
    int r = (int)((rgb >> 16) & 255), g = (int)((rgb >> 8) & 255), b = (int)(rgb & 255);
    WCHAR hex[16];
    wsprintfW(hex, L"#%06X", (unsigned)(rgb & 0xFFFFFFu));
    WCHAR dec[32];
    wsprintfW(dec, L"%d, %d, %d", r, g, b);
    Str s = {0};
    WCHAR c = (WCHAR)(L'0' + EXIT_OK);
    str_addn(&s, &c, 1);
    if (json)
        str_addf(&s, L"{\"ok\":true,\"hex\":\"%s\",\"r\":%d,\"g\":%d,\"b\":%d,\"rgb\":\"%s\",\"x\":%d,\"y\":%d}\n",
                 hex, r, g, b, dec, sx, sy);
    else
        str_addf(&s, T(PICK_DONE), D.cfg.color_hex ? hex : dec, sx, sy);
    COPYDATASTRUCT cd = {IPC_DONE, (DWORD)((s.n + 1) * sizeof(WCHAR)), s.p};
    if (s.p && IsWindow(waiter))
        SendMessageTimeoutW(waiter, WM_COPYDATA, (WPARAM)D.hwnd, (LPARAM)&cd, SMTO_ABORTIFHUNG, 1000, NULL);
    str_free(&s);
    once_check();
    return 1;
}

/* ov_cancel, while the selection is still there. The end is told from the message loop, so the copy or the pin the
 * same message goes on to make is part of it; a long screenshot tells its own end. */
void capture_closing(void)
{
    if (PK.waiter) {
        HWND waiter = PK.waiter;
        bool json = PK.json;
        PK.waiter = NULL;
        Str s = {0};
        WCHAR c = (WCHAR)(L'0' + EXIT_CANCELLED);
        str_addn(&s, &c, 1);
        if (json)
            json_err(&s, EXIT_CANCELLED, L"cancelled", T(PICK_CANCELLED));
        else
            str_add(&s, T(PICK_CANCELLED));
        COPYDATASTRUCT cd = {IPC_DONE, (DWORD)((s.n + 1) * sizeof(WCHAR)), s.p};
        if (s.p && IsWindow(waiter))
            SendMessageTimeoutW(waiter, WM_COPYDATA, (WPARAM)D.hwnd, (LPARAM)&cd, SMTO_ABORTIFHUNG, 1000, NULL);
        str_free(&s);
        once_check();
    }
    const Shot *sh = (const Shot *)(O + OV_SHOT);
    const RECT *sel = (const RECT *)(O + OV_SEL);
    if (K.phase != CAP_OPEN && K.phase != CAP_LONG)
        return;
    SetRectEmpty(&K.r);
    if (*(int32_t *)(O + OV_PHASE) == PH_EDIT)
        SetRect(&K.r, sh->vx + sel->left, sh->vy + sel->top, sh->vx + sel->right, sh->vy + sel->bottom);
    if (K.phase == CAP_OPEN) {
        K.phase = CAP_CLOSED;
        PostMessageW(D.hwnd, WM_APP_CAPTURE_END, 0, 0);
    }
}

bool capture_copy(HWND owner, const uint32_t *px, int stride, int w, int h)
{
    if (K.phase == CAP_OPEN && capture_asked())
        return true; /* capture_end, once the capture is gone */
    bool ok = clip_put_image(owner, px, stride, w, h);
    capture_note(END_COPY, NULL, ok);
    return ok;
}

void capture_copied(const uint32_t *px, int w, int h, int x, int y)
{
    if (K.phase != CAP_CLOSED || !capture_asked()) {
        also_save(px, w, h, x, y);
        if (D.cfg.shelf_enabled && D.cfg.shelf_auto_capture && !D.once)
            shelf_add_pixels(px, w, w, h, true, true, D.cfg.shelf_max_items, D.cfg.theme);
    }
    capture_end(END_COPY, px, w, h);
}

bool capture_pin(Img *img, int x, int y, bool at_cursor)
{
    bool ok = pin_add(img, x, y, at_cursor);
    capture_note(END_PIN, NULL, ok);
    return ok;
}

bool capture_saved(const WCHAR *path, const uint32_t *px, int stride, int w, int h)
{
    bool ok = image_save(path, px, stride, w, h);
    if (ok && D.cfg.shelf_enabled && D.cfg.shelf_auto_capture && !D.once)
        shelf_add_pixels(px, stride, w, h, true, true, D.cfg.shelf_max_items, D.cfg.theme);
    capture_note(END_SAVE, path, ok);
    return ok;
}

/* ---- a once process (opened for a capture, or `capture --once`) ---------------------------- */

/* Something a once process waited for may be over: the capture (with its save dialog or long screenshot), a pin, the
 * preferences window, the start of a helper that writes a file. Asked from the events that end each of them, and
 * answered from the message loop (WM_APP_CAPTURE_END), where nothing is half done. Nothing looks while it waits. */
static void once_check(void)
{
    if (D.once)
        PostMessageW(D.hwnd, WM_APP_CAPTURE_END, 1, 0);
}

static volatile LONG g_rec_busy; /* a recording is starting or running: its helper process, until it ends */

/* Is anything left? */
static bool once_busy(void)
{
    return K.phase != CAP_NONE || ov_active() || scroll_edit_active() || pin_count() || D.settings || D.helpers || g_rec_busy;
}

/* Opened by hand, as the Startup folder's shortcut opens it too, without arguments: was it that shortcut? Windows
 * names the shortcut a program was started through as the title of its start. */
static bool from_startup(void)
{
    static const int folders[2] = {CSIDL_STARTUP, CSIDL_COMMON_STARTUP};
    STARTUPINFOW si = {sizeof si};
    WCHAR dir[MAX_PATH];
    GetStartupInfoW(&si);
    for (int i = 0; i < 2 && (si.dwFlags & STARTF_TITLEISLINKNAME) && si.lpTitle; i++) {
        int n = shell_folder(folders[i], dir) ? lstrlenW(dir) : 0;
        if (n && lstrlenW(si.lpTitle) > n && si.lpTitle[n] == L'\\' &&
            CompareStringOrdinal(si.lpTitle, n, dir, n, TRUE) == CSTR_EQUAL)
            return true;
    }
    return false;
}

/* ---- recording: the selection, into an MP4 through a helper ---------------------------------- */

/* What the thread that starts the recorder is given. The name and the folder come from the
 * window thread, so that the settings are read where they are changed. */
typedef struct {
    int x, y, w, h;
    int format;
    POINT at;
    WCHAR name[NAME_CAP];
    WCHAR dir[MAX_PATH];
} RecStart;

/* What that thread tells the window thread when the helper has ended. */
typedef struct {
    int code;
    int duration_ms;
    POINT at;
    WCHAR path[2 * MAX_PATH];
} RecDone;

/* The file's path: in the folder chosen for it, on the desktop when there is none; a second
 * recording in the same second gets a number. The folder is made when it is gone. */
static bool rec_path(const RecStart *rs, WCHAR *path, int cap)
{
    WCHAR dir[MAX_PATH];
    if (rs->dir[0])
        lstrcpynW(dir, rs->dir, COUNTOF(dir));
    else if (!shell_folder(CSIDL_DESKTOPDIRECTORY, dir))
        return false;
    CreateDirectoryW(dir, NULL);
    int n = wsprintfW(path, L"%s\\%s", dir, rs->name);
    if (n <= 0 || n + 10 >= cap)
        return false;
    lstrcpynW(path + n, L".mp4", cap - n);
    for (int k = 2; k < 100; k++) {
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES)
            return true;
        wsprintfW(path + n, L"_%d.mp4", k);
    }
    return false;
}

/* Starting the helper takes some milliseconds, and a folder on a network can take more:
 * neither happens in the window thread. The helper is a process, so its DXGI and Media
 * Foundation DLLs never enter this one. */
static DWORD WINAPI rec_start_thread(void *arg)
{
    RecStart *rs = arg;
    WCHAR exe[MAX_PATH], path[2 * MAX_PATH] = L"", cmd[1024];
    bool ok = rec_path(rs, path, COUNTOF(path)) && GetModuleFileNameW(NULL, exe, COUNTOF(exe)) > 0;
    if (ok) {
        wsprintfW(cmd, L"\"%s\" --record %d %d %d %d \"%s\" %s", exe, rs->x, rs->y, rs->w, rs->h, path,
                  rs->format == REC_FMT_GIF ? L"gif" : L"mp4");
        SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
        HANDLE rd = NULL, wr = NULL;
        bool has_pipe = CreatePipe(&rd, &wr, &sa, 0) != 0;
        if (has_pipe)
            SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW si = {sizeof si};
        PROCESS_INFORMATION pi;
        si.dwFlags = STARTF_FORCEOFFFEEDBACK | (has_pipe ? STARTF_USESTDHANDLES : 0);
        if (has_pipe)
            si.hStdOutput = wr;
        ok = has_pipe ? spawn_inheriting(exe, cmd, &si, &wr, 1, &pi)
                      : (CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi) != 0);
        if (wr)
            CloseHandle(wr);
        if (ok) {
            CloseHandle(pi.hThread);
            WCHAR out_buf[2 * MAX_PATH + 32] = L"";
            int dur_ms = 0;
            if (rd) {
                DWORD total = 0, got = 0;
                while (total + sizeof(WCHAR) < sizeof(out_buf) &&
                       ReadFile(rd, (uint8_t *)out_buf + total, (DWORD)(sizeof(out_buf) - sizeof(WCHAR) - total), &got, NULL) &&
                       got > 0)
                    total += got;
                out_buf[total / sizeof(WCHAR)] = 0;
                CloseHandle(rd);
                WCHAR *nl = wcschr(out_buf, L'\n');
                if (nl) *nl = 0;
                WCHAR *tab = wcschr(out_buf, L'\t');
                if (tab) {
                    *tab++ = 0;
                    while (*tab >= L'0' && *tab <= L'9')
                        dur_ms = dur_ms * 10 + (*tab++ - L'0');
                }
                if (out_buf[0])
                    lstrcpynW(path, out_buf, COUNTOF(path));
            }
            WaitForSingleObject(pi.hProcess, INFINITE);
            DWORD code = 1;
            GetExitCodeProcess(pi.hProcess, &code);
            CloseHandle(pi.hProcess);
            RecDone *d = mem_alloc(sizeof *d);
            if (d) {
                d->code = (int)code;
                d->duration_ms = dur_ms;
                d->at = rs->at;
                lstrcpynW(d->path, path, COUNTOF(d->path));
            }
            if (!PostMessageW(D.hwnd, WM_APP_REC_DONE, 0, (LPARAM)d) && d) /* without d too: the recording is over */
                mem_free(d);
            mem_free(rs);
            return 0;
        }
        if (rd)
            CloseHandle(rd);
    }
    mem_free(rs);
    PostMessageW(D.hwnd, WM_APP_REC_DONE, 1, 0);
    return 0;
}

/* Called by the capture overlay (ov_show.S) with the selection in screen coordinates. */
static void record_start(int x, int y, int w, int h, int format)
{
    POINT at = {x + w / 2, y + h / 2};
    if (w < 2 || h < 2)
        return;
    if (InterlockedExchange(&g_rec_busy, 1)) { /* one recording at a time */
        notice_corner(T(REC_BUSY), L"", at, 2000);
        return;
    }
    RecStart *rs = mem_alloc(sizeof *rs);
    if (!rs) {
        InterlockedExchange(&g_rec_busy, 0);
        notice_corner(T(REC_FAILED), L"", at, 4000);
        return;
    }
    rs->x = x, rs->y = y, rs->w = w, rs->h = h;
    rs->format = format;
    rs->at = at;
    file_name(rs->name, at);
    lstrcpynW(rs->dir, D.cfg.rec_dir[0] ? D.cfg.rec_dir : D.cfg.save_dir, COUNTOF(rs->dir));
    if (!rs->dir[0])
        config_default_dir(true, true, rs->dir);
    HANDLE th = CreateThread(NULL, 0, rec_start_thread, rs, 0, NULL);
    if (th) {
        CloseHandle(th);
        return;
    }
    mem_free(rs);
    InterlockedExchange(&g_rec_busy, 0);
    notice_corner(T(REC_FAILED), L"", at, 4000);
}

void record_begin(int x, int y, int w, int h) { record_start(x, y, w, h, REC_FMT_MP4); }

void record_begin_gif(int x, int y, int w, int h) { record_start(x, y, w, h, REC_FMT_GIF); }

/* ---- leaving a capture ---------------------------------------------------------------------- */

static INT_PTR CALLBACK leave_fallback_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        if (GetWindow(h, GW_OWNER) != *(HWND *)(O + OV_HWND)) /* a long screenshot goes on beneath it: not in its picture */
            SetWindowDisplayAffinity(h, 0x11);                /* WDA_EXCLUDEFROMCAPTURE */
        SetDlgItemTextW(h, IDC_L_TEXT, T(LEAVE_ASK));
        SetDlgItemTextW(h, IDC_L_ASK, T(LEAVE_KEEP));
        SetDlgItemTextW(h, IDOK, T(LEAVE_YES));
        SetDlgItemTextW(h, IDCANCEL, T(O_CANCEL_BTN));
        CheckDlgButton(h, IDC_L_ASK, BST_CHECKED);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) {
            if (IsDlgButtonChecked(h, IDC_L_ASK) != BST_CHECKED) { /* not again: for this run, and into the file */
                D.cfg.exit_ask = false;
                config_set_exit_ask(false);
            }
            EndDialog(h, LOWORD(wp));
            return TRUE;
        }
        break;
    }
    return FALSE;
}

/* Themed modal confirmation matching preferences' alert card (light, dark, high contrast). */
#define LEAVE_CLASS L"CapGo.leave"
enum { LV_OK = 0, LV_CANCEL = 1, LV_CHECK = 2 };

static struct {
    bool dark, high, border, keep, keys;
    int result;          /* 0 while open, else IDOK or IDCANCEL */
    int focus, hot, down; /* LV_* or -1 */
    float scale;
    COLORREF card, ink, field, line, accent, on_accent;
    HFONT body, bold;
    RECT icon, ask, check_row, check_box, check_text, button[2];
} lv;

static int lv_dip(int v) { return (int)((float)v * lv.scale + 0.5f); }

static COLORREF lv_tone(COLORREF a, COLORREF b, int alpha)
{
    return RGB((GetRValue(a) * (255 - alpha) + GetRValue(b) * alpha) / 255,
               (GetGValue(a) * (255 - alpha) + GetGValue(b) * alpha) / 255,
               (GetBValue(a) * (255 - alpha) + GetBValue(b) * alpha) / 255);
}

static DWORD lv_dib(COLORREF c) { return (DWORD)GetRValue(c) << 16 | (DWORD)GetGValue(c) << 8 | GetBValue(c); }

static void lv_put(DWORD *d, COLORREF c, float coverage)
{
    if (coverage >= .999f)
        *d = lv_dib(c);
    else if (coverage > .002f) {
        COLORREF bg = RGB((*d >> 16) & 255, (*d >> 8) & 255, *d & 255);
        *d = lv_dib(lv_tone(bg, c, (int)(coverage * 255.f + .5f)));
    }
}

static void lv_shape(DWORD *bits, int w, int h, float l, float t, float r, float b, float radius, float ring, COLORREF c)
{
    if (!bits || r <= l || b <= t)
        return;
    GdiFlush();
    float cx = (l + r) * .5f, cy = (t + b) * .5f, hw = (r - l) * .5f, hh = (b - t) * .5f;
    radius = CLAMPI(radius, 0.f, MINI(hw, hh));
    int x0 = MAXI(0, (int)l - 1), y0 = MAXI(0, (int)t - 1);
    int x1 = MINI(w, (int)r + 1), y1 = MINI(h, (int)b + 1);
    for (int y = y0; y < y1; y++) {
        float qy = fabsf(y + .5f - cy) - (hh - radius);
        DWORD *row = bits + (size_t)y * (size_t)w;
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
            lv_put(row + x, c, cover);
        }
    }
}

static void lv_line(DWORD *bits, int w, int h, float ax, float ay, float bx, float by, float width, COLORREF c)
{
    if (!bits)
        return;
    GdiFlush();
    float half = width * .5f, dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
    int x0 = MAXI(0, (int)(MINI(ax, bx) - half) - 1), y0 = MAXI(0, (int)(MINI(ay, by) - half) - 1);
    int x1 = MINI(w, (int)(MAXI(ax, bx) + half) + 2), y1 = MINI(h, (int)(MAXI(ay, by) + half) + 2);
    for (int y = y0; y < y1; y++) {
        DWORD *row = bits + (size_t)y * (size_t)w;
        for (int x = x0; x < x1; x++) {
            float qx = x + .5f - ax, qy = y + .5f - ay;
            float k = len2 > 0.f ? CLAMPI((qx * dx + qy * dy) / len2, 0.f, 1.f) : 0.f;
            qx -= k * dx;
            qy -= k * dy;
            lv_put(row + x, c, CLAMPI(half + .5f - sqrtf(qx * qx + qy * qy), 0.f, 1.f));
        }
    }
}

static void lv_palette(void)
{
    HIGHCONTRASTW hc = {sizeof hc};
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0);
    lv.high = (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
    lv.dark = !lv.high && theme_is_dark(D.cfg.theme);
    if (lv.high) {
        lv.card = GetSysColor(COLOR_WINDOW);
        lv.ink = lv.line = GetSysColor(COLOR_WINDOWTEXT);
        lv.field = GetSysColor(COLOR_BTNFACE);
        lv.accent = GetSysColor(COLOR_HIGHLIGHT);
        lv.on_accent = GetSysColor(COLOR_HIGHLIGHTTEXT);
    } else if (lv.dark) {
        lv.card = RGB(44, 44, 46);
        lv.ink = RGB(245, 245, 247);
        lv.field = RGB(58, 58, 60);
        lv.line = RGB(72, 72, 74);
        lv.accent = RGB(10, 132, 255);
        lv.on_accent = RGB(255, 255, 255);
    } else {
        lv.card = RGB(255, 255, 255);
        lv.ink = RGB(29, 29, 31);
        lv.field = RGB(240, 240, 244);
        lv.line = RGB(222, 222, 228);
        lv.accent = RGB(0, 122, 255);
        lv.on_accent = RGB(255, 255, 255);
    }
}

static int lv_hit(LPARAM l)
{
    POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    for (int i = 0; i < 2; i++)
        if (PtInRect(&lv.button[i], p))
            return i;
    if (PtInRect(&lv.check_row, p))
        return LV_CHECK;
    return -1;
}

static void lv_paint(HWND h, HDC target)
{
    RECT r;
    GetClientRect(h, &r);
    if (r.right <= 0 || r.bottom <= 0)
        return;
    BITMAPINFO bi = {.bmiHeader = {sizeof(BITMAPINFOHEADER), r.right, -r.bottom, 1, 32, BI_RGB}};
    DWORD *bits = NULL;
    HDC dc = CreateCompatibleDC(target);
    HBITMAP bmp = dc ? CreateDIBSection(target, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0) : NULL;
    if (!bmp) {
        if (dc)
            DeleteDC(dc);
        return;
    }
    HGDIOBJ old_bmp = SelectObject(dc, bmp), old_font = SelectObject(dc, lv.bold);
    SetDCBrushColor(dc, lv.card);
    FillRect(dc, &r, GetStockObject(DC_BRUSH));
    if (lv.border) {
        HBRUSH br = CreateSolidBrush(lv.line);
        if (br) {
            FrameRect(dc, &r, br);
            DeleteObject(br);
        }
    }
    int side = lv.icon.right - lv.icon.left;
    HICON icon = (HICON)LoadImageW(D.inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, side, side, 0);
    if (icon) {
        DrawIconEx(dc, lv.icon.left, lv.icon.top, icon, side, side, 0, NULL, DI_NORMAL);
        DestroyIcon(icon);
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, lv.ink);
    RECT ask = lv.ask;
    DrawTextW(dc, T(LEAVE_ASK), -1, &ask, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);

    /* Checkbox row */
    bool c_lit = lv.hot == LV_CHECK, c_down = c_lit && lv.down == LV_CHECK;
    float cb_rad = (float)lv_dip(4);
    RECT cb = lv.check_box;
    if (lv.keep) {
        COLORREF fill = lv.accent;
        if (c_down)
            fill = lv_tone(fill, lv.ink, 50);
        else if (c_lit)
            fill = lv_tone(fill, RGB(255, 255, 255), 24);
        lv_shape(bits, r.right, r.bottom, (float)cb.left, (float)cb.top, (float)cb.right, (float)cb.bottom, cb_rad, 0.f, fill);
        RECT in = cb;
        InflateRect(&in, -lv_dip(3), -lv_dip(3));
        float cl = (float)in.left, ct = (float)in.top, cs = (float)(in.right - in.left);
        float cw = MAXI(1.4f, (float)lv_dip(17) / 10.f);
        lv_line(bits, r.right, r.bottom, cl + cs * .14f, ct + cs * .54f, cl + cs * .40f, ct + cs * .78f, cw, lv.on_accent);
        lv_line(bits, r.right, r.bottom, cl + cs * .40f, ct + cs * .78f, cl + cs * .88f, ct + cs * .24f, cw, lv.on_accent);
    } else {
        COLORREF edge = lv.high ? lv.ink : lv_tone(lv.card, lv.ink, c_lit ? 130 : lv.dark ? 95 : 68);
        lv_shape(bits, r.right, r.bottom, (float)cb.left, (float)cb.top, (float)cb.right, (float)cb.bottom, cb_rad, 0.f, edge);
        lv_shape(bits, r.right, r.bottom, (float)cb.left + 1.f, (float)cb.top + 1.f, (float)cb.right - 1.f,
                 (float)cb.bottom - 1.f, MAXI(0.f, cb_rad - 1.f), 0.f, lv.card);
    }
    if (lv.keys && lv.focus == LV_CHECK) {
        float g = (float)lv_dip(3);
        lv_shape(bits, r.right, r.bottom, cb.left - g, cb.top - g, cb.right + g, cb.bottom + g, cb_rad + g,
                 MAXI(1.5f, (float)lv_dip(15) / 10.f), lv.high ? lv.ink : lv_tone(lv.card, lv.accent, 150));
    }
    SelectObject(dc, lv.body);
    SetTextColor(dc, lv.ink);
    RECT ct = lv.check_text;
    DrawTextW(dc, T(LEAVE_KEEP), -1, &ct, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    /* Action buttons: 0 primary (Leave), 1 secondary (Cancel) */
    for (int i = 0; i < 2; i++) {
        RECT b = lv.button[i];
        bool primary = i == LV_OK, lit = lv.hot == i, pressed = lit && lv.down == i;
        COLORREF face = primary ? lv.accent : lv.field;
        if (pressed)
            face = lv_tone(face, lv.ink, primary ? 60 : 30);
        else if (lit)
            face = primary ? lv_tone(face, RGB(255, 255, 255), 30) : lv_tone(face, lv.ink, 14);
        float rad = (float)lv_dip(7);
        lv_shape(bits, r.right, r.bottom, (float)b.left, (float)b.top, (float)b.right, (float)b.bottom, rad, 0.f, face);
        if (lv.high && !primary)
            lv_shape(bits, r.right, r.bottom, (float)b.left, (float)b.top, (float)b.right, (float)b.bottom, rad, 1.f, lv.ink);
        if (lv.keys && lv.focus == i) {
            float g = (float)lv_dip(3);
            lv_shape(bits, r.right, r.bottom, b.left - g, b.top - g, b.right + g, b.bottom + g, rad + g,
                     MAXI(1.5f, (float)lv_dip(15) / 10.f), lv.high ? lv.ink : lv_tone(lv.card, lv.accent, 150));
        }
        SelectObject(dc, primary ? lv.bold : lv.body);
        SetTextColor(dc, primary ? lv.on_accent : lv.ink);
        DrawTextW(dc, primary ? T(LEAVE_YES) : T(O_CANCEL_BTN), -1, &b, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    GdiFlush();
    BitBlt(target, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old_font);
    SelectObject(dc, old_bmp);
    DeleteObject(bmp);
    DeleteDC(dc);
}

static LRESULT CALLBACK leave_wnd_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    case WM_PRINTCLIENT: {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)w;
        lv_paint(h, dc);
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int hot = lv_hit(l);
        if (hot != lv.hot) {
            lv.hot = hot;
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        lv.hot = -1;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_LBUTTONDOWN:
        lv.down = lv_hit(l);
        lv.keys = false;
        if (lv.down >= 0) {
            lv.focus = lv.down;
            SetCapture(h);
        }
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_LBUTTONUP: {
        int was = lv.down;
        lv.down = -1;
        if (GetCapture() == h)
            ReleaseCapture();
        if (was >= 0 && lv_hit(l) == was) {
            if (was == LV_CHECK)
                lv.keep = !lv.keep;
            else
                lv.result = was == LV_OK ? IDOK : IDCANCEL;
        }
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        lv.down = -1;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_KEYDOWN:
        if (w == VK_ESCAPE) {
            lv.result = IDCANCEL;
        } else if (w == VK_RETURN) {
            lv.result = lv.focus == LV_CANCEL ? IDCANCEL : IDOK;
        } else if (w == VK_SPACE) {
            if (lv.focus == LV_CHECK) {
                lv.keep = !lv.keep;
                InvalidateRect(h, NULL, FALSE);
            } else {
                lv.result = lv.focus == LV_CANCEL ? IDCANCEL : IDOK;
            }
        } else if (w == VK_TAB) {
            static const int next_fwd[3] = {LV_CHECK, LV_OK, LV_CANCEL};
            static const int next_bak[3] = {LV_CANCEL, LV_CHECK, LV_OK};
            lv.focus = GetKeyState(VK_SHIFT) < 0 ? next_bak[lv.focus] : next_fwd[lv.focus];
            lv.keys = true;
            InvalidateRect(h, NULL, FALSE);
        } else if (w == VK_LEFT || w == VK_RIGHT) {
            lv.focus = lv.focus == LV_CHECK ? (w == VK_LEFT ? LV_CANCEL : LV_OK) : (lv.focus ^ 1);
            lv.keys = true;
            InvalidateRect(h, NULL, FALSE);
        } else if (w == VK_UP || w == VK_DOWN) {
            lv.focus = lv.focus == LV_CHECK ? LV_OK : LV_CHECK;
            lv.keys = true;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_CLOSE:
        lv.result = IDCANCEL;
        return 0;
    case WM_DESTROY:
        if (!lv.result)
            lv.result = IDCANCEL;
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static int leave_popup(HWND owner)
{
    WNDCLASSW wc = {CS_DROPSHADOW, leave_wnd_proc, 0, 0, D.inst, NULL, LoadCursorW(NULL, IDC_ARROW), NULL, NULL, LEAVE_CLASS};
    RegisterClassW(&wc);

    POINT pt = {0};
    if (!GetCursorPos(&pt) && owner) {
        RECT r;
        if (GetWindowRect(owner, &r))
            pt = (POINT){(r.left + r.right) / 2, (r.top + r.bottom) / 2};
    }
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof mi};
    RECT work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (mon && GetMonitorInfoW(mon, &mi))
        work = mi.rcWork;

    memset(&lv, 0, sizeof lv);
    lv.scale = dpi_scale_of(mon);
    lv.keep = true;
    lv.focus = LV_OK;
    lv.hot = lv.down = -1;
    lv_palette();

    LOGFONTW lf = {0};
    lstrcpynW(lf.lfFaceName, T(FONT), LF_FACESIZE);
    lf.lfQuality = CLEARTYPE_QUALITY;
    lf.lfHeight = -lv_dip(14);
    lf.lfWeight = FW_NORMAL;
    lv.body = CreateFontIndirectW(&lf);
    lf.lfWeight = FW_SEMIBOLD;
    lv.bold = CreateFontIndirectW(&lf);

    int pad = lv_dip(22), side = lv_dip(36), gap = lv_dip(14), cb_sz = lv_dip(16), cb_gap = lv_dip(8);
    int bh = lv_dip(32), bgap = lv_dip(10);
    int width = lv_dip(340);
    int btn_w[2] = {lv_dip(84), lv_dip(84)};
    int ask_h = lv_dip(20), chk_w = lv_dip(120), chk_h = lv_dip(18);
    HDC dc = GetDC(owner);
    if (dc) {
        HGDIOBJ old = SelectObject(dc, lv.bold);
        for (int i = 0; i < 2; i++) {
            SelectObject(dc, i == LV_OK ? lv.bold : lv.body);
            RECT t = {0};
            DrawTextW(dc, i == LV_OK ? T(LEAVE_YES) : T(O_CANCEL_BTN), -1, &t, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
            btn_w[i] = MAXI(lv_dip(84), t.right + lv_dip(32));
        }
        RECT ct = {0};
        SelectObject(dc, lv.body);
        DrawTextW(dc, T(LEAVE_KEEP), -1, &ct, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        chk_w = ct.right;
        chk_h = MAXI(cb_sz, ct.bottom);

        int min_w = MAXI(width, pad * 2 + side + gap + cb_sz + cb_gap + chk_w + lv_dip(8));
        min_w = MAXI(min_w, pad * 2 + btn_w[0] + btn_w[1] + bgap);
        int max_w = MAXI(lv_dip(240), (work.right - work.left) - lv_dip(32));
        width = MINI(min_w, max_w);

        RECT ask_rc = {0, 0, MAXI(1, width - pad * 2 - side - gap), 0};
        SelectObject(dc, lv.bold);
        DrawTextW(dc, T(LEAVE_ASK), -1, &ask_rc, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        ask_h = MAXI(ask_rc.bottom, lv_dip(20));
        SelectObject(dc, old);
        ReleaseDC(owner, dc);
    }

    int text_x = pad + side + gap;
    int chk_row_h = chk_h + lv_dip(6);
    int content_h = ask_h + lv_dip(10) + chk_row_h;
    int block_h = MAXI(side, content_h);
    int height = pad + block_h + lv_dip(20) + bh + pad;

    lv.icon = (RECT){pad, pad, pad + side, pad + side};
    lv.ask = (RECT){text_x, pad, width - pad, pad + ask_h};
    int chk_top = pad + ask_h + lv_dip(10);
    int cb_top = chk_top + (chk_row_h - cb_sz) / 2;
    lv.check_box = (RECT){text_x, cb_top, text_x + cb_sz, cb_top + cb_sz};
    lv.check_text = (RECT){text_x + cb_sz + cb_gap, chk_top, width - pad, chk_top + chk_row_h};
    lv.check_row = (RECT){text_x - lv_dip(2), chk_top, MINI(width - pad, text_x + cb_sz + cb_gap + chk_w + lv_dip(6)),
                          chk_top + chk_row_h};

    int btop = height - pad - bh, bright = width - pad;
    for (int i = 0; i < 2; i++) {
        lv.button[i] = (RECT){bright - btn_w[i], btop, bright, btop + bh};
        bright -= btn_w[i] + bgap;
    }

    int margin = lv_dip(8);
    int x = CLAMPI(pt.x - width / 2, work.left + margin, MAXI(work.left + margin, work.right - width - margin));
    int y = CLAMPI(pt.y - height / 2, work.top + margin, MAXI(work.top + margin, work.bottom - height - margin));

    HWND w = CreateWindowExW(WS_EX_TOOLWINDOW, LEAVE_CLASS, L"CapGo", WS_POPUP, x, y, width, height, owner, NULL, D.inst, NULL);
    if (!w) {
        if (lv.body) DeleteObject(lv.body);
        if (lv.bold) DeleteObject(lv.bold);
        return (int)lang_dialog_box(D.inst, IDD_LEAVE, owner, leave_fallback_proc);
    }
    DWORD round = 2; /* DWMWCP_ROUND */
    lv.border = FAILED(DwmSetWindowAttribute(w, 33, &round, sizeof round)) || lv.high;
    BOOL use_dark = lv.dark;
    DwmSetWindowAttribute(w, 20, &use_dark, sizeof use_dark);

    bool owner_enabled = owner && IsWindowEnabled(owner);
    if (owner_enabled)
        EnableWindow(owner, FALSE);
    ShowWindow(w, SW_SHOW);
    SetForegroundWindow(w);
    MSG msg;
    while (!lv.result) {
        BOOL got = GetMessageW(&msg, NULL, 0, 0);
        if (got <= 0) {
            if (!got)
                PostQuitMessage((int)msg.wParam);
            lv.result = IDCANCEL;
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    int res = lv.result;
    bool keep = lv.keep;
    if (owner_enabled && IsWindow(owner))
        EnableWindow(owner, TRUE); /* first, so owner keeps focus cleanly */
    if (IsWindow(w))
        DestroyWindow(w);
    if (lv.body)
        DeleteObject(lv.body);
    if (lv.bold)
        DeleteObject(lv.bold);
    lv.body = lv.bold = NULL;
    if (!keep) { /* not again: for this run, and into the file */
        D.cfg.exit_ask = false;
        config_set_exit_ask(false);
    }
    if (res != IDOK && owner && IsWindow(owner) && IsWindowVisible(owner))
        SetForegroundWindow(owner);
    return res;
}

/* May a capture that holds something be left? Asked above owner while the settings want it
 * (exit_ask, unless open_capture is enabled); the question has a box that switches it off. */
bool leave_ok(HWND owner)
{
    if (!D.cfg.exit_ask || D.cfg.open_capture)
        return true;
    if (D.asking)
        return false; /* it is being asked: that answer decides */
    D.asking = true;
    bool go = leave_popup(owner) == IDOK;
    D.asking = false;
    return go;
}

/* The user leaves the capture: Esc, the close button. With a selection made there is work to lose. */
void ov_leave(void)
{
    if (*(int32_t *)(O + OV_PHASE) == PH_EDIT && !leave_ok(*(HWND *)(O + OV_HWND)))
        return;
    ov_cancel();
}

/* ---- the selection's position and size ----------------------------------------------------- */

static const short kPresets[][2] = {{1920, 1080}, {1600, 900}, {1280, 720}, {1080, 1080},
                                    {1024, 768},  {800, 600},  {640, 480}};
static int g_size[4]; /* x, y, w, h on the screen: the dialog's start, and what it was confirmed with */

/* A number typed into the dialog, with spaces around it and a minus sign. Past a million it is a million, which the
 * clamp makes what fits. False when there is none. */
static bool size_num(const WCHAR *s, int *v)
{
    while (*s == L' ')
        s++;
    bool neg = *s == L'-';
    if (neg)
        s++;
    if (*s < L'0' || *s > L'9')
        return false;
    int x = 0;
    while (*s >= L'0' && *s <= L'9') {
        x = x * 10 + (*s++ - L'0');
        if (x > 1000000)
            x = 1000000;
    }
    while (*s == L' ')
        s++;
    if (*s)
        return false;
    *v = neg ? -x : x;
    return true;
}

/* x, y, w, h on the screen, as `capture --rect` takes them, as a selection of the overlay, which covers vw x vh from
 * vx, vy: at least 1 x 1 as the handles leave it, at most all of it, and moved back where it reaches past an edge. */
static RECT size_clamp(const int *v, int vx, int vy, int vw, int vh)
{
    int w = v[2] < 1 ? 1 : v[2] > vw ? vw : v[2];
    int h = v[3] < 1 ? 1 : v[3] > vh ? vh : v[3];
    int x = v[0] - vx, y = v[1] - vy;
    x = x < 0 ? 0 : x > vw - w ? vw - w : x;
    y = y < 0 ? 0 : y > vh - h ? vh - h : y;
    return (RECT){x, y, x + w, y + h};
}

static INT_PTR CALLBACK size_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    static const int ids[4] = {IDC_SZ_X, IDC_SZ_Y, IDC_SZ_W, IDC_SZ_H};
    WCHAR t[24];
    (void)lp;
    switch (m) {
    case WM_INITDIALOG:
        SetWindowTextW(h, T(SC_SIZE));
        SetDlgItemTextW(h, IDC_SZ_POS, T(SZ_POS));
        SetDlgItemTextW(h, IDC_SZ_SIZE, T(SZ_SIZE));
        SetDlgItemTextW(h, IDC_SZ_BY, L"\x00D7");
        SetDlgItemTextW(h, IDC_SZ_PRESET_LABEL, T(SZ_PRESET));
        SetDlgItemTextW(h, IDOK, T(OK_BTN));
        SetDlgItemTextW(h, IDCANCEL, T(O_CANCEL_BTN));
        for (int i = 0; i < 4; i++)
            SetDlgItemInt(h, ids[i], (UINT)g_size[i], TRUE);
        for (int i = 0; i < COUNTOF(kPresets); i++) {
            wsprintfW(t, L"%d \x00D7 %d", kPresets[i][0], kPresets[i][1]);
            SendDlgItemMessageW(h, IDC_SZ_PRESET, CB_ADDSTRING, 0, (LPARAM)t);
        }
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDC_SZ_PRESET && HIWORD(wp) == CBN_SELCHANGE) { /* its width and height; the place stays */
            int i = (int)SendDlgItemMessageW(h, IDC_SZ_PRESET, CB_GETCURSEL, 0, 0);
            if (i >= 0 && i < COUNTOF(kPresets)) {
                SetDlgItemInt(h, IDC_SZ_W, (UINT)kPresets[i][0], FALSE);
                SetDlgItemInt(h, IDC_SZ_H, (UINT)kPresets[i][1], FALSE);
            }
            return TRUE;
        }
        if (LOWORD(wp) == IDOK) /* a box without a number keeps what it had */
            for (int i = 0; i < 4; i++) {
                GetDlgItemTextW(h, ids[i], t, COUNTOF(t));
                size_num(t, &g_size[i]);
            }
        if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) {
            EndDialog(h, LOWORD(wp));
            return TRUE;
        }
        break;
    }
    return FALSE;
}

/* The capture's dialog for the selection's position and size (Ctrl+R, a click on the size label), above the overlay.
 * It starts from the selection; while choosing, from the window in the highlight, else the monitor under the cursor.
 * True when it is confirmed: r is then the selection, in the overlay's coordinates, for the overlay to take. */
bool size_ask(RECT *r)
{
    const Shot *sh = (const Shot *)(O + OV_SHOT);
    const RECT *hl = (const RECT *)(O + OV_HL);
    if (D.asking)
        return false;
    if (*(int32_t *)(O + OV_PHASE) == PH_EDIT) {
        *r = *(const RECT *)(O + OV_SEL);
    } else if (hl->right > hl->left && hl->bottom > hl->top) {
        *r = *hl;
    } else {
        POINT at = *(const POINT *)(O + OV_CUR);
        MONITORINFO mi = {sizeof mi};
        at.x += sh->vx, at.y += sh->vy;
        GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &mi);
        *r = mi.rcMonitor;
        OffsetRect(r, -sh->vx, -sh->vy);
    }
    g_size[0] = sh->vx + r->left, g_size[1] = sh->vy + r->top;
    g_size[2] = r->right - r->left, g_size[3] = r->bottom - r->top;
    D.asking = true; /* the hotkeys wait for it, as for the question before leaving */
    bool ok = lang_dialog_box(D.inst, IDD_SIZE, *(HWND *)(O + OV_HWND), size_proc) == IDOK;
    D.asking = false;
    if (!ok || !ov_active())
        return false;
    *r = size_clamp(g_size, sh->vx, sh->vy, sh->vw, sh->vh);
    return true;
}

/* ---- the tray menu ------------------------------------------------------------------------- */

enum {
    TM_CAPTURE = 1,
    TM_PIN,
    TM_PICK,
    TM_RECORD,
    TM_RULER,
    TM_EDGE_RULER,
    TM_EDGE_CROSS,
    TM_TOGGLE,
    TM_CLOSE_PINS,
    TM_DISABLE_HK,
    TM_SETTINGS,
    TM_HELP,
    TM_EXIT,
    TM_REC_PAUSE,
    TM_REC_RESUME,
    TM_REC_END,
    TM_TRANSLATE,
    TM_TRANSLATE_CLIP,
    TM_TRANSLATE_CAPTURE,
    TM_PRIVACY,
    TM_SHELF_TOGGLE,
    TM_SHELF_ADD
};

#define TIMER_TRAY_RECORD 8
static int tray_menu_rec_state = -1;

static int tray_rec_state(HWND recorder)
{
    DWORD_PTR state = REC_IDLE;
    if (recorder)
        SendMessageTimeoutW(recorder, REC_WM_STATE, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 100, &state);
    return (int)state;
}

static void menu_item(HMENU m, UINT id, const WCHAR *text, int hk, bool enabled)
{
    WCHAR t[96];
    if (hk && D.hk[hk].vk)
        wsprintfW(t, L"%s\t%s", text, D.hk[hk].text);
    else
        lstrcpynW(t, text, COUNTOF(t));
    AppendMenuW(m, MF_STRING | (enabled ? 0 : MF_GRAYED), id, t);
}

/* The edge ruler's two items, ticked while shown. Not in tray_menu itself: daemon_proc takes that in whole, and
 * these would keep values in one more register there, saved on the way to the capture key too. */
static __attribute__((noinline)) void menu_edge_items(HMENU m)
{
    AppendMenuW(m, MF_STRING | (edge_ruler_visible() ? MF_CHECKED : 0), TM_EDGE_RULER, T(SC_EDGE_RULER));
    AppendMenuW(m, MF_STRING | (edge_ruler_cross_visible() ? MF_CHECKED : 0), TM_EDGE_CROSS, T(SC_EDGE_CROSS));
}

static HMENU tray_build_menu(HWND *recorder_out, int *state_out)
{
    HMENU m = CreatePopupMenu();
    if (!m)
        return NULL;
    menu_item(m, TM_CAPTURE, T(M_CAPTURE), HK_CAPTURE, true);
    menu_item(m, TM_PRIVACY, T(PRIVACY_CAPTURE), 0, true);
    menu_item(m, TM_PIN, T(M_PIN), HK_PIN, true);
    menu_item(m, TM_PICK, T(SC_PICKER), HK_PICK, true);
    menu_item(m, TM_RECORD, T(SC_REC), HK_RECORD, !g_rec_busy);
    HWND recorder = g_rec_busy ? FindWindowW(REC_CLASS, NULL) : NULL;
    int state = tray_rec_state(recorder);
    *recorder_out = recorder;
    *state_out = state;
    if (state != REC_IDLE) {
        bool paused = state == REC_ON_PAUSE;
        menu_item(m, paused ? TM_REC_RESUME : TM_REC_PAUSE, paused ? T(REC_TRAY_RESUME) : T(REC_TRAY_PAUSE), 0, true);
        menu_item(m, TM_REC_END, T(REC_TRAY_END), 0, true);
    }
    HMENU rulers = CreatePopupMenu();
    if (rulers) {
        menu_item(rulers, TM_RULER, T(SC_RULER), 0, true);
        menu_edge_items(rulers);
        if (!AppendMenuW(m, MF_POPUP, (UINT_PTR)rulers, T(SC_RULER)))
            DestroyMenu(rulers);
    }
    if (pin_count()) {
        HMENU pins = CreatePopupMenu();
        if (pins) {
            menu_item(pins, TM_TOGGLE, pin_any_visible() ? T(M_HIDE_PINS) : T(M_SHOW_PINS), HK_TOGGLE, true);
            menu_item(pins, TM_CLOSE_PINS, T(M_CLOSE_PINS), 0, true);
            if (!AppendMenuW(m, MF_POPUP, (UINT_PTR)pins, T(TRAY_PINS)))
                DestroyMenu(pins);
        }
    }
    if (D.cfg.shelf_enabled) {
        HMENU shelf = CreatePopupMenu();
        if (shelf) {
            menu_item(shelf, TM_SHELF_TOGGLE, T(M_SHELF_TOGGLE), HK_SHELF_TOGGLE, true);
            menu_item(shelf, TM_SHELF_ADD, T(M_SHELF_ADD), HK_SHELF_ADD, true);
            if (!AppendMenuW(m, MF_POPUP, (UINT_PTR)shelf, T(P_SHELF_HEAD)))
                DestroyMenu(shelf);
        }
    }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    menu_item(m, TM_TRANSLATE, T(TR_TRANSLATE), HK_TRANSLATE, true);
    menu_item(m, TM_TRANSLATE_CLIP, T(TR_CLIPBOARD), HK_TRANSLATE_CLIP, true);
    menu_item(m, TM_TRANSLATE_CAPTURE, T(TR_CAPTURE), HK_TRANSLATE_CAPTURE, true);
    menu_item(m, TM_SETTINGS, T(M_SETTINGS), 0, true);
    menu_item(m, TM_HELP, T(M_HELP), 0, true);
    AppendMenuW(m, MF_STRING | (D.hk_disabled ? MF_CHECKED : 0), TM_DISABLE_HK, T(M_DISABLE_HK));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    menu_item(m, TM_EXIT, T(M_EXIT), 0, true);
    SetMenuDefaultItem(m, TM_CAPTURE, FALSE); /* bold: what a left click does */
    return m;
}

static void tray_menu(POINT at)
{
    if (tray_menu_rec_state != -1)
        return;
    HWND recorder = NULL;
    int state = REC_IDLE;
    HMENU m = tray_build_menu(&recorder, &state);
    if (!m)
        return;
    SetForegroundWindow(D.hwnd);              /* so the menu closes when clicking elsewhere */
    UINT align = GetSystemMetrics(SM_MENUDROPALIGNMENT) ? TPM_RIGHTALIGN : TPM_LEFTALIGN;
    tray_menu_rec_state = state;
    SetTimer(D.hwnd, TIMER_TRAY_RECORD, 150, NULL);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON | align | TPM_BOTTOMALIGN, at.x, at.y,
                             0, D.hwnd, NULL);
    KillTimer(D.hwnd, TIMER_TRAY_RECORD);
    tray_menu_rec_state = -1;
    PostMessageW(D.hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    switch (cmd) {
    case TM_PRIVACY:
        SetTimer(D.hwnd, TIMER_MENU_PRIVACY, 200, NULL);
        break;
    case TM_CAPTURE: /* let the menu's fade-out finish so it is not in the screenshot */
        SetTimer(D.hwnd, TIMER_MENU_CAPTURE, 200, NULL);
        break;
    case TM_PIN:
        pin_clipboard();
        break;
    case TM_PICK:
        if (!ov_active())
            ov_begin_pick();
        break;
    case TM_RECORD:
        if (!ov_active() && !g_rec_busy)
            ov_begin_record();
        break;
    case TM_REC_PAUSE:
    case TM_REC_RESUME:
    case TM_REC_END:
        if (recorder && recorder == FindWindowW(REC_CLASS, NULL) && tray_rec_state(recorder) != REC_IDLE)
            PostMessageW(recorder, REC_WM_CONTROL,
                         cmd == TM_REC_END ? REC_CTL_END : cmd == TM_REC_PAUSE ? REC_CTL_PAUSE : REC_CTL_RESUME, 0);
        break;
    case TM_RULER:
        if (!ov_active())
            ov_begin_ruler();
        break;
    case TM_EDGE_RULER:
        edge_ruler_toggle();
        break;
    case TM_EDGE_CROSS:
        edge_ruler_cross_toggle();
        break;
    case TM_TOGGLE:
        pin_toggle_all();
        break;
    case TM_CLOSE_PINS:
        pin_close_all();
        break;
    case TM_SHELF_TOGGLE:
        shelf_toggle(D.cfg.shelf_enabled, D.cfg.shelf_max_items, D.cfg.theme);
        break;
    case TM_SHELF_ADD:
        if (D.cfg.shelf_enabled) {
            Img im;
            if (clip_get_image(D.hwnd, &im, false) == EXIT_OK) {
                shelf_add_pixels(im.px, im.w, im.w, im.h, true, true, D.cfg.shelf_max_items, D.cfg.theme);
                img_destroy(&im);
            } else {
                MessageBeep(MB_ICONWARNING);
            }
        }
        break;
    case TM_DISABLE_HK:
        D.hk_disabled = !D.hk_disabled;
        for (int id = 1; id < HK_COUNT; id++)
            hotkey_apply(id, D.hk[id].mod, D.hk[id].vk);
        tray_refresh_tip();
        watch_apply();
        break;
    case TM_TRANSLATE:
        translate_launch(false);
        break;
    case TM_TRANSLATE_CLIP:
        translate_launch(true);
        break;
    case TM_TRANSLATE_CAPTURE:
        ocr_capture_mode(3);
        break;
    case TM_SETTINGS:
        settings_open(NULL);
        break;
    case TM_HELP:
        run_helper(L" --shortcuts", false);
        break;
    case TM_EXIT:
        PostMessageW(D.hwnd, WM_CLOSE, 0, 0);
        break;
    }
}

/* WM_APP_REC_DONE: a recording is over (its file and where to say so in d), or it could not start (failed). */
static __attribute__((noinline)) void rec_message(WPARAM failed, LPARAM lp)
{
    RecDone *d = (RecDone *)lp;
    if (failed) {
        POINT at = {0, 0};
        GetCursorPos(&at);
        notice_corner(T(REC_FAILED), L"", at, 4000);
    } else if (d) {
        if (d->code == 0) {
            notice_record_saved(d->path, d->duration_ms, d->at);
        } else if (d->code != EXIT_CANCELLED) {
            DeleteFileW(d->path); /* a helper that crashed can leave it half written */
            notice_corner(T(REC_FAILED), L"", d->at, 4000);
        }
        mem_free(d);
    }
    if (D.once && (failed || d)) /* a once process: the notice is seen before the process goes */
        notice_wait();
    InterlockedExchange(&g_rec_busy, 0);
    once_check();
}

static LRESULT CALLBACK daemon_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == D.wm_taskbar && m) { /* Explorer restarted: the icon is gone */
        D.tray_on = false;
        if (D.cfg.tray)
            tray_add();
        return 0;
    }
    switch (m) {
    case WM_APP_TRAY:
        switch (LOWORD(lp)) {
        case WM_MOUSEMOVE: /* the mouse over the icon */
            hotkeys_retry();
            break;
        case NIN_SELECT:
        case NIN_KEYSELECT:
            if (!ov_active())
                ov_begin();
            break;
        case WM_CONTEXTMENU: {
            POINT at = {GET_X_LPARAM(wp), GET_Y_LPARAM(wp)};
            tray_menu(at);
            break;
        }
        case NIN_BALLOONUSERCLICK: /* the "new version" balloon was clicked */
            settings_open(L"update");
            break;
        }
        return 0;
    case WM_TIMER:
        if (wp == TIMER_TRAY_RECORD) {
            HWND recorder = g_rec_busy ? FindWindowW(REC_CLASS, NULL) : NULL;
            if (tray_menu_rec_state != -1 && tray_rec_state(recorder) != tray_menu_rec_state)
                EndMenu();
            return 0;
        }
        if (wp == TIMER_MENU_PRIVACY) {
            KillTimer(h, TIMER_MENU_PRIVACY);
            ocr_capture_mode(4);
        } else if (wp == TIMER_MENU_CAPTURE) {
            KillTimer(h, TIMER_MENU_CAPTURE);
            if (!ov_active())
                ov_begin();
        } else if (wp == TIMER_UPDATE) { /* the check runs in its own process */
            SetTimer(h, TIMER_UPDATE, UPDATE_EVERY_MS, NULL);
            if (D.cfg.auto_update && D.cfg.tray)
                run_helper(L" --update-check", true);
        } else if (wp == TIMER_THEME) {
            theme_apply();
        } else if (wp == TIMER_FRONT) {
            front_look(NULL);
            if (D.aside != 2)
                KillTimer(h, TIMER_FRONT);
        }
        return 0;
    case WM_SETTINGCHANGE: /* Windows went dark or light */
        if (lp && !lstrcmpW((const WCHAR *)lp, L"ImmersiveColorSet")) {
            theme_apply();
            shelf_sync_config(D.cfg.shelf_enabled, D.cfg.shelf_max_items, D.cfg.theme, D.once);
        }
        return 0;
    case WM_APP_OCR_AVAILABLE:
        if (ocr_probe_done(wp != 0))
            for (int id = 1; id < HK_COUNT; id++)
                if (id == HK_OCR || id == HK_OCRCOPY || id == HK_TRANSLATE_CAPTURE)
                    hotkey_apply(id, D.cfg.mod[id], D.cfg.vk[id]);
        return 0;
    case WM_APP_PREFERENCES: {
        if (wp == SETTINGS_RELEASE_KEYS) {
            release_hotkeys();
            return 0;
        }
        if (wp == SETTINGS_RELOAD) {
            reload();
        } else if (wp == SETTINGS_TOOLBAR) {
            if (!settings_read_toolbar(&D.cfg.toolbar, (uint64_t)lp))
                return 0;
        } else if (wp == SETTINGS_TOOLBAR_ACTIONS) {
            if (!settings_read_toolbar_actions(&D.cfg.toolbar, (uint64_t)lp))
                return 0;
        } else if (wp == SETTINGS_TOOLBAR_MORE) {
            if (!settings_read_toolbar_more(&D.cfg.toolbar, (uint64_t)lp))
                return 0;
        } else if (wp == SETTINGS_TOOLBAR_KEY) {
            if (!toolbar_unpack_key(&D.cfg.toolbar, (uint64_t)lp))
                return 0;
        } else if (wp != SETTINGS_QUERY_KEYS) {
            int id = (int)wp;
            bool on = lp != 0;
            if (D.once && (id == IDC_TRAY || id == IDC_HK_FULLSCREEN))
                on = false;
            if (!settings_set_switch(&D.cfg, id, on))
                return 0;
            if (id == IDC_DEBUG_LOG) {
                log_sync(on);
                LOGF("cfg", "debug_log switched on=%d", on);
            }
            if (id == IDC_PIN_TOP)
                pin_top_all(on);
            if (id == IDC_PIN_FRAME)
                pin_set_frame(on);
            if (id == IDC_SHELF_ENABLED) {
                pin_set_shelf(D.cfg.shelf_enabled, D.cfg.shelf_max_items, D.cfg.theme);
                hotkey_apply(HK_SHELF_TOGGLE, D.hk[HK_SHELF_TOGGLE].mod, D.hk[HK_SHELF_TOGGLE].vk);
                hotkey_apply(HK_SHELF_ADD, D.hk[HK_SHELF_ADD].mod, D.hk[HK_SHELF_ADD].vk);
                shelf_sync_config(D.cfg.shelf_enabled, D.cfg.shelf_max_items, D.cfg.theme, D.once);
                watch_apply();
            }
            if (id == IDC_TRAY) {
                if (on) tray_add();
                else tray_remove();
            }
            if (id == IDC_TRAY || id == IDC_U_AUTO)
                update_schedule(&D.cfg);
            if (id == IDC_HK_FULLSCREEN)
                watch_apply();
        }
        _Static_assert(2 * (HK_COUNT - 1) < sizeof(LRESULT) * 8, "hotkey states fit in the reply");
        LRESULT states = 0;
        for (int id = HK_COUNT - 1; id >= 1; id--)
            states = (states << 2) | hotkey_state(id);
        return states;
    }
    case WM_APP_SETTINGS_DONE:
        settings_done();
        return 0;
    case WM_APP_ALSO_FAILED:
        also_failed();
        return 0;
    case WM_APP_CAPTURE_END: /* what the capture began in the message that closed it is done (0), or something else (1) */
        LOGF("main", "capture_end wp=%d K.phase=%d once=%d busy=%d", (int)wp, K.phase, D.once, once_busy());
        if (K.phase == CAP_CLOSED && !wp)
            capture_end(K.how, NULL, 0, 0);
        if (D.once && !once_busy()) /* a once process: nothing is left */
            SendMessageW(h, WM_CLOSE, 0, 0);
        return 0;
    case WM_HOTKEY:
        LOGF("hk", "id=%d ov_active=%d asking=%d", (int)wp, ov_active(), D.asking);
        if (wp == HK_CAPTURE) {
            if (!ov_active())
                ov_begin();
        } else if (D.asking) { /* a capture is waiting for its answer: nothing else happens to it */
        } else if (wp == HK_COPY) {
            if (!ov_active()) {
                ov_auto_copy = 1;
                if (!ov_begin())
                    ov_auto_copy = 0;
            }
        } else if (wp == HK_QUICK) {
            quick_capture();
        } else if (wp == HK_PIN) {
            if (ov_active())
                ov_pin_hotkey();
            else
                pin_clipboard();
        } else if (wp == HK_TOGGLE) {
            pin_toggle_all();
        } else if (wp == HK_PICK) {
            if (!ov_active())
                ov_begin_pick();
        } else if (wp == HK_RECORD) {
            if (g_rec_busy) {
                HWND rw = FindWindowW(REC_CLASS, NULL);
                if (rw)
                    PostMessageW(rw, REC_WM_STOP, 0, 0);
            } else if (!ov_active()) {
                ov_begin_record();
            }
        } else if (wp == HK_OCR || wp == HK_OCRCOPY) {
            ocr_capture(wp == HK_OCRCOPY);
        } else if (wp == HK_TRANSLATE || wp == HK_TRANSLATE_CLIP) {
            translate_launch(wp == HK_TRANSLATE_CLIP);
        } else if (wp == HK_TRANSLATE_CAPTURE) {
            ocr_capture_mode(3);
        } else if (wp == HK_SHELF_TOGGLE) {
            shelf_toggle(D.cfg.shelf_enabled, D.cfg.shelf_max_items, D.cfg.theme);
        } else if (wp == HK_SHELF_ADD) {
            if (D.cfg.shelf_enabled) {
                Img im;
                if (clip_get_image(D.hwnd, &im, false) == EXIT_OK) {
                    shelf_add_pixels(im.px, im.w, im.w, im.h, true, true, D.cfg.shelf_max_items, D.cfg.theme);
                    img_destroy(&im);
                } else {
                    MessageBeep(MB_ICONWARNING);
                }
            }
        }
        return 0;
    case WM_APP_OCR_THEN:
        ocr_then((int)wp);
        return 0;
    case WM_COPYDATA:
        return ipc_handle(h, (HWND)wp, (const COPYDATASTRUCT *)lp);
    case WM_APP_GPU_READY:
        gpu_ready((void *)lp);
        return 0;
    case WM_DISPLAYCHANGE:
        gpu_display_changed();
        edge_ruler_refresh();
        if (D.cfg.block_fullscreen) /* a game that takes its screen often changes the display mode */
            front_check(NULL);
        return 0;
    case WM_CLOSE:
        LOGF("main", "WM_CLOSE once=%d K.phase=%d", D.once, K.phase);
        ov_cancel();
        scroll_edit_close();
        long_cancel();
        pin_close_all();
        shelf_shutdown();
        edge_ruler_hide();
        ipc_close(ipc_find_dialog(SHORTCUTS_MARK)); /* its windows go with it */
        ipc_close(ipc_find_dialog(SETTINGS_MARK));
        HWND translation = NULL;
        while ((translation = FindWindowExW(NULL, translation, TRANSLATE_CLASS, NULL)) != NULL)
            PostMessageW(translation, WM_CLOSE, 0, 0);
        tray_remove();
        for (int id = 1; id < HK_COUNT; id++)
            UnregisterHotKey(h, id);
        gpu_stop();
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    /* not a case of the switch: more cases there change the order of its tests, and put some before the capture key */
    if (m == WM_APP_REC_DONE) {
        rec_message(wp, lp);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

/* Started with the rights of an administrator, more than the user's programs have? */
static bool elevated(void)
{
    typedef BOOL(WINAPI *PFN_GetTokenInformation)(HANDLE, TOKEN_INFORMATION_CLASS, void *, DWORD, DWORD *);
    PFN_GetTokenInformation get = (PFN_GetTokenInformation)(void *)kernelbase("GetTokenInformation");
    TOKEN_ELEVATION e = {0};
    DWORD n;
    return get && get(GetCurrentProcessToken(), TokenElevation, &e, sizeof e, &n) && e.TokenIsElevated;
}

/* open: 1 a capture right away, 2 the preferences (opened by hand, see wWinMain) */
static int daemon_main(HINSTANCE inst, int argc, WCHAR **argv, bool from_cli, int open)
{
    D.inst = inst;
    WCHAR cwd[MAX_PATH * 2];
    if (!GetCurrentDirectoryW(COUNTOF(cwd), cwd))
        cwd[0] = 0;

    /* Wake up fast: above-normal priority, and never put into EcoQoS/efficiency mode.
     * Both cost nothing while idle because the thread sleeps in GetMessage. */
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
#ifdef PROCESS_POWER_THROTTLING_CURRENT_VERSION
    PROCESS_POWER_THROTTLING_STATE pt = {PROCESS_POWER_THROTTLING_CURRENT_VERSION,
                                         PROCESS_POWER_THROTTLING_EXECUTION_SPEED, 0};
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &pt, sizeof pt);
#endif
    /* A folder on a card reader without its card fails quietly instead of with Windows' "no disk" box,
     * here and in the helpers, which take this over. */
    SetErrorMode(SEM_FAILCRITICALERRORS);
    /* Do not keep the caller's directory locked. */
    WCHAR exe_dir[MAX_PATH];
    if (GetModuleFileNameW(NULL, exe_dir, MAX_PATH)) {
        WCHAR *sl = wcsrchr(exe_dir, L'\\');
        if (sl) {
            *sl = 0;
            SetCurrentDirectoryW(exe_dir);
            /* left by an update that had to move running files aside */
            WIN32_FIND_DATAW fd;
            HANDLE fh = FindFirstFileW(L"CapGo.*.old", &fd);
            if (fh != INVALID_HANDLE_VALUE) {
                do
                    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                        DeleteFileW(fd.cFileName);
                while (FindNextFileW(fh, &fd));
                FindClose(fh);
            }
        }
    }

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = daemon_proc;
    wc.hInstance = inst;
    wc.lpszClassName = DAEMON_CLASS;
    if (!RegisterClassW(&wc))
        return EXIT_FAIL;
    D.hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, DAEMON_CLASS, L"CapGo", WS_POPUP, 0, 0, 0, 0, NULL, NULL, inst, NULL);
    if (!D.hwnd)
        return EXIT_FAIL;
    /* Commands from programs with fewer rights only when this one runs as administrator, so that the user's
     * own programs, CapGo.com among them, still reach it. Else Windows keeps those programs out. */
    if (elevated()) {
        ChangeWindowMessageFilterEx(D.hwnd, WM_COPYDATA, MSGFLT_ALLOW, NULL);
        ChangeWindowMessageFilterEx(D.hwnd, WM_APP_PREFERENCES, MSGFLT_ALLOW, NULL);
    }
    D.wm_taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    ChangeWindowMessageFilterEx(D.hwnd, D.wm_taskbar, MSGFLT_ALLOW, NULL);
    ocr_refresh(D.hwnd);
    if (!ov_init(inst, D.hwnd) || !pin_init(inst, D.hwnd))
        return EXIT_FAIL;

    /* Settings: defaults, then CapGo.ini, then command-line start options
     * (lenient here: invalid ones are reported by the CLI's own start call). */
    bool start = argc == 0 || arg_eq(argv[0], L"start") || argv[0][0] == L'-';
    StartOpts so = {0};
    if (start) {
        WCHAR *tmp[66];
        int tc = 0;
        tmp[tc++] = L"start";
        for (int i = argc > 0 && arg_eq(argv[0], L"start") ? 1 : 0; i < argc && tc < 66; i++)
            tmp[tc++] = argv[i];
        if (!start_opts_parse(tc, tmp, &so, NULL))
            memset(&so, 0, sizeof so);
    }
    Config c;
    config_load(&c);
    for (int id = 1; id < HK_COUNT; id++)
        if (so.set[id]) {
            c.mod[id] = so.mod[id];
            c.vk[id] = so.vk[id];
        }
    if (so.backend)
        c.gdi = so.backend == 2;
    apply_config(&c, true);
    LOGF("main", "start once=%d open=%d from_cli=%d hk_cap_ok=%d", D.once, open, from_cli, D.hk[HK_CAPTURE].ok);

    if (!from_cli && !hotkeys_ok()) {
        Str msg = {0};
        str_add(&msg, T(HK_WARN_1));
        status_text(&msg);
        str_add(&msg, T(HK_WARN_2));
        MessageBoxW(NULL, msg.p, L"CapGo", MB_OK | MB_ICONWARNING);
        str_free(&msg);
    }
    if (open == 1)
        open_capture();
    else if (open == 2)
        settings_open(NULL);
    if (!start) { /* e.g. `CapGo.exe capture` or `CapGo.exe pin a.png` */
        Str out = {0};
        int code = cmd_run(argc, argv, cwd, &out);
        if (code && out.n && !from_cli)
            MessageBoxW(NULL, out.p, L"CapGo", MB_OK | MB_ICONWARNING);
        str_free(&out);
    }
    if (!from_cli) /* CapGo.com's command is on its way */
        once_check();

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return EXIT_OK;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show)
{
    (void)prev;
    (void)cmdline;
    (void)show;
    int argc;
    WCHAR **argv = cmdline_split(GetCommandLineW(), &argc);
    if (!argv)
        return EXIT_FAIL;
    lang_init(NULL); /* every mode below talks to the user */
    if (argc > 1 && arg_eq(argv[1], L"--save-dialog"))
        return save_dialog_helper(argc, argv);
    if (argc > 1 && arg_eq(argv[1], L"--settings"))
        return settings_main(inst, argc > 2 ? argv[2] : NULL);
    if (argc == 3 && arg_eq(argv[1], L"--translate-offline"))
        return tr_offline_helper(argv[2]);
    if (argc > 1 && arg_eq(argv[1], L"--translate"))
        return translate_main(inst, argc == 3 && arg_eq(argv[2], L"--clipboard"));
    if (argc > 1 && arg_eq(argv[1], L"--shortcuts"))
        return shortcuts_main(inst);
    if (argc > 1 && arg_eq(argv[1], L"--update-check"))
        return update_check_main();
    if (argc == 2 && arg_eq(argv[1], L"--ocr-probe")) return ocr_system_probe() ? EXIT_OK : EXIT_FAIL;
    if (argc > 1 && (arg_eq(argv[1], L"--ocr") || arg_eq(argv[1], L"--ocr-file") || arg_eq(argv[1], L"--ocr-check") || arg_eq(argv[1], L"--privacy-file")))
        return ocr_helper(argc, argv);
    if (argc > 2 && arg_eq(argv[1], L"--quick-save"))
        return quick_save(argv[2]);
    if (argc > 1 && arg_eq(argv[1], L"--record"))
        return rec_main(argc, argv);
    if (argc > 1 && arg_eq(argv[1], L"--record-cli"))
        return rec_cli_main(argc, argv);
    if (argc > 1 && arg_eq(argv[1], L"--record-test"))
        return rec_test_main(argc, argv);
    if (argc > 1 && arg_eq(argv[1], L"--annotate"))
        return annotate_cli_main(argc, argv);
    if (argc > 1 && arg_eq(argv[1], L"--scroll-cli"))
        return scroll_cli_main(argc, argv);
    if (argc > 1 && arg_eq(argv[1], L"--shelf"))
        return shelf_main(inst, argc, argv);
    if (argc > 1 && arg_eq(argv[1], L"--uninstall"))
        return uninstall_main(argc > 2 && (arg_eq(argv[2], L"/S") || arg_eq(argv[2], L"-S")));

    bool from_cli = false, once = false;
    WCHAR *av[64];
    int ac = 0;
    for (int i = 1; i < argc; i++) {
        if (arg_eq(argv[i], L"--daemon"))
            from_cli = true;
        else if (arg_eq(argv[i], L"--once")) /* a process that quits when what it was started for is done */
            once = true;
        else if (ac < COUNTOF(av))
            av[ac++] = argv[i];
    }
    /* Opened by hand, without arguments, while the settings say so (not by the Startup folder's shortcut, which
     * keeps it in the tray), or with --once alone: a capture right away, by the CapGo that runs or by this one,
     * which then quits when it is done. Shift held: the preferences instead. */
    int open = 0;
    if (!ac && !from_cli) {
        Config c;
        config_load(&c);
        if (once || (c.open_capture && !from_startup()))
            open = GetAsyncKeyState(VK_SHIFT) < 0 ? 2 : 1;
    }

    HANDLE mutex = CreateMutexW(NULL, FALSE, DAEMON_MUTEX);
    DWORD err = GetLastError();
    if (err == ERROR_ALREADY_EXISTS || (!mutex && err == ERROR_ACCESS_DENIED)) {
        /* Already running, maybe with more rights (its mutex is then not ours to open): act as a client.
         * No arguments: what a second start does (cmd_run, "_again"), or the capture of one opened by hand ("_open"). */
        if (from_cli)
            return EXIT_OK;
        HWND d = NULL;
        for (int i = 0; i < 300 && !(d = ipc_find()); i++)
            Sleep(10);
        if (!d)
            return EXIT_FAIL;
        WCHAR *again[1] = {open == 1 ? L"_open" : L"_again"};
        Str reply = {0};
        int code = ac ? ipc_call(d, ac, av, &reply) : ipc_call(d, 1, again, &reply);
        if (code != 0 && reply.n)
            MessageBoxW(NULL, reply.p, L"CapGo", MB_OK | MB_ICONWARNING);
        str_free(&reply);
        return code < 0 ? EXIT_FAIL : code;
    }
    D.once = once || open;
    int rc = daemon_main(inst, ac, av, from_cli, open);
    if (mutex)
        CloseHandle(mutex);
    return rc;
}
