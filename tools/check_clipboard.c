/* Synthetic images and a private window station: never reads the user's clipboard. */
#include "image.h"
#include <wincodec.h>

enum { MAX_W = 7, MAX_H = 129, STRIDE = MAX_W + 3 };
static uint32_t pixels[STRIDE * MAX_H];
static int checks, failures;
static bool fail_open, fail_empty, fail_alloc, fail_lock, fail_png, fail_dib, fail_encode, fail_register;
static int allocated, freed, transferred;

static void check(bool ok, const char *what)
{
    checks++;
    if (!ok) {
        DWORD written;
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), "FAIL: ", 6, &written, NULL);
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), what, lstrlenA(what), &written, NULL);
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), "\r\n", 2, &written, NULL);
        failures++;
    }
}

static BOOL WINAPI test_open(HWND owner) { return fail_open ? FALSE : OpenClipboard(owner); }
static BOOL WINAPI test_empty(void) { return fail_empty ? FALSE : EmptyClipboard(); }
static HGLOBAL WINAPI test_alloc(UINT flags, SIZE_T size)
{
    HGLOBAL g = fail_alloc ? NULL : GlobalAlloc(flags, size);
    if (g) allocated++;
    return g;
}
static LPVOID WINAPI test_lock(HGLOBAL g) { return fail_lock ? NULL : GlobalLock(g); }
static HGLOBAL WINAPI test_free(HGLOBAL g)
{
    freed++;
    return GlobalFree(g);
}
static UINT WINAPI test_register(LPCWSTR name)
{
    return fail_register ? 0 : RegisterClipboardFormatW(name);
}
static HANDLE WINAPI test_set(UINT format, HANDLE g)
{
    if ((format == CF_DIB && fail_dib) || (format != CF_DIB && fail_png))
        return NULL;
    HANDLE result = SetClipboardData(format, g);
    if (result) transferred++;
    return result;
}

/* Only image.S imports these replacements; all other code uses the real APIs. */
BOOL (WINAPI *__imp_test_open)(HWND) = test_open;
BOOL (WINAPI *__imp_test_empty)(void) = test_empty;
HGLOBAL (WINAPI *__imp_test_alloc)(UINT, SIZE_T) = test_alloc;
LPVOID (WINAPI *__imp_test_lock)(HGLOBAL) = test_lock;
HGLOBAL (WINAPI *__imp_test_free)(HGLOBAL) = test_free;
UINT (WINAPI *__imp_test_register)(LPCWSTR) = test_register;
HANDLE (WINAPI *__imp_test_set)(UINT, HANDLE) = test_set;

HRESULT test_com_create(const CLSID *cls, const IID *iid, void **out)
{
    return fail_encode ? E_FAIL : com_create(cls, iid, out);
}

/* The unused save dialog entry points still need their main.c callbacks. */
void save_dialog_args(Str *cmd, int x, int y) { (void)cmd; (void)x; (void)y; }
void save_dialog_done(const WCHAR *path) { (void)path; }
void save_dialog_file(int argc, WCHAR **argv, WCHAR *file) { (void)argc; (void)argv; (void)file; }

typedef struct {
    HGLOBAL png;
    Img dib;
    bool opened;
} Readback;

static DWORD WINAPI read_clipboard(void *arg)
{
    Readback *out = arg;
    out->opened = OpenClipboard(NULL) != FALSE;
    if (!out->opened)
        return 1;
    UINT format = RegisterClipboardFormatW(L"PNG");
    HANDLE g = GetClipboardData(format);
    if (g) {
        SIZE_T size = GlobalSize(g);
        const void *src = GlobalLock(g);
        if (src) {
            out->png = GlobalAlloc(GMEM_MOVEABLE, size);
            void *dst = out->png ? GlobalLock(out->png) : NULL;
            if (dst) {
                memcpy(dst, src, size);
                GlobalUnlock(out->png);
            } else if (out->png) {
                GlobalFree(out->png);
                out->png = NULL;
            }
            GlobalUnlock(g);
        }
    }
    CloseClipboard();
    clip_get_image(NULL, &out->dib, false);
    return 0;
}

static bool decode_png(HGLOBAL png, int w, int h)
{
    static const uint8_t signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (!png)
        return false;
    const uint8_t *bytes = GlobalLock(png);
    if (!bytes)
        return false;
    IWICImagingFactory *factory = NULL;
    IWICStream *stream = NULL;
    IWICBitmapDecoder *decoder = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICFormatConverter *converter = NULL;
    uint32_t decoded[MAX_W * MAX_H];
    UINT width = 0, height = 0;
    bool ok = false;
    if (GlobalSize(png) < sizeof signature || memcmp(bytes, signature, sizeof signature) ||
        FAILED(com_create(&CLSID_WICImagingFactory, &IID_IWICImagingFactory, (void **)&factory)) ||
        FAILED(IWICImagingFactory_CreateStream(factory, &stream)) ||
        FAILED(IWICStream_InitializeFromMemory(stream, (BYTE *)bytes, (DWORD)GlobalSize(png))) ||
        FAILED(IWICImagingFactory_CreateDecoderFromStream(factory, (IStream *)stream, NULL,
                                                         WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(IWICBitmapDecoder_GetFrame(decoder, 0, &frame)) ||
        FAILED(IWICBitmapFrameDecode_GetSize(frame, &width, &height)) || width != (UINT)w || height != (UINT)h ||
        FAILED(IWICImagingFactory_CreateFormatConverter(factory, &converter)) ||
        FAILED(IWICFormatConverter_Initialize(converter, (IWICBitmapSource *)frame, &GUID_WICPixelFormat32bppBGRA,
                                              WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom)) ||
        FAILED(IWICFormatConverter_CopyPixels(converter, NULL, w * 4, w * h * 4, (BYTE *)decoded)))
        goto done;
    ok = true;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (decoded[y * w + x] != (pixels[y * STRIDE + x] | 0xff000000u))
                ok = false;
done:
    if (converter) IWICFormatConverter_Release(converter);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (decoder) IWICBitmapDecoder_Release(decoder);
    if (stream) IWICStream_Release(stream);
    if (factory) IWICImagingFactory_Release(factory);
    GlobalUnlock(png);
    return ok;
}

static void read_and_check(int w, int h)
{
    Readback out = {0};
    HANDLE thread = CreateThread(NULL, 0, read_clipboard, &out, 0, NULL);
    check(thread != NULL, "create independent clipboard reader");
    if (!thread)
        return;
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    check(out.opened, "reader can immediately open clipboard");
    check(decode_png(out.png, w, h), "PNG decodes with correct size, RGB, row order and opaque alpha");
    bool ok = out.dib.px && out.dib.w == w && out.dib.h == h;
    if (ok)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if ((out.dib.px[y * w + x] & 0xffffffu) != (pixels[y * STRIDE + x] & 0xffffffu))
                    ok = false;
    check(ok, "legacy DIB round trip preserves pixels");
    img_destroy(&out.dib);
    if (out.png) GlobalFree(out.png);
}

static void failures_check(HWND owner)
{
    for (int mode = 0; mode < 9; ++mode) {
        check(clip_put_text(owner, L"previous clipboard content"), "prepare previous clipboard content");
        allocated = freed = transferred = 0;
        fail_open = mode == 0;
        fail_empty = mode == 1;
        fail_alloc = mode == 2;
        fail_lock = mode == 3;
        fail_png = mode == 4 || mode == 6;
        fail_dib = mode == 5 || mode == 6;
        fail_encode = mode == 7;
        fail_register = mode == 8;
        bool ok = clip_put_image(owner, pixels, STRIDE, MAX_W, MAX_H);
        check(ok == (mode == 4 || mode == 5 || mode >= 7), "copy result reflects available image formats");
        check(freed + transferred == allocated + (mode < 2 || (mode >= 4 && mode != 7) ? 1 : 0),
              "each allocated image is freed or transferred once");
        fail_open = fail_empty = fail_alloc = fail_lock = fail_png = fail_dib = fail_encode = fail_register = false;
        check(OpenClipboard(owner) != FALSE, "clipboard is closed after failure");
        if (mode <= 3)
            check(IsClipboardFormatAvailable(CF_UNICODETEXT) != FALSE, "pre-publication failure preserves previous clipboard");
        if (mode == 4 || mode >= 7)
            check(GetClipboardData(CF_DIB) != NULL, "DIB remains usable when PNG is unavailable");
        if (mode == 5)
            check(GetClipboardData(RegisterClipboardFormatW(L"PNG")) != NULL, "PNG remains usable when DIB publication fails");
        CloseClipboard();
    }
}

int wmain(int argc, WCHAR **argv)
{
    (void)argc; (void)argv;
    HWINSTA previous_station = GetProcessWindowStation();
    HDESK previous_desktop = GetThreadDesktop(GetCurrentThreadId());
    HWINSTA station = CreateWindowStationW(NULL, 0, WINSTA_ALL_ACCESS, NULL);
    if (!station || !SetProcessWindowStation(station))
        return 2;
    HDESK desktop = CreateDesktopW(L"CapGoClipboardCheck", NULL, NULL, 0, GENERIC_ALL, NULL);
    if (!desktop || !SetThreadDesktop(desktop))
        return 3;
    HWND owner = CreateWindowExW(0, L"STATIC", L"CapGo clipboard check", 0, 0, 0, 0, 0,
                                 NULL, NULL, GetModuleHandleW(NULL), NULL);
    check(owner != NULL, "create clipboard owner in private window station");
    if (owner) {
        for (int y = 0; y < MAX_H; ++y)
            for (int x = 0; x < STRIDE; ++x)
                pixels[y * STRIDE + x] = ((uint32_t)(y * 23 + x * 41) << 24) |
                    ((uint32_t)(y * 31 + x * 7) & 255) << 16 |
                    ((uint32_t)(y * 11 + x * 53) & 255) << 8 | ((uint32_t)(y * 3 + x * 13) & 255);
        const int heights[] = {1, 3, MAX_H};
        for (int w = 1; w <= MAX_W; ++w) {
            for (int j = 0; j < COUNTOF(heights); ++j) {
                check(clip_put_image(owner, pixels, STRIDE, w, heights[j]), "copy synthetic image");
                if (OpenClipboard(owner)) {
                    check(EnumClipboardFormats(0) == RegisterClipboardFormatW(L"PNG"), "PNG is the preferred format");
                    CloseClipboard();
                } else {
                    check(false, "open clipboard to check format order");
                }
                read_and_check(w, heights[j]);
            }
        }
        failures_check(owner);
        check(clip_put_image(owner, pixels, STRIDE, MAX_W, MAX_H), "copy before owner destruction");
        DestroyWindow(owner);
        read_and_check(MAX_W, MAX_H);
    }
    SetThreadDesktop(previous_desktop);
    CloseDesktop(desktop);
    SetProcessWindowStation(previous_station);
    CloseWindowStation(station);
    char result[100];
    DWORD written;
    int length = wsprintfA(result, "%d checks, %d failures\r\n", checks, failures);
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), result, length, &written, NULL);
    return failures ? 1 : 0;
}
