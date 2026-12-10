/* CapGo.com: console front end. Handles local queries, starts the background process
 * when needed, forwards commands, prints replies and returns exit codes. */
#include "common.h"
#include "lang.h"
#include "rec.h"
#include "update.h"
#include "translate.h"
#include "json.h"

static void print(const WCHAR *s, bool err)
{
    HANDLE h = GetStdHandle(err ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    int n = lstrlenW(s);
    DWORD mode, w;
    if (!n || !h || h == INVALID_HANDLE_VALUE)
        return;
    if (GetConsoleMode(h, &mode)) { /* a real console: UTF-16 straight through, any code page */
        WriteConsoleW(h, s, (DWORD)n, &w, NULL);
        return;
    }
    int bn = WideCharToMultiByte(CP_UTF8, 0, s, n, NULL, 0, NULL, NULL); /* pipes and files get UTF-8 */
    char *b = bn > 0 ? mem_alloc((size_t)bn) : NULL;
    if (!b)
        return;
    WideCharToMultiByte(CP_UTF8, 0, s, n, b, bn, NULL, NULL);
    WriteFile(h, b, (DWORD)bn, &w, NULL);
    mem_free(b);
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

static void print_fail(bool json, int code, const WCHAR *kind, const WCHAR *msg)
{
    if (!json) {
        print(msg, true);
        return;
    }
    Str out = {0};
    json_err(&out, code, kind, msg);
    if (out.p)
        print(out.p, false);
    str_free(&out);
}

static bool is_val_opt(const WCHAR *cmd, const WCHAR *opt)
{
    if (arg_eq(cmd, L"start") || cmd[0] == L'-') {
        int n = lstrlenW(opt);
        return n > 7 && arg_eq(opt + n - 7, L"-hotkey");
    }
    if (arg_eq(cmd, L"capture"))
        return arg_eq(opt, L"--rect") || arg_eq(opt, L"--out") || arg_eq(opt, L"--window") ||
               arg_eq(opt, L"--monitor") || arg_eq(opt, L"--max-width") || arg_eq(opt, L"--timeout");
    if (arg_eq(cmd, L"ocr"))
        return arg_eq(opt, L"--image") || arg_eq(opt, L"--window") || arg_eq(opt, L"--rect") ||
               arg_eq(opt, L"--monitor") || arg_eq(opt, L"--timeout");
    if (arg_eq(cmd, L"privacy"))
        return arg_eq(opt, L"--image") || arg_eq(opt, L"--window") || arg_eq(opt, L"--rect") ||
               arg_eq(opt, L"--monitor") || arg_eq(opt, L"--timeout") || arg_eq(opt, L"--out");
    if (arg_eq(cmd, L"record"))
        return arg_eq(opt, L"--monitor") || arg_eq(opt, L"--window") || arg_eq(opt, L"--rect") ||
               arg_eq(opt, L"--format") || arg_eq(opt, L"--fps") || arg_eq(opt, L"--audio") ||
               arg_eq(opt, L"--duration") || arg_eq(opt, L"--out");
    if (arg_eq(cmd, L"annotate"))
        return arg_eq(opt, L"--image") || arg_eq(opt, L"--spec") || arg_eq(opt, L"--ops") ||
               arg_eq(opt, L"--out");
    if (arg_eq(cmd, L"scroll"))
        return arg_eq(opt, L"--monitor") || arg_eq(opt, L"--window") || arg_eq(opt, L"--rect") ||
               arg_eq(opt, L"--steps") || arg_eq(opt, L"--wheel") || arg_eq(opt, L"--delay") ||
               arg_eq(opt, L"--max-height") || arg_eq(opt, L"--max-width") || arg_eq(opt, L"--timeout") ||
               arg_eq(opt, L"--scroll-at") || arg_eq(opt, L"--out");
    if (arg_eq(cmd, L"windows"))
        return arg_eq(opt, L"--filter");
    if (arg_eq(cmd, L"clipboard"))
        return arg_eq(opt, L"--save");
    if (arg_eq(cmd, L"pin"))
        return arg_eq(opt, L"--pos") || arg_eq(opt, L"--close");
    if (arg_eq(cmd, L"pick"))
        return arg_eq(opt, L"--timeout");
    if (arg_eq(cmd, L"translate"))
        return arg_eq(opt, L"--text") || arg_eq(opt, L"--image") || arg_eq(opt, L"--from") ||
               arg_eq(opt, L"--to") || arg_eq(opt, L"--service");
    return false;
}

static bool has_flag(const WCHAR *cmd, int argc, WCHAR **argv, const WCHAR *name)
{
    for (int i = 1; i < argc; i++) {
        if (arg_eq(argv[i], name))
            return true;
        if (is_val_opt(cmd, argv[i]))
            i++;
    }
    return false;
}

static bool wants_help(const WCHAR *cmd, int argc, WCHAR **argv)
{
    for (int i = 1; i < argc; i++) {
        if (arg_eq(argv[i], L"--help") || arg_eq(argv[i], L"-h") || arg_eq(argv[i], L"/?"))
            return true;
        if (is_val_opt(cmd, argv[i]))
            i++;
    }
    return false;
}

static bool print_cmd_help(const WCHAR *cmd)
{
    const WCHAR *t = NULL;
    if (arg_eq(cmd, L"start")) t = T(HELP_START);
    else if (arg_eq(cmd, L"capture")) t = T(HELP_CAPTURE);
    else if (arg_eq(cmd, L"ocr")) t = T(HELP_OCR);
    else if (arg_eq(cmd, L"privacy")) t = T(HELP_PRIVACY);
    else if (arg_eq(cmd, L"record")) t = T(HELP_RECORD);
    else if (arg_eq(cmd, L"annotate")) t = T(HELP_ANNOTATE);
    else if (arg_eq(cmd, L"scroll")) t = T(HELP_SCROLL);
    else if (arg_eq(cmd, L"monitors")) t = T(HELP_MONITORS);
    else if (arg_eq(cmd, L"windows")) t = T(HELP_WINDOWS);
    else if (arg_eq(cmd, L"clipboard")) t = T(HELP_CLIPBOARD);
    else if (arg_eq(cmd, L"pin")) t = T(HELP_PIN);
    else if (arg_eq(cmd, L"pick")) t = T(HELP_PICK);
    else if (arg_eq(cmd, L"ruler")) t = T(HELP_RULER);
    else if (arg_eq(cmd, L"status")) t = T(HELP_STATUS);
    else if (arg_eq(cmd, L"settings")) t = T(HELP_SETTINGS);
    else if (arg_eq(cmd, L"quit") || arg_eq(cmd, L"exit")) t = T(HELP_QUIT);
    else if (arg_eq(cmd, L"update")) t = T(UPD_USAGE);
    else if (arg_eq(cmd, L"translate")) t = T(TR_USAGE);
    if (!t)
        return false;
    print(t, false);
    return true;
}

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

static bool parse_signed_int(const WCHAR *s, int lo, int hi, int *out)
{
    if (!s || !*s)
        return false;
    int sign = 1;
    if (*s == L'-') {
        sign = -1;
        s++;
    }
    if (!*s)
        return false;
    long long v = 0;
    for (; *s; s++) {
        if (*s < L'0' || *s > L'9' || v > 10000000LL)
            return false;
        v = v * 10 + (*s - L'0');
    }
    v *= sign;
    if (v < lo || v > hi)
        return false;
    *out = (int)v;
    return true;
}

static const WCHAR *parse_int_sep(const WCHAR *s, WCHAR sep, int *out)
{
    if (!s || (!(*s >= L'0' && *s <= L'9') && *s != L'-'))
        return NULL;
    int sign = 1;
    if (*s == L'-') {
        sign = -1;
        s++;
    }
    if (*s < L'0' || *s > L'9')
        return NULL;
    long long v = 0;
    while (*s >= L'0' && *s <= L'9') {
        if (v > 1000000LL)
            return NULL;
        v = v * 10 + (*s++ - L'0');
    }
    if (*s != sep)
        return NULL;
    *out = (int)(v * sign);
    return sep ? s + 1 : s;
}

static bool parse_rect_arg(const WCHAR *s, RECT *out)
{
    int x, y, w, h;
    s = parse_int_sep(s, L',', &x);
    s = parse_int_sep(s, L',', &y);
    s = parse_int_sep(s, L',', &w);
    s = parse_int_sep(s, 0, &h);
    if (!s || w <= 0 || h <= 0)
        return false;
    SetRect(out, x, y, x + w, y + h);
    return true;
}

static bool parse_point_arg(const WCHAR *s, POINT *out)
{
    int x, y;
    s = parse_int_sep(s, L',', &x);
    s = parse_int_sep(s, 0, &y);
    if (!s)
        return false;
    out->x = x;
    out->y = y;
    return true;
}

static bool cli_make_temp_file(const WCHAR *prefix, const WCHAR *ext, WCHAR *out, int cap)
{
    static volatile LONG temp_seq = 0;
    WCHAR dir[MAX_PATH];
    DWORD dn = GetTempPathW(COUNTOF(dir), dir);
    if (!dn || dn >= COUNTOF(dir))
        return false;
    LONG seq = InterlockedIncrement(&temp_seq);
    if (lstrlenW(dir) + lstrlenW(prefix) + lstrlenW(ext) + 40 >= cap)
        return false;
    wsprintfW(out, L"%s%s_%lu_%lu_%lu%s", dir, prefix, (unsigned long)GetCurrentProcessId(),
              (unsigned long)GetTickCount(), (unsigned long)seq, ext);
    return true;
}

static bool cli_resolve_out(const WCHAR *out_arg, bool temp, const WCHAR *prefix, const WCHAR *ext, WCHAR *out, int cap)
{
    if (temp || !out_arg)
        return cli_make_temp_file(prefix, ext, out, cap);
    int n = lstrlenW(out_arg);
    bool trailing = n > 0 && (out_arg[n - 1] == L'\\' || out_arg[n - 1] == L'/');
    DWORD gn = GetFullPathNameW(out_arg, (DWORD)cap, out, NULL);
    if (!gn || (int)gn >= cap)
        lstrcpynW(out, out_arg, cap);
    DWORD attr = GetFileAttributesW(out);
    if (trailing || (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY))) {
        int len = lstrlenW(out);
        if (len > 0 && out[len - 1] != L'\\' && out[len - 1] != L'/' && len + 1 < cap) {
            out[len++] = L'\\';
            out[len] = 0;
        }
        WCHAR name[96];
        wsprintfW(name, L"%s_%lu_%lu%s", prefix, (unsigned long)GetCurrentProcessId(), (unsigned long)GetTickCount(), ext);
        if (len + lstrlenW(name) >= cap)
            return false;
        lstrcpynW(out + len, name, cap - len);
    }
    return true;
}

static bool cli_exe_path(WCHAR *exe, int cap)
{
    DWORD n = GetModuleFileNameW(NULL, exe, (DWORD)cap);
    WCHAR *dot = n && n < (DWORD)cap ? wcsrchr(exe, L'.') : NULL;
    if (!dot || (int)(dot - exe) + 5 > cap)
        return false;
    lstrcpyW(dot, L".exe");
    return true;
}

static bool has_pattern_file(const WCHAR *dir, const WCHAR *pattern)
{
    WCHAR q[MAX_PATH * 2];
    if (lstrlenW(dir) + lstrlenW(pattern) + 2 >= COUNTOF(q))
        return false;
    wsprintfW(q, L"%s\\%s", dir, pattern);
    WIN32_FIND_DATAW fd;
    HANDLE fh = FindFirstFileW(q, &fd);
    if (fh == INVALID_HANDLE_VALUE)
        return false;
    bool found = false;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            found = true;
            break;
        }
    } while (FindNextFileW(fh, &fd));
    FindClose(fh);
    return found;
}

static bool cli_ocr_dir_ready(void)
{
    WCHAR exe[MAX_PATH];
    if (!cli_exe_path(exe, COUNTOF(exe)))
        return false;
    WCHAR *sl = wcsrchr(exe, L'\\');
    if (!sl || (int)(sl - exe) + 5 >= COUNTOF(exe))
        return false;
    lstrcpyW(sl + 1, L"ocr");
    return has_pattern_file(exe, L"onnxruntime.dll") && has_pattern_file(exe, L"*det*.onnx") &&
           has_pattern_file(exe, L"*rec*.onnx");
}

static bool cli_capture_allowed(void)
{
    WCHAR ini[MAX_PATH];
    ini_path(ini, COUNTOF(ini));
    return ini[0] ? GetPrivateProfileIntW(L"CapGo", L"cli_capture", 1, ini) != 0 : true;
}

static int spawn_helper_pipe(const WCHAR *args, Str *stdout_text, DWORD wait_ms)
{
    WCHAR exe[MAX_PATH];
    if (!cli_exe_path(exe, COUNTOF(exe)) || GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES)
        return -1;
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE rd = NULL, wr = NULL;
    if (!CreatePipe(&rd, &wr, &sa, 0))
        return -1;
    if (!SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0)) {
        CloseHandle(rd);
        CloseHandle(wr);
        return -1;
    }
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING,
                             0, NULL);
    Str cmd = {0};
    str_add_quoted(&cmd, exe);
    str_add(&cmd, args);
    STARTUPINFOW si = {sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = wr;
    si.hStdError = nul;
    PROCESS_INFORMATION pi = {0};
    HANDLE inherited[] = {wr, nul};
    bool ok = nul != INVALID_HANDLE_VALUE && cmd.p && spawn_inheriting(exe, cmd.p, &si, inherited, 2, &pi);
    CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE)
        CloseHandle(nul);
    str_free(&cmd);
    if (!ok) {
        CloseHandle(rd);
        return -1;
    }
    int cap = 4096, len = 0;
    char *raw = stdout_text ? mem_alloc((size_t)cap) : NULL;
    char scratch[4096];
    for (;;) {
        DWORD got = 0;
        if (stdout_text && raw) {
            if (len + 4096 >= cap && cap < (8 << 20)) {
                int ncap = cap * 2;
                char *nr = mem_grow(raw, (size_t)ncap);
                if (nr) {
                    raw = nr;
                    cap = ncap;
                }
            }
            int room = cap - len - 1;
            if (room > 0) {
                if (!ReadFile(rd, raw + len, (DWORD)MINI(room, 4096), &got, NULL) || !got)
                    break;
                len += (int)got;
                continue;
            }
        }
        if (!ReadFile(rd, scratch, sizeof scratch, &got, NULL) || !got)
            break;
    }
    CloseHandle(rd);
    DWORD wait_res = WaitForSingleObject(pi.hProcess, wait_ms);
    DWORD rc = EXIT_FAIL;
    if (wait_res == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, EXIT_TIMEOUT);
        rc = EXIT_TIMEOUT;
    } else if (!GetExitCodeProcess(pi.hProcess, &rc)) {
        rc = EXIT_FAIL;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (stdout_text && raw && len > 0) {
        int wn = MultiByteToWideChar(CP_UTF8, 0, raw, len, NULL, 0);
        WCHAR *w = wn > 0 ? mem_alloc(((size_t)wn + 1) * sizeof(WCHAR)) : NULL;
        if (w) {
            MultiByteToWideChar(CP_UTF8, 0, raw, len, w, wn);
            str_addn(stdout_text, w, wn);
            mem_free(w);
        }
    }
    mem_free(raw);
    return (int)rc;
}

static bool cli_ocr_ready(void)
{
    if (cli_ocr_dir_ready())
        return true;
    return spawn_helper_pipe(L" --ocr-check", NULL, 120000) == EXIT_OK;
}

typedef struct {
    int index;
    WCHAR name[CCHDEVICENAME];
    RECT rc, work;
    float scale;
    bool primary;
} MonItem;

typedef struct {
    MonItem items[32];
    int n;
} MonList;

static BOOL CALLBACK mon_enum_cb(HMONITOR hm, HDC hdc, LPRECT lprc, LPARAM data)
{
    (void)hdc;
    (void)lprc;
    MonList *list = (MonList *)data;
    if (list->n >= COUNTOF(list->items))
        return FALSE;
    MONITORINFOEXW mi;
    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(hm, (MONITORINFO *)&mi))
        return TRUE;
    MonItem *m = &list->items[list->n];
    m->index = list->n + 1;
    lstrcpynW(m->name, mi.szDevice, COUNTOF(m->name));
    m->rc = mi.rcMonitor;
    m->work = mi.rcWork;
    m->scale = dpi_scale_of(hm);
    m->primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    list->n++;
    return TRUE;
}

static int cmd_monitors(int ac, WCHAR **av, bool json)
{
    for (int i = 1; i < ac; i++) {
        if (!arg_eq(av[i], L"--json")) {
            Str err = {0};
            str_addf(&err, T(ERR_UNKNOWN_ARG), av[i]);
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
    }
    MonList list = {0};
    EnumDisplayMonitors(NULL, NULL, mon_enum_cb, (LPARAM)&list);
    Str out = {0};
    if (json) {
        str_add(&out, L"{\"ok\":true,\"monitors\":[");
        for (int i = 0; i < list.n; i++) {
            const MonItem *m = &list.items[i];
            int pct = (int)(m->scale * 100.0f + 0.5f);
            if (i)
                str_add(&out, L",");
            str_addf(&out, L"{\"index\":%d,\"name\":", m->index);
            str_add_json(&out, m->name);
            str_addf(&out,
                     L",\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d,"
                     L"\"work\":{\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d},"
                     L"\"scale\":%d.%02d,\"primary\":%s}",
                     (int)m->rc.left, (int)m->rc.top, (int)(m->rc.right - m->rc.left), (int)(m->rc.bottom - m->rc.top),
                     (int)m->work.left, (int)m->work.top, (int)(m->work.right - m->work.left),
                     (int)(m->work.bottom - m->work.top), pct / 100, pct % 100, m->primary ? L"true" : L"false");
        }
        str_add(&out, L"]}\n");
    } else if (!list.n) {
        str_add(&out, T(MONITORS_EMPTY));
    } else {
        for (int i = 0; i < list.n; i++) {
            const MonItem *m = &list.items[i];
            int pct = (int)(m->scale * 100.0f + 0.5f);
            str_addf(&out, L"%d\t%s\t%dx%d at (%d,%d)\t%d%%%s\n", m->index, m->name,
                     (int)(m->rc.right - m->rc.left), (int)(m->rc.bottom - m->rc.top), (int)m->rc.left, (int)m->rc.top,
                     pct, m->primary ? L"\t*" : L"");
        }
    }
    if (out.p)
        print(out.p, false);
    str_free(&out);
    return EXIT_OK;
}

static void fmt_hwnd(HWND h, WCHAR *buf)
{
    uintptr_t v = (uintptr_t)h;
    static const WCHAR hex[] = L"0123456789ABCDEF";
    buf[0] = L'0';
    buf[1] = L'x';
    int digits = (sizeof(uintptr_t) > 4 && (v >> 32)) ? 16 : 8;
    for (int i = 0; i < digits; i++)
        buf[2 + i] = hex[(v >> ((digits - 1 - i) * 4)) & 0xF];
    buf[2 + digits] = 0;
}

static int cmd_windows(int ac, WCHAR **av, bool json)
{
    const WCHAR *filter = NULL;
    for (int i = 1; i < ac; i++) {
        if (arg_eq(av[i], L"--json"))
            continue;
        if (arg_eq(av[i], L"--filter")) {
            if (filter || i + 1 >= ac) {
                Str err = {0};
                if (i + 1 >= ac)
                    str_addf(&err, T(ERR_MISSING_VALUE), av[i]);
                else
                    str_add(&err, T(ERR_OPT_CONFLICT));
                print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
                str_free(&err);
                return EXIT_USAGE;
            }
            filter = av[++i];
        } else {
            Str err = {0};
            str_addf(&err, T(ERR_UNKNOWN_ARG), av[i]);
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
    }
    WinInfo *list = NULL;
    int n = win_enum(&list);
    Str out = {0};
    int shown = 0;
    if (json)
        str_add(&out, L"{\"ok\":true,\"windows\":[");
    for (int i = 0; i < n; i++) {
        const WinInfo *w = &list[i];
        if (filter && !wcs_icontains(w->title, filter) && !wcs_icontains(w->process, filter))
            continue;
        WCHAR hbuf[24];
        fmt_hwnd(w->hwnd, hbuf);
        int rw = w->minimized ? 0 : (int)(w->rc.right - w->rc.left);
        int rh = w->minimized ? 0 : (int)(w->rc.bottom - w->rc.top);
        int rx = w->minimized ? 0 : (int)w->rc.left;
        int ry = w->minimized ? 0 : (int)w->rc.top;
        if (json) {
            if (shown)
                str_add(&out, L",");
            str_add(&out, L"{\"hwnd\":");
            str_add_json(&out, hbuf);
            str_add(&out, L",\"title\":");
            str_add_json(&out, w->title);
            str_add(&out, L",\"process\":");
            str_add_json(&out, w->process);
            str_addf(&out, L",\"pid\":%lu,\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d,\"active\":%s,\"minimized\":%s}",
                     (unsigned long)w->pid, rx, ry, rw, rh, w->active ? L"true" : L"false",
                     w->minimized ? L"true" : L"false");
        } else {
            str_addf(&out, L"%s\t%s\t%dx%d+%d+%d%s%s\t", hbuf, w->process[0] ? w->process : L"-", rw, rh, rx, ry,
                     w->active ? L" [active]" : L"", w->minimized ? L" [minimized]" : L"");
            str_add(&out, w->title);
            str_add(&out, L"\n");
        }
        shown++;
    }
    if (json)
        str_add(&out, L"]}\n");
    else if (!shown)
        str_add(&out, T(WINDOWS_EMPTY));
    if (out.p)
        print(out.p, false);
    str_free(&out);
    mem_free(list);
    return EXIT_OK;
}

/* GUI translation only acknowledges opening the window/selection; data commands wait here. */
static bool translation_gui(int argc, WCHAR **argv)
{
    bool window = false, capture = false, json = false;
    for (int i = 1; i < argc; i++) {
        if (arg_eq(argv[i], L"--window") && !window && !capture) window = true;
        else if (arg_eq(argv[i], L"--capture") && !window && !capture) capture = true;
        else if (arg_eq(argv[i], L"--json") && !json) json = true;
        else return false;
    }
    return true;
}

/* once: `cmd --once`, the background process quits when that command and what it began are done */
static HWND spawn_daemon(int argc, WCHAR **argv, bool is_start, bool once, bool json)
{
    WCHAR exe[MAX_PATH];
    if (!cli_exe_path(exe, COUNTOF(exe)))
        return NULL;
    if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) {
        print_fail(json, EXIT_FAIL, L"missing_exe", T(NO_EXE));
        return NULL;
    }
    Str cmd = {0};
    str_add_quoted(&cmd, exe);
    str_add(&cmd, once ? L" --daemon --once" : L" --daemon");
    if (is_start) /* so --gdi / hotkeys apply before anything is loaded */
        for (int i = 0; i < argc; i++) {
            str_add(&cmd, L" ");
            str_add_quoted(&cmd, argv[i]);
        }
    STARTUPINFOW si = {sizeof si};
    PROCESS_INFORMATION pi;
    /* Break away from the terminal's job object, if allowed, so closing the terminal keeps it running. */
    BOOL ok = cmd.p && CreateProcessW(exe, cmd.p, NULL, NULL, FALSE, CREATE_BREAKAWAY_FROM_JOB, NULL, NULL, &si, &pi);
    if (!ok && cmd.p)
        ok = CreateProcessW(exe, cmd.p, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
    str_free(&cmd);
    if (!ok) {
        print_fail(json, EXIT_FAIL, L"spawn", T(CANNOT_START));
        return NULL;
    }
    HWND d = NULL;
    for (int i = 0; i < 1000 && !(d = ipc_find()); i++)
        if (WaitForSingleObject(pi.hProcess, 5) == WAIT_OBJECT_0) {
            DWORD code = EXIT_FAIL;
            GetExitCodeProcess(pi.hProcess, &code);
            if (code != EXIT_OK)
                break;
            Sleep(5); /* it lost a start race against another instance, whose window is on its way */
        }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    if (!d)
        print_fail(json, EXIT_FAIL, L"start_failed", T(START_FAILED));
    return d;
}

static int run_daemon_cmd(int ac, WCHAR **av, bool is_start, bool once, bool json, Str *reply)
{
    HWND d = ipc_find();
    if (!d) {
        d = spawn_daemon(ac, av, is_start, once, json);
        if (!d)
            return -10; /* spawn_daemon already printed error */
    }
    int code = ipc_call(d, ac, av, reply);
    if (code == -3) {
        WCHAR *ca[] = {L"_cancel"};
        Str dummy = {0};
        ipc_call(d, 1, ca, &dummy);
        str_free(&dummy);
        print_fail(json, EXIT_TIMEOUT, L"timeout", T(ERR_TIMEOUT));
        return EXIT_TIMEOUT;
    }
    if (code < 0) {
        print_fail(json, EXIT_FAIL, code == -2 ? L"gone" : L"ipc", code == -2 ? T(GONE) : T(NO_CONNECT));
        return EXIT_FAIL;
    }
    return code;
}

/* Returns -1 if legacy GUI mode (`CapGo ocr [--copy]`) should be forwarded to the daemon. */
static int cmd_ocr(int ac, WCHAR **av, bool json)
{
    const WCHAR *image = NULL, *window = NULL, *rect = NULL, *monitor = NULL, *timeout = NULL;
    bool full = false, wait = false, tab = false, once = false, copy = false;
    for (int i = 1; i < ac; i++) {
        const WCHAR **val = NULL;
        if (arg_eq(av[i], L"--image")) val = &image;
        else if (arg_eq(av[i], L"--window")) val = &window;
        else if (arg_eq(av[i], L"--rect")) val = &rect;
        else if (arg_eq(av[i], L"--monitor")) val = &monitor;
        else if (arg_eq(av[i], L"--timeout")) val = &timeout;
        else if (arg_eq(av[i], L"--full") && !full) { full = true; continue; }
        else if (arg_eq(av[i], L"--wait") && !wait) { wait = true; continue; }
        else if (arg_eq(av[i], L"--tab") && !tab) { tab = true; continue; }
        else if (arg_eq(av[i], L"--once") && !once) { once = true; continue; }
        else if (arg_eq(av[i], L"--copy") && !copy) { copy = true; continue; }
        else if (arg_eq(av[i], L"--json")) continue;
        else {
            Str err = {0};
            str_addf(&err, T(ERR_UNKNOWN_ARG), av[i]);
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
        if (*val || i + 1 >= ac) {
            Str err = {0};
            if (i + 1 >= ac)
                str_addf(&err, T(ERR_MISSING_VALUE), av[i]);
            else
                str_add(&err, T(ERR_OPT_CONFLICT));
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
        *val = av[++i];
    }
    int sources = (image != NULL) + full + (window != NULL) + (rect != NULL) + wait;
    if (!sources && !tab && !json && !monitor && !timeout && !once)
        return -1; /* legacy interactive `CapGo ocr [--copy]` */
    if (copy || (monitor && !full) || (timeout && !wait) || sources > 1) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_OPT_CONFLICT));
        return EXIT_USAGE;
    }
    if (!sources) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_NO_SOURCE));
        return EXIT_USAGE;
    }
    int tv = 0;
    if (timeout && !parse_pos_int(timeout, 1, 3600, &tv)) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_TIMEOUT_VAL));
        return EXIT_USAGE;
    }
    if (!cli_ocr_ready() && spawn_helper_pipe(L" --ocr-probe", NULL, 120000) != EXIT_OK) {
        print_fail(json, EXIT_FAIL, L"ocr_missing", T(ERR_OCR_MISSING));
        return EXIT_FAIL;
    }
    if (image) {
        WCHAR abs_path[MAX_PATH * 2];
        DWORD gn = GetFullPathNameW(image, COUNTOF(abs_path), abs_path, NULL);
        const WCHAR *target = (gn && gn < COUNTOF(abs_path)) ? abs_path : image;
        Str args = {0}, out = {0};
        str_add(&args, L" --ocr-file ");
        str_add_quoted(&args, target);
        if (tab) str_add(&args, L" --tab");
        if (json) str_add(&args, L" --json");
        int rc = spawn_helper_pipe(args.p, &out, 120000);
        str_free(&args);
        if (rc < 0) {
            str_free(&out);
            print_fail(json, EXIT_FAIL, L"spawn", T(CANNOT_START));
            return EXIT_FAIL;
        }
        if (out.p)
            print(out.p, rc != EXIT_OK && !json);
        str_free(&out);
        return rc;
    }
    WCHAR *cap_av[12];
    int cap_ac = 0;
    cap_av[cap_ac++] = L"capture";
    if (full) {
        cap_av[cap_ac++] = L"--full";
        if (monitor) {
            cap_av[cap_ac++] = L"--monitor";
            cap_av[cap_ac++] = (WCHAR *)monitor;
        }
    } else if (window) {
        cap_av[cap_ac++] = L"--window";
        cap_av[cap_ac++] = (WCHAR *)window;
    } else if (rect) {
        cap_av[cap_ac++] = L"--rect";
        cap_av[cap_ac++] = (WCHAR *)rect;
    } else {
        cap_av[cap_ac++] = L"--wait";
        if (timeout) {
            cap_av[cap_ac++] = L"--timeout";
            cap_av[cap_ac++] = (WCHAR *)timeout;
        }
    }
    cap_av[cap_ac++] = L"--temp";
    cap_av[cap_ac++] = L"--json";
    if (once)
        cap_av[cap_ac++] = L"--once";

    Str cap_reply = {0};
    int cap_rc = run_daemon_cmd(cap_ac, cap_av, false, once, json, &cap_reply);
    if (cap_rc == -10) {
        str_free(&cap_reply);
        return EXIT_FAIL;
    }
    if (cap_rc != EXIT_OK) {
        if (cap_reply.n) {
            if (json)
                print(cap_reply.p, false);
            else {
                Json j;
                Str msg = {0};
                if (json_parse(&j, cap_reply.p)) {
                    int tok = json_pointer(&j, L"/message");
                    if (tok >= 0 && json_string(&j, tok, &msg) && msg.n) {
                        str_add(&msg, L"\n");
                        print(msg.p, true);
                    }
                    json_free(&j);
                }
                if (!msg.n)
                    print(cap_reply.p, true);
                str_free(&msg);
            }
        }
        str_free(&cap_reply);
        return cap_rc;
    }
    Json j;
    Str temp_file = {0};
    int tok = -1;
    if (json_parse(&j, cap_reply.p ? cap_reply.p : L"")) {
        tok = json_pointer(&j, L"/file");
        if (tok >= 0)
            json_string(&j, tok, &temp_file);
        json_free(&j);
    }
    str_free(&cap_reply);
    if (!temp_file.n) {
        str_free(&temp_file);
        print_fail(json, EXIT_FAIL, L"capture_failed", T(NO_CONNECT));
        return EXIT_FAIL;
    }
    Str args = {0}, out = {0};
    str_add(&args, L" --ocr-file ");
    str_add_quoted(&args, temp_file.p);
    if (tab) str_add(&args, L" --tab");
    if (json) str_add(&args, L" --json");
    int rc = spawn_helper_pipe(args.p, &out, 120000);
    str_free(&args);
    DeleteFileW(temp_file.p);
    str_free(&temp_file);
    if (rc < 0) {
        str_free(&out);
        print_fail(json, EXIT_FAIL, L"spawn", T(CANNOT_START));
        return EXIT_FAIL;
    }
    if (out.p)
        print(out.p, rc != EXIT_OK && !json);
    str_free(&out);
    return rc;
}

static bool cli_parse_hwnd(const WCHAR *spec, HWND *out, bool *is_hex)
{
    *out = NULL;
    *is_hex = false;
    if (!spec || spec[0] != L'0' || (spec[1] != L'x' && spec[1] != L'X') || !spec[2])
        return false;
    *is_hex = true;
    uintptr_t v = 0;
    for (const WCHAR *p = spec + 2; *p; p++) {
        uintptr_t d;
        if (*p >= L'0' && *p <= L'9') d = (uintptr_t)(*p - L'0');
        else if (*p >= L'a' && *p <= L'f') d = (uintptr_t)(10 + *p - L'a');
        else if (*p >= L'A' && *p <= L'F') d = (uintptr_t)(10 + *p - L'A');
        else return false;
        v = (v << 4) | d;
    }
    *out = (HWND)v;
    return *out != NULL;
}

static bool cli_proc_stem_eq(const WCHAR *proc, const WCHAR *spec)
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

static int cli_resolve_region(bool full, const WCHAR *monitor, const WCHAR *window, const WCHAR *rect_s, bool json,
                              RECT *out_rc, HWND *out_window)
{
    if (out_window)
        *out_window = NULL;
    if (rect_s) {
        if (!parse_rect_arg(rect_s, out_rc)) {
            print_fail(json, EXIT_USAGE, L"usage", T(ERR_BAD_RECT));
            return EXIT_USAGE;
        }
        return EXIT_OK;
    }
    if (window) {
        if (arg_eq(window, L"active")) {
            HWND fg = GetForegroundWindow();
            if (!fg || !IsWindowVisible(fg)) {
                Str msg = {0};
                str_addf(&msg, T(ERR_WINDOW_NOT_FOUND), window);
                print_fail(json, EXIT_FAIL, L"window_not_found", msg.p ? msg.p : L"");
                str_free(&msg);
                return EXIT_FAIL;
            }
            if (IsIconic(fg)) {
                print_fail(json, EXIT_FAIL, L"window_minimized", T(ERR_WINDOW_MINIMIZED));
                return EXIT_FAIL;
            }
            if (!win_rect(fg, out_rc) || out_rc->right <= out_rc->left || out_rc->bottom <= out_rc->top) {
                Str msg = {0};
                str_addf(&msg, T(ERR_WINDOW_NOT_FOUND), window);
                print_fail(json, EXIT_FAIL, L"window_not_found", msg.p ? msg.p : L"");
                str_free(&msg);
                return EXIT_FAIL;
            }
            if (out_window)
                *out_window = fg;
            return EXIT_OK;
        }
        HWND hw = NULL;
        bool hex = false;
        if (cli_parse_hwnd(window, &hw, &hex)) {
            if (hw && IsWindow(hw) && IsWindowVisible(hw)) {
                if (IsIconic(hw)) {
                    print_fail(json, EXIT_FAIL, L"window_minimized", T(ERR_WINDOW_MINIMIZED));
                    return EXIT_FAIL;
                }
                if (win_rect(hw, out_rc) && out_rc->right > out_rc->left && out_rc->bottom > out_rc->top) {
                    if (out_window)
                        *out_window = hw;
                    return EXIT_OK;
                }
            }
            if (hex) {
                Str msg = {0};
                str_addf(&msg, T(ERR_WINDOW_NOT_FOUND), window);
                print_fail(json, EXIT_FAIL, L"window_not_found", msg.p ? msg.p : L"");
                str_free(&msg);
                return EXIT_FAIL;
            }
        }
        WinInfo *list = NULL;
        int n = win_enum(&list);
        int match = -1;
        for (int i = 0; i < n && match < 0; i++)
            if (arg_eq(list[i].title, window) || cli_proc_stem_eq(list[i].process, window))
                match = i;
        for (int i = 0; i < n && match < 0; i++)
            if (wcs_icontains(list[i].title, window) || wcs_icontains(list[i].process, window))
                match = i;
        int code = EXIT_OK;
        if (match < 0) {
            Str msg = {0};
            str_addf(&msg, T(ERR_WINDOW_NOT_FOUND), window);
            print_fail(json, EXIT_FAIL, L"window_not_found", msg.p ? msg.p : L"");
            str_free(&msg);
            code = EXIT_FAIL;
        } else if (list[match].minimized || list[match].rc.right <= list[match].rc.left ||
                   list[match].rc.bottom <= list[match].rc.top) {
            print_fail(json, EXIT_FAIL, L"window_minimized", T(ERR_WINDOW_MINIMIZED));
            code = EXIT_FAIL;
        } else {
            *out_rc = list[match].rc;
            if (out_window)
                *out_window = list[match].hwnd;
        }
        mem_free(list);
        return code;
    }
    (void)full;
    MonList list = {0};
    EnumDisplayMonitors(NULL, NULL, mon_enum_cb, (LPARAM)&list);
    if (!list.n) {
        print_fail(json, EXIT_FAIL, L"no_monitors", T(MONITORS_EMPTY));
        return EXIT_FAIL;
    }
    int idx = 0;
    if (monitor) {
        int mv = 0;
        if (!parse_pos_int(monitor, 1, list.n, &mv)) {
            Str msg = {0};
            str_addf(&msg, T(ERR_MONITOR_RANGE), monitor);
            print_fail(json, EXIT_FAIL, L"monitor_range", msg.p ? msg.p : L"");
            str_free(&msg);
            return EXIT_FAIL;
        }
        idx = mv - 1;
    } else {
        for (int i = 0; i < list.n; i++) {
            if (list.items[i].primary) {
                idx = i;
                break;
            }
        }
    }
    *out_rc = list.items[idx].rc;
    return EXIT_OK;
}

static void cli_print_daemon_err(bool json, const Str *reply)
{
    if (!reply->n)
        return;
    if (json) {
        print(reply->p, false);
        return;
    }
    Json j;
    Str msg = {0};
    if (json_parse(&j, reply->p)) {
        int tok = json_pointer(&j, L"/message");
        if (tok >= 0 && json_string(&j, tok, &msg) && msg.n) {
            str_add(&msg, L"\n");
            print(msg.p, true);
        }
        json_free(&j);
    }
    if (!msg.n)
        print(reply->p, true);
    str_free(&msg);
}

static bool cli_extract_json_str(const WCHAR *json_text, const WCHAR *ptr, Str *out)
{
    Json j;
    if (!json_parse(&j, json_text ? json_text : L""))
        return false;
    int tok = json_pointer(&j, ptr);
    bool ok = tok >= 0 && json_string(&j, tok, out);
    json_free(&j);
    return ok;
}

static int run_privacy_capture_pipeline(WCHAR **cap_av, int cap_ac, const WCHAR *out_path,
                                        bool whole_line, bool blur, bool once, bool json)
{
    Str cap_reply = {0};
    int cap_rc = run_daemon_cmd(cap_ac, cap_av, false, once, json, &cap_reply);
    if (cap_rc == -10) {
        str_free(&cap_reply);
        return EXIT_FAIL;
    }
    if (cap_rc != EXIT_OK) {
        cli_print_daemon_err(json, &cap_reply);
        str_free(&cap_reply);
        return cap_rc;
    }
    Str raw_temp = {0};
    cli_extract_json_str(cap_reply.p, L"/file", &raw_temp);
    str_free(&cap_reply);
    if (!raw_temp.n) {
        str_free(&raw_temp);
        print_fail(json, EXIT_FAIL, L"capture_failed", T(NO_CONNECT));
        return EXIT_FAIL;
    }
    Str args = {0}, out = {0};
    str_add(&args, L" --privacy-file ");
    str_add_quoted(&args, raw_temp.p);
    str_add(&args, L" ");
    str_add_quoted(&args, out_path);
    if (whole_line) str_add(&args, L" --whole-line");
    if (blur) str_add(&args, L" --blur");
    if (json) str_add(&args, L" --json");
    int rc = spawn_helper_pipe(args.p, &out, 120000);
    str_free(&args);
    DeleteFileW(raw_temp.p);
    str_free(&raw_temp);
    if (rc < 0) {
        str_free(&out);
        print_fail(json, EXIT_FAIL, L"spawn", T(CANNOT_START));
        return EXIT_FAIL;
    }
    if (out.p)
        print(out.p, rc != EXIT_OK && !json);
    str_free(&out);
    return rc;
}

static int cmd_privacy(int ac, WCHAR **av, bool json)
{
    const WCHAR *image = NULL, *window = NULL, *rect = NULL, *monitor = NULL, *timeout = NULL, *out_arg = NULL;
    bool full = false, wait = false, temp = false, whole_line = false, blur = false, once = false;
    for (int i = 1; i < ac; i++) {
        const WCHAR **val = NULL;
        if (arg_eq(av[i], L"--image")) val = &image;
        else if (arg_eq(av[i], L"--window")) val = &window;
        else if (arg_eq(av[i], L"--rect")) val = &rect;
        else if (arg_eq(av[i], L"--monitor")) val = &monitor;
        else if (arg_eq(av[i], L"--timeout")) val = &timeout;
        else if (arg_eq(av[i], L"--out")) val = &out_arg;
        else if (arg_eq(av[i], L"--full") && !full) { full = true; continue; }
        else if (arg_eq(av[i], L"--wait") && !wait) { wait = true; continue; }
        else if (arg_eq(av[i], L"--temp") && !temp) { temp = true; continue; }
        else if (arg_eq(av[i], L"--whole-line") && !whole_line) { whole_line = true; continue; }
        else if (arg_eq(av[i], L"--blur") && !blur) { blur = true; continue; }
        else if (arg_eq(av[i], L"--once") && !once) { once = true; continue; }
        else if (arg_eq(av[i], L"--json")) continue;
        else {
            Str err = {0};
            str_addf(&err, T(ERR_UNKNOWN_ARG), av[i]);
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
        if (*val || i + 1 >= ac) {
            Str err = {0};
            if (i + 1 >= ac)
                str_addf(&err, T(ERR_MISSING_VALUE), av[i]);
            else
                str_add(&err, T(ERR_OPT_CONFLICT));
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
        *val = av[++i];
    }
    int sources = (image != NULL) + full + (window != NULL) + (rect != NULL) + wait;
    if ((monitor && !full) || (timeout && !wait) || (out_arg && temp) || sources > 1) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_OPT_CONFLICT));
        return EXIT_USAGE;
    }
    if (!sources) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_NO_SOURCE));
        return EXIT_USAGE;
    }
    int tv = 0;
    if (timeout && !parse_pos_int(timeout, 1, 3600, &tv)) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_TIMEOUT_VAL));
        return EXIT_USAGE;
    }
    if (!image && !wait && !cli_capture_allowed()) {
        print_fail(json, EXIT_FORBIDDEN, L"forbidden", T(ERR_CLI_CAPTURE_OFF));
        return EXIT_FORBIDDEN;
    }
    if (!cli_ocr_ready()) {
        print_fail(json, EXIT_FAIL, L"ocr_missing", T(ERR_OCR_MISSING));
        return EXIT_FAIL;
    }
    WCHAR out_path[MAX_PATH * 2];
    if (!cli_resolve_out(out_arg, temp || !out_arg, L"capgo_privacy", L".png", out_path, COUNTOF(out_path))) {
        print_fail(json, EXIT_FAIL, L"failed", L"Invalid output path\n");
        return EXIT_FAIL;
    }
    if (image) {
        WCHAR abs_in[MAX_PATH * 2];
        DWORD gn = GetFullPathNameW(image, COUNTOF(abs_in), abs_in, NULL);
        const WCHAR *in_target = (gn && gn < COUNTOF(abs_in)) ? abs_in : image;
        Str args = {0}, out = {0};
        str_add(&args, L" --privacy-file ");
        str_add_quoted(&args, in_target);
        str_add(&args, L" ");
        str_add_quoted(&args, out_path);
        if (whole_line) str_add(&args, L" --whole-line");
        if (blur) str_add(&args, L" --blur");
        if (json) str_add(&args, L" --json");
        int rc = spawn_helper_pipe(args.p, &out, 120000);
        str_free(&args);
        if (rc < 0) {
            str_free(&out);
            print_fail(json, EXIT_FAIL, L"spawn", T(CANNOT_START));
            return EXIT_FAIL;
        }
        if (out.p)
            print(out.p, rc != EXIT_OK && !json);
        str_free(&out);
        return rc;
    }
    WCHAR *cap_av[14];
    int cap_ac = 0;
    cap_av[cap_ac++] = L"capture";
    if (full) {
        cap_av[cap_ac++] = L"--full";
        if (monitor) {
            cap_av[cap_ac++] = L"--monitor";
            cap_av[cap_ac++] = (WCHAR *)monitor;
        }
    } else if (window) {
        cap_av[cap_ac++] = L"--window";
        cap_av[cap_ac++] = (WCHAR *)window;
    } else if (rect) {
        cap_av[cap_ac++] = L"--rect";
        cap_av[cap_ac++] = (WCHAR *)rect;
    } else {
        cap_av[cap_ac++] = L"--wait";
        if (timeout) {
            cap_av[cap_ac++] = L"--timeout";
            cap_av[cap_ac++] = (WCHAR *)timeout;
        }
    }
    cap_av[cap_ac++] = L"--temp";
    cap_av[cap_ac++] = L"--json";
    if (once)
        cap_av[cap_ac++] = L"--once";
    return run_privacy_capture_pipeline(cap_av, cap_ac, out_path, whole_line, blur, once, json);
}

static int cmd_capture_privacy(int ac, WCHAR **av, bool json)
{
    const WCHAR *window = NULL, *rect = NULL, *monitor = NULL, *timeout = NULL, *out_arg = NULL, *max_w = NULL;
    bool full = false, wait = false, temp = false, clip = false, pin = false, once = false;
    bool privacy = false, whole_line = false, blur = false;
    for (int i = 1; i < ac; i++) {
        const WCHAR **val = NULL;
        if (arg_eq(av[i], L"--window")) val = &window;
        else if (arg_eq(av[i], L"--rect")) val = &rect;
        else if (arg_eq(av[i], L"--monitor")) val = &monitor;
        else if (arg_eq(av[i], L"--timeout")) val = &timeout;
        else if (arg_eq(av[i], L"--out")) val = &out_arg;
        else if (arg_eq(av[i], L"--max-width")) val = &max_w;
        else if (arg_eq(av[i], L"--full") && !full) { full = true; continue; }
        else if (arg_eq(av[i], L"--wait") && !wait) { wait = true; continue; }
        else if (arg_eq(av[i], L"--temp") && !temp) { temp = true; continue; }
        else if (arg_eq(av[i], L"--clip") && !clip) { clip = true; continue; }
        else if (arg_eq(av[i], L"--pin") && !pin) { pin = true; continue; }
        else if (arg_eq(av[i], L"--privacy") && !privacy) { privacy = true; continue; }
        else if (arg_eq(av[i], L"--privacy-line") && !whole_line) { whole_line = true; continue; }
        else if (arg_eq(av[i], L"--blur") && !blur) { blur = true; continue; }
        else if (arg_eq(av[i], L"--once") && !once) { once = true; continue; }
        else if (arg_eq(av[i], L"--json")) continue;
        else {
            Str err = {0};
            str_addf(&err, T(ERR_UNKNOWN_ARG), av[i]);
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
        if (*val || i + 1 >= ac) {
            Str err = {0};
            if (i + 1 >= ac)
                str_addf(&err, T(ERR_MISSING_VALUE), av[i]);
            else
                str_add(&err, T(ERR_OPT_CONFLICT));
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
        *val = av[++i];
    }
    int sources = full + (window != NULL) + (rect != NULL) + wait;
    if (!sources) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_NO_SOURCE));
        return EXIT_USAGE;
    }
    if (!privacy || clip || pin || (monitor && !full) || (timeout && !wait) || (out_arg && temp) || sources > 1) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_OPT_CONFLICT));
        return EXIT_USAGE;
    }
    int tv = 0;
    if (timeout && !parse_pos_int(timeout, 1, 3600, &tv)) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_TIMEOUT_VAL));
        return EXIT_USAGE;
    }
    int mw = 0;
    if (max_w && !parse_pos_int(max_w, 16, 16384, &mw)) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_MAX_WIDTH));
        return EXIT_USAGE;
    }
    if (!wait && !cli_capture_allowed()) {
        print_fail(json, EXIT_FORBIDDEN, L"forbidden", T(ERR_CLI_CAPTURE_OFF));
        return EXIT_FORBIDDEN;
    }
    if (!cli_ocr_ready()) {
        print_fail(json, EXIT_FAIL, L"ocr_missing", T(ERR_OCR_MISSING));
        return EXIT_FAIL;
    }
    WCHAR out_path[MAX_PATH * 2];
    if (!cli_resolve_out(out_arg, temp || !out_arg, L"capgo_privacy", L".png", out_path, COUNTOF(out_path))) {
        print_fail(json, EXIT_FAIL, L"failed", L"Invalid output path\n");
        return EXIT_FAIL;
    }
    WCHAR *cap_av[16];
    int cap_ac = 0;
    cap_av[cap_ac++] = L"capture";
    if (full) {
        cap_av[cap_ac++] = L"--full";
        if (monitor) { cap_av[cap_ac++] = L"--monitor"; cap_av[cap_ac++] = (WCHAR *)monitor; }
    } else if (window) {
        cap_av[cap_ac++] = L"--window"; cap_av[cap_ac++] = (WCHAR *)window;
    } else if (rect) {
        cap_av[cap_ac++] = L"--rect"; cap_av[cap_ac++] = (WCHAR *)rect;
    } else if (wait) {
        cap_av[cap_ac++] = L"--wait";
        if (timeout) { cap_av[cap_ac++] = L"--timeout"; cap_av[cap_ac++] = (WCHAR *)timeout; }
    }
    if (max_w) { cap_av[cap_ac++] = L"--max-width"; cap_av[cap_ac++] = (WCHAR *)max_w; }
    cap_av[cap_ac++] = L"--temp";
    cap_av[cap_ac++] = L"--json";
    if (once) cap_av[cap_ac++] = L"--once";
    return run_privacy_capture_pipeline(cap_av, cap_ac, out_path, whole_line, blur, once, json);
}

static int cmd_record(int ac, WCHAR **av, bool json)
{
    const WCHAR *monitor = NULL, *window = NULL, *rect = NULL, *format = NULL, *fps_s = NULL,
                *audio = NULL, *dur_s = NULL, *out_arg = NULL;
    bool start = false, status = false, stop = false, full = false, temp = false;
    bool cursor_on = false, cursor_off = false, click_fx = false;
    for (int i = 1; i < ac; i++) {
        const WCHAR **val = NULL;
        if (arg_eq(av[i], L"--monitor")) val = &monitor;
        else if (arg_eq(av[i], L"--window")) val = &window;
        else if (arg_eq(av[i], L"--rect")) val = &rect;
        else if (arg_eq(av[i], L"--format")) val = &format;
        else if (arg_eq(av[i], L"--fps")) val = &fps_s;
        else if (arg_eq(av[i], L"--audio")) val = &audio;
        else if (arg_eq(av[i], L"--duration")) val = &dur_s;
        else if (arg_eq(av[i], L"--out")) val = &out_arg;
        else if (arg_eq(av[i], L"--start") && !start) { start = true; continue; }
        else if (arg_eq(av[i], L"--status") && !status) { status = true; continue; }
        else if (arg_eq(av[i], L"--stop") && !stop) { stop = true; continue; }
        else if (arg_eq(av[i], L"--full") && !full) { full = true; continue; }
        else if (arg_eq(av[i], L"--temp") && !temp) { temp = true; continue; }
        else if (arg_eq(av[i], L"--cursor") && !cursor_on) { cursor_on = true; continue; }
        else if (arg_eq(av[i], L"--no-cursor") && !cursor_off) { cursor_off = true; continue; }
        else if (arg_eq(av[i], L"--click-fx") && !click_fx) { click_fx = true; continue; }
        else if (arg_eq(av[i], L"--json")) continue;
        else {
            Str err = {0};
            str_addf(&err, T(ERR_UNKNOWN_ARG), av[i]);
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
        if (*val || i + 1 >= ac) {
            Str err = {0};
            if (i + 1 >= ac)
                str_addf(&err, T(ERR_MISSING_VALUE), av[i]);
            else
                str_add(&err, T(ERR_OPT_CONFLICT));
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
        *val = av[++i];
    }
    int ctl = start + status + stop;
    if (ctl > 1) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_OPT_CONFLICT));
        return EXIT_USAGE;
    }
    if (status || stop) {
        if (full || monitor || window || rect || format || fps_s || audio || dur_s || out_arg || temp ||
            cursor_on || cursor_off || click_fx) {
            print_fail(json, EXIT_USAGE, L"usage", T(ERR_OPT_CONFLICT));
            return EXIT_USAGE;
        }
        HWND rh = FindWindowW(REC_CLI_CLASS, NULL);
        if (!rh) {
            print_fail(json, EXIT_NOTHING, L"no_recording", T(ERR_REC_NONE));
            return EXIT_NOTHING;
        }
        Str reply = {0};
        int rc;
        if (status) {
            WCHAR *sa[] = {L"_status"};
            rc = ipc_call(rh, 1, sa, &reply);
        } else {
            WCHAR *sa[] = {L"_stop", L"--wait", L"--timeout", L"60"};
            rc = ipc_call(rh, 4, sa, &reply);
        }
        if (rc == -3) {
            str_free(&reply);
            print_fail(json, EXIT_TIMEOUT, L"timeout", T(ERR_TIMEOUT));
            return EXIT_TIMEOUT;
        }
        if (rc < 0) {
            str_free(&reply);
            print_fail(json, EXIT_FAIL, rc == -2 ? L"gone" : L"ipc", rc == -2 ? T(GONE) : T(NO_CONNECT));
            return EXIT_FAIL;
        }
        if (json) {
            if (reply.p)
                print(reply.p, false);
        } else if (status) {
            Str fp = {0};
            cli_extract_json_str(reply.p, L"/file", &fp);
            if (fp.n) {
                Str m = {0};
                str_addf(&m, T(REC_STARTED), fp.p);
                print(m.p, false);
                str_free(&m);
            } else if (reply.p) {
                print(reply.p, false);
            }
            str_free(&fp);
        } else {
            Str fp = {0};
            cli_extract_json_str(reply.p, L"/file", &fp);
            if (rc == EXIT_OK && fp.n) {
                Str m = {0};
                str_addf(&m, T(REC_DONE), fp.p);
                print(m.p, false);
                str_free(&m);
            } else if (reply.p) {
                print(reply.p, rc != EXIT_OK);
            }
            str_free(&fp);
        }
        str_free(&reply);
        return rc;
    }

    int sources = full + (window != NULL) + (rect != NULL);
    if ((monitor && !full) || (out_arg && temp) || (cursor_on && cursor_off) || sources > 1) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_OPT_CONFLICT));
        return EXIT_USAGE;
    }
    int dur = 0;
    if (dur_s) {
        if (!parse_pos_int(dur_s, 1, 300, &dur)) {
            print_fail(json, EXIT_USAGE, L"usage", T(ERR_DURATION));
            return EXIT_USAGE;
        }
    } else if (!start) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_DURATION));
        return EXIT_USAGE;
    }
    bool is_gif = false;
    if (format) {
        if (arg_eq(format, L"gif")) is_gif = true;
        else if (!arg_eq(format, L"mp4")) {
            print_fail(json, EXIT_USAGE, L"usage", T(ERR_OPT_CONFLICT));
            return EXIT_USAGE;
        }
    } else if (out_arg) {
        int on = lstrlenW(out_arg);
        if (on > 4 && arg_eq(out_arg + on - 4, L".gif"))
            is_gif = true;
    }
    int fps = is_gif ? 15 : 30;
    if (fps_s && !parse_pos_int(fps_s, 5, 60, &fps)) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_FPS));
        return EXIT_USAGE;
    }
    const WCHAR *aud = audio ? audio : L"off";
    if (!arg_eq(aud, L"off") && !arg_eq(aud, L"sys") && !arg_eq(aud, L"mic") && !arg_eq(aud, L"both")) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_AUDIO));
        return EXIT_USAGE;
    }
    if (is_gif && !arg_eq(aud, L"off")) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_OPT_CONFLICT));
        return EXIT_USAGE;
    }
    if (!cli_capture_allowed()) {
        print_fail(json, EXIT_FORBIDDEN, L"forbidden", T(ERR_CLI_CAPTURE_OFF));
        return EXIT_FORBIDDEN;
    }

    RECT rc;
    int rrc = cli_resolve_region(full || !sources, monitor, window, rect, json, &rc, NULL);
    if (rrc != EXIT_OK)
        return rrc;

    WCHAR out_path[MAX_PATH * 2];
    if (!cli_resolve_out(out_arg, temp || !out_arg, L"capgo_rec", is_gif ? L".gif" : L".mp4", out_path, COUNTOF(out_path))) {
        print_fail(json, EXIT_FAIL, L"failed", L"Invalid output path\n");
        return EXIT_FAIL;
    }

    Str args = {0};
    str_addf(&args, L" --record-cli %s %d %d %d %d %s %d %s %d %d %d ",
             start ? L"async" : L"sync",
             (int)rc.left, (int)rc.top, (int)(rc.right - rc.left), (int)(rc.bottom - rc.top),
             is_gif ? L"gif" : L"mp4", fps, aud, cursor_off ? 0 : 1, click_fx ? 1 : 0, dur);
    str_add_quoted(&args, out_path);

    if (!start) {
        if (json)
            str_add(&args, L" --json");
        Str out = {0};
        DWORD wms = (DWORD)(dur + 60) * 1000u;
        int code = spawn_helper_pipe(args.p, &out, wms);
        str_free(&args);
        if (code < 0) {
            str_free(&out);
            print_fail(json, EXIT_FAIL, L"spawn", T(CANNOT_START));
            return EXIT_FAIL;
        }
        if (out.p)
            print(out.p, code != EXIT_OK && !json);
        str_free(&out);
        return code;
    }

    if (FindWindowW(REC_CLI_CLASS, NULL)) {
        str_free(&args);
        print_fail(json, EXIT_FAIL, L"rec_busy", T(ERR_REC_BUSY));
        return EXIT_FAIL;
    }
    WCHAR exe[MAX_PATH];
    if (!cli_exe_path(exe, COUNTOF(exe)) || GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) {
        str_free(&args);
        print_fail(json, EXIT_FAIL, L"missing_exe", T(NO_EXE));
        return EXIT_FAIL;
    }
    Str cmd = {0};
    str_add_quoted(&cmd, exe);
    str_add(&cmd, args.p);
    str_free(&args);

    STARTUPINFOW si = {sizeof si};
    PROCESS_INFORMATION pi = {0};
    BOOL ok = cmd.p && CreateProcessW(exe, cmd.p, NULL, NULL, FALSE, CREATE_BREAKAWAY_FROM_JOB, NULL, NULL, &si, &pi);
    if (!ok && cmd.p)
        ok = CreateProcessW(exe, cmd.p, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
    str_free(&cmd);
    if (!ok) {
        print_fail(json, EXIT_FAIL, L"spawn", T(CANNOT_START));
        return EXIT_FAIL;
    }

    Str st_reply = {0};
    bool ready = false;
    ULONGLONG t0 = GetTickCount64();
    while ((GetTickCount64() - t0) < 10000ull) {
        if (WaitForSingleObject(pi.hProcess, 25) == WAIT_OBJECT_0)
            break;
        HWND rh = FindWindowW(REC_CLI_CLASS, NULL);
        if (rh) {
            str_free(&st_reply);
            WCHAR *sa[] = {L"_status"};
            if (ipc_call(rh, 1, sa, &st_reply) == EXIT_OK && st_reply.n) {
                Str st = {0};
                if (cli_extract_json_str(st_reply.p, L"/state", &st) &&
                    st.p && (arg_eq(st.p, L"recording") || arg_eq(st.p, L"stopping"))) {
                    ready = true;
                    str_free(&st);
                    break;
                }
                str_free(&st);
            }
        }
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (!ready) {
        str_free(&st_reply);
        print_fail(json, EXIT_FAIL, L"start_failed", T(START_FAILED));
        return EXIT_FAIL;
    }
    if (json) {
        print(st_reply.p, false);
    } else {
        Str m = {0};
        str_addf(&m, T(REC_STARTED), out_path);
        print(m.p, false);
        str_free(&m);
    }
    str_free(&st_reply);
    return EXIT_OK;
}

static bool cli_write_utf8_file(const WCHAR *path, const WCHAR *text)
{
    int len = text ? lstrlenW(text) : 0;
    if (len <= 0)
        return false;
    int bn = WideCharToMultiByte(CP_UTF8, 0, text, len, NULL, 0, NULL, NULL);
    char *b = bn > 0 ? mem_alloc((size_t)bn) : NULL;
    if (!b)
        return false;
    WideCharToMultiByte(CP_UTF8, 0, text, len, b, bn, NULL, NULL);
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD wr = 0;
    bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, b, (DWORD)bn, &wr, NULL) && wr == (DWORD)bn;
    if (f != INVALID_HANDLE_VALUE)
        CloseHandle(f);
    mem_free(b);
    return ok;
}

static bool cli_read_stdin_to_file(const WCHAR *path)
{
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    if (!in || in == INVALID_HANDLE_VALUE)
        return false;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    char buf[4096];
    DWORD total = 0, rd = 0, wr = 0;
    bool ok = true;
    while (ReadFile(in, buf, sizeof buf, &rd, NULL) && rd > 0) {
        total += rd;
        if (total > (16u << 20) || !WriteFile(f, buf, rd, &wr, NULL) || wr != rd) {
            ok = false;
            break;
        }
    }
    CloseHandle(f);
    if (!ok || !total) {
        DeleteFileW(path);
        return false;
    }
    return true;
}

static int cmd_annotate(int ac, WCHAR **av, bool json)
{
    const WCHAR *image = NULL, *spec = NULL, *ops = NULL, *out_arg = NULL;
    bool use_stdin = false, temp = false;
    for (int i = 1; i < ac; i++) {
        const WCHAR **val = NULL;
        if (arg_eq(av[i], L"--image")) val = &image;
        else if (arg_eq(av[i], L"--spec")) val = &spec;
        else if (arg_eq(av[i], L"--ops")) val = &ops;
        else if (arg_eq(av[i], L"--out")) val = &out_arg;
        else if (arg_eq(av[i], L"--stdin") && !use_stdin) { use_stdin = true; continue; }
        else if (arg_eq(av[i], L"--temp") && !temp) { temp = true; continue; }
        else if (arg_eq(av[i], L"--json")) continue;
        else {
            Str err = {0};
            str_addf(&err, T(ERR_UNKNOWN_ARG), av[i]);
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
        if (*val || i + 1 >= ac) {
            Str err = {0};
            if (i + 1 >= ac)
                str_addf(&err, T(ERR_MISSING_VALUE), av[i]);
            else
                str_add(&err, T(ERR_OPT_CONFLICT));
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
        *val = av[++i];
    }
    int specs = (spec != NULL) + (ops != NULL) + use_stdin;
    if (!image || specs != 1 || (out_arg && temp)) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_OPT_CONFLICT));
        return EXIT_USAGE;
    }

    WCHAR abs_in[MAX_PATH * 2], out_path[MAX_PATH * 2], spec_path[MAX_PATH * 2];
    DWORD gn = GetFullPathNameW(image, COUNTOF(abs_in), abs_in, NULL);
    const WCHAR *in_target = (gn && gn < COUNTOF(abs_in)) ? abs_in : image;
    if (!cli_resolve_out(out_arg, temp || !out_arg, L"capgo_ann", L".png", out_path, COUNTOF(out_path))) {
        print_fail(json, EXIT_FAIL, L"failed", L"Invalid output path\n");
        return EXIT_FAIL;
    }

    bool del_spec = false;
    if (spec) {
        DWORD sn = GetFullPathNameW(spec, COUNTOF(spec_path), spec_path, NULL);
        if (!sn || (int)sn >= COUNTOF(spec_path))
            lstrcpynW(spec_path, spec, COUNTOF(spec_path));
    } else {
        if (!cli_make_temp_file(L"capgo_spec", L".json", spec_path, COUNTOF(spec_path))) {
            print_fail(json, EXIT_FAIL, L"failed", L"Cannot create temporary spec file\n");
            return EXIT_FAIL;
        }
        bool wok = ops ? cli_write_utf8_file(spec_path, ops) : cli_read_stdin_to_file(spec_path);
        if (!wok) {
            DeleteFileW(spec_path);
            print_fail(json, EXIT_USAGE, L"bad_spec", T(ERR_BAD_SPEC));
            return EXIT_USAGE;
        }
        del_spec = true;
    }

    Str args = {0}, out = {0};
    str_add(&args, L" --annotate ");
    str_add_quoted(&args, in_target);
    str_add(&args, L" ");
    str_add_quoted(&args, spec_path);
    str_add(&args, L" ");
    str_add_quoted(&args, out_path);
    if (json)
        str_add(&args, L" --json");
    int rc = spawn_helper_pipe(args.p, &out, 120000);
    str_free(&args);
    if (del_spec)
        DeleteFileW(spec_path);
    if (rc < 0) {
        str_free(&out);
        print_fail(json, EXIT_FAIL, L"spawn", T(CANNOT_START));
        return EXIT_FAIL;
    }
    if (out.p)
        print(out.p, rc != EXIT_OK && !json);
    str_free(&out);
    return rc;
}

static int cmd_scroll(int ac, WCHAR **av, bool json)
{
    const WCHAR *monitor = NULL, *window = NULL, *rect = NULL, *steps_s = NULL, *wheel_s = NULL,
                *delay_s = NULL, *max_h_s = NULL, *max_w_s = NULL, *timeout_s = NULL,
                *scroll_at_s = NULL, *out_arg = NULL;
    bool full = false, temp = false;
    for (int i = 1; i < ac; i++) {
        const WCHAR **val = NULL;
        if (arg_eq(av[i], L"--monitor")) val = &monitor;
        else if (arg_eq(av[i], L"--window")) val = &window;
        else if (arg_eq(av[i], L"--rect")) val = &rect;
        else if (arg_eq(av[i], L"--steps")) val = &steps_s;
        else if (arg_eq(av[i], L"--wheel")) val = &wheel_s;
        else if (arg_eq(av[i], L"--delay")) val = &delay_s;
        else if (arg_eq(av[i], L"--max-height")) val = &max_h_s;
        else if (arg_eq(av[i], L"--max-width")) val = &max_w_s;
        else if (arg_eq(av[i], L"--timeout")) val = &timeout_s;
        else if (arg_eq(av[i], L"--scroll-at")) val = &scroll_at_s;
        else if (arg_eq(av[i], L"--out")) val = &out_arg;
        else if (arg_eq(av[i], L"--full") && !full) { full = true; continue; }
        else if (arg_eq(av[i], L"--temp") && !temp) { temp = true; continue; }
        else if (arg_eq(av[i], L"--json")) continue;
        else {
            Str err = {0};
            str_addf(&err, T(ERR_UNKNOWN_ARG), av[i]);
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
        if (*val || i + 1 >= ac) {
            Str err = {0};
            if (i + 1 >= ac)
                str_addf(&err, T(ERR_MISSING_VALUE), av[i]);
            else
                str_add(&err, T(ERR_OPT_CONFLICT));
            print_fail(json, EXIT_USAGE, L"usage", err.p ? err.p : L"");
            str_free(&err);
            return EXIT_USAGE;
        }
        *val = av[++i];
    }
    int sources = full + (window != NULL) + (rect != NULL);
    if ((monitor && !full) || (out_arg && temp) || sources != 1) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_OPT_CONFLICT));
        return EXIT_USAGE;
    }
    int steps = 30, wheel = -3, delay_ms = 250, max_h = 0, max_w = 0, timeout = 30;
    if (steps_s && !parse_pos_int(steps_s, 1, 500, &steps)) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_SCROLL_STEPS));
        return EXIT_USAGE;
    }
    if (wheel_s && (!parse_signed_int(wheel_s, -50, 50, &wheel) || wheel == 0)) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_SCROLL_WHEEL));
        return EXIT_USAGE;
    }
    if (delay_s && !parse_pos_int(delay_s, 50, 5000, &delay_ms)) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_SCROLL_DELAY));
        return EXIT_USAGE;
    }
    if (max_h_s && !parse_pos_int(max_h_s, 64, 32000, &max_h)) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_MAX_HEIGHT));
        return EXIT_USAGE;
    }
    if (max_w_s && !parse_pos_int(max_w_s, 16, 16384, &max_w)) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_MAX_WIDTH));
        return EXIT_USAGE;
    }
    if (timeout_s && !parse_pos_int(timeout_s, 1, 300, &timeout)) {
        print_fail(json, EXIT_USAGE, L"usage", T(ERR_TIMEOUT_VAL));
        return EXIT_USAGE;
    }
    POINT scroll_pt = {0};
    bool has_scroll_at = false;
    if (scroll_at_s) {
        if (!parse_point_arg(scroll_at_s, &scroll_pt)) {
            print_fail(json, EXIT_USAGE, L"usage", T(ERR_BAD_POINT));
            return EXIT_USAGE;
        }
        has_scroll_at = true;
    }
    if (!cli_capture_allowed()) {
        print_fail(json, EXIT_FORBIDDEN, L"forbidden", T(ERR_CLI_CAPTURE_OFF));
        return EXIT_FORBIDDEN;
    }
    RECT rc;
    HWND target = NULL;
    int rrc = cli_resolve_region(full, monitor, window, rect, json, &rc, &target);
    if (rrc != EXIT_OK)
        return rrc;
    if ((rc.right - rc.left) < 32 || (rc.bottom - rc.top) < 32) {
        print_fail(json, EXIT_USAGE, L"scroll_small", T(ERR_SCROLL_SMALL));
        return EXIT_USAGE;
    }
    if (!has_scroll_at) {
        scroll_pt.x = (rc.left + rc.right) / 2;
        scroll_pt.y = (rc.top + rc.bottom) / 2;
    }
    WCHAR out_path[MAX_PATH * 2];
    if (!cli_resolve_out(out_arg, temp || !out_arg, L"capgo_scroll", L".png", out_path, COUNTOF(out_path))) {
        print_fail(json, EXIT_FAIL, L"failed", L"Invalid output path\n");
        return EXIT_FAIL;
    }
    Str args = {0}, out = {0};
    str_addf(&args, L" --scroll-cli %d %d %d %d %d %d %d %d %d %d %d %d ",
             (int)rc.left, (int)rc.top, (int)(rc.right - rc.left), (int)(rc.bottom - rc.top),
             (int)scroll_pt.x, (int)scroll_pt.y, steps, wheel, delay_ms, max_h, max_w, timeout);
    str_add_quoted(&args, out_path);
    str_addf(&args, L" %p", target);
    if (json)
        str_add(&args, L" --json");
    int code = spawn_helper_pipe(args.p, &out, (DWORD)(timeout + 30) * 1000u);
    str_free(&args);
    if (code < 0) {
        str_free(&out);
        print_fail(json, EXIT_FAIL, L"spawn", T(CANNOT_START));
        return EXIT_FAIL;
    }
    if (out.p)
        print(out.p, code != EXIT_OK && !json);
    str_free(&out);
    return code;
}

/* `CapGo update [--install] [--json]`: runs here, no background process needed. */
static int cmd_update(int ac, WCHAR **av, bool json)
{
    bool install = false;
    for (int i = 1; i < ac; i++) {
        if (arg_eq(av[i], L"--install")) {
            install = true;
        } else if (!arg_eq(av[i], L"--json")) {
            print_fail(json, EXIT_USAGE, L"usage", T(UPD_USAGE));
            return EXIT_USAGE;
        }
    }
    static const WCHAR *kState[] = {L"error", L"none", L"latest", L"newer"};
    UpdateResult r;
    update_check(&r);
    bool installed = false;
    int code = r.state == UPD_ERROR ? EXIT_FAIL : EXIT_OK;
    if (install && r.state == UPD_NEWER) {
        WCHAR setup[MAX_PATH];
        if (!json)
            print(T(DOWNLOADING), false);
        code = EXIT_FAIL;
        if (update_download(r.tag, setup, MAX_PATH, NULL, NULL)) {
            Str cmd = {0};
            update_setup_cmd(&cmd, setup);
            STARTUPINFOW si = {sizeof si};
            PROCESS_INFORMATION pi;
            if (cmd.p && CreateProcessW(setup, cmd.p, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
                DWORD rc = 1;
                WaitForSingleObject(pi.hProcess, 120000);
                if (GetExitCodeProcess(pi.hProcess, &rc) && rc == 0) {
                    installed = true;
                    code = EXIT_OK;
                }
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
            }
            str_free(&cmd);
            DeleteFileW(setup);
        }
    }
    Str out = {0};
    if (json) {
        str_addf(&out, L"{\"ok\":%s,\"state\":\"%s\",\"current\":\"%s\",\"latest\":\"%s\"",
                 code == EXIT_OK ? L"true" : L"false", kState[r.state], CAPGO_VERSION, r.tag);
        if (install)
            str_addf(&out, L",\"installed\":%s", installed ? L"true" : L"false");
        str_add(&out, L"}\n");
    } else if (installed) {
        str_addf(&out, T(UPDATED), r.tag);
    } else if (code != EXIT_OK) {
        str_add(&out, r.state == UPD_ERROR ? T(NET_FAILED) : T(UPD_FAILED));
    } else if (r.state == UPD_NEWER) {
        str_addf(&out, T(NEWER), r.tag, CAPGO_VERSION);
    } else if (r.state == UPD_NONE) {
        str_add(&out, T(NO_RELEASE));
    } else {
        str_addf(&out, T(LATEST), CAPGO_VERSION);
    }
    if (out.p)
        print(out.p, code != EXIT_OK && !json);
    str_free(&out);
    return code;
}

int wmain(int argc, WCHAR **argv)
{
    lang_init(NULL);
    /* argv[0] is the program; the command starts at argv[1] */
    WCHAR *def[] = {L"start"};
    int ac = argc - 1;
    WCHAR **av = argv + 1;
    if (ac <= 0) { /* -1: a command line of blanks, without even the program */
        ac = 1;
        av = def;
    }
    const WCHAR *c = av[0];
    if (arg_eq(c, L"help") || arg_eq(c, L"-h") || arg_eq(c, L"--help") || arg_eq(c, L"/?")) {
        if (ac >= 2 && arg_eq(c, L"help") && print_cmd_help(av[1]))
            return EXIT_OK;
        print(L"CapGo " CAPGO_VERSION, false);
        print(T(HELP), false);
        print(T(TR_USAGE), false);
        print(L"\n", false);
        return EXIT_OK;
    }
    if (arg_eq(c, L"version") || arg_eq(c, L"--version")) {
        print(L"CapGo " CAPGO_VERSION L"\n", false);
        return EXIT_OK;
    }
    if (wants_help(c, ac, av) && print_cmd_help(c))
        return EXIT_OK;

    bool json = has_flag(c, ac, av, L"--json");
    if (arg_eq(c, L"monitors"))
        return cmd_monitors(ac, av, json);
    if (arg_eq(c, L"windows"))
        return cmd_windows(ac, av, json);
    if (arg_eq(c, L"update"))
        return cmd_update(ac, av, json);
    if (arg_eq(c, L"ocr")) {
        int r = cmd_ocr(ac, av, json);
        if (r >= 0)
            return r;
    }
    if (arg_eq(c, L"privacy"))
        return cmd_privacy(ac, av, json);
    if (arg_eq(c, L"capture") &&
        (has_flag(c, ac, av, L"--privacy") || has_flag(c, ac, av, L"--privacy-line") || has_flag(c, ac, av, L"--blur")))
        return cmd_capture_privacy(ac, av, json);
    if (arg_eq(c, L"record"))
        return cmd_record(ac, av, json);
    if (arg_eq(c, L"annotate"))
        return cmd_annotate(ac, av, json);
    if (arg_eq(c, L"scroll"))
        return cmd_scroll(ac, av, json);
    if (arg_eq(c, L"translate") && !translation_gui(ac, av)) {
        Str out = {0};
        int code = translate_cli(ac, av, json, &out);
        if (out.p)
            print(out.p, code != EXIT_OK && !json);
        str_free(&out);
        return code;
    }
    bool is_start = arg_eq(c, L"start") || c[0] == L'-';
    HWND d = ipc_find();
    if (!d) {
        if (arg_eq(c, L"status") || arg_eq(c, L"quit") || arg_eq(c, L"exit")) {
            if (arg_eq(c, L"status") && json) {
                WCHAR exe[MAX_PATH];
                bool has_exe = cli_exe_path(exe, COUNTOF(exe));
                Str s = {0};
                str_addf(&s, L"{\"running\":false,\"version\":\"%s\",\"ocr_installed\":%s,\"cli_capture\":%s,\"exe\":",
                         CAPGO_VERSION, cli_ocr_ready() ? L"true" : L"false",
                         cli_capture_allowed() ? L"true" : L"false");
                str_add_json(&s, has_exe ? exe : L"");
                str_add(&s, L"}\n");
                if (s.p)
                    print(s.p, false);
                str_free(&s);
            } else if (json) {
                print_fail(true, EXIT_NOT_RUNNING, L"not_running", T(NOT_RUNNING));
            } else {
                print(T(NOT_RUNNING), false);
            }
            return EXIT_NOT_RUNNING;
        }
    }
    bool once = !is_start && has_flag(c, ac, av, L"--once");
    Str reply = {0};
    int code = run_daemon_cmd(ac, av, is_start, once, json, &reply);
    if (code == -10) {
        str_free(&reply);
        return EXIT_FAIL;
    }
    if (reply.n)
        print(reply.p, code != EXIT_OK && !json);
    str_free(&reply);
    return code;
}
