/* Run via check_rec_fallback.ps1. Fault injection stays in this test executable;
 * the production recorder has no test switches or changed defaults. */
#include "../src/common.h"

enum { NATIVE, NO_DXGI, NO_D3D11, NO_FACTORY_EXPORT, NO_DEVICE_EXPORT, FACTORY_FAILED, MODE_COUNT };
static int mode, injected, checks, failures;

static HRESULT WINAPI unavailable_factory(REFIID iid, void **out)
{
    (void)iid;
    *out = NULL;
    ++injected;
    return E_ACCESSDENIED;
}

static HMODULE WINAPI test_load_library(LPCWSTR name)
{
    if ((mode == NO_DXGI && lstrcmpiW(name, L"dxgi.dll") == 0) ||
        (mode == NO_D3D11 && lstrcmpiW(name, L"d3d11.dll") == 0)) {
        ++injected;
        SetLastError(ERROR_MOD_NOT_FOUND);
        return NULL;
    }
    return LoadLibraryW(name);
}

static FARPROC WINAPI test_get_proc(HMODULE module, LPCSTR name)
{
    if ((mode == NO_FACTORY_EXPORT && lstrcmpA(name, "CreateDXGIFactory1") == 0) ||
        (mode == NO_DEVICE_EXPORT && lstrcmpA(name, "D3D11CreateDevice") == 0)) {
        ++injected;
        return NULL;
    }
    if (mode == FACTORY_FAILED && lstrcmpA(name, "CreateDXGIFactory1") == 0)
        return (FARPROC)(void *)unavailable_factory;
    return GetProcAddress(module, name);
}

#define LoadLibraryW test_load_library
#define GetProcAddress test_get_proc
#include "../src/rec_av.c"
#undef GetProcAddress
#undef LoadLibraryW

static void check(bool ok, const char *message)
{
    ++checks;
    if (!ok) {
        char text[256];
        DWORD written;
        int len = wsprintfA(text, "FAIL: %s\r\n", message);
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), text, len, &written, NULL);
        ++failures;
    }
}

static void capture_checks(HMONITOR mon, const MONITORINFO *mi)
{
    RECT region = {mi->rcMonitor.left + 16, mi->rcMonitor.top + 18,
                   mi->rcMonitor.left + 145, mi->rcMonitor.top + 115};
    Rec r = {0};
    r.mon = mon;
    r.region = region;
    HRESULT hr = rec_open_capture(&r); /* no DXGI entry points */
    check(SUCCEEDED(hr) && r.gdi_mode, "missing DXGI entry points select GDI");
    if (SUCCEEDED(hr)) {
        check(r.out_w == 128 && r.out_h == 96, "odd capture dimensions round down to even");
        check(r.mon_x + r.src_x == region.left && r.mon_y + r.src_y == region.top,
              "cursor and click effects retain screen-to-frame offsets");
        r.clean_bgra = mem_alloc((size_t)r.out_w * r.out_h * 4);
        bool got = false;
        hr = rec_grab(&r, 0, &got);
        check(SUCCEEDED(hr) && got, "GDI produces a captured frame");
        check(memcmp(r.clean_bgra, r.gdi.px, (size_t)r.out_w * r.out_h * 4) == 0,
              "clean frame is available before optional cursor and ripple compositing");
        rec_ripple_spawn(&r, region.left + 10, region.top + 12, false, 0);
        check(r.rip[0].x == 10 && r.rip[0].y == 12, "click effects use capture-relative coordinates");
    }
    rec_close(&r);
    check(!r.gdi_mode && !r.gdi.dc && !r.gdi.bmp, "closing releases GDI resources");

    memset(&r, 0, sizeof r);
    r.mon = mon;
    r.region = region;
    r.out_w = 128;
    r.out_h = 96;
    hr = rec_reopen(&r);
    check(SUCCEEDED(hr) && r.gdi_mode && r.out_w == 128 && r.out_h == 96,
          "DXGI recovery can switch to GDI without changing encoder dimensions");
    rec_close(&r);

    memset(&r, 0, sizeof r);
    r.mon = mon;
    r.region = region;
    r.out_w = 130;
    r.out_h = 96;
    check(rec_reopen(&r) == E_ABORT, "recovery rejects changed encoder dimensions");
    rec_close(&r);

    memset(&r, 0, sizeof r);
    RECT tiny = {region.left, region.top, region.left + 1, region.top + 1};
    check(rec_open_gdi(&r, mon, tiny) == E_INVALIDARG, "sub-two-pixel region is rejected");
    RECT outside = {mi->rcMonitor.right + 1, mi->rcMonitor.top,
                    mi->rcMonitor.right + 129, mi->rcMonitor.top + 96};
    check(rec_open_gdi(&r, mon, outside) == E_INVALIDARG, "region outside the monitor is rejected");
    RECT clipped = {mi->rcMonitor.left - 10, mi->rcMonitor.top - 10,
                    mi->rcMonitor.left + 129, mi->rcMonitor.top + 97};
    hr = rec_open_gdi(&r, mon, clipped);
    check(SUCCEEDED(hr) && r.out_w == 128 && r.out_h == 96 &&
          r.region.left == mi->rcMonitor.left && r.region.top == mi->rcMonitor.top,
          "region is clipped to its monitor before allocating the capture");
    rec_close(&r);

    DWORD before = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    bool ok = true;
    for (int i = 0; i < 32; ++i) {
        memset(&r, 0, sizeof r);
        ok &= SUCCEEDED(rec_open_gdi(&r, mon, region));
        rec_close(&r);
    }
    check(ok && GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS) == before,
          "repeated fallback setup and teardown do not leak GDI objects");
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show)
{
    (void)inst; (void)prev; (void)cmdline; (void)show;
    SetProcessDPIAware();
    HMONITOR mon = MonitorFromPoint((POINT){0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = {sizeof mi};
    if (!GetMonitorInfoW(mon, &mi))
        return 1;
    capture_checks(mon, &mi);
    for (mode = NATIVE; mode < MODE_COUNT; ++mode) {
        for (int format = REC_FMT_MP4; format <= REC_FMT_GIF; ++format) {
            RecParams p = {0};
            p.region = (RECT){mi.rcMonitor.left + 16, mi.rcMonitor.top + 18,
                              mi.rcMonitor.left + 145, mi.rcMonitor.top + 115};
            p.format = format;
            p.fps = 10;
            p.audio = REC_AUD_OFF;
            LONG cursor = mode & 1; /* exercise both existing cursor settings */
            p.cursor = &cursor;
            p.click_fx = true;
            wsprintfW(p.path, L"build\\rec-fallback-check\\mode-%d.%s", mode,
                      format == REC_FMT_GIF ? L"gif" : L"mp4");
            DeleteFileW(p.path);
            injected = 0;
            HRESULT hr = rec_session_run(&p, NULL, NULL, 400, NULL, 0, NULL);
            char label[128];
            wsprintfA(label, "mode %d format %d records successfully (hr=0x%08X)", mode, format, (unsigned)hr);
            check(SUCCEEDED(hr), label);
            check(mode == NATIVE || injected > 0, "requested DXGI failure was actually injected");
            WIN32_FILE_ATTRIBUTE_DATA data;
            check(GetFileAttributesExW(p.path, GetFileExInfoStandard, &data) && data.nFileSizeLow > 100,
                  "recording produces a nonempty output file");
        }
    }
    char summary[128];
    DWORD written;
    int len = wsprintfA(summary, "%d checks, %d failures\r\n", checks, failures);
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), summary, len, &written, NULL);
    return failures ? 1 : 0;
}
