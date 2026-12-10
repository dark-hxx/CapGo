/* Isolated protocol and image-layout fixtures. All HTTP goes to the in-process fixture. */
#include "translate_picture.h"
#include "translate_offline.h"
#include "http.h"
#include "json.h"
#include "lang.h"
#include <bcrypt.h>

static LONG calls, peak, active;
static int mode;
static HANDLE overlap;
static bool seen_azure, seen_baidu, seen_youdao;
static WCHAR clipboard_guard[] = L"fixture"; /* synthetic credential only */

static bool field(const WCHAR *body, const WCHAR *name, WCHAR *out, int cap)
{
    int len = lstrlenW(name);
    while (*body) {
        const WCHAR *end = wcschr(body, L'&');
        if (!end) end = body+lstrlenW(body);
        if (end-body > len && CompareStringOrdinal(body,len,name,len,FALSE) == CSTR_EQUAL && body[len] == '=') {
            int n = (int)(end-body)-len-1;
            if (n >= cap) return false;
            memcpy(out,body+len+1,n*sizeof(WCHAR)); out[n] = 0; return true;
        }
        body = *end ? end+1 : end;
    }
    return false;
}

/* Compute an independent expected signature using Windows CNG. The query includes
 * a surrogate pair in the first ten Unicode characters of the Youdao input. */
static bool signature(const WCHAR *body, bool youdao)
{
    WCHAR salt[72], timestamp[28], sign[72];
    if (!field(body,L"salt",salt,COUNTOF(salt)) || !field(body,L"sign",sign,COUNTOF(sign))) return false;
    if (youdao && !field(body,L"curtime",timestamp,COUNTOF(timestamp))) return false;
    Str input = {0}; str_add(&input,L"app123");
    str_add(&input,youdao ? L"🐱12345678925fghijklmno" : L"🐱123456789abcdefghijklmno");
    str_add(&input,salt);
    if (youdao) str_add(&input,timestamp);
    str_add(&input,clipboard_guard);
    BYTE utf8[512], digest[32];
    int n = WideCharToMultiByte(CP_UTF8,0,input.p,input.n,(char *)utf8,sizeof utf8,NULL,NULL);
    str_free(&input);
    BCRYPT_ALG_HANDLE alg = NULL;
    int bytes = youdao ? 32 : 16;
    bool ok = BCryptOpenAlgorithmProvider(&alg,youdao ? BCRYPT_SHA256_ALGORITHM : BCRYPT_MD5_ALGORITHM,NULL,0) >= 0 &&
        BCryptHash(alg,NULL,0,utf8,n,digest,bytes) >= 0;
    if (alg) BCryptCloseAlgorithmProvider(alg,0);
    if (!ok) return false;
    WCHAR expected[65];
    for (int i = 0; i < bytes; i++) wsprintfW(expected+2*i,L"%02x",digest[i]);
    return !lstrcmpW(expected,sign);
}

bool http_text(const WCHAR *url, const WCHAR *method, const WCHAR *headers, const WCHAR *body,
                      int timeout, HANDLE cancel, Str *response, DWORD *status, DWORD *error)
{
    (void)timeout;
    InterlockedIncrement(&calls);
    *status = 200; *error = 0;
    if (mode == 1) { *status = 429; return true; }
    if (mode == 2) { str_add(response,L"[]"); return true; }
    if (mode == 3) { SetEvent(cancel); *error = ERROR_CANCELLED; return false; }
    if (lstrcmpW(method,L"POST")) return false;
    if (mode == 4) {
        Sleep(60); /* controlled per-request latency */
        if (wcsstr(url,L"index-translate")) {
            str_add(response,L"{\"choices\":[{\"message\":{\"content\":\"OK\"}}]}");
        } else {
            Json request = {0};
            if (!json_parse(&request,body)) return false;
            str_add(response,L"[");
            for (int i = 0; i < request.v[0].count; i++) {
                if (i) str_add(response,L",");
                str_add(response,L"{\"translations\":[{\"text\":\"OK\"}]}");
            }
            str_add(response,L"]"); json_free(&request);
        }
        return true;
    }
    if (wcsstr(url,L"microsofttranslator.com")) {
        Json j = {0}; Str query = {0};
        bool array = json_parse(&j,body) && j.v[0].type == JSON_ARRAY &&
            json_string(&j,json_pointer(&j,L"/1/Text"),&query) && arg_eq(query.p,L"Second");
        seen_azure = array && wcsstr(url,L"to=zh-Hans") && !wcsstr(url,L"from=") &&
            wcsstr(headers,L"Ocp-Apim-Subscription-Key: fixture\r\n") &&
            wcsstr(headers,L"Ocp-Apim-Subscription-Region: eastus\r\n");
        json_free(&j); str_free(&query);
        str_add(response,L"[{\"translations\":[{\"text\":\"甲\"}]},{\"translations\":[{\"text\":\"乙\"}]}]");
    } else if (wcsstr(url,L"youdao")) {
        seen_youdao = wcsstr(body,L"to=zh-CHS") && wcsstr(body,L"signType=v3") && signature(body,true);
        str_add(response,L"{\"errorCode\":\"0\",\"translation\":[\"甲\"]}");
    } else if (wcsstr(url,L"baidu")) {
        seen_baidu = wcsstr(body,L"to=zh") && signature(body,false);
        str_add(response,L"{\"trans_result\":[{\"src\":\"A\",\"dst\":\"甲\"},{\"src\":\"B\",\"dst\":\"乙\"}]}");
    } else if (wcsstr(url,L"index-translate")) {
        LONG running = InterlockedIncrement(&active);
        if (running == 2) { InterlockedExchange(&peak,2); SetEvent(overlap); }
        WaitForSingleObject(overlap,3000);
        const WCHAR *text = wcsstr(body,L"First") ? L"First" : L"Second";
        if (arg_eq(text,L"First")) Sleep(20);
        str_addf(response,L"{\"choices\":[{\"message\":{\"content\":\"%s\"}}]}",text);
        InterlockedDecrement(&active);
    } else return false;
    return true;
}

static int protocol(HANDLE cancel)
{
    TrService *s = mem_alloc(sizeof *s);
    if (!s) return 1;
    const WCHAR *texts[] = {L"First",L"Second"};
    TrResult r[2] = {0};
    if (!tr_load(TR_MICROSOFT_ID,s) || s->type != TR_AZURE) return 2;
    lstrcpyW(s->account,L"eastus");
    if (!tr_set_secret(s,clipboard_guard)) return 2;
    tr_picture_batch(s,texts,2,L"auto",L"zh-CN",cancel,r);
    if (!seen_azure || calls != 1 || r[0].code || r[1].code || lstrcmpW(r[0].text.p,L"甲") || lstrcmpW(r[1].text.p,L"乙")) return 3;
    str_free(&r[0].text); str_free(&r[1].text);
    for (int i = TR_YOUDAO; i <= TR_BAIDU; i++) {
        if (!tr_load(i == TR_YOUDAO ? TR_YOUDAO_ID : TR_BAIDU_ID,s) || s->type != i) return 4;
        lstrcpyW(s->account,L"app123");
        tr_set_secret(s,clipboard_guard);
        tr_run(s,L"🐱123456789abcdefghijklmno",L"auto",L"zh-CN",cancel,r);
        if (r->code || lstrcmpW(r->text.p,i == TR_YOUDAO ? L"甲" : L"甲\r\n乙")) return 4;
        str_free(&r->text);
    }
    if (!seen_baidu || !seen_youdao) return 5;
    tr_load(TR_INDEX_ID,s);
    calls = 0;
    tr_picture_batch(s,texts,2,L"en",L"zh-CN",cancel,r);
    if (calls != 2 || peak != 2 || r[0].code || r[1].code || lstrcmpW(r[0].text.p,L"First") || lstrcmpW(r[1].text.p,L"Second")) return 6;
    str_free(&r[0].text); str_free(&r[1].text);
    for (mode = 1; mode <= 3; mode++) {
        tr_defaults(s,TR_AZURE); tr_set_secret(s,clipboard_guard);
        tr_run(s,L"test",L"en",L"de",cancel,r);
        if (r->code != (mode == 1 ? TR_STATUS : mode == 2 ? TR_JSON : TR_CANCEL)) return 7+mode;
    }
    ResetEvent(cancel); mode = 0; mem_free(s);
    return 0;
}

static bool timing(HANDLE cancel)
{
    TrService *s = mem_alloc(sizeof *s);
    const WCHAR *parts[] = {L"One",L"Two",L"Three",L"Four"};
    if (!s) return false;
    mode = 4;
    for (int provider = 0; provider < 2; provider++) {
        if (provider) tr_load(TR_INDEX_ID,s);
        else { tr_defaults(s,TR_AZURE); tr_set_secret(s,clipboard_guard); }
        for (int batch = 0; batch < 2; batch++) {
            TrResult results[COUNTOF(parts)] = {0};
            calls = 0; double start = now_ms();
            if (batch) tr_picture_batch(s,parts,COUNTOF(parts),L"en",L"zh-CN",cancel,results);
            else for (int i = 0; i < COUNTOF(parts); i++)
                tr_run(s,parts[i],L"en",L"zh-CN",cancel,results+i);
            char message[128];
            int len = wsprintfA(message,"%s %s: %d calls, %d ms\r\n",provider ? "Index" : "Azure",
                                batch ? "picture" : "serial",(int)calls,(int)(now_ms()-start));
            DWORD written;
            WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),message,len,&written,NULL);
            if (calls != (batch && !provider ? 1 : 4)) return false;
            for (int i = 0; i < COUNTOF(parts); i++) {
                if (results[i].code || lstrcmpW(results[i].text.p,L"OK")) return false;
                str_free(&results[i].text);
            }
        }
    }
    mode = 0; mem_free(s); return true;
}

static int layout(HANDLE cancel)
{
    OcrLine lines[] = {
        {.rc={10,10,170,55},.len=2,.direction=OCR_SLANTED,.quad={{10,33},{162,10},{166,31},{14,54}}},
        {.rc={190,10,225,120},.text=2,.len=2,.direction=OCR_VERTICAL,.quad={{225,10},{225,120},{190,120},{190,10}}}
    };
    OcrOut o = {.line=lines,.n=2,.system=true};
    str_add(&o.chars,L"图片汉字");
    Img original = {0}, image = {0};
    if (!img_create(&original,240,130)) return 15;
    memset(original.px,255,(size_t)original.w*original.h*4);
    TrPicture *p = tr_picture_create(&original,&o);
    TrService *s = mem_alloc(sizeof *s);
    if (!p || !s) return 16;
    tr_defaults(s,TR_OFFLINE); TrResult r = {0}; calls = 0;
    tr_picture_run(p,s,L"zh-CN",L"zh-TW",cancel,&r,&image);
    if (r.code || calls || lstrcmpW(r.text.p,L"圖片\r\n漢字") || image.w != 240 || image.h != 130) return 17;
    unsigned ink[2] = {0}; HRGN slant = CreatePolygonRgn(lines[0].quad,4,WINDING);
    for (int y=0; y<image.h; y++) for (int x=0; x<image.w; x++) {
        int at = y*image.w+x;
        if (original.px[at] != 0xffffffff) return 18;
        if (image.px[at] == 0xffffffff) continue;
        if (PtInRegion(slant,x,y)) ink[0]++;
        else if (PtInRect(&lines[1].rc,(POINT){x,y})) ink[1]++;
        else return 19;
    }
    DeleteObject(slant);
    if (!ink[0] || !ink[1]) return 20;
    str_free(&r.text); img_destroy(&image);
    p->layout.line[0].quad[1] = p->layout.line[0].quad[0];
    tr_picture_run(p,s,L"zh-CN",L"zh-TW",cancel,&r,&image);
    bool complete = r.code == TR_LAYOUT && !image.px && r.text.n;
    str_free(&r.text); tr_picture_release(p); str_free(&o.chars); img_destroy(&original); mem_free(s);
    return complete ? 0 : 21;
}

int WINAPI wWinMain(HINSTANCE inst,HINSTANCE prev,WCHAR *cmd,int show)
{
    (void)inst; (void)prev; (void)cmd; (void)show;
    lang_init(NULL);
    HANDLE cancel = CreateEventW(NULL,TRUE,FALSE,NULL);
    overlap = CreateEventW(NULL,TRUE,FALSE,NULL);
    int code = protocol(cancel);
    if (!code && !timing(cancel)) code = 13;
    if (!code) code = layout(cancel);
    CloseHandle(overlap); CloseHandle(cancel);
    return code;
}
