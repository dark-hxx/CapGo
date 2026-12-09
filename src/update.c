/* Update check: GitHub answers /releases/latest with a redirect to
 * /releases/tag/<newest tag>, so one request without following redirects gives
 * the newest version: no API, no JSON, no rate limit worries. The installer is
 * then at /releases/download/<tag>/CapGo_win_setup_amd64.exe.
 * WinHTTP is loaded on demand and uses the system proxy settings. */
#include "update.h"
#include "http.h"

/* ---- versions ------------------------------------------------------------------- */

static void version_parse(const WCHAR *s, int v[3])
{
    v[0] = v[1] = v[2] = 0;
    if (*s == L'v' || *s == L'V')
        s++;
    for (int i = 0; i < 3; i++) {
        while (*s >= L'0' && *s <= L'9' && v[i] < 100000)
            v[i] = v[i] * 10 + (*s++ - L'0');
        if (*s != L'.')
            break;
        s++;
    }
}

int version_cmp(const WCHAR *a, const WCHAR *b)
{
    int x[3], y[3];
    version_parse(a, x);
    version_parse(b, y);
    for (int i = 0; i < 3; i++)
        if (x[i] != y[i])
            return x[i] < y[i] ? -1 : 1;
    return 0;
}

static bool tag_char_ok(WCHAR c)
{
    return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || c == L'.' ||
           c == L'-' || c == L'_';
}

/* ---- check ------------------------------------------------------------------------- */

void update_check(UpdateResult *r)
{
    memset(r, 0, sizeof *r);
    r->state = UPD_ERROR;
    if (!http_init())
        return;
    Http h;
    DWORD status;
    if (http_get(&h, UPDATE_HOST, UPDATE_REPO L"/releases/latest", NULL, false, &status)) {
        if (status >= 300 && status < 400) {
            WCHAR loc[1024];
            DWORD sz = sizeof loc;
            if (http_query(h.r, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, loc, &sz, WINHTTP_NO_HEADER_INDEX)) {
                const WCHAR *t = wcsstr(loc, L"/releases/tag/");
                if (t) {
                    t += 14;
                    int n = 0;
                    while (n < COUNTOF(r->tag) - 1 && tag_char_ok(t[n]))
                        n++;
                    memcpy(r->tag, t, (size_t)n * sizeof(WCHAR));
                    r->tag[n] = 0;
                    if (n > 0)
                        r->state = version_cmp(r->tag, CAPGO_VERSION) > 0 ? UPD_NEWER : UPD_LATEST;
                } else {
                    r->state = UPD_NONE; /* sent to /releases: nothing published yet */
                }
            }
        } else if (status == 404) {
            r->state = UPD_NONE;
        }
    }
    http_close(&h);
}

/* ---- download ----------------------------------------------------------------------- */

bool update_download(const WCHAR *tag, WCHAR *path, int cap, void (*progress)(int, void *), void *ctx)
{
    for (const WCHAR *p = tag; *p; p++)
        if (!tag_char_ok(*p))
            return false;
    if (!*tag || !http_init())
        return false;
    WCHAR tmp[MAX_PATH], part[MAX_PATH + 8], url[256];
    DWORD n = GetTempPathW(MAX_PATH, tmp);
    if (!n || n + lstrlenW(SETUP_FILE) + 8 >= MAX_PATH || cap < MAX_PATH)
        return false;
    wsprintfW(path, L"%s%s", tmp, SETUP_FILE);
    wsprintfW(part, L"%s.part", path);
    wsprintfW(url, L"%s/releases/download/%s/%s", UPDATE_REPO, tag, SETUP_FILE);

    Http h;
    DWORD status;
    bool ok = false;
    if (http_get(&h, UPDATE_HOST, url, NULL, true, &status) && status == 200) {
        DWORD len = 0, sz = sizeof len;
        if (!http_query(h.r, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &len,
                        &sz, WINHTTP_NO_HEADER_INDEX))
            len = 0;
        enum { BUF = 64 * 1024 };
        BYTE *buf = mem_alloc(BUF); /* on the heap: a static buffer would sit in the exe's data */
        HANDLE f = buf ? CreateFileW(part, GENERIC_WRITE | DELETE, FILE_SHARE_DELETE, NULL, CREATE_ALWAYS,
                                     FILE_ATTRIBUTE_NORMAL, NULL)
                       : INVALID_HANDLE_VALUE;
        if (f != INVALID_HANDLE_VALUE) {
            /* delete on close, so a cancelled or killed download leaves nothing in %TEMP% */
            FILE_DISPOSITION_INFO del = {TRUE};
            SetFileInformationByHandle(f, FileDispositionInfo, &del, sizeof del);
            DWORD total = 0, got, w;
            BYTE head[2] = {0, 0};
            ok = true;
            for (;;) {
                if (!http_read(h.r, buf, BUF, &got)) {
                    ok = false;
                    break;
                }
                if (!got)
                    break;
                if (total < 2)
                    memcpy(head + total, buf, MINI(2 - total, got));
                if (!WriteFile(f, buf, got, &w, NULL) || w != got || total + got > 64u * 1024 * 1024) {
                    ok = false;
                    break;
                }
                total += got;
                if (progress)
                    progress(len ? (int)((unsigned long long)total * 100 / len) : -1, ctx);
            }
            /* a Windows executable of plausible size, complete if the size was announced */
            ok = ok && head[0] == 'M' && head[1] == 'Z' && total >= 32 * 1024 && (!len || total == len);
            if (ok) {
                del.DeleteFile = FALSE; /* keep it */
                ok = SetFileInformationByHandle(f, FileDispositionInfo, &del, sizeof del) != 0;
            }
            CloseHandle(f);
            if (ok)
                ok = MoveFileExW(part, path, MOVEFILE_REPLACE_EXISTING) != 0;
            if (!ok)
                DeleteFileW(part);
        }
        mem_free(buf);
    }
    http_close(&h);
    return ok;
}

bool http_fetch(const WCHAR *host, const WCHAR *path, const WCHAR *headers, DWORD *status,
                bool (*sink)(const void *data, DWORD n, void *ctx), void *ctx)
{
    *status = 0;
    if (!http_init())
        return false;
    enum { BUF = 64 * 1024 };
    BYTE *buf = mem_alloc(BUF);
    Http h;
    bool ok = buf && http_get(&h, host, path, headers, true, status) && (*status == 200 || *status == 206);
    for (DWORD got = 0; ok;) {
        ok = http_read(h.r, buf, BUF, &got) != 0;
        if (!ok || !got)
            break; /* failed, or the end */
        if (!sink(buf, got, ctx)) {
            ok = false; /* the caller has enough, or gave up */
            break;
        }
    }
    if (buf)
        http_close(&h);
    mem_free(buf);
    return ok;
}

/* this program's folder, ending in a backslash; 0 when it cannot be told */
static int own_dir(WCHAR *dir)
{
    DWORD n = GetModuleFileNameW(NULL, dir, MAX_PATH);
    if (n >= MAX_PATH)
        n = 0;
    while (n > 0 && dir[n - 1] != L'\\')
        n--;
    dir[n] = 0;
    return (int)n;
}

bool update_installed_copy(void)
{
    WCHAR com[MAX_PATH + 16];
    if (!own_dir(com))
        return false;
    lstrcatW(com, L"CapGo.com");
    return GetFileAttributesW(com) != INVALID_FILE_ATTRIBUTES;
}

void update_setup_cmd(Str *cmd, const WCHAR *setup)
{
    WCHAR arg[MAX_PATH + 8] = L"/D=";
    int n = own_dir(arg + 3);
    str_add_quoted(cmd, setup);
    str_add(cmd, L" /update");
    if (n > 1) {
        arg[3 + n - 1] = 0; /* without the last backslash */
        str_add(cmd, L" ");
        str_add_quoted(cmd, arg);
    }
}

int update_check_main(void)
{
    UpdateResult r;
    update_check(&r);
    if (r.state != UPD_NEWER)
        return EXIT_NOTHING;
    HWND d = ipc_find();
    if (d) {
        WCHAR *argv[2] = {L"_update", r.tag};
        Str reply = {0};
        ipc_call(d, 2, argv, &reply);
        str_free(&reply);
    }
    return EXIT_OK;
}
