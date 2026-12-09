/* Console translation shares the provider engine, without starting the daemon. */
#include "translate.h"
#include "translate_offline.h"
#include "lang.h"

static HANDLE cancel_event;
static SRWLOCK cancel_lock = SRWLOCK_INIT;
static BOOL WINAPI control_handler(DWORD type)
{
    if (type != CTRL_C_EVENT && type != CTRL_BREAK_EVENT) return FALSE;
    AcquireSRWLockShared(&cancel_lock);
    if (cancel_event) SetEvent(cancel_event);
    ReleaseSRWLockShared(&cancel_lock);
    return TRUE;
}

static bool language_code(const WCHAR *s, bool source)
{
    int n = lstrlenW(s);
    if (!n || n >= 32 || (!source && arg_eq(s, L"auto"))) return false;
    for (int i = 0; i < n; i++)
        if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') ||
              (i && ((s[i] >= '0' && s[i] <= '9') || s[i] == '-' || s[i] == '_')))) return false;
    return true;
}

static int failure(Str *out, bool json, int exit_code, const WCHAR *kind, const WCHAR *message)
{
    if (json) {
        str_add(out, L"{\"ok\":false,\"error\":"); str_add_json(out, kind);
        str_add(out, L",\"message\":"); str_add_json(out, message); str_add(out, L"}\n");
    } else { str_add(out, message); str_add(out, L"\n"); }
    return exit_code;
}

/* Redirected input is UTF-8. Poll pipes so Ctrl+C can interrupt an idle producer. */
static int read_utf8(HANDLE input, HANDLE cancel, DWORD deadline, Str *text)
{
    DWORD type = GetFileType(input);
    if (type != FILE_TYPE_PIPE && type != FILE_TYPE_DISK) return EXIT_USAGE;
    int cap = TR_TEXT_LIMIT * 4 + 4, n = 0, code = EXIT_OK;
    char *bytes = mem_alloc(cap);
    if (!bytes) return EXIT_FAIL;
    for (;;) {
        if (WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) { code = EXIT_CANCELLED; break; }
        if (deadline && (LONG)(GetTickCount() - deadline) >= 0) { code = EXIT_FAIL; break; }
        DWORD available = 4096, got = 0;
        if (type == FILE_TYPE_PIPE) {
            if (!PeekNamedPipe(input, NULL, 0, NULL, &available, NULL)) {
                if (GetLastError() != ERROR_BROKEN_PIPE) code = EXIT_FAIL;
                break;
            }
            if (!available) { WaitForSingleObject(cancel, 20); continue; }
        }
        if (n == cap) { code = EXIT_USAGE; break; }
        if (!ReadFile(input, bytes + n, MINI((DWORD)(cap - n), available), &got, NULL)) {
            if (GetLastError() != ERROR_BROKEN_PIPE) code = EXIT_FAIL;
            break;
        }
        if (!got) break;
        n += got;
    }
    if (code == EXIT_OK) {
        int skip = n >= 3 && (BYTE)bytes[0] == 0xef && (BYTE)bytes[1] == 0xbb && (BYTE)bytes[2] == 0xbf ? 3 : 0;
        int count = n > skip ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes + skip, n - skip, NULL, 0) : 0;
        if (n == skip) code = EXIT_NOTHING;
        else if (!count || count > TR_TEXT_LIMIT) code = EXIT_USAGE;
        else {
            WCHAR *wide = mem_alloc((count + 1) * sizeof(WCHAR));
            if (!wide) code = EXIT_FAIL;
            else {
                MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes + skip, n - skip, wide, count);
                /* Embedded NUL cannot be represented by the provider's text contract. */
                for (int i = 0; i < count; i++) if (!wide[i]) code = EXIT_USAGE;
                if (code == EXIT_OK) {
                    str_addn(text, wide, count);
                    if (text->n != count) code = EXIT_FAIL;
                }
                mem_free(wide);
            }
        }
    }
    mem_free(bytes); return code;
}

/* Reuse the existing image OCR helper; only this child may be stopped on cancellation. */
static int read_image(const WCHAR *path, HANDLE cancel, Str *text)
{
    WCHAR exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, exe, COUNTOF(exe));
    WCHAR *dot = n && n < COUNTOF(exe) ? wcsrchr(exe, L'.') : NULL;
    if (!dot || dot - exe + 4 >= COUNTOF(exe)) return EXIT_FAIL;
    lstrcpyW(dot, L".exe");
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE input = NULL, output = NULL;
    if (!CreatePipe(&input, &output, &sa, 0)) return EXIT_FAIL;
    if (!SetHandleInformation(input, HANDLE_FLAG_INHERIT, 0)) {
        CloseHandle(input); CloseHandle(output); return EXIT_FAIL;
    }
    HANDLE null = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    Str cmd = {0}; str_add_quoted(&cmd, exe); str_add(&cmd, L" --ocr-file "); str_add_quoted(&cmd, path);
    STARTUPINFOW si = {sizeof si}; si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = null; si.hStdOutput = output; si.hStdError = null;
    PROCESS_INFORMATION pi = {0}; HANDLE inherited[] = {output, null};
    bool ok = null != INVALID_HANDLE_VALUE && cmd.p && spawn_inheriting(exe, cmd.p, &si, inherited, 2, &pi);
    CloseHandle(output); if (null != INVALID_HANDLE_VALUE) CloseHandle(null); str_free(&cmd);
    int code = EXIT_FAIL;
    if (ok) {
        DWORD deadline = GetTickCount() + 120000;
        code = read_utf8(input, cancel, deadline, text);
        HANDLE waits[] = {cancel, pi.hProcess};
        LONG remaining = (LONG)(deadline - GetTickCount());
        DWORD wait = code == EXIT_OK || code == EXIT_NOTHING ?
            WaitForMultipleObjects(2, waits, FALSE, MAXI(0, remaining)) : WAIT_FAILED;
        DWORD result = EXIT_FAIL;
        if (wait == WAIT_OBJECT_0) code = EXIT_CANCELLED;
        else if (wait != WAIT_OBJECT_0 + 1 || !GetExitCodeProcess(pi.hProcess, &result))
            code = code == EXIT_OK || code == EXIT_NOTHING ? EXIT_FAIL : code;
        else if (result == EXIT_NOTHING) code = EXIT_NOTHING;
        else if (result != EXIT_OK) code = EXIT_FAIL;
        if (WaitForSingleObject(pi.hProcess, 0) != WAIT_OBJECT_0) {
            TerminateProcess(pi.hProcess, EXIT_CANCELLED); WaitForSingleObject(pi.hProcess, 5000);
        }
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
    CloseHandle(input); return code;
}

int translate_cli(int argc, WCHAR **argv, bool json, Str *out)
{
    const WCHAR *text = NULL, *from = NULL, *to = NULL, *service = NULL, *image = NULL;
    bool clipboard = false, standard = false, list = false, install = false, json_seen = false;
    for (int i = 1; i < argc; i++) {
        const WCHAR **value = NULL;
        if (arg_eq(argv[i], L"--text")) value = &text;
        else if (arg_eq(argv[i], L"--image")) value = &image;
        else if (arg_eq(argv[i], L"--from")) value = &from;
        else if (arg_eq(argv[i], L"--to")) value = &to;
        else if (arg_eq(argv[i], L"--service")) value = &service;
        else if (arg_eq(argv[i], L"--clipboard") && !clipboard) { clipboard = true; continue; }
        else if (arg_eq(argv[i], L"--stdin") && !standard) { standard = true; continue; }
        else if (arg_eq(argv[i], L"--install-offline") && !install) { install = true; continue; }
        else if (arg_eq(argv[i], L"--list") && !list) { list = true; continue; }
        else if (arg_eq(argv[i], L"--json") && !json_seen) { json_seen = true; continue; }
        else goto usage;
        if (*value || ++i >= argc) goto usage;
        *value = argv[i];
    }
    int inputs = (text != NULL) + clipboard + standard + (image != NULL);
    if (list ? (inputs || from || to || service || install) : install ? (inputs || service || !from || !to) : inputs != 1) goto usage;
    if ((from && !language_code(from, true)) || (to && !language_code(to, false))) goto usage;
    int id; WCHAR source[32], target[32];
    tr_preferences(&id, source, target, false);
    if (install) id = TR_OFFLINE_ID;
    if (service && arg_eq(service, L"offline")) id = TR_OFFLINE_ID;
    else if (service) {
        id = 0;
        if (!*service) goto usage;
        for (const WCHAR *p = service; *p; p++) {
            if (*p < '0' || *p > '9' || id > TR_OFFLINE_ID) goto usage;
            id = id * 10 + *p - '0';
        }
        if (id > TR_OFFLINE_ID) goto usage;
    }
    TrService *s = mem_alloc(sizeof *s);
    if (!s) return failure(out, json, EXIT_FAIL, L"memory", T(TR_NETWORK));
    if (list) {
        bool first = true;
        if (json) str_add(out, L"{\"ok\":true,\"services\":[");
        for (int k = 0; k <= TR_OFFLINE_ID; k++) if (tr_load(k, s)) {
            if (json) {
                str_addf(out, L"%s{\"id\":%d,\"name\":", first ? L"" : L",", k);
                str_add_json(out, s->name);
                str_addf(out, L",\"default\":%s}", k == id ? L"true" : L"false");
            } else str_addf(out, L"%d\t%s%s\n", k, s->name, k == id ? L" *" : L"");
            first = false;
        }
        if (json) str_add(out, L"]}\n");
        mem_free(s); return EXIT_OK;
    }
    if (!tr_load(id, s)) { mem_free(s); return failure(out, json, EXIT_FAIL, L"config", T(TR_CONFIG_ERROR)); }
    if (from) lstrcpyW(source, from);
    if (to) lstrcpyW(target, to);
    Str clip = {0};
    HANDLE event = CreateEventW(NULL, TRUE, FALSE, NULL);
    AcquireSRWLockExclusive(&cancel_lock); cancel_event = event; ReleaseSRWLockExclusive(&cancel_lock);
    bool handler = event && SetConsoleCtrlHandler(control_handler, TRUE);
    TrResult r = {0};
    int input_code = EXIT_OK;
    if (handler) {
        if (clipboard) input_code = tr_clipboard(&clip);
        else if (standard) input_code = read_utf8(GetStdHandle(STD_INPUT_HANDLE), event, 0, &clip);
        else if (image) input_code = read_image(image, event, &clip);
        if (install) tr_offline_install(source, target, event, &r);
        else if (input_code == EXIT_OK) tr_run(s, text ? text : clip.p, source, target, event, &r);
    }
    else r.code = TR_NETWORK;
    if (handler) SetConsoleCtrlHandler(control_handler, FALSE);
    AcquireSRWLockExclusive(&cancel_lock); cancel_event = NULL; ReleaseSRWLockExclusive(&cancel_lock);
    if (event) CloseHandle(event);
    if (input_code != EXIT_OK) {
        const WCHAR *message = input_code == EXIT_CANCELLED ? T(TR_CANCELLED) : clipboard ? T(TR_CLIP_EMPTY) : T(TR_INPUT_ERROR);
        failure(out, json, input_code, input_code == EXIT_CANCELLED ? L"cancelled" : L"input", message);
        str_free(&clip); mem_free(s); return input_code;
    }
    static const WCHAR *errors[] = {L"", L"cancelled", L"network", L"http", L"json", L"config", L"empty", L"limit", L"secret", L"layout", L"offline_missing", L"offline_language", L"offline_failed", L"offline_install"};
    int code = r.code == TR_OK ? EXIT_OK : r.code == TR_CANCEL ? EXIT_CANCELLED : r.code == TR_EMPTY ? EXIT_NOTHING : EXIT_FAIL;
    if (r.code != TR_OK) {
        Str message = {0}; str_add(&message, tr_error(r.code));
        if (r.error) str_addf(&message, L" (%u)", r.error);
        else if (r.status) str_addf(&message, L" (HTTP %u)", r.status);
        failure(out, json, code, errors[r.code], message.p);
        str_free(&message);
    }
    else if (install) {
        str_add(out, json ? L"{\"ok\":true,\"installed\":true}\n" : T(TR_OFFLINE_INSTALLED));
    } else if (json) {
        str_addf(out, L"{\"ok\":true,\"service\":%d,\"source\":", id); str_add_json(out, source);
        str_add(out, L",\"target\":"); str_add_json(out, target);
        str_add(out, L",\"text\":"); str_add_json(out, r.text.p);
        str_add(out, L",\"elapsed_ms\":"); str_add_ms(out, r.ms); str_add(out, L"}\n");
    } else { str_add(out, r.text.p); str_add(out, L"\n"); }
    str_free(&r.text); str_free(&clip); mem_free(s); return code;
usage:
    return failure(out, json, EXIT_USAGE, L"usage", T(TR_USAGE));
}
