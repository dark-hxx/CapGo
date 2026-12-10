/* Windows.Media.Ocr in the OCR helper. MinGW supplies the imaging and buffer
 * interfaces; the few missing OCR declarations below follow the Windows SDK ABI. */
#include "ocr.h"
#include <roapi.h>
#include <winstring.h>
#include <asyncinfo.h>
#include <robuffer.h>
#include <windows.graphics.imaging.h>
#include <windows.storage.streams.h>

typedef __x_ABI_CWindows_CStorage_CStreams_CIBuffer Buffer;
typedef __x_ABI_CWindows_CStorage_CStreams_CIBufferFactory BufferFactory;
typedef __x_Windows_CStorage_CStreams_CIBufferByteAccess ByteAccess;
typedef __x_ABI_CWindows_CGraphics_CImaging_CISoftwareBitmap Bitmap;
typedef __x_ABI_CWindows_CGraphics_CImaging_CISoftwareBitmapStatics BitmapStatics;

typedef struct Engine Engine;
typedef struct Operation Operation;
typedef struct Result Result;
typedef struct Vector Vector;
typedef struct { float x, y, w, h; } WordRect;
typedef struct { const struct EngineFactoryVtbl {
    void *base[6]; HRESULT (WINAPI *max_size)(void *, UINT32 *);
    HRESULT (WINAPI *languages)(void *, Vector **); void *supported;
    HRESULT (WINAPI *from_language)(void *, void *, Engine **);
    HRESULT (WINAPI *from_profile)(void *, Engine **);
} *v; } EngineFactory;
struct Engine { const struct EngineVtbl {
    void *base[6]; HRESULT (WINAPI *recognize)(Engine *, Bitmap *, Operation **);
} *v; };
struct Operation { const struct OperationVtbl {
    void *base[6], *completed[2]; HRESULT (WINAPI *results)(Operation *, Result **);
} *v; };
struct Result { const struct ResultVtbl {
    void *base[6]; HRESULT (WINAPI *lines)(Result *, Vector **);
} *v; };
struct Vector { const struct VectorVtbl {
    void *base[6]; HRESULT (WINAPI *at)(Vector *, UINT32, void **); HRESULT (WINAPI *size)(Vector *, UINT32 *);
} *v; };
typedef struct { const struct LineVtbl {
    void *base[6]; HRESULT (WINAPI *words)(void *, Vector **); HRESULT (WINAPI *text)(void *, HSTRING *);
} *v; } Line;
typedef struct { const struct WordVtbl {
    void *base[6]; HRESULT (WINAPI *rect)(void *, WordRect *);
} *v; } Word;
static const GUID engine_iid = {0x5bffa85a,0x3384,0x3540,{0x99,0x40,0x69,0x91,0x20,0xd4,0x28,0xa8}};
static const GUID buffer_iid = {0x71af914d,0xc10f,0x484b,{0xbc,0x50,0x14,0xbc,0x62,0x3b,0x3a,0x27}};
static const GUID access_iid = {0x905a0fef,0xbc53,0x11df,{0x8c,0x49,0x00,0x1e,0x4f,0xc6,0x86,0xda}};
static const GUID bitmap_iid = {0xdf0385db,0x672f,0x4a9d,{0x80,0x6e,0xc2,0x44,0x2f,0x34,0x3e,0x86}};
static const GUID async_iid = {0x00000036,0,0,{0xc0,0,0,0,0,0,0,0x46}};

static void release(void *obj)
{
    IUnknown *p = obj;
    if (p) p->lpVtbl->Release(p);
}

typedef struct {
    HMODULE dll;
    __typeof__(&RoInitialize) init;
    __typeof__(&RoUninitialize) uninit;
    __typeof__(&WindowsCreateString) string;
    __typeof__(&WindowsDeleteString) drop_string;
    __typeof__(&WindowsGetStringRawBuffer) buffer;
    __typeof__(&RoGetActivationFactory) factory;
    bool initialized;
} Runtime;

static HRESULT factory(Runtime *rt, const WCHAR *name, const GUID *iid, void **out)
{
    HSTRING h = NULL;
    HRESULT hr = rt->string(name, lstrlenW(name), &h);
    if (SUCCEEDED(hr)) hr = rt->factory(h, iid, out);
    rt->drop_string(h);
    return hr;
}
static bool open_engine(Runtime *rt, Engine **engine, UINT32 *limit)
{
    rt->dll = LoadLibraryExW(L"combase.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!rt->dll) return false;
#define LOAD(field, api) if (!(rt->field = (void *)GetProcAddress(rt->dll, #api))) return false
    LOAD(init, RoInitialize); LOAD(uninit, RoUninitialize); LOAD(factory, RoGetActivationFactory);
    LOAD(string, WindowsCreateString); LOAD(drop_string, WindowsDeleteString); LOAD(buffer, WindowsGetStringRawBuffer);
#undef LOAD
    HRESULT hr = rt->init(RO_INIT_MULTITHREADED);
    rt->initialized = SUCCEEDED(hr);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) return false;
    EngineFactory *f = NULL;
    hr = factory(rt, L"Windows.Media.Ocr.OcrEngine", &engine_iid, (void **)&f);
    if (SUCCEEDED(hr)) hr = f->v->max_size(f, limit);
    if (SUCCEEDED(hr)) hr = f->v->from_profile(f, engine);
    if (SUCCEEDED(hr) && !*engine) {
        Vector *langs = NULL; void *lang = NULL; UINT32 count = 0;
        hr = f->v->languages(f,&langs);
        if (SUCCEEDED(hr)) hr = langs->v->size(langs,&count);
        if (SUCCEEDED(hr) && count) hr = langs->v->at(langs,0,&lang);
        if (SUCCEEDED(hr) && lang) hr = f->v->from_language(f,lang,engine);
        release(lang); release(langs);
    }
    release(f);
    return SUCCEEDED(hr) && *engine && *limit;
}
static void close_runtime(Runtime *rt)
{
    if (rt->initialized) rt->uninit();
    if (rt->dll) FreeLibrary(rt->dll);
}
bool ocr_system_probe(void)
{
    Runtime rt = {0}; Engine *engine = NULL; UINT32 limit = 0;
    bool ok = open_engine(&rt, &engine, &limit);
    release(engine); close_runtime(&rt); return ok;
}

static bool cjk_letter(WCHAR c)
{
    return (c >= 0x3400 && c <= 0x9fff) || (c >= 0x3040 && c <= 0x30ff) ||
           (c >= 0xac00 && c <= 0xd7a3) || (c >= 0xf900 && c <= 0xfaff);
}

static bool read_lines(Runtime *rt, Result *result, int w, int h, float sx, float sy, OcrOut *out)
{
    Vector *lines = NULL; UINT32 count = 0;
    HRESULT hr = result->v->lines(result, &lines);
    if (SUCCEEDED(hr)) hr = lines->v->size(lines, &count);
    if (SUCCEEDED(hr) && count && !(out->line = mem_alloc((size_t)count * sizeof(OcrLine)))) hr = E_OUTOFMEMORY;
    for (UINT32 i = 0; SUCCEEDED(hr) && i < count; i++) {
        Line *line = NULL; Vector *words = NULL; UINT32 n = 0; HSTRING text = NULL;
        hr = lines->v->at(lines, i, (void **)&line);
        if (SUCCEEDED(hr)) hr = line->v->words(line, &words);
        if (SUCCEEDED(hr)) hr = words->v->size(words, &n);
        RECT bounds = {0};
        for (UINT32 j = 0; SUCCEEDED(hr) && j < n; j++) {
            Word *word = NULL; WordRect b;
            hr = words->v->at(words, j, (void **)&word);
            if (SUCCEEDED(hr)) hr = word->v->rect(word, &b);
            if (SUCCEEDED(hr)) {
                RECT r = {MAXI(0,(int)(b.x*sx)), MAXI(0,(int)(b.y*sy)),
                          MINI(w,(int)((b.x+b.w)*sx+.999f)), MINI(h,(int)((b.y+b.h)*sy+.999f))};
                bounds = j ? rect_union(bounds,r) : r;
            }
            release(word);
        }
        if (SUCCEEDED(hr) && n) hr = line->v->text(line, &text);
        if (SUCCEEDED(hr) && text && !rect_empty(&bounds)) {
            UINT32 len = 0; const WCHAR *s = rt->buffer(text, &len);
            if (len) {
                OcrLine *l = out->line + out->n++;
                l->text = out->chars.n; l->rc = bounds; l->row = i;
                str_addn(&out->chars, s, len); l->len = out->chars.n - l->text;
                if ((UINT32)l->len != len) hr = E_OUTOFMEMORY;
                else {
                    /* System OCR separates CJK words with a synthetic space. */
                    WCHAR *raw = out->chars.p + l->text;
                    int written = 0;
                    for (int k = 0; k < l->len; k++) {
                        if (raw[k] == L' ' && written && k+1 < l->len &&
                            cjk_letter(raw[written-1]) && cjk_letter(raw[k+1])) continue;
                        raw[written++] = raw[k];
                    }
                    raw[written] = 0; l->len = written; out->chars.n = l->text + written;
                }
            }
        }
        rt->drop_string(text); release(words); release(line);
    }
    release(lines); return SUCCEEDED(hr);
}

bool ocr_system_read(const uint32_t *px, int stride, int w, int h, OcrOut *out)
{
    Runtime rt = {0}; Engine *engine = NULL; UINT32 limit = 0;
    BufferFactory *bf = NULL; Buffer *buf = NULL; ByteAccess *access = NULL;
    BitmapStatics *bs = NULL; Bitmap *bmp = NULL; Operation *op = NULL; Result *result = NULL; IAsyncInfo *info = NULL;
    memset(out, 0, sizeof *out);
    bool ok = false;
    if (!open_engine(&rt, &engine, &limit)) goto done;
    float scale = MINI(1.f, (float)limit / MAXI(w,h));
    int width = MAXI(1, (int)(w*scale)), height = MAXI(1,(int)(h*scale));
    uint64_t bytes = (uint64_t)width * height * 4;
    if (bytes > UINT32_MAX) goto done;
    BYTE *dest = NULL;
    if (FAILED(factory(&rt,L"Windows.Storage.Streams.Buffer",&buffer_iid,(void **)&bf)) ||
        FAILED(bf->lpVtbl->Create(bf,(UINT32)bytes,&buf)) ||
        FAILED(buf->lpVtbl->put_Length(buf,(UINT32)bytes)) ||
        FAILED(buf->lpVtbl->QueryInterface(buf,&access_iid,(void **)&access)) ||
        FAILED(access->lpVtbl->Buffer(access,&dest))) goto done;
    for (int y = 0; y < height; y++) {
        uint32_t *row = (uint32_t *)dest + (size_t)y*width;
        const uint32_t *src = px + (size_t)((int64_t)y*h/height)*stride;
        if (w == width) memcpy(row,src,(size_t)width*4);
        else for (int x = 0; x < width; x++) row[x] = src[(int64_t)x*w/width];
    }
    if (FAILED(factory(&rt,L"Windows.Graphics.Imaging.SoftwareBitmap",&bitmap_iid,(void **)&bs)) ||
        FAILED(bs->lpVtbl->CreateCopyWithAlphaFromBuffer(bs,buf,BitmapPixelFormat_Bgra8,width,height,BitmapAlphaMode_Ignore,&bmp)) ||
        FAILED(engine->v->recognize(engine,bmp,&op)) ||
        FAILED(((IUnknown *)op)->lpVtbl->QueryInterface((IUnknown *)op,&async_iid,(void **)&info))) goto done;
    AsyncStatus state = Started;
    while (SUCCEEDED(info->lpVtbl->get_Status(info,&state)) && state == Started) Sleep(5);
    if (state == Completed && SUCCEEDED(op->v->results(op,&result)))
        ok = read_lines(&rt,result,w,h,(float)w/width,(float)h/height,out);
done:
    release(result); release(info); release(op); release(bmp); release(bs); release(access); release(buf); release(bf);
    release(engine); close_runtime(&rt);
    if (!ok) ocr_free(out);
    out->system = true;
    return ok;
}
