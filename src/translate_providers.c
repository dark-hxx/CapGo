/* Official text-only translation services. Request order is independent of image layout. */
#include "translate.h"
#include "translate_offline.h"
#include "module_archive.h"
#include "http.h"
#include "json.h"

const WCHAR *tr_provider_url(int type)
{
    if (type == TR_AZURE) return L"https://api.cognitive.microsofttranslator.com/translate";
    if (type == TR_YOUDAO) return L"https://openapi.youdao.com/api";
    return L"https://fanyi-api.baidu.com/api/trans/vip/translate";
}

static const WCHAR *language(int type, const WCHAR *code)
{
    static const struct { const WCHAR *code, *azure, *youdao, *baidu; } map[] = {
        {L"zh-CN", L"zh-Hans", L"zh-CHS", L"zh"}, {L"zh-TW", L"zh-Hant", L"zh-CHT", L"cht"},
        {L"ja", L"ja", L"ja", L"jp"}, {L"ko", L"ko", L"ko", L"kor"},
        {L"fr", L"fr", L"fr", L"fra"}, {L"es", L"es", L"es", L"spa"}
    };
    for (int i = 0; i < COUNTOF(map); i++)
        if (arg_eq(code, map[i].code)) return type == TR_AZURE ? map[i].azure : type == TR_YOUDAO ? map[i].youdao : map[i].baidu;
    return code;
}

static void erase(Str *s)
{
    if (s->p) SecureZeroMemory(s->p, s->cap * sizeof(WCHAR));
    str_free(s);
}

static bool sign_text(const Str *input, bool sha256, WCHAR *hex)
{
    int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, input->p, input->n, NULL, 0, NULL, NULL);
    BYTE *data = bytes ? mem_alloc(bytes) : NULL, digest[32];
    if (!data) return false;
    bool ok = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, input->p, input->n, (char *)data, bytes, NULL, NULL) == bytes;
    if (ok && sha256) module_sha256(data, bytes, digest);
    else if (ok) ok = win_md5(data, bytes, digest);
    SecureZeroMemory(data, bytes); mem_free(data);
    if (ok) {
        const WCHAR *digits = L"0123456789abcdef";
        int length = sha256 ? 32 : 16;
        for (int i = 0; i < length; i++) {
            hex[2*i] = digits[digest[i] >> 4];
            hex[2*i+1] = digits[digest[i] & 15];
        }
        hex[2*length] = 0;
    }
    return ok;
}

static void youdao_input(Str *input, const WCHAR *q)
{
    int length = 0, prefix = 0, suffix[10] = {0};
    for (int i = 0; q[i];) {
        suffix[length % 10] = i;
        i += IS_HIGH_SURROGATE(q[i]) && IS_LOW_SURROGATE(q[i+1]) ? 2 : 1;
        if (++length == 10) prefix = i;
    }
    if (length <= 20) { str_add(input, q); return; }
    str_addn(input, q, prefix); str_addf(input, L"%d", length); str_add(input, q + suffix[length % 10]);
}

static bool signed_form(const TrService *s, const WCHAR *q, const WCHAR *from, const WCHAR *to,
                        const WCHAR *key, Str *body)
{
    static LONG sequence;
    FILETIME now; GetSystemTimePreciseAsFileTime(&now);
    ULARGE_INTEGER tick = {.LowPart = now.dwLowDateTime, .HighPart = now.dwHighDateTime};
    WCHAR salt[64], timestamp[24], hex[65];
    wsprintfW(salt, L"%08x%08x%08x%08x", tick.HighPart, tick.LowPart, GetCurrentProcessId(), InterlockedIncrement(&sequence));
    wsprintfW(timestamp, L"%u", (DWORD)(tick.QuadPart / 10000000 - 11644473600ULL));
    bool youdao = s->type == TR_YOUDAO;
    Str input = {0}; str_add(&input, s->account);
    if (youdao) youdao_input(&input, q); else str_add(&input, q);
    str_add(&input, salt); if (youdao) str_add(&input, timestamp);
    str_add(&input, key);
    bool ok = sign_text(&input, youdao, hex); erase(&input);
    if (!ok) return false;
    str_add(body, L"q="); tr_encode_url(body, q);
    str_add(body, L"&from="); tr_encode_url(body, from);
    str_add(body, L"&to="); tr_encode_url(body, to);
    str_add(body, youdao ? L"&appKey=" : L"&appid="); tr_encode_url(body, s->account);
    str_addf(body, L"&salt=%s&sign=%s", salt, hex);
    if (youdao) str_addf(body, L"&strict=true&signType=v3&curtime=%s", timestamp);
    return true;
}

static int unpack(const Json *j, int type, int count, TrResult *out)
{
    if (type == TR_AZURE) {
        if (j->v[0].type != JSON_ARRAY || j->v[0].count != count) return TR_JSON;
        for (int i = 0; i < count; i++) {
            WCHAR path[68]; wsprintfW(path, L"/%d/translations/0/text", i);
            if (!json_string(j, json_pointer(j, path), &out[i].text) || !out[i].text.n) return TR_JSON;
        }
        return TR_OK;
    }
    bool youdao = type == TR_YOUDAO;
    if (youdao) {
        Str status = {0};
        bool ok = json_string(j, json_pointer(j, L"/errorCode"), &status) && arg_eq(status.p, L"0");
        str_free(&status);
        if (!ok) return TR_STATUS;
    } else if (json_pointer(j, L"/error_code") >= 0) return TR_STATUS;
    int list = json_pointer(j, youdao ? L"/translation" : L"/trans_result");
    if (list < 0 || j->v[list].type != JSON_ARRAY || !j->v[list].count) return TR_JSON;
    for (int i = 0; i < j->v[list].count; i++) {
        WCHAR path[64]; wsprintfW(path, youdao ? L"/translation/%d" : L"/trans_result/%d/dst", i);
        if (i) str_add(&out->text, L"\r\n");
        if (!json_string(j, json_pointer(j, path), &out->text)) return TR_JSON;
    }
    return out->text.n ? TR_OK : TR_EMPTY;
}

static int official_request(const TrService *s, const WCHAR **texts, int count, const WCHAR *source,
                            const WCHAR *target, HANDLE cancel, TrResult *out)
{
    Str url = {0}, headers = {0}, body = {0}, key = {0}, response = {0};
    Json reply = {0};
    int code = TR_SECRET;
    if (!tr_get_secret(s, &key) || !key.n || wcschr(key.p, '\r') || wcschr(key.p, '\n')) goto done;
    const WCHAR *from = language(s->type, source), *to = language(s->type, target);
    str_add(&url, tr_provider_url(s->type));
    if (s->type == TR_AZURE) {
        str_add(&url, L"?api-version=3.0&to="); tr_encode_url(&url, to);
        if (!arg_eq(from, L"auto")) { str_add(&url, L"&from="); tr_encode_url(&url, from); }
        str_add(&headers, L"Content-Type: application/json\r\nOcp-Apim-Subscription-Key: ");
        str_add(&headers, key.p); str_add(&headers, L"\r\n");
        if (*s->account) str_addf(&headers, L"Ocp-Apim-Subscription-Region: %s\r\n", s->account);
        str_add(&body, L"[");
        for (int i = 0; i < count; i++) {
            if (i) str_add(&body, L",");
            str_add(&body, L"{\"Text\":"); str_add_json(&body, texts[i]); str_add(&body, L"}");
        }
        str_add(&body, L"]");
    } else {
        if (s->type == TR_BAIDU && WideCharToMultiByte(CP_UTF8, 0, *texts, -1, NULL, 0, NULL, NULL) > 6001) {
            code = TR_LIMIT; goto done;
        }
        str_add(&headers, L"Content-Type: application/x-www-form-urlencoded; charset=utf-8\r\n");
        if (!signed_form(s, *texts, from, to, key.p, &body)) goto done;
    }
    if (!http_text(url.p, L"POST", headers.p, body.p, s->timeout * 1000, cancel, &response, &out->status, &out->error))
        code = out->error == ERROR_CANCELLED ? TR_CANCEL : out->error == ERROR_FILE_TOO_LARGE ? TR_LIMIT : TR_NETWORK;
    else if (out->status < 200 || out->status >= 300) code = TR_STATUS;
    else code = response.p && json_parse(&reply, response.p) ? unpack(&reply, s->type, count, out) : TR_JSON;
done:
    erase(&key); erase(&headers); str_free(&body); str_free(&response); str_free(&url); json_free(&reply);
    return code;
}

typedef struct {
    const TrService *service; const WCHAR **texts, *source, *target;
    int count; volatile LONG next, failed; HANDLE cancel; TrResult *out;
} IndexWork;

static DWORD WINAPI index_worker(void *arg)
{
    IndexWork *w = arg;
    while (!InterlockedCompareExchange(&w->failed, 0, 0)) {
        int at = InterlockedIncrement(&w->next) - 1;
        if (at >= w->count) break;
        tr_run(w->service, w->texts[at], w->source, w->target, w->cancel, &w->out[at]);
        if (w->out[at].code != TR_OK) InterlockedExchange(&w->failed, 1);
    }
    return 0;
}

void tr_picture_batch(const TrService *s, const WCHAR **texts, int count, const WCHAR *source,
                      const WCHAR *target, HANDLE cancel, TrResult *out)
{
    if (!count) return;
    if (s->type == TR_OFFLINE) { tr_offline_batch(texts, count, source, target, s->timeout, cancel, out); return; }
    if (s->id == TR_INDEX_ID && count > 1) {
        IndexWork work = {s, texts, source, target, count, 0, 0, cancel, out};
        HANDLE worker = CreateThread(NULL, 0, index_worker, &work, 0, NULL);
        index_worker(&work);
        if (worker) { WaitForSingleObject(worker, INFINITE); CloseHandle(worker); }
        return;
    }
    bool official = s->type >= TR_AZURE && s->type <= TR_BAIDU;
    if (official && !tr_validate(s)) { out->code = TR_CONFIG; return; }
    for (int i = 0; i < count;) {
        int group = 1, length = lstrlenW(texts[i]);
        if (WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) { out[i].code = TR_CANCEL; break; }
        if (length > TR_TEXT_LIMIT || (s->type == TR_AZURE && length > 5000)) { out[i].code = TR_LIMIT; break; }
        if (s->type == TR_AZURE) while (i + group < count && group < 25) {
            int more = lstrlenW(texts[i + group]);
            if (length + more > 5000) break;
            length += more; group++;
        }
        if (official) out[i].code = official_request(s, texts+i, group, source, target, cancel, out+i);
        else tr_run(s, texts[i], source, target, cancel, &out[i]);
        if (out[i].code != TR_OK) break;
        i += group;
    }
}
