/* WinHTTP is loaded only by helpers that need networking. */
#include "http.h"

#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif

typedef HINTERNET(WINAPI *PFN_Open)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD);
typedef HINTERNET(WINAPI *PFN_Connect)(HINTERNET, LPCWSTR, INTERNET_PORT, DWORD);
typedef HINTERNET(WINAPI *PFN_OpenRequest)(HINTERNET, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR *, DWORD);
typedef BOOL(WINAPI *PFN_SetOption)(HINTERNET, DWORD, LPVOID, DWORD);
typedef BOOL(WINAPI *PFN_SetTimeouts)(HINTERNET, int, int, int, int);
typedef BOOL(WINAPI *PFN_Send)(HINTERNET, LPCWSTR, DWORD, LPVOID, DWORD, DWORD, DWORD_PTR);
typedef BOOL(WINAPI *PFN_Receive)(HINTERNET, LPVOID);
typedef BOOL(WINAPI *PFN_QueryHeaders)(HINTERNET, DWORD, LPCWSTR, LPVOID, LPDWORD, LPDWORD);
typedef BOOL(WINAPI *PFN_ReadData)(HINTERNET, LPVOID, DWORD, LPDWORD);
typedef BOOL(WINAPI *PFN_Close)(HINTERNET);

static struct {
    PFN_Open open;
    PFN_Connect connect;
    PFN_OpenRequest request;
    PFN_SetOption set_option;
    PFN_SetTimeouts timeouts;
    PFN_Send send;
    PFN_Receive receive;
    PFN_QueryHeaders headers;
    PFN_ReadData read;
    PFN_Close close;
    BOOL (WINAPI *crack)(LPCWSTR, DWORD, DWORD, LPURL_COMPONENTS);
    WINHTTP_STATUS_CALLBACK (WINAPI *callback)(HINTERNET, WINHTTP_STATUS_CALLBACK, DWORD, DWORD_PTR);
} WH;

static BOOL CALLBACK load_http(PINIT_ONCE once, void *parameter, void **context)
{
    /* from System32: by name alone the program's folder is searched first */
    HMODULE h = LoadLibraryExW(L"winhttp.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!h)
        return false;
#define GET(field, name) WH.field = (void *)GetProcAddress(h, name)
    GET(open, "WinHttpOpen");
    GET(connect, "WinHttpConnect");
    GET(request, "WinHttpOpenRequest");
    GET(set_option, "WinHttpSetOption");
    GET(timeouts, "WinHttpSetTimeouts");
    GET(send, "WinHttpSendRequest");
    GET(receive, "WinHttpReceiveResponse");
    GET(headers, "WinHttpQueryHeaders");
    GET(read, "WinHttpReadData");
    GET(crack, "WinHttpCrackUrl");
    GET(callback, "WinHttpSetStatusCallback");
#undef GET
    PFN_Close close = (PFN_Close)(void *)GetProcAddress(h, "WinHttpCloseHandle");
    if (!WH.open || !WH.connect || !WH.request || !WH.set_option || !WH.timeouts || !WH.send || !WH.receive ||
        !WH.headers || !WH.read || !WH.crack || !WH.callback || !close) {
        FreeLibrary(h);
        return false;
    }
    WH.close = close;
    return true;
}

bool http_init(void)
{
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    return InitOnceExecuteOnce(&once, load_http, NULL, NULL) != 0;
}

void http_close(Http *h)
{
    if (h->r) WH.close(h->r);
    if (h->c) WH.close(h->c);
    if (h->s) WH.close(h->s);
    memset(h, 0, sizeof *h);
}

/* headers: more request headers, each ending in CR LF, or NULL */
bool http_get(Http *h, const WCHAR *host, const WCHAR *path, const WCHAR *headers, bool follow, DWORD *status)
{
    memset(h, 0, sizeof *h);
    *status = 0;
    const WCHAR *ua = L"CapGo/" CAPGO_VERSION;
    h->s = WH.open(ua, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!h->s) /* before Windows 8.1 */
        h->s = WH.open(ua, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!h->s)
        return false;
    WH.timeouts(h->s, 8000, 8000, 15000, 15000);
    h->c = WH.connect(h->s, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (h->c)
        h->r = WH.request(h->c, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!h->r)
        return false;
    if (!follow) {
        DWORD f = WINHTTP_DISABLE_REDIRECTS;
        WH.set_option(h->r, WINHTTP_OPTION_DISABLE_FEATURE, &f, sizeof f);
    }
    if (!WH.send(h->r, headers, headers ? (DWORD)-1 : 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WH.receive(h->r, NULL))
        return false;
    DWORD sz = sizeof *status;
    return WH.headers(h->r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, status,
                      &sz, WINHTTP_NO_HEADER_INDEX) != 0;
}

BOOL http_read(HINTERNET h, void *buf, DWORD cap, DWORD *got) { return WH.read(h, buf, cap, got); }
BOOL http_query(HINTERNET h, DWORD info, const WCHAR *name, void *buf, DWORD *size, DWORD *index)
{
    return WH.headers(h, info, name, buf, size, index);
}

typedef struct {
    HANDLE ready, closed;
    DWORD error, count;
} Async;

static void CALLBACK http_callback(HINTERNET h, DWORD_PTR context, DWORD status, void *info, DWORD length)
{
    Async *a = (Async *)context;
    if (!a) return;
    if (status == WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING) { SetEvent(a->closed); return; }
    if (status == WINHTTP_CALLBACK_STATUS_REQUEST_ERROR) {
        a->error = ((WINHTTP_ASYNC_RESULT *)info)->dwError;
    } else if (status == WINHTTP_CALLBACK_STATUS_READ_COMPLETE) {
        a->count = length;
    } else if (status != WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE && status != WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE) {
        return;
    }
    SetEvent(a->ready);
}

static bool http_wait(Async *a, HANDLE cancel, ULONGLONG until, DWORD *error)
{
    ULONGLONG now = GetTickCount64();
    HANDLE events[2] = {cancel, a->ready};
    DWORD n = WaitForMultipleObjects(2, events, FALSE, now < until ? (DWORD)(until - now) : 0);
    *error = n == WAIT_OBJECT_0 ? ERROR_CANCELLED : n == WAIT_TIMEOUT ? ERROR_TIMEOUT
           : n == WAIT_OBJECT_0 + 1 ? a->error : GetLastError();
    return n == WAIT_OBJECT_0 + 1 && !*error;
}

bool http_url_allowed(const WCHAR *url)
{
    if (!url || !http_init()) return false;
    for (const WCHAR *p = url; *p; p++) if (*p <= 32 || *p == '#') return false;
    URL_COMPONENTS u = {sizeof u};
    u.dwHostNameLength = u.dwUserNameLength = u.dwPasswordLength = (DWORD)-1;
    if (!WH.crack(url, 0, 0, &u) || !u.dwHostNameLength || u.dwUserNameLength || u.dwPasswordLength) return false;
    if (u.nScheme == INTERNET_SCHEME_HTTPS) return true;
    if (u.nScheme != INTERNET_SCHEME_HTTP) return false;
    const WCHAR *local[] = {L"localhost", L"127.0.0.1", L"[::1]", L"::1"};
    for (int i = 0; i < COUNTOF(local); i++)
        if (CompareStringOrdinal(u.lpszHostName, u.dwHostNameLength, local[i], -1, TRUE) == CSTR_EQUAL) return true;
    return false;
}

static bool http_response(const WCHAR *url, const WCHAR *method, const WCHAR *headers, const WCHAR *body,
               int timeout_ms, HANDLE cancel, Str *response, DWORD *status, DWORD *error,
               uint8_t **binary, DWORD *binary_size, DWORD limit)
{
    *status = 0;
    *error = ERROR_INVALID_PARAMETER;
    if (!http_url_allowed(url)) return false;
    URL_COMPONENTS u = {sizeof u};
    u.dwHostNameLength = u.dwUrlPathLength = u.dwExtraInfoLength = u.dwUserNameLength = u.dwPasswordLength = (DWORD)-1;
    if (!WH.crack(url, 0, 0, &u)) return false;
    WCHAR *host = wcs_dup(u.lpszHostName, u.dwHostNameLength);
    Str path = {0};
    str_addn(&path, u.lpszUrlPath, u.dwUrlPathLength);
    if (!path.n) str_add(&path, L"/");
    str_addn(&path, u.lpszExtraInfo, u.dwExtraInfoLength);
    bool secure = u.nScheme == INTERNET_SCHEME_HTTPS;
    bool local = host && (arg_eq(host, L"localhost") || arg_eq(host, L"127.0.0.1") || arg_eq(host, L"[::1]") || arg_eq(host, L"::1"));
    if (!host || !path.p) {
        mem_free(host); str_free(&path); return false;
    }
    Http h = {0};
    Async a = {CreateEventW(NULL, FALSE, FALSE, NULL), CreateEventW(NULL, TRUE, FALSE, NULL), 0, 0};
    bool ok = false, registered = false;
    char *payload = NULL, *bytes = NULL;
    DWORD total = 0;
    enum { BLOCK = 65536 };
    if (binary) bytes = mem_alloc(limit);
    char *block = mem_alloc(BLOCK);
    int size = body ? WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, body, -1, NULL, 0, NULL, NULL) : 0;
    if (body && size) {
        payload = mem_alloc(size);
        if (payload) WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, body, -1, payload, size, NULL, NULL);
    }
    *error = ERROR_NOT_ENOUGH_MEMORY;
    if (!a.ready || !a.closed || !block || (binary && !bytes) || (body && (!size || !payload))) goto done;
    ULONGLONG until = GetTickCount64() + timeout_ms;
    h.s = WH.open(L"CapGo/" CAPGO_VERSION, local ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                  NULL, NULL, WINHTTP_FLAG_ASYNC);
    if (!h.s) goto failed;
    WH.timeouts(h.s, timeout_ms, timeout_ms, timeout_ms, timeout_ms);
    h.c = WH.connect(h.s, host, u.nPort, 0);
    if (h.c) h.r = WH.request(h.c, method, path.p, NULL, NULL, NULL, secure ? WINHTTP_FLAG_SECURE : 0);
    if (!h.r) goto failed;
    DWORD disable = (binary ? 0 : WINHTTP_DISABLE_REDIRECTS) | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!WH.set_option(h.r, WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof disable)) goto failed;
    DWORD_PTR context = (DWORD_PTR)&a;
    if (!WH.set_option(h.r, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof context)) goto failed;
    if (WH.callback(h.r, http_callback, WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES, 0)
        == WINHTTP_INVALID_STATUS_CALLBACK) goto failed;
    registered = true;
    if (WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) { *error = ERROR_CANCELLED; goto done; }
    if (!WH.send(h.r, headers, headers ? (DWORD)-1 : 0, payload, size ? size - 1 : 0, size ? size - 1 : 0, context)) goto failed;
    if (!http_wait(&a, cancel, until, error)) goto done;
    if (!WH.receive(h.r, NULL)) goto failed;
    if (!http_wait(&a, cancel, until, error)) goto done;
    DWORD sz = sizeof *status;
    if (!WH.headers(h.r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, status, &sz, NULL)) goto failed;
    if (binary && *status != 200) { *error = ERROR_WINHTTP_INVALID_SERVER_RESPONSE; goto done; }
    for (;;) {
        if (!WH.read(h.r, block, BLOCK, NULL)) goto failed;
        if (!http_wait(&a, cancel, until, error)) goto done;
        if (!a.count) break;
        if (a.count > limit - total) { *error = ERROR_FILE_TOO_LARGE; goto done; }
        char *grown = binary ? bytes : mem_grow(bytes, total + a.count);
        if (!grown) { *error = ERROR_NOT_ENOUGH_MEMORY; goto done; }
        bytes = grown;
        memcpy(bytes + total, block, a.count);
        total += a.count;
    }
    if (binary) { *binary = (uint8_t *)bytes; *binary_size = total; bytes = NULL; *error = 0; ok = true; goto done; }
    int chars = total ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, total, NULL, 0) : 0;
    if (total && !chars) { *error = ERROR_NO_UNICODE_TRANSLATION; goto done; }
    WCHAR *wide = mem_alloc(((size_t)chars + 1) * sizeof(WCHAR));
    if (!wide) { *error = ERROR_NOT_ENOUGH_MEMORY; goto done; }
    if (chars) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, total, wide, chars);
    str_addn(response, wide, chars);
    mem_free(wide);
    *error = 0;
    ok = true;
    goto done;
failed:
    *error = GetLastError();
done:
    if (h.r) {
        WH.close(h.r); h.r = NULL;
        /* The context and read/send buffers remain alive until the final notification. */
        if (registered) WaitForSingleObject(a.closed, INFINITE);
    }
    http_close(&h);
    if (a.ready) CloseHandle(a.ready);
    if (a.closed) CloseHandle(a.closed);
    mem_free(payload); mem_free(block); mem_free(bytes); mem_free(host); str_free(&path);
    return ok;
}


bool http_text(const WCHAR *url, const WCHAR *method, const WCHAR *headers, const WCHAR *body,
               int timeout_ms, HANDLE cancel, Str *response, DWORD *status, DWORD *error)
{
    return http_response(url, method, headers, body, timeout_ms, cancel, response, status, error, NULL, NULL, 2 * 1024 * 1024);
}
bool http_binary(const WCHAR *url, DWORD limit, HANDLE cancel, uint8_t **data, DWORD *size, DWORD *error)
{
    DWORD status;
    *data = NULL; *size = 0;
    return http_response(url, L"GET", NULL, NULL, 300000, cancel, NULL, &status, error, data, size, limit);
}
