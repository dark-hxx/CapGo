/* Preferences: upstream sidebar, themed controls and scrolling flow layout,
 * adapted to the fork configuration and recording engine; changes apply immediately.
 *
 * Every change is written to CapGo.ini and the background process is told to
 * apply it. Switch clicks send their saved value without waiting for the daemon.
 * Its reply reports whether each hotkey could be registered. While a hotkey field is
 * recording, the background process releases its hotkeys so the
 * keys reach the field. Runs as its own process; nothing here loads into the
 * background process. */
#include <math.h>
#include "settings.h"
#include "translate.h"
#include <dwmapi.h>
#include "config.h"
#include "draw.h"
#include "image.h"
#include "resource.h"
#include "install.h"
#include "lang.h"
#include "ocr.h"
#include "update.h"
#include "ov_layout.inc"
#include <commctrl.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <windowsx.h>

typedef BOOL(WINAPI *PFN_InitCommonControlsEx)(const INITCOMMONCONTROLSEX *);
typedef HRESULT(WINAPI *PFN_SHGetFolderPathW)(HWND, int, HANDLE, DWORD, LPWSTR);
typedef HINSTANCE(WINAPI *PFN_ShellExecuteW)(HWND, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, INT);

typedef BOOL(WINAPI *PFN_SetWindowSubclass)(HWND, SUBCLASSPROC, UINT_PTR, DWORD_PTR);
typedef LRESULT(WINAPI *PFN_DefSubclassProc)(HWND, UINT, WPARAM, LPARAM);

#define HKM_SETKEY (WM_USER + 10) /* wParam = modifiers, lParam = vk */
#define HKN_BEGIN 1               /* field notifications (WM_COMMAND high word) */
#define HKN_DONE 2

#define WM_APP_UPD_CHECKED (WM_APP + 20)  /* wParam = UpdState */
#define WM_APP_UPD_PROGRESS (WM_APP + 21) /* wParam = percent, or -1 when the size is unknown */
#define WM_APP_UPD_FETCHED (WM_APP + 22)  /* wParam = downloaded */
#define WM_APP_UPD_DONE (WM_APP + 23)     /* wParam = installer exit code */
#define WM_APP_SHOW_PAGE (WM_APP + 24)    /* wParam = page, lParam = begin its download; from a second `--settings <page>` */
#define WM_APP_OCR_PROGRESS (WM_APP + 25) /* wParam = percent */
#define WM_APP_OCR_DONE (WM_APP + 26)     /* wParam = OCR_GET_... */
#define WM_APP_SAVE_FAILED (WM_APP + 27)  /* CapGo.ini could not be written */
#define WM_APP_LAYOUT_PAGES (WM_APP + 28)
#define WM_APP_TR_TEST_DONE (WM_APP + 29)

enum { PG_GENERAL, PG_CAPTURE, PG_TOOLBAR, PG_PIN, PG_RECORD, PG_PICKER, PG_OCR, PG_TRANSLATE, PG_AGENT, PG_HOTKEYS, PG_ABOUT, PG_COUNT };
static const int kTabLabels[PG_COUNT] = {S_TAB_GENERAL, S_TAB_CAPTURE, S_TAB_TOOLBAR, S_G_PINS_GROUP, S_P_RECORD, S_P_PICKER,
                                         S_TAB_OCR, S_TR_TRANSLATE, S_TAB_AGENT, S_TAB_HOTKEYS, S_TAB_ABOUT};
static const WCHAR kViewport[] = L"CapGo.settings.viewport";

typedef struct {
    int id, type;
    WCHAR name[96], subtitle[160];
} TrListItem;

static struct {
    HINSTANCE inst;
    Config cfg, saved;
    HWND dlg, viewport, page[PG_COUNT];
    HWND nav[PG_COUNT], scroll_bar;
    WCHAR ini_path[MAX_PATH], shared_path[MAX_PATH], ocr_state[160];
    WCHAR agent_cli_path[MAX_PATH], agent_cli_dir[MAX_PATH], agent_path_state[160], agent_skill_summary[64];
    bool agent_cli_exists, agent_in_path;
    int active_page, last_width, page_width[PG_COUNT], page_height[PG_COUNT];
    SIZE natural_window, page_size;
    UINT natural_dpi;
    int scroll[2], wheel[2], toolbar_tab;
    bool custom;
    PFN_SetWindowSubclass subclass;
    PFN_DefSubclassProc subclass_default;
    int state[HK_COUNT]; /* 0 failed, 1 registered or stepping aside, 2 no hotkey */
    PFN_SHGetFolderPathW folder;
    PFN_ShellExecuteW shell_exec;
    int start_page;
    bool busy;       /* an update check, download or install is running */
    bool installing; /* the installer is swapping files: keep the window open */
    WCHAR tag[32];   /* newer release found by the check */
    WCHAR setup[MAX_PATH];
    bool reopen;     /* the language changed: show the window again, in that language */
    bool small_download;
    bool ocr_busy;   /* the text recognition module is being downloaded */
    bool ocr_auto;   /* opened to download it: begin at once */
    bool update_auto;/* opened via `--settings update`: check updates at once */
    bool portable;   /* the program by itself, not installed */
    volatile LONG ocr_cancel;
    POINT at;        /* where it was */
    bool tr_modal, tr_is_draft, tr_clear_key, tr_adv_open, tr_testing, tr_loading;
    int tr_default_id, tr_list_count, tr_list_sel, tr_list_hover, tr_list_hover_part;
    unsigned tr_test_gen;
    HANDLE tr_test_cancel;
    TrListItem tr_items[TR_LAST_ID + 2];
    TrService tr_cur;
    WCHAR tr_source[32], tr_target[32];
    WCHAR tr_endpoint_preview[512], tr_status[256];
} S;

static HWND pref_tip, tip_anchor;
static void show_tip(HWND anchor, const WCHAR *msg, bool timed);
static void hide_tip(void);
static int pref_alert(const WCHAR *text, bool ask);
#include "preferences_style.inc"
static bool apply_toolbar(void);
static bool apply_toolbar_key(bool actions, int item, bool custom, TbKey key);
static void refresh_toolbar_ui(void);
static void toollist_cancel_all(void);
static void set_toolbar_tab(int tab);
static int toollist_row_height(HWND h);
static void layout_pages(void);
static void select_page(int i);
static void populate_page(int i);
static void add_pref_tip(HWND page, int field, const WCHAR *text);
static void look(HWND h, int value);
static void invalidate_well(HWND eh);
static bool well_click_focus(HWND page, POINT pt);
static LRESULT CALLBACK pref_edit_proc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data);
static void tr_test_cancel_now(void);
static void tr_init_state(void);
static void tr_fill_form(HWND page);
static void tr_apply_theme_edits(void);
static void tr_test_done(void *job_ptr);
static void tr_test_feedback(HWND page, const WCHAR *msg);
static bool tr_handle_command(HWND page, int id, int code, HWND ctl);

/* ---- talking to the background process ------------------------------------ */

/* Sent on the preferences thread when the daemon finishes. Each hotkey uses two bits. */
static void CALLBACK hotkeys_updated(HWND daemon, UINT message, ULONG_PTR data, LRESULT states)
{
    for (int id = 1; id < HK_COUNT; id++, states >>= 2) {
        S.state[id] = (int)(states & 3);
        if (S.page[PG_HOTKEYS])
            InvalidateRect(GetDlgItem(S.page[PG_HOTKEYS], IDC_HK_FIELD1 + id - 1), NULL, FALSE);
    }
}

static void notify_daemon(UINT action, LPARAM value)
{
    HWND daemon = ipc_find();
    if (!daemon)
        return;
    if (action == SETTINGS_RELEASE_KEYS || action == SETTINGS_RELOAD) {
        DWORD_PTR state;
        if (SendMessageTimeoutW(daemon, WM_APP_PREFERENCES, action, 0, SMTO_ABORTIFHUNG, 60000, &state) &&
            action == SETTINGS_RELOAD)
            hotkeys_updated(daemon, WM_APP_PREFERENCES, 0, (LRESULT)state);
    } else {
        SendMessageCallbackW(daemon, WM_APP_PREFERENCES, action, value, hotkeys_updated, 0);
    }
}

static bool save_settings(void)
{
    Config f;
    config_load(&f); /* the save dialog's folder is the background process's to change: keep what the file has */
    lstrcpyW(S.cfg.last_dir, f.last_dir);
    /* These values can also change in a pin, picker or recording helper while preferences is open. */
#define KEEP_EXTERNAL(member) if (S.cfg.member == S.saved.member) S.cfg.member = f.member
    KEEP_EXTERNAL(pin_top);
    KEEP_EXTERNAL(pin_frame);
    KEEP_EXTERNAL(exit_ask);
    KEEP_EXTERNAL(color_hex);
    KEEP_EXTERNAL(rec_format);
    KEEP_EXTERNAL(rec_fps);
    KEEP_EXTERNAL(rec_countdown);
    KEEP_EXTERNAL(rec_cursor);
    KEEP_EXTERNAL(rec_click_fx);
    KEEP_EXTERNAL(rec_audio);
#undef KEEP_EXTERNAL
    bool saved = config_save(&S.cfg);
    if (!saved) { /* report after a hotkey field's focus callback has returned */
        S.cfg = S.saved;
        PostMessageW(S.dlg, WM_APP_SAVE_FAILED, 0, 0);
    } else
        S.saved = S.cfg;
    return saved;
}

static bool apply(void)
{
    bool saved = save_settings();
    notify_daemon(SETTINGS_RELOAD, false); /* also reclaim hotkeys if an edit failed */
    return saved;
}

/* ---- startup shortcut ------------------------------------------------------------- */

static bool startup_link(WCHAR *path)
{
    if (!S.folder || FAILED(S.folder(NULL, CSIDL_STARTUP, NULL, 0, path)))
        return false;
    lstrcatW(path, L"\\CapGo.lnk");
    return true;
}

static bool autostart_set(bool on)
{
    WCHAR link[MAX_PATH + 20];
    if (!startup_link(link))
        return false;
    if (!on)
        return DeleteFileW(link) || GetLastError() == ERROR_FILE_NOT_FOUND;
    WCHAR exe[MAX_PATH], dir[MAX_PATH];
    if (!GetModuleFileNameW(NULL, exe, MAX_PATH))
        return false;
    lstrcpyW(dir, exe);
    WCHAR *sl = wcsrchr(dir, L'\\');
    if (sl)
        *sl = 0;
    IShellLinkW *sh = NULL;
    IPersistFile *pf = NULL;
    bool ok = false;
    if (SUCCEEDED(com_create(&CLSID_ShellLink, &IID_IShellLinkW, (void **)&sh))) {
        IShellLinkW_SetPath(sh, exe);
        IShellLinkW_SetWorkingDirectory(sh, dir);
        IShellLinkW_SetDescription(sh, L"CapGo");
        if (SUCCEEDED(IShellLinkW_QueryInterface(sh, &IID_IPersistFile, (void **)&pf))) {
            ok = SUCCEEDED(IPersistFile_Save(pf, link, TRUE));
            IPersistFile_Release(pf);
        }
        IShellLinkW_Release(sh);
    }
    return ok;
}

/* On when the Startup folder's shortcut opens this very program: a portable copy that was moved, or
 * another copy's shortcut, shows off, and turning it on points the shortcut here. */
static bool autostart_on(void)
{
    WCHAR link[MAX_PATH + 20], exe[MAX_PATH], target[MAX_PATH];
    if (!startup_link(link) || GetFileAttributesW(link) == INVALID_FILE_ATTRIBUTES)
        return false;
    if (!GetModuleFileNameW(NULL, exe, MAX_PATH))
        return true;
    IShellLinkW *sh = NULL;
    IPersistFile *pf = NULL;
    bool same = true; /* a shortcut that cannot be read is taken as it was made */
    if (SUCCEEDED(com_create(&CLSID_ShellLink, &IID_IShellLinkW, (void **)&sh))) {
        if (SUCCEEDED(IShellLinkW_QueryInterface(sh, &IID_IPersistFile, (void **)&pf))) {
            if (SUCCEEDED(IPersistFile_Load(pf, link, STGM_READ)) &&
                IShellLinkW_GetPath(sh, target, MAX_PATH, NULL, SLGP_RAWPATH) == S_OK)
                same = !lstrcmpiW(target, exe);
            IPersistFile_Release(pf);
        }
        IShellLinkW_Release(sh);
    }
    return same;
}

/* ---- hotkey field ------------------------------------------------------------------
 * A flat field showing the key combination. Click (or Space) to record; while
 * recording it shows the modifiers being held and takes the next real key.
 * Esc cancels, Backspace clears. */

typedef struct {
    UINT mod, vk;
    bool rec;
    HFONT font;
} HkField;

static bool is_modifier(UINT vk)
{
    return vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LSHIFT || vk == VK_RSHIFT ||
           vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_LMENU || vk == VK_RMENU || vk == VK_LWIN || vk == VK_RWIN;
}

static bool ok_without_modifier(UINT vk)
{
    return (vk >= VK_F1 && vk <= VK_F24) || vk == VK_SNAPSHOT || vk == VK_PAUSE || vk == VK_SCROLL ||
           vk == VK_INSERT || vk == VK_DELETE || vk == VK_HOME || vk == VK_END || vk == VK_PRIOR || vk == VK_NEXT ||
           (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9);
}

static UINT held_mods(void)
{
    UINT m = 0;
    if (GetKeyState(VK_CONTROL) < 0) m |= MOD_CONTROL;
    if (GetKeyState(VK_MENU) < 0) m |= MOD_ALT;
    if (GetKeyState(VK_SHIFT) < 0) m |= MOD_SHIFT;
    if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) m |= MOD_WIN; /* no one key code covers both, as VK_SHIFT does */
    return m;
}

static void hk_notify(HWND h, int code)
{
    SendMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), code), (LPARAM)h);
}

static void hk_record(HWND h, HkField *f, bool on)
{
    if (f->rec == on)
        return;
    f->rec = on;
    InvalidateRect(h, NULL, FALSE);
    hk_notify(h, on ? HKN_BEGIN : HKN_DONE);
}

static void draw_key_field(HWND h, HDC dc)
{
    HkField *f = (HkField *)GetWindowLongPtrW(h, GWLP_USERDATA);
    RECT r;
    GetClientRect(h, &r);
    bool focus = GetFocus() == h;
    COLORREF bg = ground(h), face = bg == style.card ? style.field : style.card;
    SetDCBrushColor(dc, bg);
    FillRect(dc, &r, GetStockObject(DC_BRUSH));
    float rad = (float)dip(h, 6), ring = focus || f->rec ? MAXI(2.f, dip(h, 2)) : 1.f;
    px_round(0.f, 0.f, (float)r.right, (float)r.bottom, rad,
             focus || f->rec ? style.accent : style.high ? style.ink : style.line);
    px_round(ring, ring, r.right - ring, r.bottom - ring, rad - ring, face);
    ink_wave(h, dc, r, face);
    WCHAR t[64];
    COLORREF tc = style.ink;
    if (f->rec) {
        UINT m = held_mods();
        t[0] = 0;
        if (m) { /* in the order hotkey_format writes them */
            if (m & MOD_WIN) lstrcatW(t, L"Win+");
            if (m & MOD_CONTROL) lstrcatW(t, L"Ctrl+");
            if (m & MOD_ALT) lstrcatW(t, L"Alt+");
            if (m & MOD_SHIFT) lstrcatW(t, L"Shift+");
        } else {
            lstrcpynW(t, T(HKF_PRESS), COUNTOF(t));
        }
        tc = style.high ? style.ink : style.accent;
    } else if (f->vk) {
        hotkey_format(f->mod, f->vk, t);
    } else {
        lstrcpynW(t, T(UNSET), COUNTOF(t));
        tc = style.muted;
    }
    int hk = GetDlgCtrlID(h) - IDC_HK_FIELD1 + 1;
    if (!f->rec && hk > 0 && hk < HK_COUNT && f->vk && S.state[hk] == 0) {
        lstrcatW(t, L"  !");
        tc = style.high ? style.ink : style.danger;
    }
    HGDIOBJ of = SelectObject(dc, f->font ? (HGDIOBJ)f->font : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, tc);
    DrawTextW(dc, t, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, of);
}

static LRESULT CALLBACK hk_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    HkField *f = (HkField *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_NCCREATE) {
        f = mem_alloc(sizeof *f);
        if (!f)
            return FALSE;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)f);
    }
    if (!f)
        return DefWindowProcW(h, m, wp, lp);
    switch (m) {
    case WM_NCDESTROY:
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        mem_free(f);
        return 0;
    case WM_SETFONT:
        f->font = (HFONT)wp;
        return 0;
    case WM_GETFONT:
        return (LRESULT)f->font;
    case WM_GETDLGCODE: /* while recording, every key (Tab, Esc, Enter...) is ours */
        return f->rec ? DLGC_WANTALLKEYS : DLGC_WANTCHARS;
    case WM_LBUTTONDOWN:
        SetFocus(h);
        hk_record(h, f, true);
        return 0;
    case WM_SETFOCUS:
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_KILLFOCUS:
        hk_record(h, f, false); /* clicking elsewhere cancels */
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        UINT vk = (UINT)wp, mods = held_mods();
        if (!f->rec) {
            if (vk == VK_SPACE || vk == VK_RETURN) {
                hk_record(h, f, true);
                return 0;
            }
            break;
        }
        if (is_modifier(vk)) {
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        if (!mods && vk == VK_ESCAPE) {
            hk_record(h, f, false);
            return 0;
        }
        if (!mods && vk == VK_BACK) {
            f->mod = f->vk = 0;
            hk_record(h, f, false);
            return 0;
        }
        WCHAR name[40];
        hotkey_format(0, vk, name); /* empty for a key the settings file has no name for */
        if ((!mods && !ok_without_modifier(vk)) || !name[0]) { /* a lone letter would hijack typing */
            MessageBeep(MB_OK);
            return 0;
        }
        f->mod = mods;
        f->vk = vk;
        hk_record(h, f, false);
        return 0;
    }
    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (!f->rec)
            break;
        if (wp == VK_SNAPSHOT) { /* Print Screen only ever arrives as key-up */
            f->mod = held_mods();
            f->vk = VK_SNAPSHOT;
            hk_record(h, f, false);
        } else {
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_CHAR:
    case WM_SYSCHAR:
    case WM_DEADCHAR:
    case WM_SYSDEADCHAR:
        if (f->rec || m == WM_CHAR)
            return 0;
        break;
    case HKM_SETKEY:
        f->mod = (UINT)wp;
        f->vk = (UINT)lp;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            paint_control(h, dc, draw_key_field);
            EndPaint(h, &ps);
        }
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void resolve_save_dirs(bool make_save, bool make_rec, WCHAR *dir, WCHAR *rec)
{
    lstrcpynW(dir, S.cfg.save_dir, MAX_PATH);
    lstrcpynW(rec, S.cfg.save_dir, MAX_PATH);
    if (!dir[0]) { /* the default folders: shown, made when something is saved or opened */
        if (!config_default_dir(false, make_save, dir) || !config_default_dir(true, make_rec, rec))
            if (!S.folder || FAILED(S.folder(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, dir)))
                dir[0] = 0;
        if (!rec[0])
            lstrcpyW(rec, dir);
    }
}

static void show_save_dir(void)
{
    WCHAR dir[MAX_PATH], rec[MAX_PATH];
    resolve_save_dirs(false, false, dir, rec);
    lstrcpynW(S.shared_path, rec, COUNTOF(S.shared_path));
    if (S.page[PG_CAPTURE])
        SetDlgItemTextW(S.page[PG_CAPTURE], IDC_SAVE_DIR, dir);
    if (S.page[PG_RECORD]) {
        SetDlgItemTextW(S.page[PG_RECORD], IDC_SAVE_LABEL, rec);
        if (S.custom && !S.cfg.rec_dir[0])
            SetDlgItemTextW(S.page[PG_RECORD], IDC_REC_DIR, rec);
    }
}

/* the recording location: its own folder, or a note that it follows the one above */
static void show_rec_dir(void)
{
    HWND p = S.page[PG_RECORD];
    if (!p)
        return;
    CheckRadioButton(p, PREF_FOLLOW, PREF_CUSTOM, S.custom ? PREF_CUSTOM : PREF_FOLLOW);
    SetDlgItemTextW(p, IDC_SAVE_LABEL, S.shared_path);
    SetDlgItemTextW(p, IDC_REC_DIR, S.cfg.rec_dir[0] ? S.cfg.rec_dir : S.shared_path);
    ShowWindow(GetDlgItem(p, IDC_SAVE_LABEL), S.custom ? SW_HIDE : SW_SHOW);
    ShowWindow(GetDlgItem(p, IDC_REC_DIR), S.custom ? SW_SHOW : SW_HIDE);
    if (style.well_error == GetDlgItem(p, IDC_REC_DIR))
        style.well_error = NULL;
    S.page_width[PG_RECORD] = 0;
    layout_pages();
    InvalidateRect(p, NULL, TRUE);
}

static void location_expected_text(bool record, WCHAR *out, int cap)
{
    if (record) {
        lstrcpynW(out, S.cfg.rec_dir[0] ? S.cfg.rec_dir : S.shared_path, cap);
        return;
    }
    WCHAR dir[MAX_PATH], rec[MAX_PATH];
    resolve_save_dirs(false, false, dir, rec);
    lstrcpynW(out, dir, cap);
}

static void normalize_location_input(WCHAR *path)
{
    WCHAR *p = path;
    while (*p == L' ' || *p == L'\t')
        p++;
    int n = lstrlenW(p);
    while (n > 0 && (p[n - 1] == L' ' || p[n - 1] == L'\t'))
        p[--n] = 0;
    if (n >= 2 && p[0] == L'"' && p[n - 1] == L'"') {
        p[n - 1] = 0;
        p++;
        n -= 2;
        while (*p == L' ' || *p == L'\t') {
            p++;
            n--;
        }
        while (n > 0 && (p[n - 1] == L' ' || p[n - 1] == L'\t'))
            p[--n] = 0;
    }
    while (n > 3 && (p[n - 1] == L'\\' || p[n - 1] == L'/'))
        p[--n] = 0;
    if (p != path)
        memmove(path, p, (size_t)(n + 1) * sizeof(WCHAR));
}

static bool commit_location_dir(HWND page, HWND edit, bool revert_on_fail, bool show_error)
{
    if (!page || !edit)
        return false;
    bool record = GetDlgCtrlID(edit) == IDC_REC_DIR;
    WCHAR path[MAX_PATH], expected[MAX_PATH];
    GetDlgItemTextW(page, record ? IDC_REC_DIR : IDC_SAVE_DIR, path, COUNTOF(path));
    normalize_location_input(path);
    location_expected_text(record, expected, COUNTOF(expected));
    if (!lstrcmpW(path, expected)) {
        if (style.well_error == edit) {
            style.well_error = NULL;
            invalidate_well(edit);
        }
        SetWindowTextW(edit, expected);
        return true;
    }
    DWORD attr = *path ? GetFileAttributesW(path) : 0;
    if (*path && (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY) ||
                  !((path[0] == L'\\' && path[1] == L'\\') ||
                    (path[1] == L':' && (path[2] == L'\\' || path[2] == L'/'))))) {
        if (revert_on_fail) {
            style.well_error = NULL;
            SetWindowTextW(edit, expected);
        } else {
            style.well_error = edit;
        }
        invalidate_well(edit);
        if (show_error)
            show_tip(edit, T(P_PATH_INVALID), true);
        return false;
    }
    style.well_error = NULL;
    lstrcpynW(record ? S.cfg.rec_dir : S.cfg.save_dir, path, MAX_PATH);
    if (record)
        S.custom = *path != 0;
    apply();
    show_save_dir();
    show_rec_dir();
    invalidate_well(edit);
    return true;
}

static void open_in_explorer(HWND anchor, const WCHAR *path, bool select_file)
{
    if (!path || !*path)
        return;
    DWORD attr = GetFileAttributesW(path);
    if (attr == INVALID_FILE_ATTRIBUTES || (!select_file && !(attr & FILE_ATTRIBUTE_DIRECTORY))) {
        show_tip(anchor, T(P_PATH_INVALID), true);
        return;
    }
    WCHAR explorer[MAX_PATH + 16], arg[MAX_PATH + 16];
    UINT n = GetSystemWindowsDirectoryW(explorer, MAX_PATH);
    if (!S.shell_exec || !n || n >= MAX_PATH)
        return;
    lstrcatW(explorer, L"\\explorer.exe");
    wsprintfW(arg, select_file ? L"/select,\"%s\"" : L"\"%s\"", path);
    S.shell_exec(S.dlg, NULL, explorer, arg, NULL, SW_SHOWNORMAL);
}

static const int rec_frame_rates[] = {10, 15, 30, 60};
static const int shelf_max_presets[] = {12, 24, 36, 48};
static void show_shelf_options(void)
{
    HWND page = S.page[PG_PIN];
    if (!page)
        return;
    CheckDlgButton(page, IDC_SHELF_ENABLED, S.cfg.shelf_enabled ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(page, IDC_SHELF_AUTO, S.cfg.shelf_auto_capture ? BST_CHECKED : BST_UNCHECKED);
    int sel = 1;
    for (int i = 0; i < COUNTOF(shelf_max_presets); i++)
        if (S.cfg.shelf_max_items == shelf_max_presets[i])
            sel = i;
    SendDlgItemMessageW(page, PREF_SHELF_MAX, CB_SETCURSEL, sel, 0);
    EnableWindow(GetDlgItem(page, IDC_SHELF_AUTO), S.cfg.shelf_enabled);
    EnableWindow(GetDlgItem(page, PREF_SHELF_MAX), S.cfg.shelf_enabled);
}
static void show_record_options(void)
{
    HWND page = S.page[PG_RECORD];
    if (!page)
        return;
    SendDlgItemMessageW(page, PREF_REC_FORMAT, CB_SETCURSEL, S.cfg.rec_format, 0);
    for (int i = 0; i < COUNTOF(rec_frame_rates); i++)
        if (S.cfg.rec_fps == rec_frame_rates[i])
            SendDlgItemMessageW(page, PREF_FPS, CB_SETCURSEL, i, 0);
    SendDlgItemMessageW(page, PREF_AUDIO, CB_SETCURSEL, S.cfg.rec_audio, 0);
    EnableWindow(GetDlgItem(page, PREF_AUDIO), S.cfg.rec_format == REC_FMT_MP4);
    CheckDlgButton(page, PREF_COUNTDOWN, S.cfg.rec_countdown != 0);
    CheckDlgButton(page, PREF_CURSOR, S.cfg.rec_cursor);
    CheckDlgButton(page, PREF_CLICK_FX, S.cfg.rec_click_fx);
}

/* the file names to choose from, each shown as the name it gives right now (without a program's name in front: the
 * longest would not fit the list) */
static void show_names(void)
{
    SYSTEMTIME now;
    GetLocalTime(&now);
    SendDlgItemMessageW(S.page[PG_CAPTURE], IDC_NAME, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < NAME_COUNT; i++) {
        WCHAR t[NAME_CAP];
        name_format(i, &now, NULL, t);
        SendDlgItemMessageW(S.page[PG_CAPTURE], IDC_NAME, CB_ADDSTRING, 0, (LPARAM)t);
    }
    SendDlgItemMessageW(S.page[PG_CAPTURE], IDC_NAME, CB_SETCURSEL, (WPARAM)S.cfg.name, 0);
}

/* Windows' picker of a folder, or of a program; false when nothing was picked */
typedef HRESULT(WINAPI *PFN_SHCreateItemFromParsingName)(PCWSTR, IBindCtx *, REFIID, void **);
static bool pick_path(HWND owner, WCHAR *out, int cap, bool program, const WCHAR *initial_dir, const WCHAR *title)
{
    IFileOpenDialog *d = NULL;
    IShellItem *item = NULL;
    WCHAR *path = NULL;
    bool ok = false;
    if (FAILED(com_create(&CLSID_FileOpenDialog, &IID_IFileOpenDialog, (void **)&d)))
        return false;
    DWORD opt = 0;
    IFileOpenDialog_GetOptions(d, &opt);
    if (program) {
        COMDLG_FILTERSPEC f = {T(APPS_FILTER), L"*.exe"};
        IFileOpenDialog_SetFileTypes(d, 1, &f);
    } else {
        opt |= FOS_PICKFOLDERS;
    }
    IFileOpenDialog_SetOptions(d, opt | FOS_FORCEFILESYSTEM);
    if (title && *title)
        IFileOpenDialog_SetTitle(d, title);
    if (!program && initial_dir && *initial_dir) {
        DWORD attr = GetFileAttributesW(initial_dir);
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
            HMODULE sh = GetModuleHandleW(L"shell32.dll");
            if (!sh)
                sh = LoadLibraryW(L"shell32.dll");
            PFN_SHCreateItemFromParsingName parse =
                sh ? (PFN_SHCreateItemFromParsingName)(void *)GetProcAddress(sh, "SHCreateItemFromParsingName") : NULL;
            IShellItem *init = NULL;
            if (parse && SUCCEEDED(parse(initial_dir, NULL, &IID_IShellItem, (void **)&init)) && init) {
                IFileOpenDialog_SetFolder(d, init);
                IShellItem_Release(init);
            }
        }
    }
    if (SUCCEEDED(IFileOpenDialog_Show(d, owner)) && SUCCEEDED(IFileOpenDialog_GetResult(d, &item))) {
        if (SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &path))) {
            ok = lstrlenW(path) < cap;
            if (ok)
                lstrcpyW(out, path);
            /* ole32 is here: com_create loaded it */
            void(WINAPI * release)(void *) = (void(WINAPI *)(void *))(void *)GetProcAddress(GetModuleHandleW(L"ole32.dll"), "CoTaskMemFree");
            if (release)
                release(path);
        }
        IShellItem_Release(item);
    }
    IFileOpenDialog_Release(d);
    return ok;
}

static void show_hotkeys(void)
{
    for (int id = 1; id < HK_COUNT; id++)
        SendDlgItemMessageW(S.page[PG_HOTKEYS], IDC_HK_FIELD1 + id - 1, HKM_SETKEY, S.cfg.mod[id], S.cfg.vk[id]);
}

/* ---- the programs the hotkeys step aside for: a list like the one Windows has for a path ---- */

typedef BOOL(WINAPI *PFN_SetWindowTheme)(HWND, LPCWSTR, LPCWSTR);

/* a list view as Explorer draws one, the whole row selected */
static void list_look(HWND list, DWORD more)
{
    HMODULE ux = GetModuleHandleW(L"uxtheme.dll");
    PFN_SetWindowTheme set_theme = ux ? (PFN_SetWindowTheme)(void *)GetProcAddress(ux, "SetWindowTheme") : NULL;
    if (set_theme)
        set_theme(list, L"Explorer", NULL);
    SendMessageW(list, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | more);
}

static WCHAR *apps_text; /* what the text window edits */

static int apps_sel(HWND list) { return (int)SendMessageW(list, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED); }

static void apps_select(HWND list, int i)
{
    LVITEMW it = {0};
    it.stateMask = it.state = LVIS_SELECTED | LVIS_FOCUSED;
    SendMessageW(list, LVM_SETITEMSTATE, (WPARAM)i, (LPARAM)&it);
    SendMessageW(list, LVM_ENSUREVISIBLE, (WPARAM)i, FALSE);
}

static int apps_add(HWND list, const WCHAR *name)
{
    LVITEMW it = {0};
    it.mask = LVIF_TEXT;
    it.iItem = INT_MAX;
    it.pszText = (WCHAR *)name;
    return (int)SendMessageW(list, LVM_INSERTITEMW, 0, (LPARAM)&it);
}

/* s, names with | between them, as the rows of the list */
static void apps_fill(HWND list, const WCHAR *s)
{
    SendMessageW(list, LVM_DELETEALLITEMS, 0, 0);
    for (const WCHAR *e; *s; s = *e ? e + 1 : e) {
        while (*s == L' ')
            s++;
        for (e = s; *e && *e != L'|'; e++) {
        }
        int n = (int)(e - s);
        while (n && s[n - 1] == L' ')
            n--;
        WCHAR name[MAX_PATH];
        if (n && n < MAX_PATH) {
            lstrcpynW(name, s, n + 1);
            apps_add(list, name);
        }
    }
}

/* the rows back as one text; false when they do not fit */
static bool apps_join(HWND list, WCHAR *out, int cap)
{
    int n = 0, rows = (int)SendMessageW(list, LVM_GETITEMCOUNT, 0, 0);
    out[0] = 0;
    for (int i = 0; i < rows; i++) {
        WCHAR name[MAX_PATH];
        LVITEMW it = {0};
        it.pszText = name;
        it.cchTextMax = MAX_PATH;
        int len = (int)SendMessageW(list, LVM_GETITEMTEXTW, (WPARAM)i, (LPARAM)&it);
        if (!len)
            continue;
        if (n + !!n + len >= cap)
            return false;
        if (n)
            out[n++] = L'|';
        lstrcpyW(out + n, name);
        n += len;
    }
    return true;
}

static void apps_edit_row(HWND list, int i)
{
    if (i < 0)
        return;
    SetFocus(list);
    SendMessageW(list, LVM_EDITLABELW, (WPARAM)i, 0);
}

/* row i goes; the one that takes its place, or the last, is selected */
static void apps_delete(HWND list, int i)
{
    if (i < 0)
        return;
    SendMessageW(list, LVM_DELETEITEM, (WPARAM)i, 0);
    int rows = (int)SendMessageW(list, LVM_GETITEMCOUNT, 0, 0);
    if (rows)
        apps_select(list, i < rows ? i : rows - 1);
}

/* a program picked in Windows' file window: its file name, once */
static void apps_browse(HWND h, HWND list)
{
    WCHAR path[MAX_PATH];
    if (!pick_path(h, path, MAX_PATH, true, NULL, NULL))
        return;
    const WCHAR *name = wcsrchr(path, L'\\');
    LVFINDINFOW find = {LVFI_STRING, name ? name + 1 : path};
    int i = (int)SendMessageW(list, LVM_FINDITEMW, (WPARAM)-1, (LPARAM)&find);
    apps_select(list, i >= 0 ? i : apps_add(list, find.psz));
}

static INT_PTR CALLBACK apps_text_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    (void)lp;
    if (m == WM_INITDIALOG) {
        SetWindowTextW(h, T(APPS_TITLE));
        SetDlgItemTextW(h, IDC_APPS_TEXT_LABEL, T(APPS_TEXT_LABEL));
        SetDlgItemTextW(h, IDOK, T(OK_BTN));
        SetDlgItemTextW(h, IDCANCEL, T(O_CANCEL_BTN));
        SendDlgItemMessageW(h, IDC_APPS_TEXT_EDIT, EM_LIMITTEXT, COUNTOF(S.cfg.block_apps) - 1, 0);
        SetDlgItemTextW(h, IDC_APPS_TEXT_EDIT, apps_text);
        return TRUE;
    }
    if (m == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) {
        if (LOWORD(wp) == IDOK)
            GetDlgItemTextW(h, IDC_APPS_TEXT_EDIT, apps_text, COUNTOF(S.cfg.block_apps));
        EndDialog(h, LOWORD(wp));
        return TRUE;
    }
    return FALSE;
}

static INT_PTR CALLBACK apps_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    static const struct {
        unsigned short id, s;
    } kButtons[] = {{IDC_APPS_NEW, S_APPS_NEW},       {IDC_APPS_EDIT, S_APPS_EDIT}, {IDC_APPS_BROWSE, S_APPS_BROWSE},
                    {IDC_APPS_DELETE, S_APPS_DELETE}, {IDC_APPS_TEXT, S_APPS_TEXT}, {IDOK, S_OK_BTN},
                    {IDCANCEL, S_O_CANCEL_BTN}};
    HWND list = GetDlgItem(h, IDC_LIST);
    switch (m) {
    case WM_INITDIALOG: {
        SetWindowTextW(h, T(APPS_TITLE));
        for (int i = 0; i < COUNTOF(kButtons); i++)
            SetDlgItemTextW(h, kButtons[i].id, g_tr[kButtons[i].s]);
        list_look(list, LVS_EX_GRIDLINES);
        LVCOLUMNW col = {0};
        col.mask = LVCF_WIDTH;
        SendMessageW(list, LVM_INSERTCOLUMNW, 0, (LPARAM)&col);
        SendMessageW(list, LVM_SETCOLUMNWIDTH, 0, LVSCW_AUTOSIZE_USEHEADER);
        apps_fill(list, S.cfg.block_apps);
        if (SendMessageW(list, LVM_GETITEMCOUNT, 0, 0))
            apps_select(list, 0);
        return TRUE;
    }
    case WM_NOTIFY: {
        const NMHDR *n = (const NMHDR *)lp;
        if (n->idFrom != IDC_LIST)
            break;
        if (n->code == NM_DBLCLK)
            apps_edit_row(list, ((const NMITEMACTIVATE *)lp)->iItem);
        else if (n->code == LVN_KEYDOWN && ((const NMLVKEYDOWN *)lp)->wVKey == VK_DELETE)
            apps_delete(list, apps_sel(list));
        else if (n->code == LVN_KEYDOWN && ((const NMLVKEYDOWN *)lp)->wVKey == VK_F2)
            apps_edit_row(list, apps_sel(list));
        else if (n->code == LVN_BEGINLABELEDITW)
            SendMessageW((HWND)SendMessageW(list, LVM_GETEDITCONTROL, 0, 0), EM_LIMITTEXT, MAX_PATH - 1, 0);
        else if (n->code == LVN_ENDLABELEDITW) { /* the row keeps what was typed, trimmed; an empty row goes */
            const NMLVDISPINFOW *d = (const NMLVDISPINFOW *)lp;
            WCHAR name[MAX_PATH], *t = name;
            LVITEMW it = {0};
            it.pszText = name;
            it.cchTextMax = MAX_PATH;
            if (d->item.pszText)
                lstrcpynW(name, d->item.pszText, MAX_PATH);
            else
                SendMessageW(list, LVM_GETITEMTEXTW, (WPARAM)d->item.iItem, (LPARAM)&it);
            while (*t == L' ')
                t++;
            for (int k = lstrlenW(t); k && t[k - 1] == L' ';)
                t[--k] = 0;
            it.pszText = t;
            if (*t)
                SendMessageW(list, LVM_SETITEMTEXTW, (WPARAM)d->item.iItem, (LPARAM)&it);
            else
                apps_delete(list, d->item.iItem);
        }
        SetWindowLongPtrW(h, DWLP_MSGRESULT, FALSE);
        return TRUE;
    }
    case WM_COMMAND:
        if (HIWORD(wp) != BN_CLICKED)
            break;
        if (SendMessageW(list, LVM_GETEDITCONTROL, 0, 0)) { /* Enter or Esc ends the editing of a row */
            if (LOWORD(wp) == IDCANCEL)
                SendMessageW(list, LVM_CANCELEDITLABEL, 0, 0);
            else
                SetFocus(list);
            if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)
                return TRUE;
        }
        switch (LOWORD(wp)) {
        case IDC_APPS_NEW: {
            int i = apps_add(list, L"");
            apps_select(list, i);
            apps_edit_row(list, i);
            break;
        }
        case IDC_APPS_EDIT:
            apps_edit_row(list, apps_sel(list));
            break;
        case IDC_APPS_BROWSE:
            apps_browse(h, list);
            break;
        case IDC_APPS_DELETE:
            apps_delete(list, apps_sel(list));
            break;
        case IDC_APPS_TEXT: {
            WCHAR t[COUNTOF(S.cfg.block_apps)];
            apps_join(list, t, COUNTOF(t));
            apps_text = t;
            if (lang_dialog_box(S.inst, IDD_APPS_TEXT, h, apps_text_proc) == IDOK)
                apps_fill(list, t);
            break;
        }
        case IDOK: {
            WCHAR t[COUNTOF(S.cfg.block_apps)];
            if (!apps_join(list, t, COUNTOF(t))) {
                MessageBeep(MB_ICONWARNING);
                break;
            }
            if (lstrcmpW(t, S.cfg.block_apps)) {
                lstrcpyW(S.cfg.block_apps, t);
                apply();
            }
            EndDialog(h, IDOK);
            break;
        }
        case IDCANCEL:
            EndDialog(h, IDCANCEL);
            break;
        }
        return TRUE;
    case WM_CLOSE:
        EndDialog(h, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

/* ---- shortcut list: short and plain, the few keys people actually use ------------- */

/* One row: what it does, and its keys. The keys are a toolbar action shortcut (`tb_act >= 0`),
 * a fixed name (the same in every language), else a text, else the global hotkey `hk` as it is set. */
typedef struct {
    int group; /* 0..2: S_SC_G_CAPTURE + group */
    int what;  /* S_... */
    const WCHAR *keys;
    int keys_s; /* S_..., 0: none */
    int hk;
    int tb_act; /* TB_ACT_*, or -1 */
} Shortcut;

static const Shortcut kShortcuts[] = {
    {0, S_SC_START, NULL, 0, HK_CAPTURE, -1},
    {0, S_SC_COPY_HK, NULL, 0, HK_COPY, -1},
    {0, S_SC_QUICK, NULL, 0, HK_QUICK, -1},
    {0, S_SC_PICKER, NULL, 0, HK_PICK, -1},
    {0, S_SC_WINDOW, NULL, S_K_CLICK, 0, -1},
    {0, S_SC_COPY, NULL, S_K_ENTER_DBL, 0, -1},
    {0, S_SC_SAVE, NULL, 0, 0, TB_ACT_SAVE},
    {0, S_SC_PIN, NULL, 0, 0, TB_ACT_PIN},
    {0, S_SC_OCR, NULL, 0, 0, TB_ACT_OCR},
    {0, S_PRIVACY_CAPTURE, NULL, 0, 0, TB_ACT_PRIVACY},
    {0, S_PM_OCR, NULL, 0, 0, TB_ACT_OCRCOPY},
    {0, S_SC_LONG, NULL, 0, 0, TB_ACT_LONG},
    {0, S_SC_SIZE, L"Ctrl+R", 0, 0, -1},
    {0, S_SC_GIF, NULL, 0, 0, TB_ACT_GIF},
    {0, S_SC_REC, NULL, 0, 0, TB_ACT_REC},
    {0, S_SC_UNDO, L"Ctrl+Z", 0, 0, -1},
    {0, S_SC_CANCEL, L"Esc", 0, 0, -1},
    {1, S_SC_PIN_CLIP, NULL, 0, HK_PIN, -1},
    {1, S_SC_ZOOM, NULL, S_K_WHEEL, 0, -1},
    {1, S_SC_OPACITY, NULL, S_K_CTRL_WHEEL, 0, -1},
    {1, S_SC_CLOSE, NULL, S_K_DBL_ESC, 0, -1},
    {2, S_SC_GROW, NULL, S_K_WHEEL_CAP, 0, -1},
    {2, S_SC_NUDGE, NULL, S_K_ARROWS, 0, -1},
    {2, S_SC_NUDGE10, NULL, S_K_SHIFT_SAME, 0, -1},
    {2, S_SC_COLOR, NULL, S_K_C_CAP, 0, -1},
};

static void fill_shortcuts(HWND list)
{
    list_look(list, 0);
    LVCOLUMNW col = {0};
    col.mask = LVCF_TEXT | LVCF_WIDTH;
    col.cx = 100;
    col.pszText = L"";
    SendMessageW(list, LVM_INSERTCOLUMNW, 0, (LPARAM)&col);
    col.pszText = L"";
    SendMessageW(list, LVM_INSERTCOLUMNW, 1, (LPARAM)&col);
    SendMessageW(list, LVM_ENABLEGROUPVIEW, TRUE, 0);
    for (int g = 0; g < 3; g++) {
        LVGROUP lg = {0};
        lg.cbSize = sizeof lg;
        lg.mask = LVGF_HEADER | LVGF_GROUPID;
        lg.pszHeader = (WCHAR *)g_tr[S_SC_G_CAPTURE + g];
        lg.iGroupId = g;
        SendMessageW(list, LVM_INSERTGROUP, (WPARAM)-1, (LPARAM)&lg);
    }
    for (int i = 0; i < COUNTOF(kShortcuts); i++) {
        const Shortcut *s = &kShortcuts[i];
        WCHAR keys[40];
        if (s->tb_act >= 0) {
            TbKey tk = S.cfg.toolbar.action_key[s->tb_act];
            if (tk.vk)
                hotkey_format(tk.mod, tk.vk, keys);
            else
                lstrcpynW(keys, T(SC_UNSET), COUNTOF(keys));
        } else if (s->keys || s->keys_s)
            lstrcpynW(keys, s->keys ? s->keys : g_tr[s->keys_s], COUNTOF(keys));
        else if (S.cfg.vk[s->hk])
            hotkey_format(S.cfg.mod[s->hk], S.cfg.vk[s->hk], keys);
        else
            lstrcpynW(keys, T(SC_UNSET), COUNTOF(keys));
        LVITEMW it = {0};
        it.mask = LVIF_TEXT | LVIF_GROUPID;
        it.iItem = i;
        it.iGroupId = s->group;
        it.pszText = (WCHAR *)g_tr[s->what];
        int row = (int)SendMessageW(list, LVM_INSERTITEMW, 0, (LPARAM)&it);
        it.mask = LVIF_TEXT;
        it.iItem = row;
        it.iSubItem = 1;
        it.pszText = keys;
        SendMessageW(list, LVM_SETITEMTEXTW, (WPARAM)row, (LPARAM)&it);
    }
    RECT rc;
    GetClientRect(list, &rc);
    int w0 = (rc.right - rc.left) * 11 / 20;
    SendMessageW(list, LVM_SETCOLUMNWIDTH, 0, w0);
    SendMessageW(list, LVM_SETCOLUMNWIDTH, 1, rc.right - rc.left - w0 - GetSystemMetrics(SM_CXVSCROLL));
}

static INT_PTR CALLBACK shortcuts_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    (void)lp;
    if (m == WM_INITDIALOG) {
        HICON small = LoadImageW(S.inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                 GetSystemMetrics(SM_CYSMICON), 0);
        SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)small);
        SetPropW(h, SHORTCUTS_MARK, (HANDLE)1);
        SetWindowTextW(h, T(SHORTCUTS_TITLE));
        SetDlgItemTextW(h, IDOK, T(OK_BTN));
        fill_shortcuts(GetDlgItem(h, IDC_LIST));
        SetForegroundWindow(h);
        return TRUE;
    }
    if (m == WM_DESTROY)
        RemovePropW(h, SHORTCUTS_MARK);
    if ((m == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) || m == WM_CLOSE) {
        EndDialog(h, 0);
        return TRUE;
    }
    return FALSE;
}

static void show_help(HWND owner)
{
    lang_dialog_box(S.inst, IDD_SHORTCUTS, owner, shortcuts_proc);
}

/* ---- update page: check, download, install (each step on a worker thread) ---------- */

static UpdateResult g_upd;
static bool g_relaunch; /* updated: reopen this window from the new exe */

static void upd_status(const WCHAR *t)
{
    HWND u = S.page[PG_ABOUT];
    if (!u)
        return;
    SetDlgItemTextW(u, IDC_U_STATUS, t);
    S.page_width[PG_ABOUT] = 0;
    layout_pages();
}

static void upd_buttons(bool check, bool install)
{
    HWND u = S.page[PG_ABOUT], f = GetFocus();
    if ((!check && f == GetDlgItem(u, IDC_U_CHECK)) || (!install && f == GetDlgItem(u, IDC_U_INSTALL)))
        SendMessageW(S.dlg, WM_NEXTDLGCTL, (WPARAM)GetDlgItem(u, IDC_U_AUTO), TRUE); /* keep Esc/Tab working */
    EnableWindow(GetDlgItem(u, IDC_U_CHECK), check);
    ShowWindow(GetDlgItem(u, IDC_U_INSTALL), install ? SW_SHOW : SW_HIDE);
    EnableWindow(GetDlgItem(u, IDC_U_INSTALL), install);
}

static bool upd_run(LPTHREAD_START_ROUTINE fn)
{
    HANDLE t = CreateThread(NULL, 0, fn, NULL, 0, NULL);
    if (!t)
        return false;
    CloseHandle(t);
    S.busy = true;
    return true;
}

static DWORD WINAPI check_thread(void *p)
{
    (void)p;
    update_check(&g_upd);
    PostMessageW(S.dlg, WM_APP_UPD_CHECKED, (WPARAM)g_upd.state, 0);
    return 0;
}

static void upd_check(void)
{
    if (S.busy || S.portable)
        return;
    upd_buttons(false, false);
    upd_status(T(U_CHECKING));
    if (!upd_run(check_thread)) {
        upd_status(T(U_CHECK_FAILED));
        upd_buttons(true, false);
    }
}

static void upd_checked(int state)
{
    S.busy = false;
    WCHAR t[96];
    switch (state) {
    case UPD_NEWER:
        lstrcpynW(S.tag, g_upd.tag, COUNTOF(S.tag));
        wsprintfW(t, T(U_NEWER), S.tag);
        upd_status(t);
        upd_buttons(true, true);
        return;
    case UPD_LATEST:
        upd_status(T(U_LATEST));
        break;
    case UPD_NONE:
        upd_status(T(U_NONE));
        break;
    default:
        upd_status(T(U_NET_FAILED));
        break;
    }
    upd_buttons(true, false);
}

static void fetch_progress(int pct, void *ctx)
{
    static int last = -2;
    (void)ctx;
    if (pct != last) {
        last = pct;
        PostMessageW(S.dlg, WM_APP_UPD_PROGRESS, (WPARAM)pct, 0);
    }
}

static DWORD WINAPI fetch_thread(void *p)
{
    (void)p;
    bool ok = update_download(S.tag, S.setup, COUNTOF(S.setup), fetch_progress, NULL);
    PostMessageW(S.dlg, WM_APP_UPD_FETCHED, ok, 0);
    return 0;
}

/* The installer (/update) closes the background process, swaps the files (a running
 * exe like this one is moved aside) and starts CapGo again. */
static DWORD WINAPI install_thread(void *proc)
{
    DWORD code = 1;
    WaitForSingleObject((HANDLE)proc, 120000);
    if (!GetExitCodeProcess((HANDLE)proc, &code) || code == STILL_ACTIVE)
        code = 1;
    CloseHandle((HANDLE)proc);
    PostMessageW(S.dlg, WM_APP_UPD_DONE, code, 0);
    return 0;
}

/* Number of pins on screen; updating restarts CapGo, which closes them. */
static int daemon_pins(void)
{
    HWND d = ipc_find();
    int n = 0;
    if (d) {
        WCHAR *argv[2] = {L"status", L"--json"};
        Str r = {0};
        const WCHAR *p = ipc_call(d, 2, argv, &r) == 0 && r.p ? wcsstr(r.p, L"\"pins\":") : NULL;
        if (p)
            for (p += 7; *p >= L'0' && *p <= L'9' && n < 100000; p++)
                n = n * 10 + (*p - L'0');
        str_free(&r);
    }
    return n;
}

static void upd_install(void)
{
    if (S.busy || !S.tag[0])
        return;
    if (daemon_pins() > 0 && pref_alert(T(U_CONFIRM), true) != IDOK)
        return;
    upd_buttons(false, false);
    upd_status(T(U_DOWNLOADING));
    if (!upd_run(fetch_thread)) {
        upd_status(T(U_DOWNLOAD_FAILED));
        upd_buttons(true, true);
    }
}

static void upd_fetched(bool ok)
{
    if (!ok) {
        S.busy = false;
        upd_status(T(U_DOWNLOAD_FAILED));
        upd_buttons(true, true);
        return;
    }
    upd_status(T(U_INSTALLING));
    Str cmd = {0};
    update_setup_cmd(&cmd, S.setup);
    STARTUPINFOW si = {sizeof si};
    PROCESS_INFORMATION pi;
    HANDLE t = NULL;
    S.installing = true;
    if (cmd.p && CreateProcessW(S.setup, cmd.p, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        t = CreateThread(NULL, 0, install_thread, pi.hProcess, 0, NULL);
        if (t)
            CloseHandle(t);
        else
            CloseHandle(pi.hProcess);
    }
    str_free(&cmd);
    if (!t) {
        S.busy = S.installing = false;
        DeleteFileW(S.setup);
        upd_status(T(U_INSTALL_FAILED));
        upd_buttons(true, true);
    }
}

static void upd_done(DWORD code)
{
    S.busy = S.installing = false;
    DeleteFileW(S.setup);
    if (code == 0) {
        g_relaunch = true;
        EndDialog(S.dlg, 0);
        return;
    }
    upd_status(T(U_INSTALL_FAILED));
    upd_buttons(true, true);
}

/* ---- text recognition page: the optional module, downloaded on a worker thread ------ */

static void ocr_show(void)
{
    HWND o = S.page[PG_OCR], f = GetFocus();
    bool packed = !ocr_installed() && ocr_packed(); /* in the program itself, unpacked when first used */
    bool there = ocr_installed() || packed;
    WCHAR t[160];
    if (there)
        wsprintfW(t, T(O_STATE_OK), ocr_size_mb());
    else
        lstrcpynW(t, T(O_STATE_NONE), COUNTOF(t));
    lstrcpynW(S.ocr_state, t, COUNTOF(S.ocr_state));
    SetDlgItemTextW(o, IDC_O_STATE, t);
    SetDlgItemTextW(o, IDC_O_INSTALL, (S.ocr_busy && !S.small_download) ? T(O_CANCEL_BTN) : T(O_INSTALL_BTN));
    SetDlgItemTextW(o, IDC_O_MODEL,
                    (S.ocr_busy && S.small_download) ? T(O_CANCEL_BTN)
                    : !ocr_small_installed()         ? T(O_SMALL_INSTALL)
                    : S.cfg.ocr_small                ? T(O_TINY_USE)
                                                     : T(O_SMALL_USE));
    bool install = !S.portable && (S.ocr_busy ? !S.ocr_cancel : !there), remove = !S.portable && !S.ocr_busy && there && !packed;
    if ((!install && f == GetDlgItem(o, IDC_O_INSTALL)) || (!remove && f == GetDlgItem(o, IDC_O_REMOVE)))
        if (S.nav[PG_OCR])
            SendMessageW(S.dlg, WM_NEXTDLGCTL, (WPARAM)S.nav[PG_OCR], TRUE); /* keep Esc/Tab working */
    EnableWindow(GetDlgItem(o, IDC_O_INSTALL), install);
    EnableWindow(GetDlgItem(o, IDC_O_REMOVE), remove);
    EnableWindow(GetDlgItem(o, IDC_O_MODEL), !S.ocr_busy || (S.small_download && !S.ocr_cancel));
    EnableWindow(GetDlgItem(o, IDC_O_SMALL_REMOVE), !S.ocr_busy && ocr_small_installed());
    if (S.small_download && S.ocr_busy) EnableWindow(GetDlgItem(o, IDC_O_INSTALL), FALSE);
    ShowWindow(GetDlgItem(o, IDC_O_BAR), S.ocr_busy ? SW_SHOW : SW_HIDE);
    S.page_width[PG_OCR] = 0;
    layout_pages();
}

static void ocr_progress(int pct, void *ctx)
{
    (void)ctx;
    PostMessageW(S.dlg, WM_APP_OCR_PROGRESS, (WPARAM)pct, 0);
}

static DWORD WINAPI ocr_thread(void *p)
{
    int r = p ? ocr_small_get(&S.ocr_cancel, ocr_progress, NULL) : ocr_get(&S.ocr_cancel, ocr_progress, NULL);
    PostMessageW(S.dlg, WM_APP_OCR_DONE, (WPARAM)r, 0);
    return 0;
}

static void ocr_install(bool small)
{
    if (S.ocr_busy) { /* the button says Cancel now */
        InterlockedExchange(&S.ocr_cancel, 1);
        ocr_show();
        return;
    }
    if (!small && (S.portable || ocr_installed()))
        return;
    S.ocr_cancel = 0;
    S.small_download = small;
    HANDLE t = CreateThread(NULL, 0, ocr_thread, (void *)(UINT_PTR)small, 0, NULL);
    if (!t)
        return;
    CloseHandle(t);
    S.ocr_busy = true;
    SendDlgItemMessageW(S.page[PG_OCR], IDC_O_BAR, PBM_SETPOS, 0, 0);
    SetDlgItemTextW(S.page[PG_OCR], IDC_O_STATUS, T(U_DOWNLOADING));
    ocr_show();
}

static void ocr_done(int result)
{
    S.ocr_busy = false;
    S.ocr_cancel = 0;
    if (S.small_download && result == OCR_GET_OK) {
        S.cfg.ocr_small = true;
        if (!apply()) result = OCR_GET_WRITE;
    }
    S.small_download = false;
    SetDlgItemTextW(S.page[PG_OCR], IDC_O_STATUS,
                    result == OCR_GET_NET ? T(U_DOWNLOAD_FAILED) : result == OCR_GET_CHECK ? T(O_CHECK_FAILED)
                    : result == OCR_GET_WRITE ? T(O_WRITE_FAILED) : L"");
    ocr_show();
    if (result == OCR_GET_OK)
        notify_daemon(SETTINGS_RELOAD, false); /* its toolbar gets the text buttons */
}

static void ensure_ini(WCHAR *path)
{
    config_path(path, MAX_PATH);
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES)
        config_save(&S.cfg);
}

/* Another language: keep it, tell the background process, and show this window
 * again in it, where it was. A dialog is laid out once, for the font it is created
 * with, so it is not changed in place. */
/* ---- AI Agent CLI PATH & bundled SKILL.md management ---- */

static const struct {
    const WCHAR *name;
    const WCHAR *rel_dir;
} kAgentSkills[6] = {
    {L".agents", L".agents\\skills\\capgo"},
    {L"Claude Code", L".claude\\skills\\capgo"},
    {L"Cursor", L".cursor\\skills\\capgo"},
    {L"Antigravity (agy)", L".gemini\\config\\skills\\capgo"},
    {L"Codex", L".codex\\skills\\capgo"},
    {L"Grok", L".grok\\skills\\capgo"},
};

#ifndef AGENT_HOME_DIR
static bool agent_home_dir(WCHAR *out, int cap)
{
    DWORD n = GetEnvironmentVariableW(L"USERPROFILE", out, (DWORD)cap);
    if (n && n < (DWORD)cap)
        return true;
    if (S.folder && SUCCEEDED(S.folder(NULL, CSIDL_PROFILE, NULL, 0, out)) && out[0])
        return true;
    return false;
}
#endif

static bool agent_ensure_dirs(const WCHAR *dir)
{
    WCHAR tmp[MAX_PATH * 2];
    int len = lstrlenW(dir);
    if (len <= 0 || len >= COUNTOF(tmp))
        return false;
    lstrcpynW(tmp, dir, COUNTOF(tmp));
    int i = 0;
    if (tmp[0] && tmp[1] == L':' && (tmp[2] == L'\\' || tmp[2] == L'/'))
        i = 3;
    else if (tmp[0] == L'\\' && tmp[1] == L'\\')
        i = 2;
    for (; tmp[i]; i++) {
        if (tmp[i] == L'\\' || tmp[i] == L'/') {
            WCHAR sep = tmp[i];
            tmp[i] = 0;
            if (tmp[0])
                CreateDirectoryW(tmp, NULL);
            tmp[i] = sep;
        }
    }
    CreateDirectoryW(tmp, NULL);
    DWORD attr = GetFileAttributesW(tmp);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static bool agent_skill_paths(int idx, WCHAR *dir_out, int dir_cap, WCHAR *file_out, int file_cap)
{
    if (idx < 0 || idx >= COUNTOF(kAgentSkills))
        return false;
    WCHAR home[MAX_PATH];
    if (!agent_home_dir(home, COUNTOF(home)))
        return false;
    int hlen = lstrlenW(home);
    while (hlen > 0 && (home[hlen - 1] == L'\\' || home[hlen - 1] == L'/'))
        home[--hlen] = 0;
    if (hlen + lstrlenW(kAgentSkills[idx].rel_dir) + 12 >= dir_cap ||
        hlen + lstrlenW(kAgentSkills[idx].rel_dir) + 12 >= file_cap)
        return false;
    wsprintfW(dir_out, L"%s\\%s", home, kAgentSkills[idx].rel_dir);
    wsprintfW(file_out, L"%s\\SKILL.md", dir_out);
    return true;
}

static bool agent_skill_installed(int idx)
{
    WCHAR dir[MAX_PATH * 2], file[MAX_PATH * 2];
    if (!agent_skill_paths(idx, dir, COUNTOF(dir), file, COUNTOF(file)))
        return false;
    DWORD attr = GetFileAttributesW(file);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

static bool agent_skill_set(int idx, bool install, WCHAR *file_out, int file_cap)
{
    WCHAR dir[MAX_PATH * 2], file[MAX_PATH * 2];
    if (!agent_skill_paths(idx, dir, COUNTOF(dir), file, COUNTOF(file)))
        return false;
    if (file_out && file_cap > 0)
        lstrcpynW(file_out, file, file_cap);
    if (!install) {
        DWORD attr = GetFileAttributesW(file);
        if (attr != INVALID_FILE_ATTRIBUTES && !DeleteFileW(file))
            return false;
        RemoveDirectoryW(dir);
        return true;
    }
    HRSRC rs = FindResourceW(S.inst, MAKEINTRESOURCEW(IDR_AGENT_SKILL), RT_RCDATA);
    HGLOBAL hg = rs ? LoadResource(S.inst, rs) : NULL;
    const void *data = hg ? LockResource(hg) : NULL;
    DWORD sz = rs ? SizeofResource(S.inst, rs) : 0;
    if (!data || !sz || !agent_ensure_dirs(dir))
        return false;
    HANDLE f = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    DWORD wr = 0;
    bool ok = WriteFile(f, data, sz, &wr, NULL) && wr == sz;
    CloseHandle(f);
    return ok;
}

static void agent_norm_dir(const WCHAR *s, int len, WCHAR *out, int cap)
{
    int i = 0;
    while (i < len && (s[i] == L' ' || s[i] == L'\t' || s[i] == L'"'))
        i++;
    while (len > i && (s[len - 1] == L' ' || s[len - 1] == L'\t' || s[len - 1] == L'"'))
        len--;
    while (len > i && (s[len - 1] == L'\\' || s[len - 1] == L'/')) {
        if (len - i == 3 && s[i + 1] == L':')
            break;
        len--;
    }
    int n = MINI(cap - 1, len - i);
    if (n > 0)
        memcpy(out, s + i, (size_t)n * sizeof(WCHAR));
    out[n > 0 ? n : 0] = 0;
}

static bool agent_path_edit(bool write, bool add, bool *out_present)
{
    typedef LSTATUS(WINAPI *PFN_RegOpenKeyExW)(HKEY, LPCWSTR, DWORD, REGSAM, PHKEY);
    typedef LSTATUS(WINAPI *PFN_RegQueryValueExW)(HKEY, LPCWSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD);
    typedef LSTATUS(WINAPI *PFN_RegSetValueExW)(HKEY, LPCWSTR, DWORD, DWORD, const BYTE *, DWORD);
    typedef LSTATUS(WINAPI *PFN_RegCloseKey)(HKEY);

    if (out_present)
        *out_present = false;
    if (!S.agent_cli_dir[0])
        return false;
    HMODULE adv = LoadLibraryW(L"advapi32.dll");
    if (!adv)
        return false;
    PFN_RegOpenKeyExW reg_open = (PFN_RegOpenKeyExW)(void *)GetProcAddress(adv, "RegOpenKeyExW");
    PFN_RegQueryValueExW reg_query = (PFN_RegQueryValueExW)(void *)GetProcAddress(adv, "RegQueryValueExW");
    PFN_RegSetValueExW reg_set = (PFN_RegSetValueExW)(void *)GetProcAddress(adv, "RegSetValueExW");
    PFN_RegCloseKey reg_close = (PFN_RegCloseKey)(void *)GetProcAddress(adv, "RegCloseKey");
    if (!reg_open || !reg_query || !reg_set || !reg_close) {
        FreeLibrary(adv);
        return false;
    }

    HKEY hk = NULL;
    LSTATUS st = reg_open(HKEY_CURRENT_USER, L"Environment", 0, write ? (KEY_READ | KEY_WRITE) : KEY_READ, &hk);
    if (st != ERROR_SUCCESS) {
        FreeLibrary(adv);
        return false;
    }

    DWORD type = 0, cb = 0;
    st = reg_query(hk, L"Path", NULL, &type, NULL, &cb);
    WCHAR *buf = NULL;
    if (st == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && cb > 0 && cb < (1u << 20)) {
        buf = mem_alloc(cb + sizeof(WCHAR) * 2);
        if (!buf || reg_query(hk, L"Path", NULL, &type, (LPBYTE)buf, &cb) != ERROR_SUCCESS) {
            mem_free(buf);
            reg_close(hk);
            FreeLibrary(adv);
            return false;
        }
        buf[cb / sizeof(WCHAR)] = 0;
    } else if (st != ERROR_FILE_NOT_FOUND) {
        reg_close(hk);
        FreeLibrary(adv);
        return false;
    }

    WCHAR target[MAX_PATH];
    agent_norm_dir(S.agent_cli_dir, lstrlenW(S.agent_cli_dir), target, COUNTOF(target));
    bool found = false;
    Str rebuilt = {0};

    if (buf) {
        const WCHAR *p = buf;
        while (*p) {
            const WCHAR *semi = wcschr(p, L';');
            int seg_len = semi ? (int)(semi - p) : lstrlenW(p);
            WCHAR norm[MAX_PATH * 2];
            agent_norm_dir(p, seg_len, norm, COUNTOF(norm));
            bool eq = norm[0] && lstrcmpiW(norm, target) == 0;
            if (eq)
                found = true;
            if (write && norm[0] && !eq) {
                if (rebuilt.n)
                    str_add(&rebuilt, L";");
                str_addn(&rebuilt, p, seg_len);
            }
            if (!semi)
                break;
            p = semi + 1;
        }
        mem_free(buf);
    }

    if (out_present)
        *out_present = found;

    bool ok = true;
    if (write) {
        if (add) {
            if (rebuilt.n)
                str_add(&rebuilt, L";");
            str_add(&rebuilt, target);
        }
        const WCHAR *val = rebuilt.p ? rebuilt.p : L"";
        DWORD vbytes = (DWORD)((lstrlenW(val) + 1) * sizeof(WCHAR));
        ok = reg_set(hk, L"Path", 0, REG_EXPAND_SZ, (const BYTE *)val, vbytes) == ERROR_SUCCESS;
        if (ok) {
            if (out_present)
                *out_present = add;
            SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"Environment", SMTO_ABORTIFHUNG, 500, NULL);
        }
    }

    str_free(&rebuilt);
    reg_close(hk);
    FreeLibrary(adv);
    return ok;
}

static void agent_sync_state(void)
{
    WCHAR exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, exe, COUNTOF(exe));
    S.agent_cli_path[0] = 0;
    S.agent_cli_dir[0] = 0;
    S.agent_cli_exists = false;
    if (n && n < COUNTOF(exe)) {
        WCHAR *dot = wcsrchr(exe, L'.');
        if (dot && (int)(dot - exe) + 5 <= COUNTOF(S.agent_cli_path)) {
            lstrcpynW(S.agent_cli_path, exe, COUNTOF(S.agent_cli_path));
            lstrcpyW(S.agent_cli_path + (dot - exe), L".com");
            DWORD a = GetFileAttributesW(S.agent_cli_path);
            S.agent_cli_exists = a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
        }
        WCHAR *sl = wcsrchr(exe, L'\\');
        if (sl && (int)(sl - exe) < COUNTOF(S.agent_cli_dir)) {
            int dlen = (int)(sl - exe);
            memcpy(S.agent_cli_dir, exe, (size_t)dlen * sizeof(WCHAR));
            S.agent_cli_dir[dlen] = 0;
        }
    }
    bool in_path = false;
    agent_path_edit(false, false, &in_path);
    S.agent_in_path = in_path;
    const WCHAR *st = !S.agent_cli_exists ? T(AG_PATH_MISSING)
                    : S.agent_in_path     ? T(AG_PATH_IN)
                                          : T(AG_PATH_OUT);
    lstrcpynW(S.agent_path_state, st, COUNTOF(S.agent_path_state));
}

static void agent_sync_summary(void)
{
    int installed = 0;
    for (int i = 0; i < COUNTOF(kAgentSkills); i++)
        if (agent_skill_installed(i))
            installed++;
    wsprintfW(S.agent_skill_summary, T(AG_SKILL_COUNT), installed, COUNTOF(kAgentSkills));
}

static void agent_refresh_ui(HWND page, bool reflow)
{
    agent_sync_state();
    agent_sync_summary();
    if (!page)
        return;
    SetDlgItemTextW(page, PREF_AGENT_PATH, S.agent_cli_path);
    SetDlgItemTextW(page, PREF_AGENT_PATH_STATE, S.agent_path_state);
    HWND pbtn = GetDlgItem(page, PREF_AGENT_PATH_BTN);
    if (pbtn) {
        SetWindowTextW(pbtn, S.agent_in_path ? T(AG_PATH_REMOVE) : T(AG_PATH_ADD));
        look(pbtn, S.agent_in_path ? LOOK_PLAIN : LOOK_PRIMARY);
        EnableWindow(pbtn, S.agent_cli_exists || S.agent_in_path);
        InvalidateRect(pbtn, NULL, FALSE);
    }
    SetDlgItemTextW(page, PREF_AGENT_SKILL_SUMMARY, S.agent_skill_summary);
    for (int i = 0; i < COUNTOF(kAgentSkills); i++)
        CheckDlgButton(page, PREF_AG_SKILL_BASE + i, agent_skill_installed(i) ? BST_CHECKED : BST_UNCHECKED);
    if (reflow) {
        S.page_width[PG_AGENT] = 0;
        layout_pages();
    }
}

static void set_language(int lang)
{
    int previous = lang_choice();
    lang_choose(lang);
    if (!apply()) {
        lang_choose(previous);
        return;
    }
    RECT rc;
    GetWindowRect(S.dlg, &rc);
    S.at.x = rc.left;
    S.at.y = rc.top;
    S.reopen = true;
    EndDialog(S.dlg, 0);
}

/* One scalar carries the saved layout to the daemon without a second INI read.
 * Each entry is a four-bit tool ID with its enabled flag in bit four; bit 55
 * carries toolbar_fold. Actions fit in 8 four-bit slots (ID bits 0..2, enabled bit 3). */
static bool apply_toolbar(void)
{
    if (!save_settings())
        return false;
    uint64_t packed = 0;
    for (int i = T_LAST - 1; i >= 0; i--) {
        unsigned tool = S.cfg.toolbar.order[i];
        unsigned entry = tool | ((S.cfg.toolbar.enabled & (1u << tool)) ? 16u : 0u);
        packed = (packed << 5) | entry;
    }
    if (S.cfg.toolbar.fold)
        packed |= 1ULL << (T_LAST * 5);
    notify_daemon(SETTINGS_TOOLBAR, (LPARAM)packed);

    uint64_t apacked = 0;
    for (int i = TB_ACT_COUNT - 1; i >= 0; i--) {
        unsigned act = S.cfg.toolbar.action_order[i];
        unsigned entry = act | ((S.cfg.toolbar.action_enabled & (1u << act)) ? 16u : 0u);
        apacked = (apacked << 5) | entry;
    }
    notify_daemon(SETTINGS_TOOLBAR_ACTIONS, (LPARAM)apacked);

    uint64_t mpacked = ((uint64_t)(S.cfg.toolbar.folded >> T_RECT) & ((1ULL << T_LAST) - 1)) |
                       ((uint64_t)(S.cfg.toolbar.action_folded & ((1u << TB_ACT_COUNT) - 1u)) << 16);
    notify_daemon(SETTINGS_TOOLBAR_MORE, (LPARAM)mpacked);
    refresh_toolbar_ui();
    return true;
}

static bool apply_toolbar_key(bool actions, int item, bool custom, TbKey key)
{
    if (!save_settings())
        return false;
    notify_daemon(SETTINGS_TOOLBAR_KEY, (LPARAM)toolbar_pack_key(actions, item, custom, key));
    refresh_toolbar_ui();
    return true;
}

bool settings_read_toolbar(ToolbarLayout *layout, uint64_t packed)
{
    _Static_assert(T_LAST * 5 + 1 <= 64 && T_LAST < 16, "toolbar layout fits in LPARAM");
    ToolbarLayout saved = *layout;
    saved.enabled = 0;
    unsigned seen = 0;
    for (int i = 0; i < T_LAST; i++, packed >>= 5) {
        unsigned tool = packed & 15;
        if (tool < T_RECT || tool > T_LAST || (seen & (1u << tool)))
            return false;
        seen |= 1u << tool;
        saved.order[i] = (uint8_t)tool;
        if (packed & 16)
            saved.enabled |= 1u << tool;
    }
    saved.fold = (packed & 1u) != 0;
    *layout = saved;
    return true;
}

bool settings_read_toolbar_actions(ToolbarLayout *layout, uint64_t packed)
{
    _Static_assert(TB_ACT_COUNT * 5 <= 64 && TB_ACT_COUNT <= 16, "action layout fits in LPARAM");
    ToolbarLayout saved = *layout;
    saved.action_enabled = 0;
    unsigned seen = 0;
    for (int i = 0; i < TB_ACT_COUNT; i++, packed >>= 5) {
        unsigned act = packed & 15;
        if (act >= TB_ACT_COUNT || (seen & (1u << act)))
            return false;
        seen |= 1u << act;
        saved.action_order[i] = (uint8_t)act;
        if (packed & 16)
            saved.action_enabled |= 1u << act;
    }
    *layout = saved;
    return true;
}

bool settings_read_toolbar_more(ToolbarLayout *layout, uint64_t packed)
{
    _Static_assert(T_LAST <= 16 && TB_ACT_COUNT <= 16, "more masks fit in LPARAM");
    layout->folded = (unsigned)((packed & ((1ULL << T_LAST) - 1)) << T_RECT);
    layout->action_folded = (unsigned)((packed >> 16) & ((1u << TB_ACT_COUNT) - 1u));
    return true;
}

bool settings_set_switch(Config *cfg, int id, bool on)
{
    switch (id) {
    case IDC_TRAY: cfg->tray = on; break;
    case IDC_OPEN_CAPTURE: cfg->open_capture = on; break;
    case IDC_DEBUG_LOG: cfg->debug_log = on; break;
    case IDC_PIN_TOP: cfg->pin_top = on; break;
    case IDC_PIN_FRAME: cfg->pin_frame = on; break;
    case IDC_PIN_TEXT: cfg->pin_text = on; break;
    case IDC_SHELF_ENABLED: cfg->shelf_enabled = on; break;
    case IDC_SHELF_AUTO: cfg->shelf_auto_capture = on; break;
    case IDC_U_AUTO: cfg->auto_update = on; break;
    case IDC_EXIT_ASK: cfg->exit_ask = on; break;
    case IDC_CLI_CAPTURE: cfg->cli_capture = on; break;
    case IDC_HK_FULLSCREEN: cfg->block_fullscreen = on; break;
    case IDC_ALSO_SAVE: cfg->also_save = on; break;
    case IDC_APP_NAME: cfg->app_name = on; break;
    case PREF_COUNTDOWN: cfg->rec_countdown = on ? 3 : 0; break;
    case PREF_CURSOR: cfg->rec_cursor = on; break;
    case PREF_CLICK_FX: cfg->rec_click_fx = on; break;
    default: return false;
    }
    return true;
}

static void page_command(HWND page, int id, int code, HWND ctl)
{
    WCHAR path[MAX_PATH];
    if (id >= PREF_HELP && code == BN_CLICKED) {
        int text = id - PREF_HELP;
        if (text < S_COUNT)
            show_tip(ctl, g_tr[text], false);
        return;
    }
    if (code == CBN_SELCHANGE && (id == PREF_REC_FORMAT || id == PREF_FPS || id == PREF_AUDIO || id == PREF_SHELF_MAX)) {
        int value = (int)SendMessageW(ctl, CB_GETCURSEL, 0, 0);
        if (value < 0) return;
        if (id == PREF_REC_FORMAT) {
            S.cfg.rec_format = value;
            EnableWindow(GetDlgItem(page, PREF_AUDIO), value == REC_FMT_MP4);
        } else if (id == PREF_FPS) {
            S.cfg.rec_fps = rec_frame_rates[value];
        } else if (id == PREF_SHELF_MAX) {
            S.cfg.shelf_max_items = shelf_max_presets[CLAMPI(value, 0, COUNTOF(shelf_max_presets) - 1)];
        } else S.cfg.rec_audio = value;
        apply();
        return;
    }
    if (id == IDC_LANG) {
        int lang = (int)SendMessageW(ctl, CB_GETCURSEL, 0, 0) - 1; /* the first entry is LG_AUTO */
        if (code != CBN_SELCHANGE || lang == lang_choice())
            return;
        if (S.busy || S.ocr_busy || S.tr_testing) /* a worker thread is about to report to this window */
            SendMessageW(ctl, CB_SETCURSEL, (WPARAM)(lang_choice() + 1), 0);
        else
            set_language(lang);
        return;
    }
    if (page == S.page[PG_TRANSLATE] && tr_handle_command(page, id, code, ctl))
        return;
    int *choice = id == IDC_THEME ? &S.cfg.theme : id == IDC_DETECT ? &S.cfg.detect : id == IDC_NAME ? &S.cfg.name
                 : id == IDC_APP_TITLE ? &S.cfg.app_title : id == PREF_PRIVACY_MODE ? &S.cfg.privacy_whole_line : NULL;
    if (choice) { /* a list of a setting's values, in their order */
        int i = (int)SendMessageW(ctl, CB_GETCURSEL, 0, 0);
        if (code == CBN_SELCHANGE && i >= 0) {
            *choice = i;
            apply();
            if (id == IDC_THEME) {
                pref_palette();
                tr_apply_theme_edits();
                RedrawWindow(S.dlg, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE);
            }
        }
        return;
    }
    if (id >= IDC_HK_FIELD1 && id < IDC_HK_FIELD1 + HK_COUNT - 1) {
        int hk = id - IDC_HK_FIELD1 + 1;
        if (code == HKN_BEGIN) {
            notify_daemon(SETTINGS_RELEASE_KEYS, false); /* let our own hotkeys reach the field */
        } else if (code == HKN_DONE) {
            HkField *f = (HkField *)GetWindowLongPtrW(ctl, GWLP_USERDATA);
            S.cfg.mod[hk] = f->mod;
            S.cfg.vk[hk] = f->vk;
            apply();
        }
        return;
    }
    if (id >= IDC_HK_CLEAR1 && id <= IDC_HK_CLEAR9) {
        int hk = id - IDC_HK_CLEAR1 + 1;
        S.cfg.mod[hk] = S.cfg.vk[hk] = 0;
        show_hotkeys();
        apply();
        return;
    }
    if (code != BN_CLICKED)
        return;
    if (ctl && ((DWORD)GetWindowLongPtrW(ctl, GWL_STYLE) & BS_TYPEMASK) == BS_AUTOCHECKBOX) {
        bool on = IsDlgButtonChecked(page, id) == BST_CHECKED;
        if (settings_set_switch(&S.cfg, id, on)) {
            if (id == IDC_APP_NAME)
                EnableWindow(GetDlgItem(page, IDC_APP_TITLE), on);
            if (id == IDC_SHELF_ENABLED) {
                EnableWindow(GetDlgItem(page, IDC_SHELF_AUTO), on);
                EnableWindow(GetDlgItem(page, PREF_SHELF_MAX), on);
            }
            if (save_settings())
                notify_daemon(id, on);
            return;
        }
    }
    if (id >= PREF_AG_SKILL_BASE && id < PREF_AG_SKILL_BASE + COUNTOF(kAgentSkills)) {
        int idx = id - PREF_AG_SKILL_BASE;
        bool want = IsDlgButtonChecked(page, id) == BST_CHECKED;
        WCHAR dest[MAX_PATH * 2] = {0}, status[512];
        if (agent_skill_set(idx, want, dest, COUNTOF(dest))) {
            if (want) {
                WCHAR head[MAX_PATH * 2];
                lstrcpynW(head, dest, COUNTOF(head));
                wsprintfW(status, T(AG_SKILL_INSTALLED), kAgentSkills[idx].name, head);
            } else {
                wsprintfW(status, T(AG_SKILL_REMOVED), kAgentSkills[idx].name);
            }
        } else {
            wsprintfW(status, T(AG_SKILL_FAILED), kAgentSkills[idx].name);
            CheckDlgButton(page, id, agent_skill_installed(idx) ? BST_CHECKED : BST_UNCHECKED);
        }
        SetDlgItemTextW(page, PREF_AGENT_STATUS, status);
        agent_sync_summary();
        SetDlgItemTextW(page, PREF_AGENT_SKILL_SUMMARY, S.agent_skill_summary);
        S.page_width[PG_AGENT] = 0;
        layout_pages();
        return;
    }
    switch (id) {
    case PREF_TOOL_FOLD:
        S.cfg.toolbar.fold = IsDlgButtonChecked(page, PREF_TOOL_FOLD) == BST_CHECKED;
        apply_toolbar();
        break;
    case PREF_AGENT_PATH_BTN: {
        bool want_add = !S.agent_in_path;
        bool ok = agent_path_edit(true, want_add, NULL);
        SetDlgItemTextW(page, PREF_AGENT_STATUS,
                        ok ? (want_add ? T(AG_PATH_ADDED) : T(AG_PATH_REMOVED)) : T(AG_PATH_FAILED));
        agent_refresh_ui(page, true);
        break;
    }
    case PREF_AGENT_COPY_TEST:
        clip_put_text(S.dlg, L"CapGo.com status --json");
        show_tip(ctl, T(AG_COPIED), true);
        break;
    case PREF_AGENT_COPY_NPX:
        clip_put_text(S.dlg, L"npx skills add dark-hxx/CapGo -g");
        show_tip(ctl, T(AG_COPIED), true);
        break;
    case PREF_AGENT_INSTALL_ALL: {
        int ok_count = 0, fail_idx = -1;
        for (int i = 0; i < COUNTOF(kAgentSkills); i++) {
            if (agent_skill_set(i, true, NULL, 0))
                ok_count++;
            else if (fail_idx < 0)
                fail_idx = i;
        }
        WCHAR status[160];
        if (ok_count == COUNTOF(kAgentSkills))
            wsprintfW(status, T(AG_ALL_DONE), ok_count);
        else
            wsprintfW(status, T(AG_SKILL_FAILED), kAgentSkills[fail_idx >= 0 ? fail_idx : 0].name);
        SetDlgItemTextW(page, PREF_AGENT_STATUS, status);
        agent_refresh_ui(page, true);
        break;
    }
    case PREF_RECORD_KEYS:
    case PREF_PICK_KEYS:
        select_page(PG_HOTKEYS);
        SetFocus(GetDlgItem(S.page[PG_HOTKEYS], IDC_HK_FIELD1 + (id == PREF_RECORD_KEYS ? HK_RECORD : HK_PICK) - 1));
        break;
    case PREF_TO_BUILTIN:
        show_help(S.dlg);
        break;
    case PREF_PICK_FMT:
    case PREF_PICK_FMT + 60:
        S.cfg.color_hex = id == PREF_PICK_FMT;
        apply();
        break;
    case PREF_FOLLOW:
    case PREF_CUSTOM:
        S.custom = id == PREF_CUSTOM;
        if (!S.custom) {
            S.cfg.rec_dir[0] = 0;
            apply();
        }
        show_rec_dir();
        break;
    case PREF_SCREEN_APPLY:
    case PREF_REC_APPLY:
        commit_location_dir(page, GetDlgItem(page, id == PREF_REC_APPLY ? IDC_REC_DIR : IDC_SAVE_DIR), false, true);
        break;
    case PREF_APPS_APPLY:
        GetDlgItemTextW(page, PREF_APPS_EDIT, S.cfg.block_apps, COUNTOF(S.cfg.block_apps));
        apply();
        show_tip(ctl, T(P_SAVED), true);
        break;
    case IDC_AUTOSTART: {
        bool on = IsDlgButtonChecked(page, IDC_AUTOSTART) == BST_CHECKED;
        if (!autostart_set(on)) {
            pref_alert(on ? T(AUTOSTART_ADD_FAILED) : T(AUTOSTART_DEL_FAILED), false);
            CheckDlgButton(page, IDC_AUTOSTART, autostart_on() ? BST_CHECKED : BST_UNCHECKED);
        }
        break;
    }
    case IDC_DXGI:
    case IDC_GDI:
        S.cfg.gdi = id == IDC_GDI;
        apply();
        break;
    case IDC_OPEN_INI:
        ensure_ini(path);
        if (S.shell_exec)
            S.shell_exec(S.dlg, L"open", path, NULL, NULL, SW_SHOWNORMAL);
        break;
    case IDC_OPEN_LOG:
        ensure_ini(path);
        config_log_path(path, COUNTOF(path));
        if (path[0]) {
            HANDLE f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, NULL);
            if (f != INVALID_HANDLE_VALUE)
                CloseHandle(f);
            if (S.shell_exec)
                S.shell_exec(S.dlg, L"open", path, NULL, NULL, SW_SHOWNORMAL);
        }
        break;
    case IDC_OPEN_DIR:
        ensure_ini(path);
        open_in_explorer(ctl, path, true);
        break;
    case PREF_SAVE_OPEN: {
        WCHAR dir[MAX_PATH], rec[MAX_PATH];
        resolve_save_dirs(!S.cfg.save_dir[0], false, dir, rec);
        open_in_explorer(ctl, dir, false);
        break;
    }
    case PREF_REC_OPEN: {
        WCHAR dir[MAX_PATH], rec[MAX_PATH];
        if (S.custom && S.cfg.rec_dir[0])
            lstrcpynW(rec, S.cfg.rec_dir, MAX_PATH);
        else
            resolve_save_dirs(false, !S.cfg.save_dir[0], dir, rec);
        open_in_explorer(ctl, rec, false);
        break;
    }
    case IDC_PROJECT:
        if (S.shell_exec)
            S.shell_exec(S.dlg, L"open", L"https://" UPDATE_HOST UPDATE_REPO, NULL, NULL, SW_SHOWNORMAL);
        break;
    case IDC_U_CHECK:
        upd_check();
        break;
    case IDC_U_INSTALL:
        upd_install();
        break;
    case IDC_O_MODEL:
        if (S.ocr_busy || !S.cfg.ocr_small || !ocr_small_installed()) ocr_install(true);
        else {
            S.cfg.ocr_small = false;
            apply();
            ocr_show();
        }
        break;
    case IDC_O_SMALL_REMOVE:
        if (ocr_small_remove()) {
            S.cfg.ocr_small = false;
            apply();
        } else SetDlgItemTextW(page, IDC_O_STATUS, T(O_WRITE_FAILED));
        ocr_show();
        break;
    case IDC_O_INSTALL:
        ocr_install(false);
        break;
    case IDC_O_REMOVE:
        SetDlgItemTextW(page, IDC_O_STATUS, ocr_remove() ? L"" : T(O_WRITE_FAILED));
        ocr_show();
        notify_daemon(SETTINGS_RELOAD, false); /* its toolbar no longer has the text buttons */
        break;
    case IDC_SAVE_PICK: {
        WCHAR init[MAX_PATH], unused[MAX_PATH];
        resolve_save_dirs(false, false, init, unused);
        if (pick_path(S.dlg, S.cfg.save_dir, COUNTOF(S.cfg.save_dir), false, init, T(C_SAVE_DIR))) {
            style.well_error = NULL;
            show_save_dir();
            apply();
            invalidate_well(GetDlgItem(page, IDC_SAVE_DIR));
        }
        break;
    }
    case IDC_REC_PICK: {
        const WCHAR *init = (S.custom && S.cfg.rec_dir[0]) ? S.cfg.rec_dir : S.shared_path;
        if (pick_path(S.dlg, S.cfg.rec_dir, COUNTOF(S.cfg.rec_dir), false, init, T(C_REC_DIR))) {
            style.well_error = NULL;
            S.custom = true;
            show_rec_dir();
            apply();
        }
        break;
    }
    case IDC_HELPBTN:
    case IDC_BUILTIN:
        show_help(S.dlg);
        break;
    case IDC_HK_APPS:
        lang_dialog_box(S.inst, IDD_APPS, S.dlg, apps_proc);
        break;
    case IDC_DEFAULTS: {
        Config d;
        config_defaults(&d);
        if (page == S.page[PG_GENERAL]) {
            S.cfg.tray = d.tray;
            CheckDlgButton(page, IDC_TRAY, d.tray ? BST_CHECKED : BST_UNCHECKED);
            S.cfg.open_capture = d.open_capture;
            CheckDlgButton(page, IDC_OPEN_CAPTURE, d.open_capture ? BST_CHECKED : BST_UNCHECKED);
            S.cfg.debug_log = d.debug_log;
            CheckDlgButton(page, IDC_DEBUG_LOG, d.debug_log ? BST_CHECKED : BST_UNCHECKED);
            S.cfg.theme = d.theme;
            SendDlgItemMessageW(page, IDC_THEME, CB_SETCURSEL, (WPARAM)d.theme, 0);
            if (!S.portable && (autostart_on() || autostart_set(true))) /* on by default */
                CheckDlgButton(page, IDC_AUTOSTART, BST_CHECKED);
            if (lang_choice() != LG_AUTO && !S.busy && !S.ocr_busy) { /* as for the list of languages */
                set_language(LG_AUTO);
                return;
            }
        } else if (page == S.page[PG_CAPTURE]) {
            S.cfg.gdi = d.gdi;
            CheckRadioButton(page, IDC_DXGI, IDC_GDI, d.gdi ? IDC_GDI : IDC_DXGI);
            S.cfg.detect = d.detect;
            S.cfg.privacy_whole_line = d.privacy_whole_line;
            SendDlgItemMessageW(page, PREF_PRIVACY_MODE, CB_SETCURSEL, d.privacy_whole_line, 0);
            SendDlgItemMessageW(page, IDC_DETECT, CB_SETCURSEL, (WPARAM)d.detect, 0);
            S.cfg.exit_ask = d.exit_ask;
            CheckDlgButton(page, IDC_EXIT_ASK, d.exit_ask ? BST_CHECKED : BST_UNCHECKED);
            S.cfg.save_dir[0] = 0;
            show_save_dir();
            S.cfg.name = d.name;
            SendDlgItemMessageW(page, IDC_NAME, CB_SETCURSEL, (WPARAM)d.name, 0);
            S.cfg.app_name = d.app_name;
            CheckDlgButton(page, IDC_APP_NAME, d.app_name ? BST_CHECKED : BST_UNCHECKED);
            S.cfg.app_title = d.app_title;
            SendDlgItemMessageW(page, IDC_APP_TITLE, CB_SETCURSEL, (WPARAM)d.app_title, 0);
            EnableWindow(GetDlgItem(page, IDC_APP_TITLE), d.app_name);
            S.cfg.also_save = d.also_save;
            CheckDlgButton(page, IDC_ALSO_SAVE, d.also_save ? BST_CHECKED : BST_UNCHECKED);
        } else if (page == S.page[PG_TOOLBAR]) {
            toollist_cancel_all();
            S.cfg.toolbar = d.toolbar;
            CheckDlgButton(page, PREF_TOOL_FOLD, d.toolbar.fold ? BST_CHECKED : BST_UNCHECKED);
            refresh_toolbar_ui();
        } else if (page == S.page[PG_PIN]) {
            S.cfg.pin_top = d.pin_top;
            S.cfg.pin_frame = d.pin_frame;
            S.cfg.pin_text = d.pin_text;
            S.cfg.shelf_enabled = d.shelf_enabled;
            S.cfg.shelf_auto_capture = d.shelf_auto_capture;
            S.cfg.shelf_max_items = d.shelf_max_items;
            CheckDlgButton(page, IDC_PIN_TOP, d.pin_top);
            CheckDlgButton(page, IDC_PIN_FRAME, d.pin_frame);
            CheckDlgButton(page, IDC_PIN_TEXT, d.pin_text);
            show_shelf_options();
        } else if (page == S.page[PG_PICKER]) {
            S.cfg.color_hex = d.color_hex;
            CheckRadioButton(page, PREF_PICK_FMT, PREF_PICK_FMT + 60,
                             d.color_hex ? PREF_PICK_FMT : PREF_PICK_FMT + 60);
        } else if (page == S.page[PG_RECORD]) {
            S.cfg.rec_dir[0] = 0;
            S.cfg.rec_format = d.rec_format;
            S.cfg.rec_fps = d.rec_fps;
            S.cfg.rec_countdown = d.rec_countdown;
            S.cfg.rec_cursor = d.rec_cursor;
            S.cfg.rec_click_fx = d.rec_click_fx;
            S.cfg.rec_audio = d.rec_audio;
            S.custom = false;
            SendDlgItemMessageW(page, PREF_REC_FORMAT, CB_RESETCONTENT, 0, 0);
            SendDlgItemMessageW(page, PREF_FPS, CB_RESETCONTENT, 0, 0);
            SendDlgItemMessageW(page, PREF_AUDIO, CB_RESETCONTENT, 0, 0);
            populate_page(PG_RECORD);
        } else if (page == S.page[PG_HOTKEYS]) {
            memcpy(S.cfg.mod, d.mod, sizeof d.mod);
            memcpy(S.cfg.vk, d.vk, sizeof d.vk);
            show_hotkeys();
            S.cfg.block_fullscreen = d.block_fullscreen;
            CheckDlgButton(page, IDC_HK_FULLSCREEN, d.block_fullscreen ? BST_CHECKED : BST_UNCHECKED);
            S.cfg.block_apps[0] = 0;
            SetDlgItemTextW(page, PREF_APPS_EDIT, L"");
        } else if (page == S.page[PG_AGENT]) {
            S.cfg.cli_capture = d.cli_capture;
            CheckDlgButton(page, IDC_CLI_CAPTURE, d.cli_capture ? BST_CHECKED : BST_UNCHECKED);
        }
        apply();
        pref_palette();
        tr_apply_theme_edits();
        RedrawWindow(S.dlg, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE);
        break;
    }
    }
}

static INT_PTR CALLBACK page_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_INITDIALOG:
        return FALSE;
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT *item = (MEASUREITEMSTRUCT *)lp;
        if (item->CtlType == ODT_COMBOBOX) {
            item->itemHeight = dip(h, 26);
            return TRUE;
        }
        break;
    }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *item = (const DRAWITEMSTRUCT *)lp;
        if (item->CtlType == ODT_BUTTON) {
            paint_control(item->hwndItem, item->hDC, draw_pref_button);
            return TRUE;
        }
        if (item->CtlType == ODT_COMBOBOX) {
            if ((item->itemState & ODS_COMBOBOXEDIT) && GetDlgItem(item->hwndItem, PREF_COMBO_COVER))
                InvalidateRect(GetDlgItem(item->hwndItem, PREF_COMBO_COVER), NULL, FALSE);
            else
                combo_row(item->hwndItem, item->hDC, item->rcItem, (int)item->itemID, item->itemState);
            return TRUE;
        }
        break;
    }
    case WM_ERASEBKGND:
        paint_deck(h, (HDC)wp);
        SetWindowLongPtrW(h, DWLP_MSGRESULT, 1);
        return TRUE;
    case WM_CTLCOLORDLG:
        return (INT_PTR)style.paper_brush;
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, style.ink);
        SetBkColor((HDC)wp, style.high ? GetSysColor(COLOR_WINDOW) : style.well);
        return (INT_PTR)style.well_brush;
    case WM_CTLCOLORLISTBOX:
        SetTextColor((HDC)wp, style.ink);
        SetBkColor((HDC)wp, style.card);
        return (INT_PTR)style.card_brush;
    case WM_CTLCOLORSTATIC: {
        int lk = (int)GetWindowLongPtrW((HWND)lp, GWLP_USERDATA);
        if (lk == LOOK_WELL_TEXT || lk == LOOK_WELL_MUTED) {
            SetTextColor((HDC)wp, lk == LOOK_WELL_MUTED ? style.muted : style.ink);
            SetBkColor((HDC)wp, style.high ? GetSysColor(COLOR_WINDOW) : style.well);
            return (INT_PTR)style.well_brush;
        }
        bool card = ground((HWND)lp) == style.card;
        SetTextColor((HDC)wp, lk == LOOK_MUTED ? style.muted : style.ink);
        SetBkColor((HDC)wp, card ? style.card : style.paper);
        return (INT_PTR)(card ? style.card_brush : style.paper_brush);
    }
    case WM_LBUTTONDOWN:
        if (well_click_focus(h, (POINT){GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}))
            return TRUE;
        break;
    case WM_COMMAND:
        page_command(h, LOWORD(wp), HIWORD(wp), (HWND)lp);
        return TRUE;
    }
    return FALSE;
}

/* A single tip serves all pages: a small rounded card under its anchor, in the
 * preferences' colors. It never takes activation or the mouse. */
#define PREF_TIP_CLASS L"CapGo.preferences.tip"
static WCHAR tip_text[1024];
static LRESULT CALLBACK tip_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_NCHITTEST)
        return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE)
        return MA_NOACTIVATE;
    if (m == WM_ERASEBKGND)
        return 1;
    if (m == WM_PAINT || m == WM_PRINTCLIENT) {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)w;
        RECT r;
        GetClientRect(h, &r);
        SetDCBrushColor(dc, style.dark ? style.field : style.card);
        FillRect(dc, &r, GetStockObject(DC_BRUSH));
        HGDIOBJ old = SelectObject(dc, style.body);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, style.ink);
        InflateRect(&r, -dip(h, 12), -dip(h, 8));
        DrawTextW(dc, tip_text, -1, &r, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static bool ensure_tip(void)
{
    if (!pref_tip) {
        WNDCLASSW wc = {CS_DROPSHADOW, tip_proc, 0, 0, S.inst, NULL, LoadCursorW(NULL, IDC_ARROW), NULL, NULL,
                        PREF_TIP_CLASS};
        RegisterClassW(&wc); /* again after a language change reopened the window: already there */
        pref_tip = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, PREF_TIP_CLASS, NULL,
                                   WS_POPUP, 0, 0, 0, 0, S.dlg, NULL, S.inst, NULL);
        if (pref_tip) {
            DWORD round = 3; /* DWMWA_WINDOW_CORNER_PREFERENCE: DWMWCP_ROUNDSMALL */
            DwmSetWindowAttribute(pref_tip, 33, &round, sizeof round);
        }
    }
    return pref_tip != NULL;
}
#define PREF_TIP_TIMER 8573
static void hide_tip(void)
{
    if (!tip_anchor)
        return;
    ShowWindow(pref_tip, SW_HIDE);
    KillTimer(S.dlg, PREF_TIP_TIMER);
    tip_anchor = NULL;
}
static void show_tip(HWND anchor, const WCHAR *msg, bool timed)
{
    RECT r;
    if (!anchor || !IsWindowVisible(anchor) || !GetWindowRect(anchor, &r) || !ensure_tip())
        return;
    hide_tip();
    lstrcpynW(tip_text, msg, COUNTOF(tip_text));
    int pad_x = dip(anchor, 12), pad_y = dip(anchor, 8);
    RECT window, text = {0, 0, dip(anchor, 360), 0};
    HDC dc = GetDC(pref_tip);
    if (dc) {
        HGDIOBJ old = SelectObject(dc, style.body);
        DrawTextW(dc, tip_text, -1, &text, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        ReleaseDC(pref_tip, dc);
    }
    int w = text.right + 2 * pad_x, ht = text.bottom + 2 * pad_y;
    int x = r.left, y = r.bottom + dip(anchor, 4);
    if (GetWindowRect(S.dlg, &window)) {
        int gap = dip(anchor, 12);
        x = MAXI(window.left + gap, MINI(x, window.right - w - gap));
    }
    MONITORINFO mi = {sizeof mi};
    if (GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &mi)) {
        if (y + ht > mi.rcWork.bottom) /* no room below the anchor: above it */
            y = r.top - dip(anchor, 4) - ht;
        x = MAXI(mi.rcWork.left, MINI(x, mi.rcWork.right - w));
    }
    BOOL dark = style.dark;
    DwmSetWindowAttribute(pref_tip, 20, &dark, sizeof dark);
    SetWindowPos(pref_tip, HWND_TOP, x, y, w, ht, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(pref_tip, NULL, FALSE);
    tip_anchor = anchor;
    if (timed)
        SetTimer(S.dlg, PREF_TIP_TIMER, 6000, NULL);
}
/* The text of a control that is cut short, or explained, shown when the mouse rests on it. text: read
 * each time, so a path that changes is shown as it is now. */
static LRESULT CALLBACK hover_tip_proc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR text)
{
    if (m == WM_MOUSEMOVE && tip_anchor != h) {
        TRACKMOUSEEVENT t = {sizeof t, TME_HOVER | TME_LEAVE, h, HOVER_DEFAULT};
        TrackMouseEvent(&t);
    } else if (m == WM_MOUSEHOVER && *(const WCHAR *)text)
        show_tip(h, (const WCHAR *)text, false);
    else if ((m == WM_MOUSELEAVE || m == WM_LBUTTONDOWN || m == WM_NCDESTROY) && tip_anchor == h)
        hide_tip();
    if (m == WM_NCDESTROY)
        RemovePropW(h, L"CapGo.tip.bound");
    return S.subclass_default(h, m, w, l);
}
static void add_pref_tip(HWND page, int field, const WCHAR *text)
{
    HWND control = GetDlgItem(page, field);
    if (control && S.subclass)
        S.subclass(control, hover_tip_proc, 5, (DWORD_PTR)text);
}

/* ---- an alert in the same look: the message beside the program's icon, then OK, and Cancel
 * when it asks. Modal to the preferences; returns IDOK or IDCANCEL. ---- */
#define PREF_ALERT_CLASS L"CapGo.preferences.alert"
static struct {
    bool ask, keys; /* keys: used from the keyboard, so the chosen button shows its ring */
    int result;     /* 0 while open */
    int focus, hot, down; /* 0 OK, 1 Cancel, -1 none */
    RECT button[2], icon, body;
    const WCHAR *text;
} alert;
static int alert_hit(LPARAM l)
{
    POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    for (int i = 0; i <= (int)alert.ask; i++)
        if (PtInRect(&alert.button[i], p))
            return i;
    return -1;
}
static void alert_paint(HWND h, HDC target)
{
    RECT r;
    GetClientRect(h, &r);
    BITMAPINFO bi = {.bmiHeader = {sizeof(BITMAPINFOHEADER), r.right, -r.bottom, 1, 32, BI_RGB}};
    DWORD *bits = NULL;
    HDC dc = CreateCompatibleDC(target);
    HBITMAP bmp = dc ? CreateDIBSection(target, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0) : NULL;
    if (!bmp) {
        if (dc)
            DeleteDC(dc);
        return;
    }
    HGDIOBJ old_bmp = SelectObject(dc, bmp), old_font = SelectObject(dc, style.body);
    Pix saved = style.pix;
    style.pix = (Pix){bits, r.right, r.bottom, 0, 0};
    COLORREF bg = style.card;
    SetDCBrushColor(dc, bg);
    FillRect(dc, &r, GetStockObject(DC_BRUSH));
    int side = alert.icon.right - alert.icon.left;
    HICON icon = (HICON)LoadImageW(S.inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, side, side, 0);
    if (icon) {
        DrawIconEx(dc, alert.icon.left, alert.icon.top, icon, side, side, 0, NULL, DI_NORMAL);
        DestroyIcon(icon);
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, style.ink);
    RECT body = alert.body;
    DrawTextW(dc, alert.text, -1, &body, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
    for (int i = 0; i <= (int)alert.ask; i++) {
        RECT b = alert.button[i];
        bool primary = i == 0, lit = alert.hot == i, pressed = lit && alert.down == i;
        COLORREF face = primary ? style.accent : style.field;
        if (pressed)
            face = tone(face, style.ink, primary ? 60 : 30);
        else if (lit)
            face = primary ? tone(face, RGB(255, 255, 255), 30) : tone(face, style.ink, 14);
        float rad = (float)dip(h, 7);
        px_round((float)b.left, (float)b.top, (float)b.right, (float)b.bottom, rad, face);
        if (style.high && !primary)
            px_shape((float)b.left, (float)b.top, (float)b.right, (float)b.bottom, rad, 1.f, style.ink);
        if (alert.keys && alert.focus == i) {
            float g = (float)dip(h, 3);
            px_shape(b.left - g, b.top - g, b.right + g, b.bottom + g, rad + g, MAXI(1.5f, dip(h, 15) / 10.f),
                     style.high ? style.ink : tone(bg, style.accent, 150));
        }
        SelectObject(dc, primary ? style.nav_sel : style.body);
        SetTextColor(dc, primary ? style.on_accent : style.ink);
        DrawTextW(dc, primary ? T(OK_BTN) : T(TR_CANCEL), -1, &b, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    GdiFlush();
    BitBlt(target, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
    style.pix = saved;
    SelectObject(dc, old_font);
    SelectObject(dc, old_bmp);
    DeleteObject(bmp);
    DeleteDC(dc);
}
static LRESULT CALLBACK alert_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    case WM_PRINTCLIENT: {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)w;
        alert_paint(h, dc);
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int hot = alert_hit(l);
        if (hot != alert.hot) {
            alert.hot = hot;
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        alert.hot = -1;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_LBUTTONDOWN:
        alert.down = alert_hit(l);
        alert.keys = false;
        if (alert.down >= 0) {
            alert.focus = alert.down;
            SetCapture(h);
        }
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_LBUTTONUP: {
        int was = alert.down;
        alert.down = -1;
        if (GetCapture() == h)
            ReleaseCapture();
        if (was >= 0 && alert_hit(l) == was)
            alert.result = was ? IDCANCEL : IDOK;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        alert.down = -1;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_KEYDOWN:
        if (w == VK_ESCAPE)
            alert.result = alert.ask ? IDCANCEL : IDOK;
        else if (w == VK_RETURN || w == VK_SPACE)
            alert.result = alert.focus ? IDCANCEL : IDOK;
        else if (w == VK_TAB || w == VK_LEFT || w == VK_RIGHT) {
            if (alert.ask)
                alert.focus ^= 1;
            alert.keys = true;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_CLOSE:
        alert.result = alert.ask ? IDCANCEL : IDOK;
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static int pref_alert(const WCHAR *text, bool ask)
{
    hide_tip();
    WNDCLASSW wc = {CS_DROPSHADOW, alert_proc, 0, 0, S.inst, NULL, LoadCursorW(NULL, IDC_ARROW), NULL, NULL,
                    PREF_ALERT_CLASS};
    RegisterClassW(&wc);
    memset(&alert, 0, sizeof alert);
    alert.ask = ask;
    alert.hot = alert.down = -1;
    alert.text = text;
    HWND o = S.dlg;
    int pad = dip(o, 24), side = dip(o, 40), gap = dip(o, 16), width = dip(o, 420);
    int bh = dip(o, 32), bgap = dip(o, 10), body_w = width - 2 * pad - side - gap;
    RECT body = {0, 0, body_w, 0};
    int label[2] = {0, 0};
    HDC dc = GetDC(o);
    if (dc) {
        HGDIOBJ old = SelectObject(dc, style.body);
        DrawTextW(dc, text, -1, &body, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, style.nav_sel);
        for (int i = 0; i <= (int)ask; i++) {
            RECT t = {0};
            DrawTextW(dc, i ? T(TR_CANCEL) : T(OK_BTN), -1, &t, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
            label[i] = t.right;
        }
        SelectObject(dc, old);
        ReleaseDC(o, dc);
    }
    int text_h = MAXI(body.bottom, dip(o, 18)), block = MAXI(side, text_h);
    int height = pad + block + dip(o, 24) + bh + pad;
    alert.icon = (RECT){pad, pad, pad + side, pad + side};
    alert.body = (RECT){pad + side + gap, pad + (block - text_h) / 2, width - pad, pad + (block - text_h) / 2 + text_h};
    int top = height - pad - bh, right = width - pad;
    for (int i = 0; i <= (int)ask; i++) {
        int bw = MAXI(dip(o, 88), label[i] + dip(o, 32));
        alert.button[i] = (RECT){right - bw, top, right, top + bh};
        right -= bw + bgap;
    }
    RECT owner;
    GetWindowRect(o, &owner);
    int x = (owner.left + owner.right - width) / 2, y = (owner.top + owner.bottom - height) / 2;
    HWND w = CreateWindowExW(0, PREF_ALERT_CLASS, T(SETTINGS_TITLE), WS_POPUP, x, y, width, height, o, NULL, S.inst, NULL);
    if (!w)
        return ask ? MessageBoxW(o, text, T(SETTINGS_TITLE), MB_OKCANCEL | MB_ICONQUESTION)
                   : MessageBoxW(o, text, T(SETTINGS_TITLE), MB_OK | MB_ICONWARNING);
    DWORD round = 2; /* DWMWCP_ROUND */
    DwmSetWindowAttribute(w, 33, &round, sizeof round);
    BOOL dark = style.dark;
    DwmSetWindowAttribute(w, 20, &dark, sizeof dark);
    EnableWindow(o, FALSE);
    ShowWindow(w, SW_SHOW);
    MessageBeep(ask ? MB_ICONQUESTION : MB_ICONWARNING);
    MSG msg;
    while (!alert.result) {
        BOOL got = GetMessageW(&msg, NULL, 0, 0);
        if (got <= 0) {
            if (!got)
                PostQuitMessage((int)msg.wParam);
            alert.result = IDCANCEL;
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    EnableWindow(o, TRUE); /* first, so that the preferences take the activation back */
    DestroyWindow(w);
    return alert.result;
}
static void move_page(void)
{
    HWND page = S.page[S.active_page];
    RECT r;
    GetWindowRect(page, &r);
    MapWindowPoints(NULL, S.viewport, (POINT *)&r, 2);
    if (r.left == -S.scroll[SB_HORZ] && r.top == -S.scroll[SB_VERT] && r.right - r.left == S.page_size.cx &&
        r.bottom - r.top == S.page_size.cy)
        return;
    SetWindowPos(page, NULL, -S.scroll[SB_HORZ], -S.scroll[SB_VERT], S.page_size.cx, S.page_size.cy,
                 SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOCOPYBITS);
}

static bool scroll_info(int axis, SCROLLINFO *info)
{
    *info = (SCROLLINFO){sizeof *info, SIF_ALL};
    return axis == SB_VERT && S.scroll_bar && S.active_page >= 0 && GetScrollInfo(S.scroll_bar, SB_CTL, info) &&
           info->nPage > 0 && info->nMax + 1 > (int)info->nPage;
}

static void scroll_to(int axis, const SCROLLINFO *info, int position)
{
    int at = CLAMPI(position, 0, info->nMax + 1 - (int)info->nPage);
    if (at != S.scroll[axis]) {
        hide_tip();
        S.scroll[axis] = at;
        SetScrollPos(S.scroll_bar, SB_CTL, at, FALSE);
        InvalidateRect(S.scroll_bar, NULL, FALSE);
        move_page();
    }
}

static int scroll_line(int axis)
{
    RECT step = {0, 0, 13, 8};
    MapDialogRect(S.page[S.active_page], &step);
    return MAXI(1, axis == SB_HORZ ? step.right : step.bottom);
}

static bool scroll_request(int axis, UINT command)
{
    SCROLLINFO info;
    if (!scroll_info(axis, &info))
        return false;
    int at = info.nPos;
    switch (command) {
    case SB_LINEUP: at -= scroll_line(axis); break;
    case SB_LINEDOWN: at += scroll_line(axis); break;
    case SB_PAGEUP: at -= (int)info.nPage; break;
    case SB_PAGEDOWN: at += (int)info.nPage; break;
    case SB_TOP: at = 0; break;
    case SB_BOTTOM: at = info.nMax; break;
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION: at = info.nTrackPos; break;
    default: return false;
    }
    scroll_to(axis, &info, at);
    return true;
}

static bool scroll_wheel(UINT message, WPARAM wp)
{
    bool horizontal = message == WM_MOUSEHWHEEL || (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT);
    int axis = horizontal ? SB_HORZ : SB_VERT;
    SCROLLINFO info;
    if (!scroll_info(axis, &info))
        return false;
    UINT lines = 3;
    SystemParametersInfoW(horizontal ? SPI_GETWHEELSCROLLCHARS : SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
    int delta = GET_WHEEL_DELTA_WPARAM(wp);
    S.wheel[axis] += message == WM_MOUSEHWHEEL ? delta : -delta;
    int steps = S.wheel[axis] / WHEEL_DELTA;
    S.wheel[axis] %= WHEEL_DELTA;
    int step = lines >= info.nPage ? (int)info.nPage : (int)lines * scroll_line(axis);
    scroll_to(axis, &info, info.nPos + steps * step);
    return true;
}

static void reveal_control(HWND control)
{
    if (!S.viewport || S.active_page < 0 || !IsChild(S.page[S.active_page], control))
        return;
    RECT bounds, view;
    if (!GetWindowRect(control, &bounds) || !GetClientRect(S.viewport, &view))
        return;
    MapWindowPoints(NULL, S.viewport, (POINT *)&bounds, 2);
    const LONG first[] = {bounds.left, bounds.top}, last[] = {bounds.right, bounds.bottom}, size[] = {view.right, view.bottom};
    for (int axis = SB_HORZ; axis <= SB_VERT; axis++) {
        SCROLLINFO info;
        if (scroll_info(axis, &info)) {
            int delta = first[axis] < 0 || last[axis] - first[axis] > size[axis] ? first[axis]
                                                                              : MAXI(0, last[axis] - size[axis]);
            scroll_to(axis, &info, info.nPos + delta);
        }
    }
}

static LRESULT CALLBACK viewport_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_VSCROLL || m == WM_HSCROLL) {
        scroll_request(m == WM_VSCROLL ? SB_VERT : SB_HORZ, LOWORD(wp));
        return 0;
    }
    if ((m == WM_MOUSEWHEEL || m == WM_MOUSEHWHEEL) && scroll_wheel(m, wp))
        return 0;
    if (m == WM_ERASEBKGND) {
        RECT r;
        GetClientRect(h, &r);
        FillRect((HDC)wp, &r, style.paper_brush);
        return 1;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static LRESULT CALLBACK scrollbar_style(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data)
{
    if (!style.high && (m == WM_PAINT || m == WM_PRINTCLIENT || (m == WM_PRINT && (l & PRF_CLIENT)))) {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)w;
        RECT r;
        GetClientRect(h, &r);
        FillRect(dc, &r, style.paper_brush);
        SCROLLINFO info;
        SCROLLBARINFO thumb = {sizeof thumb};
        if (scroll_info(SB_VERT, &info) && GetScrollBarInfo(h, OBJID_CLIENT, &thumb) &&
            thumb.xyThumbBottom > thumb.xyThumbTop) {
            int width = MAXI(2, dip(h, 4));
            RECT track = {(r.right - width) / 2, thumb.xyThumbTop, (r.right + width) / 2, thumb.xyThumbBottom};
            shape(dc, track, width, tone(style.paper, style.ink, 70));
        }
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    return S.subclass_default(h, m, w, l);
}
static LRESULT CALLBACK scroll_control(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data)
{
    /* WM_TIMER is delivered after pending paints. A long list of native
     * children can otherwise consume an entire animation before the next tick. */
    if ((m == WM_PAINT || m == WM_NCPAINT) && style.wave && style.wave != h && !style.painting) {
        double t = now_ms();
        if (t - style.last_ink >= 16 && t - style.ripple.began < RIPPLE_MS && IsWindowVisible(style.wave)) {
            style.last_ink = t;
            RedrawWindow(style.wave, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE);
        }
    }
    /* These children have no frame or scrollbar. Letting DefWindowProc paint
     * an empty non-client area on every shortcut row stalls the next frame. */
    if (m == WM_NCPAINT && data)
        return 0;
    if ((m == WM_KEYDOWN || m == WM_GETDLGCODE) && wp == VK_RETURN) {
        int cid = GetDlgCtrlID(h);
        int submit = cid == PREF_APPS_EDIT ? PREF_APPS_APPLY
                     : cid == PREF_RATE    ? PREF_RATE_APPLY
                                           : 0;
        if (submit) {
            if (m == WM_GETDLGCODE)
                return S.subclass_default(h, m, wp, lp) | DLGC_WANTMESSAGE;
            SendDlgItemMessageW(GetParent(h), submit, BM_CLICK, 0, 0);
            return 0;
        }
    }
    if (m == WM_KEYDOWN && wp == 'A' && GetKeyState(VK_CONTROL) < 0) {
        WCHAR cls[16];
        if (GetClassNameW(h, cls, COUNTOF(cls)) && arg_eq(cls, L"Edit")) {
            SendMessageW(h, EM_SETSEL, 0, -1);
            return 0;
        }
    }
    if (m == WM_SETFOCUS) {
        int cid = GetDlgCtrlID(h);
        if (cid != PREF_TOOL_LIST && cid != PREF_ACTION_LIST && cid != PREF_TOOL_TABS && cid != PREF_TOOL_PREVIEW &&
            cid != PREF_TR_LIST)
            reveal_control(h);
    }
    if ((m == WM_MOUSEWHEEL || m == WM_MOUSEHWHEEL) && !SendMessageW(h, CB_GETDROPPEDSTATE, 0, 0) &&
        GetDlgCtrlID(h) != TR_OPTIONS && scroll_wheel(m, wp))
        return 0;
    if (m == WM_KEYDOWN && (wp == VK_PRIOR || wp == VK_NEXT) &&
        !(SendMessageW(h, WM_GETDLGCODE, wp, 0) & (DLGC_WANTALLKEYS | DLGC_WANTARROWS | DLGC_WANTCHARS)) &&
        scroll_request(SB_VERT, wp == VK_PRIOR ? SB_PAGEUP : SB_PAGEDOWN))
        return 0;
    return S.subclass_default(h, m, wp, lp);
}

enum { LIST_MAX = T_LAST > TB_ACT_COUNT ? T_LAST : TB_ACT_COUNT };
static const uint8_t kActionBtns[TB_ACT_COUNT] = {
    [TB_ACT_PIN] = B_PIN,
    [TB_ACT_SAVE] = B_SAVE,
    [TB_ACT_TRANSLATE] = B_TRANSLATE,
    [TB_ACT_OCR] = B_OCR,
    [TB_ACT_OCRCOPY] = B_OCRCOPY,
    [TB_ACT_LONG] = B_LONG,
    [TB_ACT_REC] = B_REC,
    [TB_ACT_GIF] = B_GIF,
    [TB_ACT_PRIVACY] = B_PRIVACY,
};
static bool is_action_list(HWND h) { return GetDlgCtrlID(h) == PREF_ACTION_LIST; }
static int list_count(HWND h) { return is_action_list(h) ? TB_ACT_COUNT : T_LAST; }
static uint8_t *list_order(HWND h)
{
    return is_action_list(h) ? S.cfg.toolbar.action_order : S.cfg.toolbar.order;
}
static unsigned *list_enabled(HWND h)
{
    return is_action_list(h) ? &S.cfg.toolbar.action_enabled : &S.cfg.toolbar.enabled;
}
static unsigned *list_folded(HWND h)
{
    return is_action_list(h) ? &S.cfg.toolbar.action_folded : &S.cfg.toolbar.folded;
}

enum { HIT_ROW = 0, HIT_UP = 1, HIT_DOWN = 2, HIT_SEG_BAR = 3, HIT_SEG_MORE = 4, HIT_SEG_OFF = 5, HIT_KEY = 6 };

typedef struct {
    int focus_row, hover_row, hover_part, press_row, press_part, drag_src, drag_dst, drag_y, press_y;
    int rec_row;
    bool keys_released;
    bool dragging;
    ToolbarLayout backup;
} ToolListState;

static void refresh_toolbar_ui(void)
{
    HWND page = S.page[PG_TOOLBAR];
    if (!page)
        return;
    static const int ids[] = {PREF_TOOL_PREVIEW, PREF_TOOL_TABS, PREF_TOOL_LIST, PREF_ACTION_LIST};
    for (int i = 0; i < COUNTOF(ids); i++) {
        HWND c = GetDlgItem(page, ids[i]);
        if (c)
            InvalidateRect(c, NULL, FALSE);
    }
}

static void toollist_record_end(HWND h, ToolListState *st, bool reclaim_keys, bool keep_tip)
{
    if (!st || st->rec_row < 0)
        return;
    st->rec_row = -1;
    if (!keep_tip)
        hide_tip();
    if (st->keys_released) {
        st->keys_released = false;
        if (reclaim_keys)
            notify_daemon(SETTINGS_RELOAD, false);
    }
    InvalidateRect(h, NULL, FALSE);
}

static void toollist_cancel_all(void)
{
    HWND page = S.page[PG_TOOLBAR];
    if (!page)
        return;
    static const int ids[] = {PREF_TOOL_LIST, PREF_ACTION_LIST};
    for (int i = 0; i < COUNTOF(ids); i++) {
        HWND list = GetDlgItem(page, ids[i]);
        if (!list)
            continue;
        ToolListState *st = (ToolListState *)GetWindowLongPtrW(list, GWLP_USERDATA);
        if (st && st->rec_row >= 0)
            toollist_record_end(list, st, true, false);
    }
}

static void set_toolbar_tab(int tab)
{
    tab = CLAMPI(tab, 0, 1);
    if (S.toolbar_tab == tab)
        return;
    toollist_cancel_all();
    S.toolbar_tab = tab;
    S.page_width[PG_TOOLBAR] = 0;
    layout_pages();
    refresh_toolbar_ui();
}

static void toollist_split_tip(bool actions, int item, const WCHAR **name, int *nlen, const WCHAR **sc)
{
    _Static_assert(IC_PRIVACY - IC_UNDO == B_PRIVACY - B_UNDO, "action icon order");
    _Static_assert(S_TIP_PRIVACY - S_TIP_UNDO == B_PRIVACY - B_UNDO, "action tip order");
    const WCHAR *txt = actions ? g_tr[S_TIP_UNDO + (kActionBtns[item] - B_UNDO)] : g_tr[S_TIP_TOOL1 + item - T_RECT];
    *name = txt ? txt : L"";
    const WCHAR *gap = txt ? wcsstr(txt, L"  ") : NULL;
    if (gap) {
        *nlen = (int)(gap - txt);
        const WCHAR *p = gap;
        while (*p == L' ')
            p++;
        *sc = *p ? p : NULL;
    } else {
        *nlen = lstrlenW(*name);
        *sc = NULL;
    }
}

static void toollist_item_name(bool actions, int item, WCHAR *out, int cap)
{
    const WCHAR *name, *sc;
    int nlen;
    toollist_split_tip(actions, item, &name, &nlen, &sc);
    if (nlen >= cap)
        nlen = cap - 1;
    if (nlen > 0)
        memcpy(out, name, (size_t)nlen * sizeof(WCHAR));
    out[nlen > 0 ? nlen : 0] = 0;
}

static int toollist_row_height(HWND h) { return MAXI(1, dip(h, 42)); }

static int toollist_seg_width(HWND h)
{
    int w = dip(h, 42);
    HDC dc = GetDC(h);
    if (dc) {
        HGDIOBJ old = SelectObject(dc, style.small_sel ? style.small_sel : style.body);
        static const int labels[] = {S_P_TOOL_BAR, S_P_TOOL_MORE, S_P_TOOL_OFF, S_P_TOOL_SHOW};
        int mx = 0;
        for (int i = 0; i < COUNTOF(labels); i++) {
            SIZE sz = {0};
            const WCHAR *t = g_tr[labels[i]];
            if (t && GetTextExtentPoint32W(dc, t, lstrlenW(t), &sz))
                mx = MAXI(mx, sz.cx);
        }
        SelectObject(dc, old);
        ReleaseDC(h, dc);
        w = mx + dip(h, 16);
    }
    return CLAMPI(w, dip(h, 38), dip(h, 66));
}

static RECT toollist_track_rect(HWND h, RECT row)
{
    int nseg = S.cfg.toolbar.fold ? 3 : 2;
    int sw = toollist_seg_width(h), ph = dip(h, 26), pad = dip(h, 2);
    int track_w = nseg * sw + pad * 2;
    int right = row.right - dip(h, 4);
    int top = row.top + (row.bottom - row.top - ph) / 2;
    return (RECT){right - track_w, top, right, top + ph};
}

static RECT toollist_seg_rect(HWND h, RECT row, int seg_index)
{
    RECT tr = toollist_track_rect(h, row);
    int sw = toollist_seg_width(h), pad = dip(h, 2);
    return (RECT){tr.left + pad + seg_index * sw, tr.top + pad, tr.left + pad + (seg_index + 1) * sw, tr.bottom - pad};
}

static RECT toollist_arrow_rect(HWND h, RECT row, bool down)
{
    RECT tr = toollist_track_rect(h, row);
    int bw = dip(h, 22), gap = dip(h, 3), right = tr.left - dip(h, 8);
    int top = row.top + (row.bottom - row.top - bw) / 2;
    int x1 = down ? right : right - bw - gap;
    return (RECT){x1 - bw, top, x1, top + bw};
}

static RECT toollist_key_rect(HWND h, RECT row)
{
    RECT au = toollist_arrow_rect(h, row, false);
    int well = dip(h, 26), tx0 = row.left + dip(h, 18) + well + dip(h, 10);
    int right = au.left - dip(h, 8);
    int avail = right - tx0;
    int min_name = dip(h, 64);
    int pw = CLAMPI(avail - min_name, 0, dip(h, 116));
    if (pw < dip(h, 52))
        return (RECT){0, 0, 0, 0};
    int ph = dip(h, 26);
    int top = row.top + (row.bottom - row.top - ph) / 2;
    return (RECT){right - pw, top, right, top + ph};
}

static bool toollist_is_reserved(UINT mods, UINT vk)
{
    if (vk == VK_ESCAPE || vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU)
        return true;
    if (!mods && (vk == VK_RETURN || vk == VK_BACK || vk == VK_DELETE))
        return true;
    if ((vk >= VK_LEFT && vk <= VK_DOWN) && !(mods & (MOD_ALT | MOD_WIN)))
        return true;
    if (mods == MOD_CONTROL && (vk == 'C' || vk == 'Z' || vk == 'Y' || vk == 'A' || vk == 'R'))
        return true;
    if (mods == (MOD_CONTROL | MOD_SHIFT) && vk == 'Z')
        return true;
    if (mods == MOD_SHIFT && (vk == 'W' || vk == 'A' || vk == 'S' || vk == 'D'))
        return true;
    return false;
}

static bool toollist_find_conflict(bool self_actions, int self_item, UINT mods, UINT vk, WCHAR *who, int cap)
{
    if (!vk)
        return false;
    for (int act = 0; act < TB_ACT_COUNT; act++) {
        if (self_actions && act == self_item)
            continue;
        TbKey k = S.cfg.toolbar.action_key[act];
        if (k.vk == vk && k.mod == mods) {
            toollist_item_name(true, act, who, cap);
            return true;
        }
    }
    for (int tool = T_RECT; tool <= T_LAST; tool++) {
        if (!self_actions && tool == self_item)
            continue;
        if (!(S.cfg.toolbar.tool_key_custom & (1u << tool)))
            continue;
        TbKey k = S.cfg.toolbar.tool_key[tool];
        if (k.vk == vk && k.mod == mods) {
            toollist_item_name(false, tool, who, cap);
            return true;
        }
    }
    return false;
}

static bool toollist_matches_global(UINT mods, UINT vk)
{
    if (!vk)
        return false;
    for (int hk = 1; hk < HK_COUNT; hk++)
        if (S.cfg.vk[hk] == vk && S.cfg.mod[hk] == mods)
            return true;
    return false;
}

static void toollist_record_begin(HWND h, ToolListState *st, int row)
{
    int count = list_count(h);
    if (!st || row < 0 || row >= count)
        return;
    if (st->dragging) {
        S.cfg.toolbar = st->backup;
        st->dragging = false;
        KillTimer(h, 1);
    }
    bool was_rec = st->rec_row >= 0;
    st->rec_row = row;
    st->focus_row = row;
    if (!was_rec) {
        notify_daemon(SETTINGS_RELEASE_KEYS, false);
        st->keys_released = true;
    }
    show_tip(h, T(P_TOOL_KEY_HINT), false);
    InvalidateRect(h, NULL, FALSE);
}

static bool toollist_commit_key(HWND h, ToolListState *st, int row, bool custom, TbKey key, bool keep_tip)
{
    int count = list_count(h);
    if (row < 0 || row >= count)
        return false;
    bool actions = is_action_list(h);
    int item = list_order(h)[row];
    if (actions) {
        TbKey def = toolbar_action_default_key(item);
        if (!custom) {
            WCHAR who[64];
            if (def.vk && toollist_find_conflict(true, item, def.mod, def.vk, who, COUNTOF(who))) {
                WCHAR msg[160];
                wsprintfW(msg, T(P_TOOL_KEY_CONFLICT), who);
                show_tip(h, msg, true);
                MessageBeep(MB_OK);
                return false;
            }
            key = def;
            S.cfg.toolbar.action_key[item] = def;
            S.cfg.toolbar.action_key_custom &= ~(1u << item);
        } else {
            S.cfg.toolbar.action_key[item] = key;
            if (key.mod == def.mod && key.vk == def.vk) {
                S.cfg.toolbar.action_key_custom &= ~(1u << item);
                custom = false;
            } else {
                S.cfg.toolbar.action_key_custom |= 1u << item;
            }
        }
    } else {
        if (!custom) {
            key = (TbKey){0, 0};
            S.cfg.toolbar.tool_key[item] = key;
            S.cfg.toolbar.tool_key_custom &= ~(1u << item);
        } else {
            S.cfg.toolbar.tool_key[item] = key;
            S.cfg.toolbar.tool_key_custom |= 1u << item;
        }
    }
    apply_toolbar_key(actions, item, custom, key);
    if (st && st->rec_row >= 0)
        toollist_record_end(h, st, true, keep_tip);
    return true;
}

static bool toollist_try_bind(HWND h, ToolListState *st, int row, UINT mods, UINT vk)
{
    WCHAR name[40];
    hotkey_format(0, vk, name);
    if ((!mods && !ok_without_modifier(vk)) || !name[0] || vk > 0xFFu) {
        MessageBeep(MB_OK);
        return false;
    }
    if (toollist_is_reserved(mods, vk)) {
        show_tip(h, T(P_TOOL_KEY_RESERVED), true);
        MessageBeep(MB_OK);
        return false;
    }
    bool actions = is_action_list(h);
    int item = list_order(h)[row];
    WCHAR who[64];
    if (toollist_find_conflict(actions, item, mods, vk, who, COUNTOF(who))) {
        WCHAR msg[160];
        wsprintfW(msg, T(P_TOOL_KEY_CONFLICT), who);
        show_tip(h, msg, true);
        MessageBeep(MB_OK);
        return false;
    }
    bool warn_global = toollist_matches_global(mods, vk);
    if (warn_global)
        show_tip(h, T(P_TOOL_KEY_GLOBAL), true);
    return toollist_commit_key(h, st, row, true, (TbKey){(uint8_t)mods, (uint8_t)vk}, warn_global);
}

static int toollist_hit_part(HWND h, int row, int x)
{
    RECT rc;
    GetClientRect(h, &rc);
    RECT r = {0, 0, rc.right, toollist_row_height(h)};
    RECT sb = toollist_seg_rect(h, r, 0);
    if (x >= sb.left && x <= sb.right)
        return HIT_SEG_BAR;
    if (S.cfg.toolbar.fold) {
        RECT sm = toollist_seg_rect(h, r, 1);
        if (x >= sm.left && x <= sm.right)
            return HIT_SEG_MORE;
        RECT so = toollist_seg_rect(h, r, 2);
        if (x >= so.left && x <= so.right)
            return HIT_SEG_OFF;
    } else {
        RECT so = toollist_seg_rect(h, r, 1);
        if (x >= so.left && x <= so.right)
            return HIT_SEG_OFF;
    }
    int count = list_count(h);
    RECT au = toollist_arrow_rect(h, r, false);
    if (row > 0 && x >= au.left && x <= au.right)
        return HIT_UP;
    RECT ad = toollist_arrow_rect(h, r, true);
    if (row >= 0 && row < count - 1 && x >= ad.left && x <= ad.right)
        return HIT_DOWN;
    RECT kr = toollist_key_rect(h, r);
    if (kr.right > kr.left && x >= kr.left && x <= kr.right)
        return HIT_KEY;
    return HIT_ROW;
}

static void reveal_tool_row(HWND h, int row)
{
    if (!S.viewport || S.active_page < 0 || !IsChild(S.page[S.active_page], h))
        return;
    RECT view;
    if (!GetClientRect(S.viewport, &view))
        return;
    int rh = toollist_row_height(h);
    RECT r = {0, row * rh, 1, (row + 1) * rh};
    MapWindowPoints(h, S.viewport, (POINT *)&r, 2);
    SCROLLINFO info;
    if (scroll_info(SB_VERT, &info)) {
        int delta = r.top < 0 ? r.top : MAXI(0, r.bottom - view.bottom);
        if (delta)
            scroll_to(SB_VERT, &info, info.nPos + delta);
    }
}

static void toollist_set_part(HWND h, int row, int part)
{
    int count = list_count(h);
    if (row < 0 || row >= count)
        return;
    int item = list_order(h)[row];
    unsigned bit = 1u << item;
    if (part == HIT_SEG_BAR) {
        *list_enabled(h) |= bit;
        if (S.cfg.toolbar.fold)
            *list_folded(h) &= ~bit;
    } else if (part == HIT_SEG_MORE && S.cfg.toolbar.fold) {
        *list_enabled(h) |= bit;
        *list_folded(h) |= bit;
    } else if (part == HIT_SEG_OFF) {
        *list_enabled(h) &= ~bit;
    } else if (part == HIT_UP || part == HIT_DOWN) {
        int next = part == HIT_UP ? row - 1 : row + 1;
        if (next < 0 || next >= count)
            return;
        uint8_t *ord = list_order(h);
        uint8_t tmp = ord[row];
        ord[row] = ord[next];
        ord[next] = tmp;
        ToolListState *st = (ToolListState *)GetWindowLongPtrW(h, GWLP_USERDATA);
        if (st)
            st->focus_row = next;
    } else {
        return;
    }
    apply_toolbar();
}

static void draw_micro_chevron(HWND h, RECT box, bool down, COLORREF c)
{
    float cx = (box.left + box.right) * 0.5f;
    float cy = (box.top + box.bottom) * 0.5f;
    float dx = (float)dip(h, 3.5);
    float dy = (float)dip(h, 2);
    float w = MAXI(1.2f, dip(h, 14) / 10.f);
    float y0 = down ? cy - dy : cy + dy;
    float y1 = down ? cy + dy : cy - dy;
    px_line(cx - dx, y0, cx, y1, w, c);
    px_line(cx, y1, cx + dx, y0, w, c);
}

static void draw_tool_row(HWND h, HDC dc, RECT row, int row_idx, int count, bool actions, int item, bool enabled,
                          bool folded, bool hovered, int hover_part, bool lifted, bool focused, bool recording,
                          const ToolbarKeys *resolved)
{
    COLORREF bg = lifted  ? tone(style.card, style.ink, style.dark ? 22 : 12)
                : hovered ? tone(style.card, style.ink, style.dark ? 12 : 7)
                          : style.card;
    if (lifted || hovered)
        px_round((float)row.left, (float)row.top + 1.f, (float)row.right, (float)row.bottom - 1.f, (float)dip(h, 6), bg);
    if (lifted)
        px_shape((float)row.left, (float)row.top + 1.f, (float)row.right, (float)row.bottom - 1.f, (float)dip(h, 6), 1.f,
                 style.line);

    float dr = MAXI(1.0f, (float)dip(h, 11) / 10.f);
    float gy = (row.top + row.bottom) * 0.5f;
    COLORREF grip = enabled ? tone(bg, style.muted, hovered ? 230 : 150) : tone(bg, style.muted, 110);
    for (int rr = -1; rr <= 1; rr++) {
        float cy = gy + (float)(rr * dip(h, 4));
        for (int cc = 0; cc < 2; cc++) {
            float cx = (float)(row.left + dip(h, 4)) + dr + (float)(cc * dip(h, 4));
            px_round(cx - dr, cy - dr, cx + dr, cy + dr, dr, grip);
        }
    }

    int well = dip(h, 26), wx = row.left + dip(h, 18);
    int wy = row.top + (row.bottom - row.top - well) / 2;
    COLORREF well_bg = tone(bg, style.ink, style.dark ? 14 : 6);
    px_round((float)wx, (float)wy, (float)(wx + well), (float)(wy + well), (float)dip(h, 6), well_bg);
    int isz = dip(h, 16), ix = wx + (well - isz) / 2;
    RECT ibox = {ix, row.top, ix + isz, row.bottom};
    int icon = actions ? IC_UNDO + (kActionBtns[item] - B_UNDO) : IC_RECT + item - T_RECT;
    pref_icon(ibox, icon, enabled ? style.ink : style.muted);

    bool fold_on = S.cfg.toolbar.fold;
    RECT tr = toollist_track_rect(h, row);
    float tr_r = (float)dip(h, 7);
    COLORREF tr_bg = style.high ? style.paper : style.dark ? tone(style.paper, style.card, 120) : style.field;
    px_round((float)tr.left, (float)tr.top, (float)tr.right, (float)tr.bottom, tr_r, tr_bg);
    if (style.high)
        px_shape((float)tr.left, (float)tr.top, (float)tr.right, (float)tr.bottom, tr_r, 1.f, style.ink);

    int active_seg = !enabled ? (fold_on ? 2 : 1) : (fold_on && folded) ? 1 : 0;
    int nseg = fold_on ? 3 : 2;
    const WCHAR *seg_txt[3] = {
        fold_on ? T(P_TOOL_BAR) : T(P_TOOL_SHOW),
        fold_on ? T(P_TOOL_MORE) : T(P_TOOL_OFF),
        T(P_TOOL_OFF),
    };
    const int seg_parts[3] = {HIT_SEG_BAR, fold_on ? HIT_SEG_MORE : HIT_SEG_OFF, HIT_SEG_OFF};
    HGDIOBJ old = SelectObject(dc, style.body);
    SetBkMode(dc, TRANSPARENT);
    for (int s = 0; s < nseg; s++) {
        RECT sr = toollist_seg_rect(h, row, s);
        bool is_act = s == active_seg;
        bool is_hot = hovered && hover_part == seg_parts[s];
        float seg_r = (float)dip(h, 5);
        COLORREF fg = style.muted;
        if (is_act) {
            COLORREF s_bg, s_bd;
            if (s == 0) {
                s_bg = style.high ? style.selected : style.chip_done_bg;
                s_bd = style.high ? style.ink : tone(style.chip_done_bg, style.chip_done_fg, style.dark ? 95 : 55);
                fg = style.high ? style.on_accent : style.chip_done_fg;
            } else if (fold_on && s == 1) {
                s_bg = style.dark ? style.field : style.card;
                s_bd = style.dark ? style.line : tone(style.line, style.ink, 14);
                fg = style.ink;
            } else {
                s_bg = style.dark ? tone(style.card, style.field, 160) : style.card;
                s_bd = style.line;
                fg = style.muted;
            }
            px_round((float)sr.left, (float)sr.top, (float)sr.right, (float)sr.bottom, seg_r, s_bg);
            px_shape((float)sr.left, (float)sr.top, (float)sr.right, (float)sr.bottom, seg_r, 1.f, s_bd);
        } else if (is_hot) {
            px_round((float)sr.left, (float)sr.top, (float)sr.right, (float)sr.bottom, seg_r,
                     tone(tr_bg, style.ink, style.dark ? 14 : 9));
            fg = style.ink;
        }
        SelectObject(dc, is_act ? (style.small_sel ? style.small_sel : style.body)
                                : (style.small ? style.small : style.body));
        SetTextColor(dc, fg);
        DrawTextW(dc, seg_txt[s], -1, &sr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    RECT au = toollist_arrow_rect(h, row, false);
    RECT ad = toollist_arrow_rect(h, row, true);
    if ((hovered || focused) && !lifted) {
        for (int b = 0; b < 2; b++) {
            RECT br = b == 0 ? au : ad;
            bool can = b == 0 ? (row_idx > 0) : (row_idx < count - 1);
            bool bhot = can && hovered && hover_part == (b == 0 ? HIT_UP : HIT_DOWN);
            if (bhot)
                px_round((float)br.left, (float)br.top, (float)br.right, (float)br.bottom, (float)dip(h, 5),
                         tone(bg, style.ink, style.dark ? 22 : 12));
            draw_micro_chevron(h, br, b == 1, can ? (bhot ? style.ink : style.muted) : tone(bg, style.muted, 80));
        }
    }

    RECT kr = toollist_key_rect(h, row);
    if (kr.right > kr.left) {
        TbKey k = actions ? resolved->action[item] : resolved->tool[item];
        bool is_auto = !actions && ((resolved->tool_auto & (1u << item)) != 0);
        bool is_custom = actions ? ((S.cfg.toolbar.action_key_custom & (1u << item)) != 0)
                                 : ((S.cfg.toolbar.tool_key_custom & (1u << item)) != 0);
        bool key_hot = !lifted && hovered && hover_part == HIT_KEY;
        float krad = (float)dip(h, 6);
        float kbw = recording ? MAXI(2.f, (float)dip(h, 2)) : 1.f;
        COLORREF kbg = recording ? style.field
                     : key_hot   ? tone(tr_bg, style.ink, style.dark ? 16 : 8)
                                 : tr_bg;
        COLORREF kbd = recording ? (style.high ? style.ink : style.accent)
                     : style.high ? style.ink
                     : key_hot    ? tone(style.line, style.accent, 110)
                     : (is_custom && k.vk && enabled) ? tone(style.line, style.accent, style.dark ? 95 : 70)
                                                      : style.line;
        px_round((float)kr.left, (float)kr.top, (float)kr.right, (float)kr.bottom, krad, kbg);
        px_shape((float)kr.left, (float)kr.top, (float)kr.right, (float)kr.bottom, krad, kbw, kbd);

        WCHAR ktxt[64];
        COLORREF kfg;
        if (recording) {
            UINT m = held_mods();
            ktxt[0] = 0;
            if (m) {
                if (m & MOD_WIN) lstrcatW(ktxt, L"Win+");
                if (m & MOD_CONTROL) lstrcatW(ktxt, L"Ctrl+");
                if (m & MOD_ALT) lstrcatW(ktxt, L"Alt+");
                if (m & MOD_SHIFT) lstrcatW(ktxt, L"Shift+");
            } else {
                lstrcpynW(ktxt, T(HKF_PRESS), COUNTOF(ktxt));
            }
            kfg = style.high ? style.ink : style.accent;
            SelectObject(dc, style.small_sel ? style.small_sel : style.body);
        } else if (k.vk) {
            hotkey_format(k.mod, k.vk, ktxt);
            kfg = !enabled ? tone(bg, style.muted, 135) : is_auto ? style.muted : style.ink;
            SelectObject(dc, (is_custom && enabled) ? (style.small_sel ? style.small_sel : style.body)
                                                    : (style.small ? style.small : style.body));
        } else {
            lstrcpynW(ktxt, T(UNSET), COUNTOF(ktxt));
            kfg = !enabled ? tone(bg, style.muted, 115) : tone(kbg, style.muted, 185);
            SelectObject(dc, style.small ? style.small : style.body);
        }
        RECT ktr = {kr.left + dip(h, 6), kr.top, kr.right - dip(h, 6), kr.bottom};
        SetTextColor(dc, kfg);
        DrawTextW(dc, ktxt, -1, &ktr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }

    SelectObject(dc, style.body);
    int tx0 = wx + well + dip(h, 10);
    int tx1 = (kr.right > kr.left ? kr.left : au.left) - dip(h, 8);
    if (tx1 > tx0) {
        const WCHAR *name, *sc;
        int nlen;
        toollist_split_tip(actions, item, &name, &nlen, &sc);
        RECT nr = {tx0, row.top, tx1, row.bottom};
        SetTextColor(dc, enabled ? style.ink : style.muted);
        DrawTextW(dc, name, nlen, &nr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    SelectObject(dc, old);
    if (focused && !recording)
        focus_ring(h, dc, (RECT){row.left + 1, row.top + 1, row.right - 1, row.bottom - 1}, dip(h, 6),
                   style.high ? style.ink : style.accent);
}

static void draw_tool_list(HWND h, HDC dc)
{
    ToolListState *st = (ToolListState *)GetWindowLongPtrW(h, GWLP_USERDATA);
    RECT rc;
    GetClientRect(h, &rc);
    SetDCBrushColor(dc, style.card);
    FillRect(dc, &rc, GetStockObject(DC_BRUSH));
    if (!st)
        return;

    int rh = toollist_row_height(h);
    bool actions = is_action_list(h);
    int count = actions ? TB_ACT_COUNT : T_LAST;
    const uint8_t *src_order = list_order(h);
    unsigned en_mask = *list_enabled(h);
    unsigned fold_mask = *list_folded(h);
    int order[LIST_MAX];
    for (int i = 0; i < count; i++)
        order[i] = src_order[i];
    int dragged_item = (st->dragging && st->drag_src >= 0 && st->drag_src < count) ? order[st->drag_src] : -1;
    if (st->dragging && dragged_item >= 0 && st->drag_dst >= 0 && st->drag_dst < count && st->drag_src != st->drag_dst) {
        int tmp = order[st->drag_src];
        if (st->drag_src < st->drag_dst)
            for (int i = st->drag_src; i < st->drag_dst; i++) order[i] = order[i + 1];
        else
            for (int i = st->drag_src; i > st->drag_dst; i--) order[i] = order[i - 1];
        order[st->drag_dst] = tmp;
    }

    ToolbarLayout preview = S.cfg.toolbar;
    if (!actions && st->dragging) {
        for (int i = 0; i < count; i++)
            preview.order[i] = (uint8_t)order[i];
    }
    ToolbarKeys resolved;
    toolbar_resolve_keys(&preview, &resolved);

    bool show_key = show_focus(h);
    for (int i = 0; i < count; i++) {
        RECT row = {0, i * rh, rc.right, (i + 1) * rh};
        bool skip_div = (!st->dragging && (st->hover_row == i || st->hover_row == i - 1)) ||
                        (st->dragging && (st->drag_dst == i || st->drag_dst == i - 1));
        if (i > 0 && !skip_div) {
            SetDCBrushColor(dc, style.hairline);
            FillRect(dc, &(RECT){dip(h, 4), row.top, rc.right - dip(h, 4), row.top + 1}, GetStockObject(DC_BRUSH));
        }
        if (st->dragging && i == st->drag_dst) {
            px_round((float)row.left, (float)row.top + 1.f, (float)row.right, (float)row.bottom - 1.f,
                     (float)dip(h, 6), tone(style.card, style.accent, 18));
            continue;
        }
        int item = order[i];
        bool en = (en_mask & (1u << item)) != 0;
        bool fd = (fold_mask & (1u << item)) != 0;
        bool hov = !st->dragging && st->hover_row == i;
        draw_tool_row(h, dc, row, i, count, actions, item, en, fd, hov, hov ? st->hover_part : HIT_ROW, false,
                      show_key && st->focus_row == i, !st->dragging && st->rec_row == i, &resolved);
    }

    if (st->dragging && dragged_item >= 0) {
        int top = CLAMPI(st->drag_y - rh / 2, 0, MAXI(0, rc.bottom - rh));
        RECT row = {0, top, rc.right, top + rh};
        bool en = (en_mask & (1u << dragged_item)) != 0;
        bool fd = (fold_mask & (1u << dragged_item)) != 0;
        draw_tool_row(h, dc, row, st->drag_dst, count, actions, dragged_item, en, fd, true, HIT_ROW, true, false,
                      false, &resolved);
    }
}

static LRESULT CALLBACK toollist_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    ToolListState *st = (ToolListState *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_NCCREATE) {
        st = mem_alloc(sizeof *st);
        if (!st)
            return FALSE;
        memset(st, 0, sizeof *st);
        st->hover_row = st->press_row = st->drag_src = st->drag_dst = st->rec_row = -1;
        st->hover_part = st->press_part = HIT_ROW;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)st);
        return TRUE;
    }
    if (!st)
        return DefWindowProcW(h, m, wp, lp);

    int rh = toollist_row_height(h);
    int count = list_count(h);
    track_key_focus(m, wp);
    switch (m) {
    case WM_NCDESTROY:
        if (st->rec_row >= 0)
            toollist_record_end(h, st, true, false);
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        mem_free(st);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    case WM_PRINTCLIENT: {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)wp;
        paint_control(h, dc, draw_tool_list);
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && (HWND)wp == h) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(h, &p);
            int at = (p.y >= 0 && p.y < count * rh) ? p.y / rh : -1;
            int part = at >= 0 ? toollist_hit_part(h, at, p.x) : HIT_ROW;
            SetCursor(LoadCursorW(NULL, st->dragging ? IDC_SIZENS : part != HIT_ROW ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_SETFOCUS:
        if (style.key_focus)
            reveal_tool_row(h, st->focus_row);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_KILLFOCUS:
        if (st->rec_row >= 0)
            toollist_record_end(h, st, true, false);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_GETDLGCODE:
        if (st->rec_row >= 0)
            return DLGC_WANTALLKEYS;
        if (wp == VK_ESCAPE && st->dragging)
            return DLGC_WANTMESSAGE;
        return DLGC_WANTARROWS | DLGC_WANTCHARS;
    case WM_LBUTTONDOWN: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (style.key_focus) {
            HWND prev = GetFocus();
            style.key_focus = false;
            if (prev && prev != h)
                InvalidateRect(prev, NULL, FALSE);
        }
        if (!(SendMessageW(S.dlg, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
            SendMessageW(S.dlg, WM_CHANGEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);
        SetFocus(h);
        int row = CLAMPI(p.y < 0 ? 0 : p.y / rh, 0, count - 1);
        int part = toollist_hit_part(h, row, p.x);
        if (st->rec_row >= 0 && !(part == HIT_KEY && row == st->rec_row))
            toollist_record_end(h, st, part != HIT_KEY, false);
        st->focus_row = row;
        st->press_row = row;
        st->press_y = p.y;
        st->drag_y = p.y;
        st->press_part = part;
        st->dragging = false;
        SetCapture(h);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (st->press_row >= 0 && st->press_part == HIT_ROW) {
            int dy = p.y >= st->press_y ? p.y - st->press_y : st->press_y - p.y;
            if (!st->dragging && dy >= dip(h, 4)) {
                st->dragging = true;
                st->drag_src = st->press_row;
                st->drag_dst = st->press_row;
                st->backup = S.cfg.toolbar;
                SetTimer(h, 1, 30, NULL);
            }
            if (st->dragging) {
                st->drag_y = p.y;
                st->drag_dst = CLAMPI(p.y < 0 ? 0 : p.y / rh, 0, count - 1);
                InvalidateRect(h, NULL, FALSE);
                return 0;
            }
        }
        int at = (p.y >= 0 && p.y < count * rh) ? p.y / rh : -1;
        int part = at >= 0 ? toollist_hit_part(h, at, p.x) : HIT_ROW;
        if (at != st->hover_row || part != st->hover_part) {
            st->hover_row = at;
            st->hover_part = part;
            InvalidateRect(h, NULL, FALSE);
        }
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (!st->dragging && (st->hover_row != -1 || st->hover_part != HIT_ROW)) {
            st->hover_row = -1;
            st->hover_part = HIT_ROW;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_TIMER:
        if (wp == 1 && st->dragging && S.viewport) {
            POINT cp;
            GetCursorPos(&cp);
            POINT vp = cp, hp = cp;
            ScreenToClient(S.viewport, &vp);
            ScreenToClient(h, &hp);
            RECT vrc;
            GetClientRect(S.viewport, &vrc);
            int margin = dip(h, 28);
            bool moved = false;
            if (vp.y < margin)
                moved = scroll_request(SB_VERT, SB_LINEUP);
            else if (vp.y > vrc.bottom - margin)
                moved = scroll_request(SB_VERT, SB_LINEDOWN);
            if (moved) {
                ScreenToClient(h, &cp);
                st->drag_y = cp.y;
                st->drag_dst = CLAMPI(cp.y < 0 ? 0 : cp.y / rh, 0, count - 1);
                InvalidateRect(h, NULL, FALSE);
            } else if (hp.y != st->drag_y) {
                st->drag_y = hp.y;
                st->drag_dst = CLAMPI(hp.y < 0 ? 0 : hp.y / rh, 0, count - 1);
                InvalidateRect(h, NULL, FALSE);
            }
        }
        return 0;
    case WM_LBUTTONUP: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (st->dragging) {
            int src = st->drag_src, dst = st->drag_dst;
            st->dragging = false;
            st->press_row = st->drag_src = st->drag_dst = -1;
            st->press_part = HIT_ROW;
            KillTimer(h, 1);
            if (GetCapture() == h)
                ReleaseCapture();
            if (src != dst && src >= 0 && dst >= 0 && src < count && dst < count) {
                uint8_t *ord = list_order(h);
                uint8_t moved = ord[src];
                if (src < dst)
                    for (int i = src; i < dst; i++) ord[i] = ord[i + 1];
                else
                    for (int i = src; i > dst; i--) ord[i] = ord[i - 1];
                ord[dst] = moved;
                st->focus_row = dst;
                apply_toolbar();
            }
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        int was_part = st->press_part;
        int was_row = st->press_row;
        st->press_part = HIT_ROW;
        st->press_row = -1;
        if (GetCapture() == h)
            ReleaseCapture();
        if (was_part != HIT_ROW && was_row >= 0 && was_row < count) {
            int at = p.y < 0 ? -1 : p.y / rh;
            if (at == was_row && toollist_hit_part(h, at, p.x) == was_part) {
                if (was_part == HIT_KEY)
                    toollist_record_begin(h, st, was_row);
                else
                    toollist_set_part(h, was_row, was_part);
            }
        }
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_RBUTTONDOWN:
        if (st->dragging) {
            S.cfg.toolbar = st->backup;
            st->dragging = false;
            KillTimer(h, 1);
            st->press_part = HIT_ROW;
            st->press_row = st->drag_src = st->drag_dst = -1;
            if (GetCapture() == h)
                ReleaseCapture();
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        if (st->rec_row >= 0)
            toollist_record_end(h, st, true, false);
        return 0;
    case WM_RBUTTONUP: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int at = (p.y >= 0 && p.y < count * rh) ? p.y / rh : -1;
        if (at < 0 || at >= count)
            return 0;
        st->focus_row = at;
        InvalidateRect(h, NULL, FALSE);
        bool actions = is_action_list(h);
        int item = list_order(h)[at];
        ToolbarKeys resolved;
        toolbar_resolve_keys(&S.cfg.toolbar, &resolved);
        TbKey cur = actions ? resolved.action[item] : resolved.tool[item];
        bool is_custom = actions ? ((S.cfg.toolbar.action_key_custom & (1u << item)) != 0)
                                 : ((S.cfg.toolbar.tool_key_custom & (1u << item)) != 0);
        HMENU menu = CreatePopupMenu();
        if (!menu)
            return 0;
        AppendMenuW(menu, MF_STRING, 1, T(P_TOOL_KEY_EDIT));
        AppendMenuW(menu, MF_STRING | ((!cur.vk && (actions || is_custom)) ? MF_GRAYED : 0), 2, T(P_TOOL_KEY_CLEAR));
        AppendMenuW(menu, MF_STRING | (!is_custom ? MF_GRAYED : 0), 3, T(P_TOOL_KEY_RESET));
        POINT sp = p;
        ClientToScreen(h, &sp);
        int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, sp.x, sp.y, 0, h, NULL);
        DestroyMenu(menu);
        if (cmd == 1) {
            SetFocus(h);
            toollist_record_begin(h, st, at);
        } else if (cmd == 2) {
            toollist_commit_key(h, st, at, true, (TbKey){0, 0}, false);
        } else if (cmd == 3) {
            toollist_commit_key(h, st, at, false, (TbKey){0, 0}, false);
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (st->dragging) {
            S.cfg.toolbar = st->backup;
            st->dragging = false;
            KillTimer(h, 1);
        }
        st->press_part = HIT_ROW;
        st->press_row = st->drag_src = st->drag_dst = -1;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_CHAR:
    case WM_SYSCHAR:
    case WM_DEADCHAR:
    case WM_SYSDEADCHAR:
        if (st->rec_row >= 0)
            return 0;
        break;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (st->rec_row >= 0) {
            if (wp == VK_SNAPSHOT)
                toollist_try_bind(h, st, st->rec_row, held_mods(), VK_SNAPSHOT);
            else
                InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        break;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        if (st->rec_row >= 0) {
            UINT vk = (UINT)wp, mods = held_mods();
            if (is_modifier(vk)) {
                InvalidateRect(h, NULL, FALSE);
                return 0;
            }
            if (!mods && vk == VK_ESCAPE) {
                toollist_record_end(h, st, true, false);
                return 0;
            }
            if (!mods && vk == VK_BACK) {
                toollist_commit_key(h, st, st->rec_row, true, (TbKey){0, 0}, false);
                return 0;
            }
            if (!mods && vk == VK_DELETE) {
                toollist_commit_key(h, st, st->rec_row, false, (TbKey){0, 0}, false);
                return 0;
            }
            toollist_try_bind(h, st, st->rec_row, mods, vk);
            return 0;
        }
        if (wp == VK_ESCAPE && st->dragging) {
            S.cfg.toolbar = st->backup;
            st->dragging = false;
            KillTimer(h, 1);
            st->press_part = HIT_ROW;
            st->press_row = st->drag_src = st->drag_dst = -1;
            if (GetCapture() == h)
                ReleaseCapture();
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        if ((wp == VK_RETURN || wp == VK_F2) && !st->dragging) {
            toollist_record_begin(h, st, st->focus_row);
            return 0;
        }
        if (wp == VK_UP || wp == VK_DOWN) {
            int dir = wp == VK_UP ? -1 : 1;
            int next = CLAMPI(st->focus_row + dir, 0, count - 1);
            bool alt = (m == WM_SYSKEYDOWN && (lp & (1L << 29))) || GetKeyState(VK_MENU) < 0;
            if (alt && next != st->focus_row) {
                toollist_set_part(h, st->focus_row, dir < 0 ? HIT_UP : HIT_DOWN);
            } else {
                st->focus_row = next;
            }
            style.key_focus = true;
            SendMessageW(S.dlg, WM_CHANGEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEFOCUS), 0);
            reveal_tool_row(h, st->focus_row);
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        if (wp == VK_LEFT || wp == VK_RIGHT) {
            int item = list_order(h)[st->focus_row];
            unsigned bit = 1u << item;
            bool en = (*list_enabled(h) & bit) != 0;
            bool fd = (*list_folded(h) & bit) != 0;
            bool fold_on = S.cfg.toolbar.fold;
            int cur = !en ? (fold_on ? 2 : 1) : (fold_on && fd) ? 1 : 0;
            int next = CLAMPI(cur + (wp == VK_LEFT ? -1 : 1), 0, fold_on ? 2 : 1);
            int part = next == 0 ? HIT_SEG_BAR : (fold_on && next == 1) ? HIT_SEG_MORE : HIT_SEG_OFF;
            toollist_set_part(h, st->focus_row, part);
            style.key_focus = true;
            SendMessageW(S.dlg, WM_CHANGEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEFOCUS), 0);
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        if (wp == VK_SPACE && !st->dragging) {
            int item = list_order(h)[st->focus_row];
            unsigned bit = 1u << item;
            if (S.cfg.toolbar.fold && GetKeyState(VK_SHIFT) < 0)
                toollist_set_part(h, st->focus_row, (*list_folded(h) & bit) ? HIT_SEG_BAR : HIT_SEG_MORE);
            else
                toollist_set_part(h, st->focus_row, (*list_enabled(h) & bit) ? HIT_SEG_OFF : HIT_SEG_BAR);
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        break;
    }
    }
    return DefWindowProcW(h, m, wp, lp);
}

typedef struct {
    int hover_idx;
    int nslots;
    struct {
        RECT rc;
        bool actions;
        uint8_t item;
    } slots[T_LAST + TB_ACT_COUNT];
} ToolPreviewState;

static void draw_three_dots(HWND h, RECT box, COLORREF c)
{
    float r = MAXI(1.1f, (float)dip(h, 13) / 10.f);
    float cy = (box.top + box.bottom) * 0.5f;
    float cx = (box.left + box.right) * 0.5f;
    float step = (float)dip(h, 4);
    for (int d = -1; d <= 1; d++) {
        float x = cx + (float)d * step;
        px_round(x - r, cy - r, x + r, cy + r, r, c);
    }
}

static void draw_tool_preview(HWND h, HDC dc)
{
    ToolPreviewState *st = (ToolPreviewState *)GetWindowLongPtrW(h, GWLP_USERDATA);
    RECT rc;
    GetClientRect(h, &rc);
    SetDCBrushColor(dc, style.card);
    FillRect(dc, &rc, GetStockObject(DC_BRUSH));
    if (!st)
        return;

    st->nslots = 0;
    COLORREF stage_bg = tone(style.card, style.ink, style.dark ? 16 : 6);
    float rad = (float)dip(h, 8);
    px_round((float)rc.left, (float)rc.top, (float)rc.right, (float)rc.bottom, rad, stage_bg);
    px_shape((float)rc.left, (float)rc.top, (float)rc.right, (float)rc.bottom, rad, 1.f, style.line);

    bool fold_on = S.cfg.toolbar.fold;
    uint8_t bar_tools[T_LAST], bar_acts[TB_ACT_COUNT], more_items[T_LAST + TB_ACT_COUNT];
    bool more_act[T_LAST + TB_ACT_COUNT];
    int n_bt = 0, n_ba = 0, n_more = 0;
    bool has_pin = false, has_save = false;

    for (int i = 0; i < T_LAST; i++) {
        uint8_t t = S.cfg.toolbar.order[i];
        unsigned bit = 1u << t;
        if (!(S.cfg.toolbar.enabled & bit))
            continue;
        if (fold_on && (S.cfg.toolbar.folded & bit)) {
            more_items[n_more] = t;
            more_act[n_more++] = false;
        } else {
            bar_tools[n_bt++] = t;
        }
    }
    for (int i = 0; i < TB_ACT_COUNT; i++) {
        uint8_t a = S.cfg.toolbar.action_order[i];
        unsigned bit = 1u << a;
        if (!(S.cfg.toolbar.action_enabled & bit))
            continue;
        if (fold_on && (S.cfg.toolbar.action_folded & bit)) {
            more_items[n_more] = a;
            more_act[n_more++] = true;
        } else if (a == TB_ACT_PIN) {
            has_pin = true;
        } else if (a == TB_ACT_SAVE) {
            has_save = true;
        } else {
            bar_acts[n_ba++] = a;
        }
    }

    /* Main bar button count + separators */
    int n_seps = (n_bt > 0 ? 1 : 0) + ((n_ba > 0 || n_more > 0) ? 1 : 0) + 1;
    int n_btns = n_bt + 2 /* undo/redo */ + n_ba + (n_more > 0 ? 1 : 0) + (has_pin ? 1 : 0) +
                 (has_save ? 1 : 0) + 2 /* close/ok */;
    int avail = MAXI(dip(h, 80), (rc.right - rc.left) - dip(h, 24));
    int bs = dip(h, 24), sep_w = dip(h, 7), pad_x = dip(h, 8);
    while (bs > dip(h, 14) && n_btns * bs + n_seps * sep_w + 2 * pad_x > avail)
        bs--;
    int bh = dip(h, 34);
    int bar_w = MINI(avail + dip(h, 8), n_btns * bs + n_seps * sep_w + 2 * pad_x);
    int x = (rc.left + rc.right - bar_w) / 2;
    int mh = dip(h, 28);
    int total_h = n_more > 0 ? bh + dip(h, 8) + mh : bh;
    int bar_y = rc.top + ((rc.bottom - rc.top) - total_h) / 2;

    px_round((float)x, (float)bar_y, (float)(x + bar_w), (float)(bar_y + bh), rad, style.card);
    px_shape((float)x, (float)bar_y, (float)(x + bar_w), (float)(bar_y + bh), rad, 1.f, style.line);

    int cx = x + pad_x;
    int isz = CLAMPI(bs - dip(h, 9), dip(h, 10), dip(h, 15));
    int iy = bar_y + (bh - bs) / 2;
    COLORREF hot_bg = tone(style.card, style.ink, style.dark ? 22 : 12);

    for (int i = 0; i < n_bt; i++) {
        RECT br = {cx, iy, cx + bs, iy + bs};
        int si = st->nslots;
        if (si < COUNTOF(st->slots)) {
            st->slots[si].rc = br;
            st->slots[si].actions = false;
            st->slots[si].item = bar_tools[i];
            st->nslots++;
        }
        if (st->hover_idx == si)
            px_round((float)br.left + 1.f, (float)br.top + 1.f, (float)br.right - 1.f, (float)br.bottom - 1.f,
                     (float)dip(h, 5), hot_bg);
        RECT ib = {br.left + (bs - isz) / 2, br.top, br.left + (bs + isz) / 2, br.bottom};
        pref_icon(ib, IC_RECT + bar_tools[i] - T_RECT, style.ink);
        cx += bs;
    }
    if (n_bt > 0) {
        int sx = cx + sep_w / 2;
        SetDCBrushColor(dc, style.line);
        FillRect(dc, &(RECT){sx, bar_y + dip(h, 7), sx + 1, bar_y + bh - dip(h, 7)}, GetStockObject(DC_BRUSH));
        cx += sep_w;
    }
    for (int u = 0; u < 2; u++) {
        RECT br = {cx, iy, cx + bs, iy + bs};
        RECT ib = {br.left + (bs - isz) / 2, br.top, br.left + (bs + isz) / 2, br.bottom};
        pref_icon(ib, u == 0 ? IC_UNDO : IC_REDO, style.muted);
        cx += bs;
    }
    if (n_ba > 0 || n_more > 0) {
        int sx = cx + sep_w / 2;
        SetDCBrushColor(dc, style.line);
        FillRect(dc, &(RECT){sx, bar_y + dip(h, 7), sx + 1, bar_y + bh - dip(h, 7)}, GetStockObject(DC_BRUSH));
        cx += sep_w;
        for (int i = 0; i < n_ba; i++) {
            RECT br = {cx, iy, cx + bs, iy + bs};
            int si = st->nslots;
            if (si < COUNTOF(st->slots)) {
                st->slots[si].rc = br;
                st->slots[si].actions = true;
                st->slots[si].item = bar_acts[i];
                st->nslots++;
            }
            if (st->hover_idx == si)
                px_round((float)br.left + 1.f, (float)br.top + 1.f, (float)br.right - 1.f, (float)br.bottom - 1.f,
                         (float)dip(h, 5), hot_bg);
            RECT ib = {br.left + (bs - isz) / 2, br.top, br.left + (bs + isz) / 2, br.bottom};
            pref_icon(ib, IC_UNDO + (kActionBtns[bar_acts[i]] - B_UNDO), style.ink);
            cx += bs;
        }
        if (n_more > 0) {
            RECT br = {cx, iy, cx + bs, iy + bs};
            px_round((float)br.left + 1.f, (float)br.top + 1.f, (float)br.right - 1.f, (float)br.bottom - 1.f,
                     (float)dip(h, 5), tone(style.card, style.accent, style.dark ? 36 : 22));
            draw_three_dots(h, br, style.high ? style.ink : style.accent);
            cx += bs;
        }
    }
    {
        int sx = cx + sep_w / 2;
        SetDCBrushColor(dc, style.line);
        FillRect(dc, &(RECT){sx, bar_y + dip(h, 7), sx + 1, bar_y + bh - dip(h, 7)}, GetStockObject(DC_BRUSH));
        cx += sep_w;
        static const uint8_t finish_acts[] = {TB_ACT_PIN, TB_ACT_SAVE};
        const bool finish_on[] = {has_pin, has_save};
        for (int f = 0; f < 2; f++) {
            if (!finish_on[f])
                continue;
            RECT br = {cx, iy, cx + bs, iy + bs};
            int si = st->nslots;
            if (si < COUNTOF(st->slots)) {
                st->slots[si].rc = br;
                st->slots[si].actions = true;
                st->slots[si].item = finish_acts[f];
                st->nslots++;
            }
            if (st->hover_idx == si)
                px_round((float)br.left + 1.f, (float)br.top + 1.f, (float)br.right - 1.f, (float)br.bottom - 1.f,
                         (float)dip(h, 5), hot_bg);
            RECT ib = {br.left + (bs - isz) / 2, br.top, br.left + (bs + isz) / 2, br.bottom};
            pref_icon(ib, finish_acts[f] == TB_ACT_PIN ? IC_PIN : IC_SAVE, style.ink);
            cx += bs;
        }
        for (int e = 0; e < 2; e++) {
            RECT br = {cx, iy, cx + bs, iy + bs};
            RECT ib = {br.left + (bs - isz) / 2, br.top, br.left + (bs + isz) / 2, br.bottom};
            pref_icon(ib, e == 0 ? IC_CLOSE : IC_OK, e == 1 ? (style.high ? style.ink : style.accent) : style.muted);
            cx += bs;
        }
    }

    if (n_more > 0) {
        int m_bs = dip(h, 22), m_pad = dip(h, 8);
        while (m_bs > dip(h, 13) && (n_more + 1) * m_bs + 2 * m_pad > avail)
            m_bs--;
        int mw = MINI(avail + dip(h, 8), (n_more + 1) * m_bs + 2 * m_pad);
        int mx = (rc.left + rc.right - mw) / 2;
        int my = bar_y + bh + dip(h, 8);
        px_round((float)mx, (float)my, (float)(mx + mw), (float)(my + mh), (float)dip(h, 7), style.card);
        px_shape((float)mx, (float)my, (float)(mx + mw), (float)(my + mh), (float)dip(h, 7), 1.f, style.line);

        int mcx = mx + m_pad, miy = my + (mh - m_bs) / 2;
        int misz = CLAMPI(m_bs - dip(h, 8), dip(h, 10), dip(h, 13));
        draw_three_dots(h, (RECT){mcx, miy, mcx + m_bs, miy + m_bs}, style.high ? style.ink : style.accent);
        mcx += m_bs;
        for (int i = 0; i < n_more; i++) {
            RECT br = {mcx, miy, mcx + m_bs, miy + m_bs};
            int si = st->nslots;
            if (si < COUNTOF(st->slots)) {
                st->slots[si].rc = br;
                st->slots[si].actions = more_act[i];
                st->slots[si].item = more_items[i];
                st->nslots++;
            }
            if (st->hover_idx == si)
                px_round((float)br.left + 1.f, (float)br.top + 1.f, (float)br.right - 1.f, (float)br.bottom - 1.f,
                         (float)dip(h, 5), hot_bg);
            RECT ib = {br.left + (m_bs - misz) / 2, br.top, br.left + (m_bs + misz) / 2, br.bottom};
            int ic = more_act[i] ? IC_UNDO + (kActionBtns[more_items[i]] - B_UNDO) : IC_RECT + more_items[i] - T_RECT;
            pref_icon(ib, ic, style.ink);
            mcx += m_bs;
        }
    }
}

static LRESULT CALLBACK toolpreview_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    ToolPreviewState *st = (ToolPreviewState *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_NCCREATE) {
        st = mem_alloc(sizeof *st);
        if (!st)
            return FALSE;
        memset(st, 0, sizeof *st);
        st->hover_idx = -1;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)st);
        return TRUE;
    }
    if (!st)
        return DefWindowProcW(h, m, wp, lp);
    switch (m) {
    case WM_NCDESTROY:
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        mem_free(st);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    case WM_PRINTCLIENT: {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)wp;
        paint_control(h, dc, draw_tool_preview);
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && (HWND)wp == h) {
            SetCursor(LoadCursorW(NULL, st->hover_idx >= 0 ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int hit = -1;
        for (int i = 0; i < st->nslots; i++)
            if (PtInRect(&st->slots[i].rc, p)) {
                hit = i;
                break;
            }
        if (hit != st->hover_idx) {
            st->hover_idx = hit;
            InvalidateRect(h, NULL, FALSE);
        }
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (st->hover_idx != -1) {
            st->hover_idx = -1;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_LBUTTONUP: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        for (int i = 0; i < st->nslots; i++) {
            if (PtInRect(&st->slots[i].rc, p)) {
                bool actions = st->slots[i].actions;
                uint8_t item = st->slots[i].item;
                set_toolbar_tab(actions ? 1 : 0);
                HWND page = S.page[PG_TOOLBAR];
                HWND list = page ? GetDlgItem(page, actions ? PREF_ACTION_LIST : PREF_TOOL_LIST) : NULL;
                if (list) {
                    const uint8_t *ord = list_order(list);
                    int cnt = list_count(list), row = 0;
                    for (int k = 0; k < cnt; k++)
                        if (ord[k] == item) {
                            row = k;
                            break;
                        }
                    ToolListState *lst = (ToolListState *)GetWindowLongPtrW(list, GWLP_USERDATA);
                    if (lst)
                        lst->focus_row = row;
                    style.key_focus = true;
                    SendMessageW(S.dlg, WM_CHANGEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEFOCUS), 0);
                    SetFocus(list);
                    reveal_tool_row(list, row);
                    InvalidateRect(list, NULL, FALSE);
                }
                break;
            }
        }
        return 0;
    }
    }
    return DefWindowProcW(h, m, wp, lp);
}

typedef struct {
    int hover;
} ToolTabsState;

static void toolbar_tab_counts(bool actions, int *bar_cnt, int *more_cnt, int *en_cnt)
{
    int cnt = actions ? TB_ACT_COUNT : T_LAST;
    unsigned en = actions ? S.cfg.toolbar.action_enabled : S.cfg.toolbar.enabled;
    unsigned fd = actions ? S.cfg.toolbar.action_folded : S.cfg.toolbar.folded;
    int b = 0, m = 0, e = 0;
    for (int i = 0; i < cnt; i++) {
        unsigned bit = 1u << (actions ? i : i + T_RECT);
        if (!(en & bit))
            continue;
        e++;
        if (S.cfg.toolbar.fold && (fd & bit))
            m++;
        else
            b++;
    }
    *bar_cnt = b;
    *more_cnt = m;
    *en_cnt = e;
}

static void draw_tool_tabs(HWND h, HDC dc)
{
    ToolTabsState *st = (ToolTabsState *)GetWindowLongPtrW(h, GWLP_USERDATA);
    RECT rc;
    GetClientRect(h, &rc);
    SetDCBrushColor(dc, style.paper);
    FillRect(dc, &rc, GetStockObject(DC_BRUSH));
    if (!st)
        return;

    float rad = (float)dip(h, 8);
    COLORREF track = style.high ? style.paper : style.dark ? style.card : RGB(236, 236, 240);
    px_round((float)rc.left, (float)rc.top, (float)rc.right, (float)rc.bottom, rad, track);
    if (style.high || style.dark)
        px_shape((float)rc.left, (float)rc.top, (float)rc.right, (float)rc.bottom, rad, 1.f,
                 style.high ? style.ink : style.line);

    int pad = dip(h, 3);
    int half = ((rc.right - rc.left) - 2 * pad) / 2;
    HGDIOBJ old = SelectObject(dc, style.body);
    SetBkMode(dc, TRANSPARENT);
    for (int t = 0; t < 2; t++) {
        RECT tr = {rc.left + pad + t * half, rc.top + pad,
                   t == 0 ? rc.left + pad + half : rc.right - pad, rc.bottom - pad};
        bool active = S.toolbar_tab == t;
        bool hot = !active && st->hover == t;
        if (active) {
            px_round((float)tr.left, (float)tr.top, (float)tr.right, (float)tr.bottom, (float)dip(h, 6), style.card);
            px_shape((float)tr.left, (float)tr.top, (float)tr.right, (float)tr.bottom, (float)dip(h, 6), 1.f,
                     style.high ? style.ink : tone(style.line, style.ink, style.dark ? 16 : 10));
        } else if (hot) {
            px_round((float)tr.left, (float)tr.top, (float)tr.right, (float)tr.bottom, (float)dip(h, 6),
                     tone(track, style.ink, style.dark ? 16 : 8));
        }
        int bc, mc, ec;
        toolbar_tab_counts(t == 1, &bc, &mc, &ec);
        WCHAR label[96];
        const WCHAR *base = t == 0 ? T(P_TOOLBAR) : T(P_TOOLBAR_ACTIONS);
        if (S.cfg.toolbar.fold)
            wsprintfW(label, L"%s (%d/%d)", base, bc, mc);
        else
            wsprintfW(label, L"%s (%d)", base, ec);
        SelectObject(dc, active && style.nav_sel ? style.nav_sel : style.body);
        SetTextColor(dc, active ? style.ink : (hot ? style.ink : style.muted));
        RECT lr = tr;
        InflateRect(&lr, -dip(h, 6), 0);
        DrawTextW(dc, label, -1, &lr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    SelectObject(dc, old);
    if (show_focus(h))
        focus_ring(h, dc, (RECT){rc.left + 1, rc.top + 1, rc.right - 1, rc.bottom - 1}, dip(h, 8),
                   style.high ? style.ink : style.accent);
}

static LRESULT CALLBACK tooltabs_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    ToolTabsState *st = (ToolTabsState *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_NCCREATE) {
        st = mem_alloc(sizeof *st);
        if (!st)
            return FALSE;
        st->hover = -1;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)st);
        return TRUE;
    }
    if (!st)
        return DefWindowProcW(h, m, wp, lp);
    track_key_focus(m, wp);
    switch (m) {
    case WM_NCDESTROY:
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        mem_free(st);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    case WM_PRINTCLIENT: {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)wp;
        paint_control(h, dc, draw_tool_tabs);
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && (HWND)wp == h) {
            SetCursor(LoadCursorW(NULL, IDC_HAND));
            return TRUE;
        }
        break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;
    case WM_MOUSEMOVE: {
        RECT rc;
        GetClientRect(h, &rc);
        int x = GET_X_LPARAM(lp);
        int hv = x < (rc.left + rc.right) / 2 ? 0 : 1;
        if (hv != st->hover) {
            st->hover = hv;
            InvalidateRect(h, NULL, FALSE);
        }
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (st->hover != -1) {
            st->hover = -1;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_LBUTTONUP: {
        RECT rc;
        GetClientRect(h, &rc);
        int tab = GET_X_LPARAM(lp) < (rc.left + rc.right) / 2 ? 0 : 1;
        SetFocus(h);
        set_toolbar_tab(tab);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_SPACE) {
            set_toolbar_tab(wp == VK_SPACE ? 1 - S.toolbar_tab : (wp == VK_LEFT ? 0 : 1));
            style.key_focus = true;
            SendMessageW(S.dlg, WM_CHANGEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEFOCUS), 0);
            return 0;
        }
        break;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void tr_apply_theme_edits(void)
{
    HWND p = S.page[PG_TRANSLATE];
    HWND ed = p ? GetDlgItem(p, TR_OPTIONS) : NULL;
    if (!ed)
        return;
    HMODULE ux = GetModuleHandleW(L"uxtheme.dll");
    PFN_SetWindowTheme set_theme = ux ? (PFN_SetWindowTheme)(void *)GetProcAddress(ux, "SetWindowTheme") : NULL;
    if (set_theme)
        set_theme(ed, style.dark && !style.high ? L"DarkMode_Explorer" : L"Explorer", NULL);
}

static void tr_test_cancel_now(void)
{
    if (S.tr_test_cancel) {
        SetEvent(S.tr_test_cancel);
        CloseHandle(S.tr_test_cancel);
        S.tr_test_cancel = NULL;
    }
    S.tr_testing = false;
    S.tr_test_gen++;
}

static void tr_make_subtitle(const TrService *s, WCHAR *out, int cap)
{
    if (s->type == TR_GOOGLE)
        lstrcpynW(out, T(TR_GOOGLE_SUB), cap);
    else if (s->type == TR_OFFLINE)
        lstrcpynW(out, T(TR_OFFLINE_SUB), cap);
    else if (s->type == TR_CHAT) {
        if (s->model[0]) {
            lstrcpynW(out, L"Chat Completions \x00B7 ", cap);
            int n = lstrlenW(out);
            if (n < cap - 1)
                lstrcpynW(out + n, s->model, cap - n);
        } else {
            lstrcpynW(out, L"Chat Completions", cap);
        }
    } else {
        lstrcpynW(out, tr_provider_name(s->type), cap);
    }
}

static void tr_update_endpoint_preview(const TrService *s)
{
    S.tr_endpoint_preview[0] = 0;
    if (s->type != TR_CHAT || !s->url[0])
        return;
    Str url = {0};
    tr_endpoint(s, &url);
    if (url.p && url.n) {
        const WCHAR *fmt = T(TR_ENDPOINT_PREFIX);
        const WCHAR *pct = fmt ? wcsstr(fmt, L"%s") : NULL;
        if (pct) {
            int pre = (int)(pct - fmt);
            int n = MINI(pre, COUNTOF(S.tr_endpoint_preview) - 1);
            memcpy(S.tr_endpoint_preview, fmt, (size_t)n * sizeof(WCHAR));
            S.tr_endpoint_preview[n] = 0;
            int rem = COUNTOF(S.tr_endpoint_preview) - 1 - n;
            if (rem > 0)
                lstrcpynW(S.tr_endpoint_preview + n, url.p, rem + 1);
            int cur = lstrlenW(S.tr_endpoint_preview);
            int post_rem = COUNTOF(S.tr_endpoint_preview) - 1 - cur;
            if (post_rem > 0)
                lstrcpynW(S.tr_endpoint_preview + cur, pct + 2, post_rem + 1);
        } else {
            lstrcpynW(S.tr_endpoint_preview, url.p, COUNTOF(S.tr_endpoint_preview));
        }
    }
    str_free(&url);
}

static void tr_reload_list(int prefer_id, bool keep_draft)
{
    tr_preferences(&S.tr_default_id, S.tr_source, S.tr_target, false);
    S.tr_list_count = 0;
    S.tr_list_sel = 0;
    TrService *tmp = mem_alloc(sizeof *tmp);
    if (tmp) {
        const int builtins[] = {0, TR_INDEX_ID, TR_YOUDAO_ID, TR_BAIDU_ID, TR_MICROSOFT_ID, TR_OFFLINE_ID};
        for (int b = 0; b < COUNTOF(builtins); b++) {
            if (tr_load(builtins[b], tmp) && S.tr_list_count < COUNTOF(S.tr_items)) {
                TrListItem *it = &S.tr_items[S.tr_list_count++];
                it->id = tmp->id;
                it->type = tmp->type;
                lstrcpynW(it->name, tmp->name, COUNTOF(it->name));
                tr_make_subtitle(tmp, it->subtitle, COUNTOF(it->subtitle));
            }
        }
        for (int k = 1; k <= TR_SERVICES; k++) {
            if (tr_load(k, tmp) && S.tr_list_count < COUNTOF(S.tr_items)) {
                TrListItem *it = &S.tr_items[S.tr_list_count++];
                it->id = tmp->id;
                it->type = tmp->type;
                lstrcpynW(it->name, tmp->name, COUNTOF(it->name));
                tr_make_subtitle(tmp, it->subtitle, COUNTOF(it->subtitle));
            }
        }
        mem_free(tmp);
    }
    if (keep_draft && S.tr_is_draft && S.tr_list_count < COUNTOF(S.tr_items)) {
        TrListItem *it = &S.tr_items[S.tr_list_count];
        it->id = -1;
        it->type = S.tr_cur.type;
        lstrcpynW(it->name,
                  S.tr_cur.name[0] ? S.tr_cur.name : tr_provider_name(S.tr_cur.type),
                  COUNTOF(it->name));
        tr_make_subtitle(&S.tr_cur, it->subtitle, COUNTOF(it->subtitle));
        S.tr_list_sel = S.tr_list_count++;
    } else {
        int found = -1;
        for (int i = 0; i < S.tr_list_count; i++)
            if (S.tr_items[i].id == prefer_id) {
                found = i;
                break;
            }
        S.tr_list_sel = found >= 0 ? found : 0;
        if (S.tr_list_count > 0)
            tr_load(S.tr_items[S.tr_list_sel].id, &S.tr_cur);
        else
            tr_defaults(&S.tr_cur, TR_GOOGLE);
        S.tr_is_draft = false;
        S.tr_clear_key = false;
    }
    tr_update_endpoint_preview(&S.tr_cur);
    HWND page = S.page[PG_TRANSLATE];
    if (page) {
        HWND list = GetDlgItem(page, PREF_TR_LIST);
        if (list)
            InvalidateRect(list, NULL, FALSE);
    }
}

static void tr_init_state(void)
{
    S.tr_list_hover = -1;
    S.tr_list_hover_part = 0;
    S.tr_is_draft = false;
    S.tr_clear_key = false;
    tr_preferences(&S.tr_default_id, S.tr_source, S.tr_target, false);
    tr_reload_list(S.tr_default_id, false);
    S.tr_adv_open = (S.tr_cur.type == TR_HTTP);
    lstrcpynW(S.tr_status, (S.tr_cur.type == TR_CHAT || S.tr_cur.type == TR_HTTP) ? T(TR_TEST_HINT) : L"",
              COUNTOF(S.tr_status));
}

static void tr_refresh_layout(HWND page)
{
    if (!page)
        return;
    SetDlgItemTextW(page, PREF_TR_STATUS, S.tr_status);
    S.page_width[PG_TRANSLATE] = 0;
    layout_pages();
    InvalidateRect(page, NULL, TRUE);
}

static void tr_set_status(HWND page, const WCHAR *msg)
{
    lstrcpynW(S.tr_status, msg ? msg : L"", COUNTOF(S.tr_status));
    if (page)
        SetDlgItemTextW(page, PREF_TR_STATUS, S.tr_status);
}

static void tr_attach_tip_once(HWND page, int id, const WCHAR *text)
{
    HWND c = GetDlgItem(page, id);
    if (c && !GetPropW(c, L"CapGo.tip.bound")) {
        SetPropW(c, L"CapGo.tip.bound", (HANDLE)1);
        add_pref_tip(page, id, text);
    }
}

static void tr_fill_form(HWND page)
{
    if (!page)
        return;
    S.tr_loading = true;
    HWND auth_cb = GetDlgItem(page, TR_AUTH);
    if (auth_cb && SendMessageW(auth_cb, CB_GETCOUNT, 0, 0) == 0) {
        const WCHAR *auth[] = {T(TR_NO_AUTH), L"Bearer", L"Header API Key"};
        for (int i = 0; i < 3; i++)
            SendMessageW(auth_cb, CB_ADDSTRING, 0, (LPARAM)auth[i]);
    }
    HWND src = GetDlgItem(page, PREF_TR_SRC), dst = GetDlgItem(page, PREF_TR_DST);
    if (src && dst && SendMessageW(src, CB_GETCOUNT, 0, 0) == 0) {
        for (int k = 0; k < TR_CODES; k++) {
            const WCHAR *name = tr_code_name(k);
            SendMessageW(src, CB_ADDSTRING, 0, (LPARAM)name);
            if (k)
                SendMessageW(dst, CB_ADDSTRING, 0, (LPARAM)name);
        }
        SendMessageW(src, CB_SETCURSEL, 0, 0);
        SendMessageW(dst, CB_SETCURSEL, 0, 0);
        for (int k = 0; k < TR_CODES; k++) {
            if (arg_eq(tr_codes[k], S.tr_source))
                SendMessageW(src, CB_SETCURSEL, k, 0);
            if (k && arg_eq(tr_codes[k], S.tr_target))
                SendMessageW(dst, CB_SETCURSEL, k - 1, 0);
        }
    }
    if (S.tr_cur.type != TR_GOOGLE && S.tr_cur.type != TR_OFFLINE) {
        SetDlgItemTextW(page, TR_NAME, S.tr_cur.name);
        SetDlgItemTextW(page, TR_URL, S.tr_cur.url);
        SetDlgItemTextW(page, TR_MODEL, S.tr_cur.type >= TR_AZURE ? S.tr_cur.account : S.tr_cur.model);
        SetDlgItemTextW(page, TR_HEADER, S.tr_cur.header);
        SetDlgItemTextW(page, TR_KEY, L"");
        WCHAR num[16];
        wsprintfW(num, L"%d", S.tr_cur.timeout);
        SetDlgItemTextW(page, TR_TIMEOUT, num);
        SetDlgItemTextW(page, TR_OPTIONS, S.tr_cur.options);
        if (auth_cb)
            SendMessageW(auth_cb, CB_SETCURSEL, S.tr_cur.auth, 0);
        SetDlgItemTextW(page, PREF_TR_ENDPOINT, S.tr_endpoint_preview);
        tr_apply_theme_edits();
    }
    HWND def_btn = GetDlgItem(page, TR_DEFAULT);
    if (def_btn)
        EnableWindow(def_btn, !S.tr_is_draft && S.tr_cur.id >= 0 && S.tr_cur.id != S.tr_default_id);
    SetDlgItemTextW(page, PREF_TR_STATUS, S.tr_status);
    tr_attach_tip_once(page, PREF_TR_URL_RO, S.tr_cur.url);
    tr_attach_tip_once(page, PREF_TR_ENDPOINT, S.tr_endpoint_preview);
    S.tr_loading = false;
}

static WCHAR *tr_alloc_ctrl_text(HWND h)
{
    int n = GetWindowTextLengthW(h);
    WCHAR *buf = mem_alloc(((size_t)n + 1) * sizeof(WCHAR));
    if (buf)
        GetWindowTextW(h, buf, n + 1);
    return buf;
}

static bool tr_read_form(HWND page, TrService *s)
{
    *s = S.tr_cur;
    if (s->type == TR_GOOGLE || s->type == TR_OFFLINE || s->id == TR_INDEX_ID)
        return true;
    if (GetDlgItem(page, TR_NAME))
        GetDlgItemTextW(page, TR_NAME, s->name, COUNTOF(s->name));
    if (s->type < TR_AZURE && GetDlgItem(page, TR_URL))
        GetDlgItemTextW(page, TR_URL, s->url, COUNTOF(s->url));
    if (s->type >= TR_AZURE)
        GetDlgItemTextW(page, TR_MODEL, s->account, COUNTOF(s->account));
    else if (GetDlgItem(page, TR_MODEL))
        GetDlgItemTextW(page, TR_MODEL, s->model, COUNTOF(s->model));
    if (GetDlgItem(page, TR_HEADER))
        GetDlgItemTextW(page, TR_HEADER, s->header, COUNTOF(s->header));
    if (s->type < TR_AZURE && GetDlgItem(page, TR_OPTIONS))
        GetDlgItemTextW(page, TR_OPTIONS, s->options, COUNTOF(s->options));
    HWND auth_cb = GetDlgItem(page, TR_AUTH);
    if (auth_cb && s->type < TR_AZURE) {
        int a = (int)SendMessageW(auth_cb, CB_GETCURSEL, 0, 0);
        if (a >= 0)
            s->auth = a;
    }
    BOOL valid = TRUE;
    if (GetDlgItem(page, TR_TIMEOUT))
        s->timeout = (int)GetDlgItemInt(page, TR_TIMEOUT, &valid, FALSE);
    if (s->type >= TR_AZURE && s->type <= TR_BAIDU) {
        const WCHAR *field = valid ? tr_official_invalid_field(s) : T(TR_TIMEOUT);
        if (field) {
            Str message = {0};
            str_addf(&message, T(TR_CHECK_FIELD), field);
            tr_test_feedback(page, message.p ? message.p : field);
            str_free(&message);
            return false;
        }
    } else if (!valid || !tr_validate(s)) {
        tr_test_feedback(page, T(TR_CONFIG_ERROR));
        return false;
    }
    HWND key_ed = GetDlgItem(page, TR_KEY);
    if ((s->auth != TR_AUTH_NONE || s->type >= TR_AZURE) && key_ed) {
        WCHAR *key = tr_alloc_ctrl_text(key_ed);
        if (!key)
            return false;
        bool ok = true;
        if (*key)
            ok = tr_set_secret(s, key);
        else if (S.tr_clear_key)
            ok = tr_set_secret(s, L"");
        SecureZeroMemory(key, (size_t)(lstrlenW(key) + 1) * sizeof(WCHAR));
        mem_free(key);
        if (!ok) {
            tr_test_feedback(page, T(TR_KEY_ERROR));
            return false;
        }
    }
    return true;
}

typedef struct {
    HWND target;
    unsigned gen;
    HANDLE cancel;
    TrService service;
    TrResult result;
} TrTestJob;

static DWORD WINAPI tr_test_worker(void *arg)
{
    TrTestJob *j = arg;
    tr_run(&j->service, L"Hello, world!", L"en", L"zh-CN", j->cancel, &j->result);
    if (!IsWindow(j->target) || !PostMessageW(j->target, WM_APP_TR_TEST_DONE, 0, (LPARAM)j)) {
        str_free(&j->result.text);
        CloseHandle(j->cancel);
        mem_free(j);
    }
    return 0;
}

static void tr_test_start(HWND page)
{
    if (S.tr_testing) {
        tr_test_cancel_now();
        tr_test_feedback(page, T(TR_CANCELLED));
        return;
    }
    TrTestJob *j = mem_alloc(sizeof *j);
    if (!j)
        return;
    if (!tr_read_form(page, &j->service)) {
        mem_free(j);
        return;
    }
    j->cancel = CreateEventW(NULL, TRUE, FALSE, NULL);
    HANDLE dup = NULL;
    if (!j->cancel || !DuplicateHandle(GetCurrentProcess(), j->cancel, GetCurrentProcess(), &dup, 0, FALSE,
                                       DUPLICATE_SAME_ACCESS)) {
        if (j->cancel)
            CloseHandle(j->cancel);
        mem_free(j);
        return;
    }
    j->target = S.dlg;
    j->gen = ++S.tr_test_gen;
    HANDLE t = CreateThread(NULL, 0, tr_test_worker, j, 0, NULL);
    if (!t) {
        CloseHandle(dup);
        CloseHandle(j->cancel);
        mem_free(j);
        tr_test_feedback(page, T(TR_NETWORK));
        return;
    }
    CloseHandle(t);
    S.tr_test_cancel = dup;
    S.tr_testing = true;
    tr_test_feedback(page, T(TR_WORKING));
}

static void tr_test_done(void *job_ptr)
{
    TrTestJob *j = job_ptr;
    if (j->gen == S.tr_test_gen) {
        if (S.tr_test_cancel) {
            CloseHandle(S.tr_test_cancel);
            S.tr_test_cancel = NULL;
        }
        S.tr_testing = false;
        Str status = {0};
        if (j->result.code == TR_OK || j->result.code == TR_LAYOUT) {
            str_add(&status, j->result.code == TR_LAYOUT ? T(TR_PIC_LAYOUT) : T(TR_SUCCESS));
            str_add(&status, L" \x00B7 ");
            str_add_ms(&status, j->result.ms);
            str_add(&status, L" ms");
            if (j->result.text.p && j->result.text.n) {
                str_add(&status, L"\r\n");
                str_addn(&status, j->result.text.p, MINI(120, j->result.text.n));
            }
        } else {
            str_add(&status, tr_error(j->result.code));
            if (j->result.status)
                str_addf(&status, L" (HTTP %u)", j->result.status);
            else if (j->result.error)
                str_addf(&status, L" (%u)", j->result.error);
        }
        HWND page = S.page[PG_TRANSLATE];
        tr_test_feedback(page, status.p ? status.p : L"");
        str_free(&status);
    }
    str_free(&j->result.text);
    CloseHandle(j->cancel);
    mem_free(j);
}

static void tr_make_default(HWND page, int id)
{
    if (id < 0)
        return;
    WCHAR src[32], dst[32];
    int chosen = 0;
    tr_preferences(&chosen, src, dst, false);
    chosen = id;
    if (tr_preferences(&chosen, src, dst, true)) {
        S.tr_default_id = id;
        tr_set_status(page, T(P_SAVED));
    } else {
        tr_set_status(page, T(SETTINGS_SAVE_FAILED));
    }
    if (page) {
        HWND list = GetDlgItem(page, PREF_TR_LIST);
        if (list)
            InvalidateRect(list, NULL, FALSE);
        HWND def_btn = GetDlgItem(page, TR_DEFAULT);
        if (def_btn)
            EnableWindow(def_btn, !S.tr_is_draft && S.tr_cur.id >= 0 && S.tr_cur.id != S.tr_default_id);
        tr_refresh_layout(page);
    }
}

static void tr_select_row(HWND page, int row)
{
    if (row < 0 || row >= S.tr_list_count || row == S.tr_list_sel)
        return;
    int id = S.tr_items[row].id;
    if (id < 0)
        return;
    tr_test_cancel_now();
    S.tr_is_draft = false;
    S.tr_clear_key = false;
    tr_reload_list(id, false);
    S.tr_adv_open = (S.tr_cur.type == TR_HTTP);
    tr_set_status(page, (S.tr_cur.type == TR_CHAT || S.tr_cur.type == TR_HTTP) ? T(TR_TEST_HINT) : L"");
    tr_refresh_layout(page);
    tr_fill_form(page);
}

static bool tr_handle_command(HWND page, int id, int code, HWND ctl)
{
    if (S.tr_loading)
        return true;
    if (code == EN_CHANGE && (id == TR_NAME || id == TR_URL || id == TR_MODEL || id == TR_HEADER ||
                              id == TR_KEY || id == TR_TIMEOUT || id == TR_OPTIONS)) {
        if (S.tr_testing) {
            tr_test_cancel_now();
            tr_test_feedback(page, T(TR_TEST_HINT));
        }
        if (id == TR_NAME) {
            GetDlgItemTextW(page, TR_NAME, S.tr_cur.name, COUNTOF(S.tr_cur.name));
            if (S.tr_list_sel >= 0 && S.tr_list_sel < S.tr_list_count) {
                lstrcpynW(S.tr_items[S.tr_list_sel].name,
                          S.tr_cur.name[0] ? S.tr_cur.name
                                           : tr_provider_name(S.tr_cur.type),
                          COUNTOF(S.tr_items[S.tr_list_sel].name));
                InvalidateRect(GetDlgItem(page, PREF_TR_LIST), NULL, FALSE);
            }
        } else if (id == TR_URL) {
            bool had_ep = S.tr_endpoint_preview[0] != 0;
            GetDlgItemTextW(page, TR_URL, S.tr_cur.url, COUNTOF(S.tr_cur.url));
            tr_update_endpoint_preview(&S.tr_cur);
            bool has_ep = S.tr_endpoint_preview[0] != 0;
            if (had_ep != has_ep) {
                tr_refresh_layout(page);
                tr_attach_tip_once(page, PREF_TR_ENDPOINT, S.tr_endpoint_preview);
            } else {
                SetDlgItemTextW(page, PREF_TR_ENDPOINT, S.tr_endpoint_preview);
            }
        } else if (id == TR_MODEL) {
            if (S.tr_cur.type >= TR_AZURE)
                GetDlgItemTextW(page, TR_MODEL, S.tr_cur.account, COUNTOF(S.tr_cur.account));
            else
                GetDlgItemTextW(page, TR_MODEL, S.tr_cur.model, COUNTOF(S.tr_cur.model));
            if (S.tr_list_sel >= 0 && S.tr_list_sel < S.tr_list_count) {
                tr_make_subtitle(&S.tr_cur, S.tr_items[S.tr_list_sel].subtitle,
                                 COUNTOF(S.tr_items[S.tr_list_sel].subtitle));
                InvalidateRect(GetDlgItem(page, PREF_TR_LIST), NULL, FALSE);
            }
        } else if (id == TR_HEADER) {
            GetDlgItemTextW(page, TR_HEADER, S.tr_cur.header, COUNTOF(S.tr_cur.header));
        } else if (id == TR_TIMEOUT) {
            BOOL ok = FALSE;
            int v = (int)GetDlgItemInt(page, TR_TIMEOUT, &ok, FALSE);
            if (ok)
                S.tr_cur.timeout = v;
        } else if (id == TR_OPTIONS) {
            GetDlgItemTextW(page, TR_OPTIONS, S.tr_cur.options, COUNTOF(S.tr_cur.options));
            if (S.tr_cur.type == TR_CHAT) {
                tr_update_endpoint_preview(&S.tr_cur);
                SetDlgItemTextW(page, PREF_TR_ENDPOINT, S.tr_endpoint_preview);
            }
        }
        return true;
    }
    if (code == CBN_SELCHANGE && id == TR_AUTH) {
        int auth = (int)SendMessageW(ctl, CB_GETCURSEL, 0, 0);
        if (auth >= 0 && auth != S.tr_cur.auth) {
            tr_test_cancel_now();
            S.tr_cur.auth = auth;
            bool had_hdr = GetDlgItem(page, TR_HEADER) != NULL;
            bool had_key = GetDlgItem(page, TR_KEY) != NULL;
            tr_refresh_layout(page);
            S.tr_loading = true;
            if (!had_hdr && GetDlgItem(page, TR_HEADER))
                SetDlgItemTextW(page, TR_HEADER, S.tr_cur.header);
            if (!had_key && GetDlgItem(page, TR_KEY))
                SetDlgItemTextW(page, TR_KEY, L"");
            S.tr_loading = false;
        }
        return true;
    }
    if (code == CBN_SELCHANGE && (id == PREF_TR_SRC || id == PREF_TR_DST)) {
        int src = (int)SendDlgItemMessageW(page, PREF_TR_SRC, CB_GETCURSEL, 0, 0);
        int dst = (int)SendDlgItemMessageW(page, PREF_TR_DST, CB_GETCURSEL, 0, 0) + 1;
        if (src >= 0 && src < TR_CODES && dst >= 1 && dst < TR_CODES) {
            int chosen = 0;
            WCHAR old_s[32], old_d[32];
            tr_preferences(&chosen, old_s, old_d, false);
            lstrcpynW(S.tr_source, tr_codes[src], COUNTOF(S.tr_source));
            lstrcpynW(S.tr_target, tr_codes[dst], COUNTOF(S.tr_target));
            if (!tr_preferences(&chosen, S.tr_source, S.tr_target, true)) {
                tr_set_status(page, T(SETTINGS_SAVE_FAILED));
                tr_refresh_layout(page);
            }
        }
        return true;
    }
    if (code != BN_CLICKED)
        return false;
    switch (id) {
    case PREF_TR_ADD_CHAT:
    case PREF_TR_ADD_HTTP: {
        int type = TR_CHAT;
        if (id == PREF_TR_ADD_HTTP) {
            HMENU menu = CreatePopupMenu();
            if (!menu) return true;
            const int types[] = {TR_HTTP, TR_AZURE, TR_YOUDAO, TR_BAIDU};
            for (int i = 0; i < COUNTOF(types); ++i)
                AppendMenuW(menu, MF_STRING, types[i], tr_provider_name(types[i]));
            RECT rc;
            GetWindowRect(GetDlgItem(page, id), &rc);
            type = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, rc.left, rc.bottom, 0, page, NULL);
            DestroyMenu(menu);
            if (!type) return true;
        }
        tr_test_cancel_now();
        tr_defaults(&S.tr_cur, type);
        S.tr_is_draft = true;
        S.tr_clear_key = false;
        S.tr_adv_open = (S.tr_cur.type == TR_HTTP);
        tr_update_endpoint_preview(&S.tr_cur);
        tr_set_status(page, T(TR_TEST_HINT));
        tr_reload_list(-1, true);
        tr_refresh_layout(page);
        tr_fill_form(page);
        SetFocus(GetDlgItem(page, TR_NAME));
        return true;
    }
    case TR_DUPLICATE: {
        TrService *dup = mem_alloc(sizeof *dup);
        if (!dup)
            return true;
        if (tr_read_form(page, dup)) {
            tr_test_cancel_now();
            S.tr_cur = *dup;
            S.tr_cur.id = -1;
            S.tr_cur.secret[0] = 0;
            S.tr_is_draft = true;
            S.tr_clear_key = false;
            S.tr_adv_open = (S.tr_cur.type == TR_HTTP);
            tr_update_endpoint_preview(&S.tr_cur);
            tr_set_status(page, T(TR_TEST_HINT));
            tr_reload_list(-1, true);
            tr_refresh_layout(page);
            tr_fill_form(page);
            SetFocus(GetDlgItem(page, TR_NAME));
        }
        mem_free(dup);
        return true;
    }
    case TR_SAVE: {
        TrService *s = mem_alloc(sizeof *s);
        if (!s)
            return true;
        if (tr_read_form(page, s)) {
            if (tr_save(s)) {
                tr_test_cancel_now();
                S.tr_cur = *s;
                S.tr_is_draft = false;
                S.tr_clear_key = false;
                tr_update_endpoint_preview(&S.tr_cur);
                tr_set_status(page, T(P_SAVED));
                tr_reload_list(s->id, false);
                tr_refresh_layout(page);
                tr_fill_form(page);
            } else {
                tr_set_status(page, T(SETTINGS_SAVE_FAILED));
                tr_refresh_layout(page);
            }
        }
        mem_free(s);
        return true;
    }
    case TR_DELETE:
        if (!S.tr_is_draft && S.tr_cur.id > 0 && S.tr_cur.id <= TR_SERVICES) {
            if (pref_alert(T(TR_DELETE_CONFIRM), true) != IDOK)
                return true;
            if (tr_delete(S.tr_cur.id)) {
                tr_test_cancel_now();
                S.tr_is_draft = false;
                S.tr_clear_key = false;
                tr_reload_list(0, false);
                S.tr_adv_open = (S.tr_cur.type == TR_HTTP);
                tr_set_status(page, (S.tr_cur.type == TR_CHAT || S.tr_cur.type == TR_HTTP) ? T(TR_TEST_HINT) : L"");
                tr_refresh_layout(page);
                tr_fill_form(page);
            } else {
                tr_set_status(page, T(SETTINGS_SAVE_FAILED));
                tr_refresh_layout(page);
            }
        }
        return true;
    case TR_DEFAULT:
        if (!S.tr_is_draft && S.tr_cur.id >= 0)
            tr_make_default(page, S.tr_cur.id);
        return true;
    case TR_TEST:
        tr_test_start(page);
        return true;
    case TR_CLEAR_KEY:
        S.tr_clear_key = !S.tr_clear_key;
        tr_refresh_layout(page);
        return true;
    case PREF_TR_ADV_TOGGLE: {
        S.tr_adv_open = !S.tr_adv_open;
        bool had_opt = GetDlgItem(page, TR_OPTIONS) != NULL;
        bool had_mdl = GetDlgItem(page, TR_MODEL) != NULL;
        tr_refresh_layout(page);
        S.tr_loading = true;
        if (!had_opt && GetDlgItem(page, TR_OPTIONS)) {
            SetDlgItemTextW(page, TR_OPTIONS, S.tr_cur.options);
            tr_apply_theme_edits();
        }
        if (!had_mdl && GetDlgItem(page, TR_MODEL))
            SetDlgItemTextW(page, TR_MODEL, S.tr_cur.type >= TR_AZURE ? S.tr_cur.account : S.tr_cur.model);
        S.tr_loading = false;
        return true;
    }
    case PREF_TR_KEYS:
        select_page(PG_HOTKEYS);
        SetFocus(GetDlgItem(S.page[PG_HOTKEYS], IDC_HK_FIELD1 + HK_TRANSLATE - 1));
        return true;
    }
    return false;
}

static int trlist_row_height(HWND h) { return MAXI(1, dip(h, 50)); }

static RECT trlist_def_rect(HWND h, RECT row)
{
    int w = dip(h, 64), bh = dip(h, 24);
    HDC dc = GetDC(h);
    if (dc) {
        HGDIOBJ old = SelectObject(dc, style.small_sel ? style.small_sel : style.body);
        SIZE sz = {0};
        const WCHAR *t = T(TR_DEFAULT);
        if (t && GetTextExtentPoint32W(dc, t, lstrlenW(t), &sz))
            w = MAXI(dip(h, 54), sz.cx + dip(h, 16));
        SelectObject(dc, old);
        ReleaseDC(h, dc);
    }
    w = MINI(w, MAXI(dip(h, 40), (row.right - row.left) / 3));
    int right = row.right - dip(h, 10);
    int top = row.top + (row.bottom - row.top - bh) / 2;
    return (RECT){right - w, top, right, top + bh};
}

static void draw_tr_list(HWND h, HDC dc)
{
    RECT rc;
    GetClientRect(h, &rc);
    SetDCBrushColor(dc, style.card);
    FillRect(dc, &rc, GetStockObject(DC_BRUSH));
    int rh = trlist_row_height(h);
    bool show_key = show_focus(h);
    HGDIOBJ old = SelectObject(dc, style.body);
    SetBkMode(dc, TRANSPARENT);
    for (int i = 0; i < S.tr_list_count; i++) {
        const TrListItem *it = &S.tr_items[i];
        RECT row = {0, i * rh, rc.right, (i + 1) * rh};
        bool sel = i == S.tr_list_sel;
        bool hot = !sel && i == S.tr_list_hover;
        bool is_def = it->id >= 0 && it->id == S.tr_default_id;
        bool is_draft = it->id < 0;
        bool skip_div = sel || hot || (i > 0 && (i - 1 == S.tr_list_sel || i - 1 == S.tr_list_hover));
        if (i > 0 && !skip_div) {
            SetDCBrushColor(dc, style.hairline);
            FillRect(dc, &(RECT){dip(h, 6), row.top, rc.right - dip(h, 6), row.top + 1}, GetStockObject(DC_BRUSH));
        }
        COLORREF row_bg = style.card;
        if (sel) {
            row_bg = style.high ? style.selected : style.dark ? tone(style.card, style.accent, 46) : style.selected;
            px_round((float)row.left, (float)(row.top + dip(h, 2)), (float)row.right, (float)(row.bottom - dip(h, 2)),
                     (float)dip(h, 7), row_bg);
            float iw = (float)MAXI(3, dip(h, 3));
            float ih = (float)dip(h, 20);
            float ix = (float)dip(h, 2), iy = (row.top + row.bottom - ih) * 0.5f;
            px_round(ix, iy, ix + iw, iy + ih, iw * 0.5f, style.high ? style.on_accent : style.sel_accent);
        } else if (hot) {
            row_bg = tone(style.card, style.ink, style.dark ? 12 : 7);
            px_round((float)row.left, (float)(row.top + dip(h, 2)), (float)row.right, (float)(row.bottom - dip(h, 2)),
                     (float)dip(h, 7), row_bg);
        }
        int well = dip(h, 28), wx = row.left + dip(h, 12), wy = row.top + (row.bottom - row.top - well) / 2;
        COLORREF wbg = style.high ? row_bg : tone(row_bg, sel ? style.accent : style.ink, style.dark ? (sel ? 36 : 16) : (sel ? 22 : 7));
        px_round((float)wx, (float)wy, (float)(wx + well), (float)(wy + well), (float)dip(h, 7), wbg);
        int isz = dip(h, 16), ix = wx + (well - isz) / 2;
        int icon;
        switch (it->type) {
        case TR_GOOGLE:  icon = IC_TR_GOOGLE; break;
        case TR_CHAT:    icon = it->id == TR_INDEX_ID ? IC_TR_BILIBILI : IC_AGENT; break;
        case TR_OFFLINE: icon = IC_TR_BERGAMOT; break;
        case TR_YOUDAO:  icon = IC_TR_YOUDAO; break;
        case TR_BAIDU:   icon = IC_TR_BAIDU; break;
        case TR_AZURE:   icon = IC_TR_MICROSOFT; break;
        default:         icon = IC_SLIDERS; break;
        }
        pref_icon((RECT){ix, row.top, ix + isz, row.bottom}, icon,
                  sel ? (style.high ? style.on_accent : style.sel_accent) : style.ink);

        int text_right = row.right - dip(h, 10);
        if (is_def || is_draft) {
            const WCHAR *btxt = is_def ? T(TR_DEFAULT_BADGE) : T(TR_UNSAVED_BADGE);
            HFONT bf = style.small_sel ? style.small_sel : style.body;
            SelectObject(dc, bf);
            SIZE bsz = {0};
            GetTextExtentPoint32W(dc, btxt, lstrlenW(btxt), &bsz);
            int bw = bsz.cx + dip(h, 14), bh = dip(h, 22);
            RECT br = {row.right - dip(h, 10) - bw, row.top + (row.bottom - row.top - bh) / 2,
                       row.right - dip(h, 10), row.top + (row.bottom - row.top + bh) / 2};
            COLORREF bbg = is_def ? style.chip_done_bg : tone(row_bg, style.ink, style.dark ? 28 : 12);
            px_round((float)br.left, (float)br.top, (float)br.right, (float)br.bottom, (float)dip(h, 6), bbg);
            if (is_def && style.high)
                px_shape((float)br.left, (float)br.top, (float)br.right, (float)br.bottom, (float)dip(h, 6), 1.f,
                         style.ink);
            SetTextColor(dc, is_def ? style.chip_done_fg : style.muted);
            DrawTextW(dc, btxt, -1, &br, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            text_right = br.left - dip(h, 10);
        } else if (i == S.tr_list_hover) {
            RECT dr = trlist_def_rect(h, row);
            bool bhot = S.tr_list_hover_part == 1;
            COLORREF bbg = bhot ? tone(style.field, style.accent, style.dark ? 40 : 18) : style.field;
            px_round((float)dr.left, (float)dr.top, (float)dr.right, (float)dr.bottom, (float)dip(h, 6),
                     style.high ? style.ink : bhot ? style.sel_accent : style.line);
            px_round(dr.left + 1.f, dr.top + 1.f, dr.right - 1.f, dr.bottom - 1.f, (float)dip(h, 5), bbg);
            SelectObject(dc, style.small_sel ? style.small_sel : style.body);
            SetTextColor(dc, bhot ? style.sel_accent : style.ink);
            DrawTextW(dc, T(TR_DEFAULT), -1, &dr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            text_right = dr.left - dip(h, 10);
        }

        int tx0 = wx + well + dip(h, 12);
        if (text_right > tx0) {
            int mid = (row.top + row.bottom) / 2;
            RECT tr = {tx0, row.top + dip(h, 7), text_right, mid + dip(h, 1)};
            RECT sr = {tx0, mid - dip(h, 1), text_right, row.bottom - dip(h, 6)};
            SelectObject(dc, sel ? (style.nav_sel ? style.nav_sel : style.body) : style.body);
            SetTextColor(dc, sel && style.high ? style.on_accent : style.ink);
            DrawTextW(dc, it->name, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(dc, style.small ? style.small : style.body);
            SetTextColor(dc, sel && style.high ? style.on_accent : style.muted);
            DrawTextW(dc, it->subtitle, -1, &sr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
        if (show_key && sel)
            focus_ring(h, dc, (RECT){row.left + 1, row.top + 1, row.right - 1, row.bottom - 1}, dip(h, 7),
                       style.high ? style.ink : style.accent);
    }
    SelectObject(dc, old);
}

static void reveal_tr_row(HWND h, int row)
{
    if (!S.viewport || S.active_page < 0 || !IsChild(S.page[S.active_page], h))
        return;
    RECT view;
    if (!GetClientRect(S.viewport, &view))
        return;
    int rh = trlist_row_height(h);
    RECT r = {0, row * rh, 1, (row + 1) * rh};
    MapWindowPoints(h, S.viewport, (POINT *)&r, 2);
    SCROLLINFO info;
    if (scroll_info(SB_VERT, &info)) {
        int delta = r.top < 0 ? r.top : MAXI(0, r.bottom - view.bottom);
        if (delta)
            scroll_to(SB_VERT, &info, info.nPos + delta);
    }
}

static LRESULT CALLBACK trlist_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    int rh = trlist_row_height(h);
    track_key_focus(m, wp);
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    case WM_PRINTCLIENT: {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)wp;
        paint_control(h, dc, draw_tr_list);
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && (HWND)wp == h) {
            SetCursor(LoadCursorW(NULL, IDC_HAND));
            return TRUE;
        }
        break;
    case WM_SETFOCUS:
        if (style.key_focus)
            reveal_tr_row(h, S.tr_list_sel);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_KILLFOCUS:
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;
    case WM_MOUSEMOVE: {
        RECT rc;
        GetClientRect(h, &rc);
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int at = (p.y >= 0 && p.y < S.tr_list_count * rh) ? p.y / rh : -1;
        int part = 0;
        if (at >= 0) {
            const TrListItem *it = &S.tr_items[at];
            if (it->id >= 0 && it->id != S.tr_default_id) {
                RECT dr = trlist_def_rect(h, (RECT){0, at * rh, rc.right, (at + 1) * rh});
                if (PtInRect(&dr, p))
                    part = 1;
            }
        }
        if (at != S.tr_list_hover || part != S.tr_list_hover_part) {
            S.tr_list_hover = at;
            S.tr_list_hover_part = part;
            InvalidateRect(h, NULL, FALSE);
        }
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (S.tr_list_hover != -1 || S.tr_list_hover_part != 0) {
            S.tr_list_hover = -1;
            S.tr_list_hover_part = 0;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        if (style.key_focus) {
            HWND prev = GetFocus();
            style.key_focus = false;
            if (prev && prev != h)
                InvalidateRect(prev, NULL, FALSE);
        }
        if (!(SendMessageW(S.dlg, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
            SendMessageW(S.dlg, WM_CHANGEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);
        SetFocus(h);
        RECT rc;
        GetClientRect(h, &rc);
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int at = (p.y >= 0 && p.y < S.tr_list_count * rh) ? p.y / rh : -1;
        int part = 0;
        if (at >= 0) {
            const TrListItem *it = &S.tr_items[at];
            if (it->id >= 0 && it->id != S.tr_default_id) {
                RECT dr = trlist_def_rect(h, (RECT){0, at * rh, rc.right, (at + 1) * rh});
                if (PtInRect(&dr, p))
                    part = 1;
            }
        }
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)((at + 1) | (part << 16)));
        SetCapture(h);
        return 0;
    }
    case WM_LBUTTONUP: {
        LPARAM saved = (LPARAM)GetWindowLongPtrW(h, GWLP_USERDATA);
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        if (GetCapture() == h)
            ReleaseCapture();
        int down_at = (int)(saved & 0xFFFF) - 1;
        int down_part = (int)(saved >> 16);
        RECT rc;
        GetClientRect(h, &rc);
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int up_at = (p.y >= 0 && p.y < S.tr_list_count * rh) ? p.y / rh : -1;
        int up_part = 0;
        if (up_at >= 0) {
            const TrListItem *it = &S.tr_items[up_at];
            if (it->id >= 0 && it->id != S.tr_default_id) {
                RECT dr = trlist_def_rect(h, (RECT){0, up_at * rh, rc.right, (up_at + 1) * rh});
                if (PtInRect(&dr, p))
                    up_part = 1;
            }
        }
        if (down_at >= 0 && down_at == up_at && down_part == up_part) {
            if (up_part == 1)
                tr_make_default(GetParent(h), S.tr_items[up_at].id);
            else
                tr_select_row(GetParent(h), up_at);
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_UP || wp == VK_DOWN) {
            int next = CLAMPI(S.tr_list_sel + (wp == VK_UP ? -1 : 1), 0, MAXI(0, S.tr_list_count - 1));
            style.key_focus = true;
            SendMessageW(S.dlg, WM_CHANGEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEFOCUS), 0);
            tr_select_row(GetParent(h), next);
            reveal_tr_row(h, S.tr_list_sel);
            return 0;
        }
        break;
    }
    return DefWindowProcW(h, m, wp, lp);
}

#include "preferences_pages.inc"

static void invalidate_well(HWND eh)
{
    HWND page = eh ? GetParent(eh) : NULL;
    if (!page)
        return;
    int id = GetDlgCtrlID(eh);
    for (int i = 0; i < PG_COUNT; i++)
        if (S.page[i] == page) {
            for (int k = 0; k < deck[i].wells; k++)
                if (deck[i].well[k].id == id) {
                    InvalidateRect(page, &deck[i].well[k].r, TRUE);
                    return;
                }
            return;
        }
}

static bool well_click_focus(HWND page, POINT pt)
{
    for (int i = 0; i < PG_COUNT; i++)
        if (S.page[i] == page) {
            for (int k = 0; k < deck[i].wells; k++) {
                const DeckWell *dw = &deck[i].well[k];
                if (!dw->readonly && PtInRect(&dw->r, pt)) {
                    HWND eh = GetDlgItem(page, dw->id);
                    if (eh && IsWindowVisible(eh) && IsWindowEnabled(eh)) {
                        SetFocus(eh);
                        return true;
                    }
                }
            }
            return false;
        }
    return false;
}

static bool location_edit_dirty(HWND h)
{
    WCHAR cur[MAX_PATH], exp[MAX_PATH];
    GetWindowTextW(h, cur, COUNTOF(cur));
    normalize_location_input(cur);
    location_expected_text(GetDlgCtrlID(h) == IDC_REC_DIR, exp, COUNTOF(exp));
    return lstrcmpW(cur, exp) != 0;
}

static LRESULT CALLBACK pref_edit_proc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data)
{
    if (data && m == WM_ERASEBKGND && GetFocus() != h)
        return 1;
    if (data && (m == WM_PAINT || m == WM_PRINTCLIENT) && GetFocus() != h) {
        PAINTSTRUCT ps;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)w;
        RECT rc;
        GetClientRect(h, &rc);
        SetDCBrushColor(dc, style.high ? GetSysColor(COLOR_WINDOW) : style.well);
        FillRect(dc, &rc, GetStockObject(DC_BRUSH));
        WCHAR buf[MAX_PATH];
        if (GetWindowTextW(h, buf, COUNTOF(buf)) > 0) {
            HGDIOBJ old = SelectObject(dc, style.body);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, IsWindowEnabled(h) ? style.ink : style.muted);
            DrawTextW(dc, buf, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_PATH_ELLIPSIS);
            SelectObject(dc, old);
        }
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_MOUSEMOVE) {
        if (style.well_hover != h) {
            HWND old = style.well_hover;
            style.well_hover = h;
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE | (data ? TME_HOVER : 0), h, HOVER_DEFAULT};
            TrackMouseEvent(&t);
            if (old)
                invalidate_well(old);
            invalidate_well(h);
        } else if (data && tip_anchor != h) {
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE | TME_HOVER, h, HOVER_DEFAULT};
            TrackMouseEvent(&t);
        }
    }
    if (data && m == WM_MOUSEHOVER) {
        WCHAR buf[MAX_PATH];
        RECT rc;
        if (GetWindowTextW(h, buf, COUNTOF(buf)) > 0 && GetClientRect(h, &rc)) {
            HDC dc = GetDC(h);
            SIZE sz = {0};
            if (dc) {
                HGDIOBJ old = SelectObject(dc, style.body);
                GetTextExtentPoint32W(dc, buf, lstrlenW(buf), &sz);
                SelectObject(dc, old);
                ReleaseDC(h, dc);
            }
            if (sz.cx > rc.right - rc.left)
                show_tip(h, buf, false);
        }
    }
    if (m == WM_MOUSELEAVE) {
        if (style.well_hover == h) {
            style.well_hover = NULL;
            invalidate_well(h);
        }
        if (tip_anchor == h)
            hide_tip();
    }
    if (m == WM_LBUTTONDOWN && tip_anchor == h)
        hide_tip();
    if (data && m == WM_GETDLGCODE) {
        if (w == VK_RETURN || (w == VK_ESCAPE && (style.well_error == h || location_edit_dirty(h))))
            return S.subclass_default(h, m, w, l) | DLGC_WANTMESSAGE;
    }
    if (data && m == WM_KEYDOWN) {
        if (w == VK_RETURN) {
            commit_location_dir(GetParent(h), h, false, true);
            return 0;
        }
        if (w == VK_ESCAPE && (style.well_error == h || location_edit_dirty(h))) {
            WCHAR exp[MAX_PATH];
            location_expected_text(GetDlgCtrlID(h) == IDC_REC_DIR, exp, COUNTOF(exp));
            style.well_error = NULL;
            SetWindowTextW(h, exp);
            if (tip_anchor == h)
                hide_tip();
            invalidate_well(h);
            return 0;
        }
    }
    if ((m == WM_CHAR || m == WM_PASTE) && style.well_error == h) {
        style.well_error = NULL;
        invalidate_well(h);
    }
    if (m == WM_NCDESTROY) {
        if (style.well_hover == h)
            style.well_hover = NULL;
        if (style.well_error == h)
            style.well_error = NULL;
        if (tip_anchor == h)
            hide_tip();
    }
    LRESULT res = S.subclass_default(h, m, w, l);
    if (m == WM_SETFOCUS) {
        if (data)
            InvalidateRect(h, NULL, TRUE);
        invalidate_well(h);
    } else if (m == WM_KILLFOCUS) {
        if (data && IsWindow(h)) {
            HWND next = (HWND)w;
            int nid = next && GetParent(next) == GetParent(h) ? GetDlgCtrlID(next) : 0;
            bool skip_tip = !IsWindowVisible(h) || nid == IDC_SAVE_PICK || nid == IDC_REC_PICK ||
                            nid == PREF_FOLLOW || nid == IDC_DEFAULTS;
            if (location_edit_dirty(h)) {
                if (skip_tip) {
                    WCHAR exp[MAX_PATH];
                    location_expected_text(GetDlgCtrlID(h) == IDC_REC_DIR, exp, COUNTOF(exp));
                    style.well_error = NULL;
                    SetWindowTextW(h, exp);
                } else {
                    commit_location_dir(GetParent(h), h, true, next != NULL);
                }
            } else if (style.well_error == h) {
                style.well_error = NULL;
            }
            InvalidateRect(h, NULL, FALSE);
        }
        invalidate_well(h);
    } else if (data && m == WM_SETTEXT && IsWindow(h)) {
        if (style.well_error == h) {
            style.well_error = NULL;
            invalidate_well(h);
        }
        if (GetFocus() != h)
            InvalidateRect(h, NULL, FALSE);
    }
    return res;
}

static void tr_test_feedback(HWND page, const WCHAR *msg)
{
    tr_set_status(page, msg);
    if (!page) return;
    SetDlgItemTextW(page, TR_TEST, S.tr_testing ? T(TR_CANCEL) : T(TR_TEST_LABEL));

    /* Normally only these two captions change. Reflow only if a wrapped
     * result needs more room than the status control already has. */
    RECT rc;
    if (GetClientRect(GetDlgItem(page, PREF_TR_STATUS), &rc)) {
        Flow flow = {.page = page};
        if (measured(&flow, S.tr_status, rc.right, style.body) + 1 > rc.bottom)
            tr_refresh_layout(page);
    }
}

static void populate_page(int i);
static int rail_width(HWND h, int width)
{
    return MINI(dip(h, 190), MAXI(dip(h, 84), width * 28 / 100));
}

static void pref_brand_title(WCHAR *out, int cap)
{
    WCHAR s[64];
    lstrcpynW(s, T(M_SETTINGS), COUNTOF(s));
    int n = lstrlenW(s);
    while (n > 0 && (s[n - 1] == L'.' || s[n - 1] == L'\x2026' || s[n - 1] == L' '))
        s[--n] = 0;
    lstrcpynW(out, L"CapGo ", cap);
    int len = lstrlenW(out);
    if (len < cap - 1)
        lstrcpynW(out + len, s, cap - len);
}

static void paint_rail(HWND h, HDC dc)
{
    RECT r;
    GetClientRect(h, &r);
    int nav = rail_width(h, r.right);
    if (nav <= 0)
        return;
    FillRect(dc, &(RECT){0, 0, nav, r.bottom}, style.rail_brush);
    if (nav > 1) {
        SetDCBrushColor(dc, style.high ? style.ink : style.line);
        FillRect(dc, &(RECT){nav - 1, 0, nav, r.bottom}, GetStockObject(DC_BRUSH));
    }
    if (r.bottom >= dip(h, 240) && nav > dip(h, 40)) {
        int side = dip(h, 20);
        int bx = nav >= dip(h, 106) ? dip(h, 18) : MAXI(dip(h, 8), (nav - side) / 2);
        int by = dip(h, 16);
        HICON app = (HICON)LoadImageW(S.inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, side, side, LR_DEFAULTCOLOR);
        if (app) {
            DrawIconEx(dc, bx, by, app, side, side, 0, NULL, DI_NORMAL);
            DestroyIcon(app);
        }
        if (nav >= dip(h, 106)) {
            WCHAR title[96];
            pref_brand_title(title, COUNTOF(title));
            RECT tr = {bx + side + dip(h, 8), by - dip(h, 2), nav - dip(h, 12), by + side + dip(h, 2)};
            HGDIOBJ old = SelectObject(dc, style.brand ? style.brand : style.heading);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, style.high ? style.ink : style.slate);
            DrawTextW(dc, title, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            SelectObject(dc, old);
        }
    }
}

static void layout_pages(void)
{
    if (!S.viewport || S.active_page < 0)
        return;
    RECT r;
    GetClientRect(S.dlg, &r);
    int w = r.right, ht = r.bottom, nav = S.tr_modal ? 0 : rail_width(S.dlg, w);
    if (!S.tr_modal) {
        int brand_h = ht >= dip(S.dlg, 240) ? dip(S.dlg, 38) : 0;
        int top = dip(S.dlg, 10) + brand_h;
        int row = MINI(dip(S.dlg, 34), MAXI(1, (ht - top - dip(S.dlg, 10)) / PG_COUNT));
        for (int i = 0; i < PG_COUNT; i++)
            SetWindowPos(S.nav[i], NULL, dip(S.dlg, 10), top + i * row, nav - dip(S.dlg, 20), row,
                         SWP_NOZORDER | SWP_NOACTIVATE);
    }
    int body = MAXI(1, w - nav);
    int gutter = GetSystemMetricsForDpi(SM_CXVSCROLL, GetDpiForWindow(S.dlg));
    SetWindowPos(S.viewport, NULL, nav, 0, MAXI(1, body - gutter), ht, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(S.scroll_bar, NULL, w - gutter, 0, gutter, ht, SWP_NOZORDER | SWP_NOACTIVATE);
    int i = S.active_page;
    /* Always reserve the scrollbar gutter. Switching pages leaves the columns in place. */
    if (S.last_width != w) {
        memset(S.page_width, 0, sizeof S.page_width);
        S.last_width = w;
    }
    int cols = MAXI(1, body - GetSystemMetricsForDpi(SM_CXVSCROLL, GetDpiForWindow(S.dlg)));
    if (S.page_width[i] != cols) {
        S.page_width[i] = cols;
        S.page_height[i] = compose_page(i, cols, false);
        if (S.page[i])
            InvalidateRect(S.page[i], NULL, TRUE);
    }
    SCROLLINFO info = {sizeof info, SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL, 0,
                       MAXI(0, S.page_height[i] - 1), (UINT)MAXI(1, ht)};
    S.scroll[SB_VERT] = CLAMPI(S.scroll[SB_VERT], 0, MAXI(0, S.page_height[i] - ht));
    info.nPos = S.scroll[SB_VERT];
    SetScrollInfo(S.scroll_bar, SB_CTL, &info, FALSE);
    InvalidateRect(S.scroll_bar, NULL, FALSE);
    S.page_size = (SIZE){cols, MAXI(ht, S.page_height[i])};
    move_page();
}
static bool ensure_page(int i)
{
    if (!S.page[i]) {
        if (i == PG_TRANSLATE)
            tr_init_state();
        if (i == PG_AGENT) {
            agent_sync_state();
            agent_sync_summary();
        }
        S.page[i] = lang_dialog_create(S.inst, IDD_PAGE_GENERAL, S.viewport, page_proc);
        if (!S.page[i])
            return false;
        RECT view;
        GetClientRect(S.dlg, &view);
        int width = view.right - (S.tr_modal ? 0 : rail_width(S.dlg, view.right)) -
                    GetSystemMetricsForDpi(SM_CXVSCROLL, GetDpiForWindow(S.dlg));
        S.page_width[i] = MAXI(1, width);
        S.page_height[i] = compose_page(i, S.page_width[i], true);
        populate_page(i);
    }
    return true;
}
static void select_page(int i)
{
    if (i < 0 || i >= PG_COUNT || !S.viewport)
        return;
    if (S.active_page == i && S.page[i])
        return;
    int old = S.active_page;
    hide_tip();
    if (old >= 0 && S.nav[old])
        InvalidateRect(S.nav[old], NULL, FALSE);
    S.active_page = i;
    S.scroll[SB_VERT] = 0;
    S.wheel[SB_VERT] = 0;
    if (!ensure_page(i)) {
        S.active_page = old;
        return;
    }
    if (i == PG_HOTKEYS)
        PostMessageW(S.dlg, WM_APP + 30, 0, 0);
    if (old >= 0 && S.page_width[i]) {
        RECT view;
        GetClientRect(S.viewport, &view);
        SCROLLINFO info = {sizeof info,
                           SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL,
                           0,
                           MAXI(0, S.page_height[i] - 1),
                           (UINT)view.bottom,
                           0};
        SetScrollInfo(S.scroll_bar, SB_CTL, &info, FALSE);
        InvalidateRect(S.scroll_bar, NULL, FALSE);
        S.page_size = (SIZE){S.page_width[i], MAXI(view.bottom, S.page_height[i])};
        move_page();
    } else
        layout_pages();
    /* Keep inactive pages allocated but hidden: they cannot paint, take focus,
     * or receive accessibility hit tests while another page is in front. */
    if (old >= 0) {
        HWND prior = S.page[old];
        if (IsChild(prior, GetFocus()) && S.nav[i])
            SetFocus(S.nav[i]);
        SetWindowPos(prior, NULL, 0, 0, 0, 0, SWP_HIDEWINDOW | SWP_NOMOVE | SWP_NOSIZE |
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOSENDCHANGING);
    }
    HWND next = S.page[i];
    UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOSENDCHANGING;
    if (!(GetWindowLongPtrW(next, GWL_STYLE) & WS_VISIBLE))
        flags |= SWP_SHOWWINDOW;
    SetWindowPos(next, HWND_TOP, 0, 0, 0, 0, flags);
    RECT visible;
    GetClientRect(S.viewport, &visible);
    OffsetRect(&visible, S.scroll[SB_HORZ], S.scroll[SB_VERT]);
    RedrawWindow(next, &visible, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_NOFRAME);
    if (S.nav[i])
        InvalidateRect(S.nav[i], NULL, FALSE);
}
static void fit_settings(HWND window)
{
    RECT rect;
    if (!GetWindowRect(window, &rect))
        return;
    POINT at = {rect.left, rect.top};
    HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info = {sizeof info};
    UINT dpi = GetDpiForWindow(window);
    if (!GetMonitorInfoW(monitor, &info) || !dpi || !S.natural_dpi)
        return;
    const RECT *work = &info.rcWork;
    int width = MulDiv(S.natural_window.cx, dpi, S.natural_dpi), height = MulDiv(S.natural_window.cy, dpi, S.natural_dpi);
    /* Give a required vertical scrollbar room when the work area allows it,
     * so it does not force a horizontal scrollbar. */
    if (S.viewport && height > work->bottom - work->top)
        width += GetSystemMetricsForDpi(SM_CXVSCROLL, dpi);
    int w = MINI(width, work->right - work->left);
    int h = MINI(height, work->bottom - work->top);
    at.x = CLAMPI(at.x, work->left, work->right - w);
    at.y = CLAMPI(at.y, work->top, work->bottom - h);
    if (w > 0 && h > 0 && (at.x != rect.left || at.y != rect.top || w != rect.right - rect.left || h != rect.bottom - rect.top))
        SetWindowPos(window, NULL, at.x, at.y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void populate_page(int i)
{
    HWND p = S.page[i];
    WCHAR t[128];
    switch (i) {
    case PG_GENERAL:
        add_pref_tip(p, IDC_INI_PATH, S.ini_path);
        wsprintfW(t, T(G_LANG_AUTO), lang_name(lang_system()));
        SendDlgItemMessageW(p, IDC_LANG, CB_ADDSTRING, 0, (LPARAM)t);
        for (int k = 0; k < LG_COUNT; k++)
            SendDlgItemMessageW(p, IDC_LANG, CB_ADDSTRING, 0, (LPARAM)lang_name(k));
        for (int k = 0; k <= THEME_DARK; k++)
            SendDlgItemMessageW(p, IDC_THEME, CB_ADDSTRING, 0, (LPARAM)g_tr[S_G_THEME_AUTO + k]);
        SendDlgItemMessageW(p, IDC_LANG, CB_SETCURSEL, lang_choice() + 1, 0);
        SendDlgItemMessageW(p, IDC_THEME, CB_SETCURSEL, S.cfg.theme, 0);
        CheckDlgButton(p, IDC_AUTOSTART, autostart_on());
        CheckDlgButton(p, IDC_TRAY, S.cfg.tray);
        CheckDlgButton(p, IDC_OPEN_CAPTURE, S.cfg.open_capture);
        CheckDlgButton(p, IDC_DEBUG_LOG, S.cfg.debug_log);
        break;
    case PG_CAPTURE:
        for (int k = 0; k <= DETECT_ELEMENTS; k++)
            SendDlgItemMessageW(p, IDC_DETECT, CB_ADDSTRING, 0, (LPARAM)g_tr[S_C_DETECT_CONTROLS + k]);
        SendDlgItemMessageW(p, IDC_DETECT, CB_SETCURSEL, S.cfg.detect, 0);
        SendDlgItemMessageW(p, PREF_PRIVACY_MODE, CB_ADDSTRING, 0, (LPARAM)T(PRIVACY_KEYWORDS));
        SendDlgItemMessageW(p, PREF_PRIVACY_MODE, CB_ADDSTRING, 0, (LPARAM)T(PRIVACY_LINE));
        SendDlgItemMessageW(p, PREF_PRIVACY_MODE, CB_SETCURSEL, S.cfg.privacy_whole_line, 0);
        for (int k = 0; k < 2; k++)
            SendDlgItemMessageW(p, IDC_APP_TITLE, CB_ADDSTRING, 0, (LPARAM)g_tr[S_C_APP_PROGRAM + k]);
        SendDlgItemMessageW(p, IDC_APP_TITLE, CB_SETCURSEL, S.cfg.app_title, 0);
        EnableWindow(GetDlgItem(p, IDC_APP_TITLE), S.cfg.app_name);
        CheckDlgButton(p, IDC_APP_NAME, S.cfg.app_name);
        CheckDlgButton(p, IDC_ALSO_SAVE, S.cfg.also_save);
        CheckDlgButton(p, IDC_EXIT_ASK, S.cfg.exit_ask);
        CheckRadioButton(p, IDC_DXGI, IDC_GDI, S.cfg.gdi ? IDC_GDI : IDC_DXGI);
        show_names();
        SendDlgItemMessageW(p, IDC_NAME, CB_SETCURSEL, S.cfg.name, 0);
        show_save_dir();
        add_pref_tip(p, IDC_DXGI, T(C_DXGI_TIP));
        add_pref_tip(p, IDC_GDI, T(C_GDI_TIP));
        break;
    case PG_TOOLBAR:
        CheckDlgButton(p, PREF_TOOL_FOLD, S.cfg.toolbar.fold);
        refresh_toolbar_ui();
        break;
    case PG_PIN:
        CheckDlgButton(p, IDC_PIN_TOP, S.cfg.pin_top);
        CheckDlgButton(p, IDC_PIN_FRAME, S.cfg.pin_frame);
        CheckDlgButton(p, IDC_PIN_TEXT, S.cfg.pin_text);
        SendDlgItemMessageW(p, PREF_SHELF_MAX, CB_RESETCONTENT, 0, 0);
        for (int k = 0; k < COUNTOF(shelf_max_presets); k++) {
            wsprintfW(t, L"%d", shelf_max_presets[k]);
            SendDlgItemMessageW(p, PREF_SHELF_MAX, CB_ADDSTRING, 0, (LPARAM)t);
        }
        show_shelf_options();
        break;
    case PG_RECORD: {
        add_pref_tip(p, IDC_SAVE_LABEL, S.shared_path);
        SendDlgItemMessageW(p, PREF_REC_FORMAT, CB_ADDSTRING, 0, (LPARAM)L"MP4 (H.264)");
        SendDlgItemMessageW(p, PREF_REC_FORMAT, CB_ADDSTRING, 0, (LPARAM)L"GIF");
        for (int k = 0; k < COUNTOF(rec_frame_rates); k++) {
            wsprintfW(t, L"%d FPS", rec_frame_rates[k]);
            SendDlgItemMessageW(p, PREF_FPS, CB_ADDSTRING, 0, (LPARAM)t);
        }
        for (int k = 0; k < 4; k++)
            SendDlgItemMessageW(p, PREF_AUDIO, CB_ADDSTRING, 0, (LPARAM)g_tr[S_REC_AUD_OFF + k]);
        show_record_options();
        show_save_dir();
        show_rec_dir();
        break;
    }
    case PG_PICKER:
        CheckDlgButton(p, PREF_PICK_FMT, S.cfg.color_hex);
        CheckDlgButton(p, PREF_PICK_FMT + 60, !S.cfg.color_hex);
        break;
    case PG_HOTKEYS:
        show_hotkeys();
        CheckDlgButton(p, IDC_HK_FULLSCREEN, S.cfg.block_fullscreen);
        SetDlgItemTextW(p, PREF_APPS_EDIT, S.cfg.block_apps);
        break;
    case PG_TRANSLATE:
        tr_fill_form(p);
        break;
    case PG_OCR:
        SendDlgItemMessageW(p, IDC_O_BAR, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
        ocr_show();
        break;
    case PG_AGENT:
        CheckDlgButton(p, IDC_CLI_CAPTURE, S.cfg.cli_capture);
        agent_refresh_ui(p, false);
        add_pref_tip(p, PREF_AGENT_PATH, S.agent_cli_path);
        break;
    case PG_ABOUT:
        SetDlgItemTextW(p, IDC_VERSION,
                        S.portable ? L"CapGo " CAPGO_VERSION L" portable" : L"CapGo " CAPGO_VERSION);
        CheckDlgButton(p, IDC_U_AUTO, S.cfg.auto_update && !S.portable);
        EnableWindow(GetDlgItem(p, IDC_U_AUTO), !S.portable);
        EnableWindow(GetDlgItem(p, IDC_U_CHECK), !S.portable);
        ShowWindow(GetDlgItem(p, IDC_U_INSTALL), SW_HIDE);
        break;
    }
}
#define PREF_PREPARE_TIMER 8572
static INT_PTR CALLBACK main_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_INITDIALOG: {
        S.dlg = h;
        S.active_page = -1;
        pref_palette();
        pref_fonts(h);
        if (S.tr_modal) {
            HWND ownd = GetWindow(h, GW_OWNER);
            MONITORINFO mi = {sizeof mi};
            HMONITOR mon = MonitorFromWindow(ownd ? ownd : h, MONITOR_DEFAULTTONEAREST);
            UINT dpi = GetDpiForWindow(h);
            int mw = MulDiv(660, dpi, 96), mh = MulDiv(680, dpi, 96);
            if (GetMonitorInfoW(mon, &mi)) {
                mw = MINI(mw, mi.rcWork.right - mi.rcWork.left);
                mh = MINI(mh, mi.rcWork.bottom - mi.rcWork.top);
            }
            RECT ow;
            int x = mi.rcWork.left, y = mi.rcWork.top;
            if (GetWindowRect(ownd ? ownd : h, &ow)) {
                x = (ow.left + ow.right - mw) / 2;
                y = (ow.top + ow.bottom - mh) / 2;
            }
            if (mi.cbSize == sizeof mi) {
                x = CLAMPI(x, mi.rcWork.left, mi.rcWork.right - mw);
                y = CLAMPI(y, mi.rcWork.top, mi.rcWork.bottom - mh);
            }
            SetWindowPos(h, NULL, x, y, mw, mh, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        RECT rect;
        GetWindowRect(h, &rect);
        S.natural_window = (SIZE){rect.right - rect.left, rect.bottom - rect.top};
        S.natural_dpi = GetDpiForWindow(h);
        fit_settings(h);
        S.viewport = CreateWindowExW(WS_EX_CONTROLPARENT, kViewport, NULL, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0,
                                     0, 0, 0, h, NULL, S.inst, NULL);
        S.scroll_bar =
            CreateWindowW(L"ScrollBar", NULL, WS_CHILD | WS_VISIBLE | SBS_VERT, 0, 0, 0, 0, h, NULL, S.inst, NULL);
        if (S.subclass)
            S.subclass(S.scroll_bar, scrollbar_style, 2, 0);
        if (!S.tr_modal)
            SetPropW(h, SETTINGS_MARK, (HANDLE)1);
        SetWindowTextW(h, S.tr_modal ? T(TR_SERVICES_LABEL) : T(SETTINGS_TITLE));
        SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)LoadIconW(S.inst, MAKEINTRESOURCEW(IDI_APP)));
        S.custom = *S.cfg.rec_dir != 0;
        config_path(S.ini_path, COUNTOF(S.ini_path));
        if (!S.tr_modal) {
            for (int i = 0; i < PG_COUNT; i++) {
                HWND b = CreateWindowW(L"Button", g_tr[kTabLabels[i]], WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                       0, 0, 0, 0, h, (HMENU)(INT_PTR)(PREF_NAV + i), S.inst, NULL);
                S.nav[i] = b;
                if (S.subclass)
                    S.subclass(b, pref_button_proc, 2, 0);
            }
        }
        select_page(S.start_page);
        if (S.tr_modal)
            SetFocus(GetDlgItem(S.page[PG_TRANSLATE], PREF_TR_LIST));
        else
            SetFocus(S.nav[S.start_page]);
        style.key_focus = false;
        SendMessageW(h, WM_CHANGEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);
        if (S.reopen) {
            S.reopen = false;
            SetWindowPos(h, NULL, S.at.x, S.at.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
            fit_settings(h);
        }
        if (!S.tr_modal) {
            SetTimer(h, PREF_PREPARE_TIMER, 100, NULL);
            if (S.start_page == PG_ABOUT && S.update_auto)
                upd_check();
            if (S.start_page == PG_OCR && S.ocr_auto)
                ocr_install(false);
        }
        S.ocr_auto = false;
        S.update_auto = false;
        return FALSE;
    }
    case WM_PAINT:
        if (!S.tr_modal) {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            paint_rail(h, dc);
            EndPaint(h, &ps);
            return TRUE;
        }
        break;
    case WM_PRINTCLIENT:
        if (!S.tr_modal) {
            paint_rail(h, (HDC)wp);
            return TRUE;
        }
        break;
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *item = (DRAWITEMSTRUCT *)lp;
        if (item->CtlType == ODT_BUTTON && item->CtlID >= PREF_NAV && item->CtlID < PREF_NAV + PG_COUNT) {
            paint_control(item->hwndItem, item->hDC, draw_pref_button);
            return TRUE;
        }
        break;
    }
    case WM_TIMER:
        if (wp == PREF_TIP_TIMER) {
            hide_tip();
            return TRUE;
        }
        if (wp == PREF_PREPARE_TIMER) {
            /* These two pages create the most native controls. Prepare one per
             * idle interval after the dialog opens, outside pointer feedback. */
            if (style.wave || GetCapture())
                return TRUE;
            if (!S.page[PG_CAPTURE] && ensure_page(PG_CAPTURE))
                return TRUE;
            KillTimer(h, PREF_PREPARE_TIMER);
            ensure_page(PG_HOTKEYS);
            return TRUE;
        }
        if (wp == PREF_WAVE_TIMER) {
            HWND target = style.wave;
            if (!target || now_ms() - style.ripple.began >= RIPPLE_MS) {
                KillTimer(h, PREF_WAVE_TIMER);
                style.wave = NULL;
            }
            if (target && IsWindowVisible(target))
                RedrawWindow(target, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE);
            return TRUE;
        }
        break;
    case WM_CTLCOLORSCROLLBAR:
        return (INT_PTR)style.paper_brush;
    case WM_CTLCOLORDLG:
        return (INT_PTR)(S.tr_modal ? style.paper_brush : style.rail_brush);
    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wp, S.tr_modal ? style.paper : style.rail);
        SetTextColor((HDC)wp, style.ink);
        return (INT_PTR)(S.tr_modal ? style.paper_brush : style.rail_brush);
    case WM_DESTROY:
        if (!S.tr_modal)
            RemovePropW(h, SETTINGS_MARK);
        tr_test_cancel_now();
        S.viewport = NULL;
        tip_anchor = NULL;
        memset(S.nav, 0, sizeof S.nav);
        memset(S.page, 0, sizeof S.page);
        memset(S.page_width, 0, sizeof S.page_width);
        if (style.body)
            DeleteObject(style.body);
        if (style.nav_sel)
            DeleteObject(style.nav_sel);
        if (style.heading)
            DeleteObject(style.heading);
        if (style.brand)
            DeleteObject(style.brand);
        if (style.title)
            DeleteObject(style.title);
        if (style.small)
            DeleteObject(style.small);
        if (style.small_sel)
            DeleteObject(style.small_sel);
        if (style.mono)
            DeleteObject(style.mono);
        pref_tip = NULL; /* Windows destroys the owned tip with this dialog. */
        if (style.button_dc) DeleteDC(style.button_dc);
        if (style.button_bitmap) DeleteObject(style.button_bitmap);
        style.button_dc = NULL;
        style.button_bitmap = NULL;
        style.button_bits = NULL;
        style.button_w = style.button_h = 0;
        draw_release();
        if (style.field_brush)
            DeleteObject(style.field_brush);
        if (style.well_brush)
            DeleteObject(style.well_brush);
        if (style.paper_brush)
            DeleteObject(style.paper_brush);
        if (style.rail_brush)
            DeleteObject(style.rail_brush);
        if (style.card_brush)
            DeleteObject(style.card_brush);
        memset(&style, 0, sizeof style);
        return FALSE;
    case WM_VSCROLL:
        if ((HWND)lp == S.scroll_bar) {
            scroll_request(SB_VERT, LOWORD(wp));
            return TRUE;
        }
        break;
    case WM_ENTERSIZEMOVE:
        hide_tip();
        return FALSE;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = dip(h, 520);
        mm->ptMinTrackSize.y = dip(h, 380);
        SetWindowLongPtrW(h, DWLP_MSGRESULT, 0);
        return TRUE;
    }
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) {
            hide_tip();
            layout_pages();
            InvalidateRect(h, NULL, TRUE);
            if (S.active_page >= 0 && S.page[S.active_page])
                InvalidateRect(S.page[S.active_page], NULL, TRUE);
        }
        return FALSE;
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
        pref_palette();
        tr_apply_theme_edits();
        RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE);
        return FALSE;
    case WM_DPICHANGED:
    case WM_DISPLAYCHANGE:
        PostMessageW(h, WM_APP_LAYOUT_PAGES, 0, 0);
        return FALSE;
    case WM_APP_LAYOUT_PAGES:
        hide_tip();
        fit_settings(h);
        pref_fonts(h);
        memset(S.page_width, 0, sizeof S.page_width);
        layout_pages();
        reveal_control(GetFocus());
        return TRUE;
    case WM_APP + 30:
        notify_daemon(SETTINGS_QUERY_KEYS, false);
        return TRUE;
    case WM_APP_UPD_CHECKED:
        upd_checked((int)wp);
        return TRUE;
    case WM_APP_UPD_PROGRESS: {
        WCHAR t[48];
        if ((int)wp >= 0)
            wsprintfW(t, T(U_DOWNLOAD_PCT), (int)wp);
        else
            lstrcpynW(t, T(U_DOWNLOADING), COUNTOF(t));
        upd_status(t);
        return TRUE;
    }
    case WM_APP_UPD_FETCHED:
        upd_fetched(wp != 0);
        return TRUE;
    case WM_APP_UPD_DONE:
        upd_done((DWORD)wp);
        return TRUE;
    case WM_ACTIVATE: /* back in front: a pin's menu and the exit question each change a switch of their own */
        if (LOWORD(wp) == WA_INACTIVE)
            hide_tip();
        if (LOWORD(wp) != WA_INACTIVE) {
            Config f;
            if (config_load(&f)) {
                S.saved.pin_top = S.cfg.pin_top = f.pin_top;
                S.saved.pin_frame = S.cfg.pin_frame = f.pin_frame;
                S.saved.shelf_enabled = S.cfg.shelf_enabled = f.shelf_enabled;
                S.saved.shelf_auto_capture = S.cfg.shelf_auto_capture = f.shelf_auto_capture;
                S.saved.shelf_max_items = S.cfg.shelf_max_items = f.shelf_max_items;
                S.saved.exit_ask = S.cfg.exit_ask = f.exit_ask;
                S.saved.color_hex = S.cfg.color_hex = f.color_hex;
                S.saved.rec_format = S.cfg.rec_format = f.rec_format;
                S.saved.rec_fps = S.cfg.rec_fps = f.rec_fps;
                S.saved.rec_audio = S.cfg.rec_audio = f.rec_audio;
                S.saved.rec_countdown = S.cfg.rec_countdown = f.rec_countdown;
                S.saved.rec_cursor = S.cfg.rec_cursor = f.rec_cursor;
                S.saved.rec_click_fx = S.cfg.rec_click_fx = f.rec_click_fx;
                show_record_options();
                CheckDlgButton(S.page[PG_PICKER], PREF_PICK_FMT, f.color_hex);
                CheckDlgButton(S.page[PG_PICKER], PREF_PICK_FMT + 60, !f.color_hex);
                CheckDlgButton(S.page[PG_PIN], IDC_PIN_TOP, f.pin_top ? BST_CHECKED : BST_UNCHECKED);
                CheckDlgButton(S.page[PG_PIN], IDC_PIN_FRAME, f.pin_frame ? BST_CHECKED : BST_UNCHECKED);
                show_shelf_options();
                CheckDlgButton(S.page[PG_CAPTURE], IDC_EXIT_ASK, f.exit_ask ? BST_CHECKED : BST_UNCHECKED);
            }
        }
        break;
    case WM_APP_SHOW_PAGE:
        if (!S.tr_modal && (int)wp >= 0 && (int)wp < PG_COUNT) {
            select_page((int)wp);
            if ((int)wp == PG_ABOUT && lp == 2)
                upd_check();
            if ((int)wp == PG_OCR) {
                ocr_show(); /* it may have been installed or removed meanwhile */
                if (lp == 1 && !S.ocr_busy)
                    ocr_install(false);
            }
        }
        return TRUE;
    case WM_APP_TR_TEST_DONE:
        tr_test_done((void *)lp);
        return TRUE;
    case WM_APP_OCR_PROGRESS: {
        WCHAR t[48];
        wsprintfW(t, T(U_DOWNLOAD_PCT), (int)wp);
        SetDlgItemTextW(S.page[PG_OCR], IDC_O_STATUS, t);
        SendDlgItemMessageW(S.page[PG_OCR], IDC_O_BAR, PBM_SETPOS, wp, 0);
        return TRUE;
    }
    case WM_APP_OCR_DONE:
        ocr_done((int)wp);
        return TRUE;
    case WM_APP_SAVE_FAILED:
        if (S.active_page >= 0) {
            int current = S.active_page;
            S.active_page = -1;
            DestroyWindow(S.page[current]);
            S.page[current] = NULL;
            S.page_width[current] = 0;
            S.custom = *S.cfg.rec_dir != 0;
            select_page(current);
        }
        if (S.active_page >= 0 && S.nav[S.active_page])
            show_tip(S.nav[S.active_page], T(SETTINGS_SAVE_FAILED), true);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) >= PREF_NAV && LOWORD(wp) < PREF_NAV + PG_COUNT && HIWORD(wp) == BN_CLICKED) {
            select_page(LOWORD(wp) - PREF_NAV);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL && !S.installing) /* not while the installer is swapping files */
            EndDialog(h, 0);
        return TRUE;
    case WM_CLOSE:
        if (!S.installing)
            EndDialog(h, 0);
        return TRUE;
    }
    return FALSE;
}

static void helper_init(HINSTANCE inst)
{
    static bool initialized;
    S.inst = inst;
    if (!initialized) {
        initialized = true;
        HMODULE cc = LoadLibraryW(L"comctl32.dll"), sh = LoadLibraryW(L"shell32.dll");
        PFN_InitCommonControlsEx icc = cc ? (PFN_InitCommonControlsEx)(void *)GetProcAddress(cc, "InitCommonControlsEx") : NULL;
        if (icc) {
            INITCOMMONCONTROLSEX ic = {sizeof ic,
                                       ICC_TAB_CLASSES | ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_PROGRESS_CLASS};
            icc(&ic);
        }
        if (sh) {
            S.folder = (PFN_SHGetFolderPathW)(void *)GetProcAddress(sh, "SHGetFolderPathW");
            S.shell_exec = (PFN_ShellExecuteW)(void *)GetProcAddress(sh, "ShellExecuteW");
        }
        if (cc) {
            S.subclass = (PFN_SetWindowSubclass)(void *)GetProcAddress(cc, "SetWindowSubclass");
            S.subclass_default = (PFN_DefSubclassProc)(void *)GetProcAddress(cc, "DefSubclassProc");
        }
        WNDCLASSW wc = {0};
        wc.lpfnWndProc = hk_proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(NULL, IDC_HAND);
        wc.lpszClassName = L"CapGo.hotkey";
        RegisterClassW(&wc);
        wc.lpfnWndProc = viewport_proc;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.lpszClassName = kViewport;
        RegisterClassW(&wc);
        wc.lpfnWndProc = toollist_proc;
        wc.lpszClassName = L"CapGo.toollist";
        RegisterClassW(&wc);
        wc.lpfnWndProc = toolpreview_proc;
        wc.lpszClassName = L"CapGo.toolpreview";
        RegisterClassW(&wc);
        wc.lpfnWndProc = tooltabs_proc;
        wc.lpszClassName = L"CapGo.tooltabs";
        RegisterClassW(&wc);
        wc.lpfnWndProc = trlist_proc;
        wc.lpszClassName = L"CapGo.trlist";
        RegisterClassW(&wc);
    }
    S.portable = !update_installed_copy();
    for (int id = 1; id < HK_COUNT; id++)
        S.state[id] = 2;
    config_load(&S.cfg);
    S.saved = S.cfg;
    agent_sync_state();
}

int settings_main(HINSTANCE inst, const WCHAR *page)
{
    S.ocr_auto = page && arg_eq(page, L"ocr-install"); /* from the installer: download the module at once */
    S.update_auto = page && arg_eq(page, L"update");
    S.start_page = !page                                     ? PG_GENERAL
                   : S.update_auto || arg_eq(page, L"about") ? PG_ABOUT
                   : arg_eq(page, L"translate")              ? PG_TRANSLATE
                   : arg_eq(page, L"agent")                  ? PG_AGENT
                   : arg_eq(page, L"ocr") || S.ocr_auto      ? PG_OCR
                   : arg_eq(page, L"capture")                ? PG_CAPTURE
                   : arg_eq(page, L"toolbar")                ? PG_TOOLBAR
                   : arg_eq(page, L"pin")                    ? PG_PIN
                   : arg_eq(page, L"record")                 ? PG_RECORD
                   : arg_eq(page, L"picker")                 ? PG_PICKER
                   : arg_eq(page, L"hotkeys")                ? PG_HOTKEYS
                                                             : PG_GENERAL;
    HWND open = ipc_find_dialog(SETTINGS_MARK);
    if (open) {
        if (page)
            PostMessageW(open, WM_APP_SHOW_PAGE, (WPARAM)S.start_page, S.ocr_auto ? 1 : S.update_auto ? 2 : 0);
        ShowWindow(open, SW_RESTORE);
        SetForegroundWindow(open);
        return 0;
    }
    helper_init(inst);
    do { /* again after the language was changed */
        lang_dialog_box(inst, IDD_SETTINGS, NULL, main_proc);
        S.start_page = PG_GENERAL;
    } while (S.reopen);
    if (S.busy && !S.installing && S.setup[0]) /* closed right after a download */
        DeleteFileW(S.setup);
    if (g_relaunch) { /* show the new version: ask the new CapGo to open this page */
        HWND d = NULL;
        for (int i = 0; i < 50 && !(d = ipc_find()); i++)
            Sleep(100);
        WCHAR *argv[2] = {L"settings", L"update"};
        Str r = {0};
        AllowSetForegroundWindow(ASFW_ANY);
        bool asked = d && ipc_call(d, 2, argv, &r) == 0;
        str_free(&r);
        WCHAR exe[MAX_PATH]; /* this program's name: the new one has it now */
        DWORD n = asked ? 0 : GetModuleFileNameW(NULL, exe, MAX_PATH);
        if (n && n < MAX_PATH) {
            Str cmd = {0};
            str_add_quoted(&cmd, exe);
            str_add(&cmd, L" --settings update");
            STARTUPINFOW si = {sizeof si};
            PROCESS_INFORMATION pi;
            if (cmd.p && CreateProcessW(exe, cmd.p, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
            }
            str_free(&cmd);
        }
    }
    return 0;
}

void settings_translate_manage(HWND owner)
{
    helper_init(GetModuleHandleW(NULL));
    S.tr_modal = true;
    S.start_page = PG_TRANSLATE;
    S.reopen = false;
    S.ocr_auto = false;
    S.update_auto = false;
    lang_dialog_box(S.inst, IDD_SETTINGS, owner, main_proc);
    S.tr_modal = false;
}

int shortcuts_main(HINSTANCE inst)
{
    HWND open = ipc_find_dialog(SHORTCUTS_MARK);
    if (open) {
        SetForegroundWindow(open);
        return 0;
    }
    helper_init(inst);
    show_help(NULL);
    return 0;
}
