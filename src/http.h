/* Shared WinHTTP transport. The caller owns every returned buffer and handle. */
#pragma once
#include "common.h"
#include <winhttp.h>
typedef struct { HINTERNET s, c, r; } Http;
bool http_init(void);
bool http_url_allowed(const WCHAR *url);
bool http_get(Http *h, const WCHAR *host, const WCHAR *path, const WCHAR *headers, bool follow, DWORD *status);
void http_close(Http *h);
BOOL http_read(HINTERNET h, void *buf, DWORD cap, DWORD *got);
BOOL http_query(HINTERNET h, DWORD info, const WCHAR *name, void *buf, DWORD *size, DWORD *index);
/* Bounded UTF-8 response; no redirects or ambient authentication. cancel is an event.
 * HTTPS, or HTTP to a literal loopback address only. error is a Win32 error code. */
bool http_text(const WCHAR *url, const WCHAR *method, const WCHAR *headers, const WCHAR *body,
               int timeout_ms, HANDLE cancel, Str *response, DWORD *status, DWORD *error);

/* Fixed module downloads: caller verifies size/hash; redirects permitted, no authentication. */
bool http_binary(const WCHAR *url, DWORD limit, HANDLE cancel, uint8_t **data, DWORD *size, DWORD *error);
