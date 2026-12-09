/* Recording A/V engine: DXGI desktop duplication with GDI fallback, cursor + click-ripple compositing,
 * Media Foundation H.264/MP4 + optional WASAPI AAC audio (system loopback & mic),
 * and WIC animated GIF output. All DLLs are loaded dynamically at run time. */
#include "common.h"
#include "config.h"
#include "draw.h"
#include "rec.h"
#include <audioclient.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmdeviceapi.h>
#include <wincodec.h>
#include <math.h>

#define REC_MF_VERSION 0x00020070
#define REC_AUD_RATE   48000
#define REC_AUD_CHUNK  960   /* 20ms at 48kHz */
#define REC_AUD_RING   48000 /* 1s stereo int16 ring buffer */
#define REC_MAX_RIPPLE 8

static const GUID k_iid_factory1 = {0x770aae78, 0xf26f, 0x4dba, {0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87}};
static const GUID k_iid_output1 = {0x00cddea8, 0x939b, 0x4b83, {0xa3, 0x40, 0xa6, 0x85, 0x22, 0x66, 0x66, 0xcc}};
static const GUID k_iid_texture2d = {0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}};

static const GUID k_mt_major = {0x48eba18e, 0xf8c9, 0x4687, {0xbf, 0x11, 0x0a, 0x74, 0xc9, 0xf9, 0x6a, 0x8f}};
static const GUID k_mt_subtype = {0xf7e34c9a, 0x42e8, 0x4714, {0xb7, 0x4b, 0xcb, 0x29, 0xd7, 0x2c, 0x35, 0xe5}};
static const GUID k_mt_bitrate = {0x20332624, 0xfb0d, 0x4d9e, {0xbd, 0x0d, 0xcb, 0xf6, 0x78, 0x6c, 0x10, 0x2e}};
static const GUID k_mt_interlace = {0xe2724bb8, 0xe676, 0x4806, {0xb4, 0xb2, 0xa8, 0xd6, 0xef, 0xb4, 0x4c, 0xcd}};
static const GUID k_mt_frame_size = {0x1652c33d, 0xd6b2, 0x4012, {0xb8, 0x34, 0x72, 0x03, 0x08, 0x49, 0xa3, 0x7d}};
static const GUID k_mt_frame_rate = {0xc459a2e8, 0x3d2c, 0x4e44, {0xb1, 0x32, 0xfe, 0xe5, 0x15, 0x6c, 0x7b, 0xb0}};
static const GUID k_mt_par = {0xc6376a1e, 0x8d0a, 0x4027, {0xbe, 0x45, 0x6d, 0x9a, 0x0a, 0xd3, 0x9b, 0xb6}};
static const GUID k_mt_stride = {0x644b4e48, 0x1e02, 0x4516, {0xb0, 0xeb, 0xc0, 0x1c, 0xa9, 0xd4, 0x9a, 0xc6}};
static const GUID k_mt_indep = {0xc9173739, 0x5e56, 0x461c, {0xb7, 0x13, 0x46, 0xfb, 0x99, 0x5c, 0xb9, 0x5f}};
static const GUID k_mt_fixed = {0xb8ebefaf, 0xb718, 0x4e04, {0xb0, 0xa9, 0x11, 0x67, 0x75, 0xe3, 0x32, 0x1b}};
static const GUID k_mt_video = {0x73646976, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID k_fmt_h264 = {0x34363248, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID k_fmt_nv12 = {0x3231564e, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};

static const GUID k_mt_audio = {0x73647561, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID k_fmt_aac = {0x00001610, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID k_fmt_pcm = {0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID k_mt_aud_ch = {0x37e48bf5, 0x645e, 0x4c5b, {0x89, 0xde, 0xad, 0xa9, 0xe2, 0x9b, 0x69, 0x6a}};
static const GUID k_mt_aud_rate = {0x5faeeae7, 0x0290, 0x4c31, {0x9e, 0x8a, 0xc5, 0x34, 0xf6, 0x8d, 0x9d, 0xba}};
static const GUID k_mt_aud_avg = {0x1aab75c8, 0xcfef, 0x451c, {0xab, 0x95, 0xac, 0x03, 0x4b, 0x8e, 0x17, 0x31}};
static const GUID k_mt_aud_align = {0x322de230, 0x9eeb, 0x43bd, {0xab, 0x7a, 0xff, 0x41, 0x22, 0x51, 0x54, 0x1d}};
static const GUID k_mt_aud_bits = {0xf2deb57f, 0x40fa, 0x4764, {0xaa, 0x33, 0xed, 0x4f, 0x2d, 0x1f, 0xf6, 0x69}};
static const GUID k_mt_aac_pt = {0xbfbabe79, 0x7434, 0x4d1c, {0x94, 0xf0, 0x72, 0xa3, 0xb9, 0xe1, 0x71, 0x88}};

static const GUID k_clsid_mmdev = {0xbcde0395, 0xe52f, 0x467c, {0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e}};
static const GUID k_iid_mmdev = {0xa95664d2, 0x9614, 0x4f35, {0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6}};
static const GUID k_iid_ac = {0x1cb9ad4c, 0xdbfa, 0x4c32, {0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2}};
static const GUID k_iid_acc = {0xc8adbd64, 0xe71e, 0x48a0, {0xa4, 0xde, 0x18, 0x5c, 0x39, 0x5c, 0xd3, 0x17}};
static const GUID k_sub_float = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID k_sub_pcm = {0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};

static const GUID k_clsid_wic = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
static const GUID k_iid_wic = {0xec5ec8a9, 0xc395, 0x4314, {0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70}};
static const GUID k_fmt_gif = {0x1f8a5601, 0x7d4d, 0x4cbd, {0x9c, 0x82, 0x1b, 0xc8, 0xd4, 0xee, 0xb9, 0xa5}};
static const GUID k_wic_bgr32 = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0e}};
static const GUID k_wic_idx8 = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x04}};

typedef HRESULT(WINAPI *PFN_CreateDXGIFactory1)(REFIID, void **);
typedef HRESULT(WINAPI *PFN_D3D11CreateDevice)(IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT,
                                               const D3D_FEATURE_LEVEL *, UINT, UINT, ID3D11Device **,
                                               D3D_FEATURE_LEVEL *, ID3D11DeviceContext **);
typedef HRESULT(WINAPI *PFN_MFStartup)(UINT32, UINT32);
typedef HRESULT(WINAPI *PFN_MFShutdown)(void);
typedef HRESULT(WINAPI *PFN_MFCreateMediaType)(IMFMediaType **);
typedef HRESULT(WINAPI *PFN_MFCreateMemoryBuffer)(DWORD, IMFMediaBuffer **);
typedef HRESULT(WINAPI *PFN_MFCreateSample)(IMFSample **);
typedef HRESULT(WINAPI *PFN_MFCreateSinkWriterFromURL)(const WCHAR *, IMFByteStream *, IMFAttributes *,
                                                       IMFSinkWriter **);
typedef HRESULT(WINAPI *PFN_CoInitializeEx)(void *, DWORD);
typedef void(WINAPI *PFN_CoUninitialize)(void);
typedef HRESULT(WINAPI *PFN_CoCreateInstance)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID *);
typedef void(WINAPI *PFN_CoTaskMemFree)(LPVOID);

typedef struct {
    HCURSOR handle;
    int w, h, hot_x, hot_y;
    uint32_t *px;
    uint8_t *alpha;
    bool visible;
    int x, y; /* top-left relative to cropped output frame */
} RecCursor;

typedef struct {
    bool active, right;
    int x, y;   /* relative to cropped output frame */
    double t0;
} RecRipple;

typedef struct {
    IAudioClient *client;
    IAudioCaptureClient *cap;
    int rate, ch, bits;
    bool is_float;
    int16_t *ring; /* REC_AUD_RING stereo frames */
    int rd, wr, count;
    double frac;
    float prev_l, prev_r;
} RecAudSrc;

typedef struct {
    HMODULE dxgi, d3d11, mfplat, mfreadwrite, ole32;
    PFN_MFShutdown mf_shutdown;
    PFN_CoUninitialize co_uninit;
    PFN_CoCreateInstance co_create;
    PFN_CoTaskMemFree co_free;
    PFN_CreateDXGIFactory1 create_factory;
    PFN_D3D11CreateDevice create_device;
    PFN_MFCreateMediaType create_media_type;
    PFN_MFCreateMemoryBuffer create_memory_buffer;
    PFN_MFCreateSample create_sample;
    PFN_MFCreateSinkWriterFromURL create_writer;
    bool com_owned, mf_started;

    ID3D11Device *dev;
    ID3D11DeviceContext *ctx;
    IDXGIOutputDuplication *dupl;
    ID3D11Texture2D *staging;
    int tex_w, tex_h, mon_x, mon_y;
    float scale;
    int src_x, src_y, out_w, out_h;
    HMONITOR mon;
    RECT region;
    int format, fps;
    bool gdi_mode;
    Img gdi;

    uint32_t *clean_bgra; /* unmodified cropped desktop frame */
    uint32_t *work_bgra;  /* composited with ripples + cursor */
    uint8_t *nv12;

    /* MP4 writer */
    IMFSinkWriter *writer;
    DWORD vstream, astream;
    IMFSample *vsample, *asample;
    IMFMediaBuffer *vbuf, *abuf;
    bool audio_on;
    RecAudSrc aud_sys, aud_mic;
    int64_t aud_written;

    /* WIC GIF writer */
    IWICImagingFactory *wic;
    IWICStream *gstream;
    IWICBitmapEncoder *genc;

    RecCursor cur;
    RecRipple rip[REC_MAX_RIPPLE];
    bool btn_l, btn_r;
} Rec;

void rec_log(const WCHAR *stage, HRESULT hr)
{
    WCHAR path[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"CAPGO_RECORD_LOG", path, COUNTOF(path));
    if (!n || n >= COUNTOF(path))
        return;
    HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    WCHAR buf[256];
    int len = wsprintfW(buf, L"%s hr=0x%08X\r\n", stage, (unsigned)hr);
    DWORD written;
    WriteFile(f, buf, (DWORD)len * sizeof(WCHAR), &written, NULL);
    CloseHandle(f);
}

/* ---- pixels --------------------------------------------------------------------- */

static inline uint8_t rec_y(uint32_t c)
{
    int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    int v = ((47 * r + 157 * g + 16 * b + 128) >> 8) + 16;
    return (uint8_t)CLAMPI(v, 0, 255);
}

static void bgra_to_nv12(Rec *r, const uint32_t *src)
{
    const int w = r->out_w, h = r->out_h;
    uint8_t *y = r->nv12, *uv = r->nv12 + (size_t)w * (size_t)h;
    for (int j = 0; j < h; j += 2) {
        const uint32_t *p0 = src + (size_t)j * (size_t)w;
        const uint32_t *p1 = p0 + w;
        uint8_t *y0 = y + (size_t)j * (size_t)w;
        uint8_t *y1 = y0 + w;
        uint8_t *u = uv + (size_t)(j / 2) * (size_t)w;
        for (int i = 0; i < w; i += 2) {
            const uint32_t c00 = p0[i], c01 = p0[i + 1], c10 = p1[i], c11 = p1[i + 1];
            y0[i] = rec_y(c00);
            y0[i + 1] = rec_y(c01);
            y1[i] = rec_y(c10);
            y1[i + 1] = rec_y(c11);
            int rv = (((c00 >> 16) & 255) + ((c01 >> 16) & 255) + ((c10 >> 16) & 255) + ((c11 >> 16) & 255) + 2) >> 2;
            int gv = (((c00 >> 8) & 255) + ((c01 >> 8) & 255) + ((c10 >> 8) & 255) + ((c11 >> 8) & 255) + 2) >> 2;
            int bv = ((c00 & 255) + (c01 & 255) + (c10 & 255) + (c11 & 255) + 2) >> 2;
            u[i] = (uint8_t)CLAMPI(((-26 * rv - 87 * gv + 112 * bv + 128) >> 8) + 128, 0, 255);
            u[i + 1] = (uint8_t)CLAMPI(((112 * rv - 102 * gv - 10 * bv + 128) >> 8) + 128, 0, 255);
        }
    }
}

/* ---- cursor & click ripple ------------------------------------------------------ */

static void rec_cursor_free(RecCursor *c)
{
    mem_free(c->px);
    mem_free(c->alpha);
    c->px = NULL;
    c->alpha = NULL;
    c->w = c->h = 0;
    c->visible = false;
}

static void rec_cursor_load(Rec *r, HCURSOR hcur)
{
    RecCursor *c = &r->cur;
    rec_cursor_free(c);
    c->handle = hcur;
    ICONINFO ii;
    if (!GetIconInfo(hcur, &ii))
        return;
    BITMAP bm = {0};
    int w = 0, h = 0;
    bool ok = false;
    if (ii.hbmColor && GetObjectW(ii.hbmColor, sizeof bm, &bm)) {
        w = bm.bmWidth;
        h = bm.bmHeight;
        if (w > 0 && h > 0 && w <= 256 && h <= 256) {
            uint32_t *px = mem_alloc((size_t)w * (size_t)h * 4);
            uint8_t *a = mem_alloc((size_t)w * (size_t)h);
            if (px && a) {
                BITMAPINFO bi = {0};
                bi.bmiHeader.biSize = sizeof bi.bmiHeader;
                bi.bmiHeader.biWidth = w;
                bi.bmiHeader.biHeight = -h;
                bi.bmiHeader.biPlanes = 1;
                bi.bmiHeader.biBitCount = 32;
                bi.bmiHeader.biCompression = BI_RGB;
                HDC dc = GetDC(NULL);
                int got = dc && GetDIBits(dc, ii.hbmColor, 0, h, px, &bi, DIB_RGB_COLORS);
                if (dc)
                    ReleaseDC(NULL, dc);
                if (got) {
                    bool any = false;
                    for (int i = 0; i < w * h; i++) {
                        a[i] = (uint8_t)(px[i] >> 24);
                        any |= a[i] != 0;
                    }
                    if (!any && ii.hbmMask) {
                        BITMAP mb = {0};
                        if (GetObjectW(ii.hbmMask, sizeof mb, &mb) && mb.bmWidth == w && mb.bmHeight >= h * 2) {
                            int stride = ((w + 31) / 32) * 4;
                            uint8_t *bits = mem_alloc((size_t)stride * (size_t)h * 2);
                            if (bits) {
                                BITMAPINFO mi = {0};
                                mi.bmiHeader.biSize = sizeof mi.bmiHeader;
                                mi.bmiHeader.biWidth = w;
                                mi.bmiHeader.biHeight = -2 * h;
                                mi.bmiHeader.biPlanes = 1;
                                mi.bmiHeader.biBitCount = 1;
                                mi.bmiHeader.biCompression = BI_RGB;
                                HDC dc2 = GetDC(NULL);
                                int got2 = dc2 && GetDIBits(dc2, ii.hbmMask, 0, 2 * h, bits, &mi, DIB_RGB_COLORS);
                                if (dc2)
                                    ReleaseDC(NULL, dc2);
                                if (got2)
                                    for (int j = 0; j < h; j++)
                                        for (int i = 0; i < w; i++) {
                                            int byte = i >> 3, bit = 7 - (i & 7);
                                            int and_bit = (bits[j * stride + byte] >> bit) & 1;
                                            int xor_bit = (bits[(h + j) * stride + byte] >> bit) & 1;
                                            int k = j * w + i;
                                            if (and_bit) {
                                                a[k] = 0;
                                            } else {
                                                px[k] = xor_bit ? 0x00FFFFFF : 0;
                                                a[k] = 255;
                                            }
                                        }
                                mem_free(bits);
                            }
                        }
                    }
                    c->px = px;
                    c->alpha = a;
                    c->w = w;
                    c->h = h;
                    ok = true;
                }
            }
            if (!ok) {
                mem_free(px);
                mem_free(a);
            }
        }
    }
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    if (ii.hbmMask) DeleteObject(ii.hbmMask);
    if (!ok)
        return;

    int ow = w, oh = h;
    UINT dpi = (UINT)(96.f * r->scale + 0.5f);
    int tw = GetSystemMetricsForDpi(SM_CXCURSOR, dpi);
    if (tw < 8 || tw > 256)
        tw = ow;
    int th = MAXI(1, oh * tw / ow);
    if (tw != ow || th != oh) {
        uint32_t *np = mem_alloc((size_t)tw * (size_t)th * 4);
        uint8_t *na = mem_alloc((size_t)tw * (size_t)th);
        if (np && na) {
            for (int j = 0; j < th; j++)
                for (int i = 0; i < tw; i++) {
                    int sx = i * ow / tw, sy = j * oh / th;
                    np[j * tw + i] = c->px[sy * ow + sx];
                    na[j * tw + i] = c->alpha[sy * ow + sx];
                }
            mem_free(c->px);
            mem_free(c->alpha);
            c->px = np;
            c->alpha = na;
            c->w = tw;
            c->h = th;
        } else {
            mem_free(np);
            mem_free(na);
        }
    }
    c->hot_x = (int)((int64_t)ii.xHotspot * c->w / ow);
    c->hot_y = (int)((int64_t)ii.yHotspot * c->h / oh);
}

static void rec_ripple_spawn(Rec *r, int sx, int sy, bool right, double now)
{
    int slot = 0;
    double oldest = 1e30;
    for (int i = 0; i < REC_MAX_RIPPLE; i++) {
        if (!r->rip[i].active) {
            slot = i;
            break;
        }
        if (r->rip[i].t0 < oldest) {
            oldest = r->rip[i].t0;
            slot = i;
        }
    }
    r->rip[slot].active = true;
    r->rip[slot].right = right;
    r->rip[slot].x = sx - r->mon_x - r->src_x;
    r->rip[slot].y = sy - r->mon_y - r->src_y;
    r->rip[slot].t0 = now;
}

static void rec_ripple_poll_and_draw(Rec *r, bool enabled, double now)
{
    bool dl = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    bool dr = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    if (enabled && ((dl && !r->btn_l) || (dr && !r->btn_r))) {
        POINT pt;
        if (GetCursorPos(&pt)) {
            if (dl && !r->btn_l)
                rec_ripple_spawn(r, pt.x, pt.y, false, now);
            if (dr && !r->btn_r)
                rec_ripple_spawn(r, pt.x, pt.y, true, now);
        }
    }
    r->btn_l = dl;
    r->btn_r = dr;

    Surf s = {r->work_bgra, r->out_w, 0, 0, {0, 0, r->out_w, r->out_h}};
    for (int i = 0; i < REC_MAX_RIPPLE; i++) {
        RecRipple *rp = &r->rip[i];
        if (!rp->active)
            continue;
        double age = now - rp->t0;
        if (age < 0.0 || age >= 360.0) {
            rp->active = false;
            continue;
        }
        float t = (float)(age / 360.0);
        float ease = 1.f - (1.f - t) * (1.f - t);
        float rad = (6.f + 22.f * ease) * r->scale;
        int alpha = CLAMPI((int)((1.f - t) * 225.f), 0, 255);
        uint32_t col = rp->right ? 0xFF8C24u : 0x1A8CFFu;
        d_disc(&s, (float)rp->x + 0.5f, (float)rp->y + 0.5f, rad, col, alpha / 4);
        d_ellipse(&s, (float)rp->x + 0.5f, (float)rp->y + 0.5f, rad, rad, 2.2f * r->scale, col, alpha);
    }
}

static void rec_cursor_composite(Rec *r)
{
    RecCursor *c = &r->cur;
    CURSORINFO ci = {sizeof ci};
    if (!GetCursorInfo(&ci) || !(ci.flags & CURSOR_SHOWING)) {
        c->visible = false;
        return;
    }
    if (ci.hCursor != c->handle)
        rec_cursor_load(r, ci.hCursor);
    if (!c->px)
        return;
    c->visible = true;
    c->x = (int)ci.ptScreenPos.x - r->mon_x - r->src_x - c->hot_x;
    c->y = (int)ci.ptScreenPos.y - r->mon_y - r->src_y - c->hot_y;
    for (int j = 0; j < c->h; j++) {
        int y = c->y + j;
        if (y < 0 || y >= r->out_h)
            continue;
        uint32_t *row = r->work_bgra + (size_t)y * (size_t)r->out_w;
        for (int i = 0; i < c->w; i++) {
            int x = c->x + i;
            if (x < 0 || x >= r->out_w)
                continue;
            uint8_t a = c->alpha[j * c->w + i];
            if (!a)
                continue;
            uint32_t fg = c->px[j * c->w + i], bg = row[x];
            if (a == 255) {
                row[x] = (fg & 0xFFFFFFu) | 0xFF000000u;
            } else {
                int nb = 255 - a;
                int rr = (((fg >> 16) & 255) * a + ((bg >> 16) & 255) * nb + 127) / 255;
                int gg = (((fg >> 8) & 255) * a + ((bg >> 8) & 255) * nb + 127) / 255;
                int bb = ((fg & 255) * a + (bg & 255) * nb + 127) / 255;
                row[x] = 0xFF000000u | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | (uint32_t)bb;
            }
        }
    }
}

/* ---- DXGI ----------------------------------------------------------------------- */

static bool rect_inside(const RECT *r, int x, int y)
{
    return x >= r->left && x < r->right && y >= r->top && y < r->bottom;
}

static HRESULT rec_open_output(Rec *r, HMONITOR mon, RECT region)
{
    if (!r->create_factory || !r->create_device)
        return E_NOINTERFACE;
    IDXGIFactory1 *factory = NULL;
    HRESULT hr = r->create_factory(&k_iid_factory1, (void **)&factory);
    if (FAILED(hr))
        return hr;
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    bool found = false;
    for (UINT ai = 0; !found; ai++) {
        IDXGIAdapter1 *ad = NULL;
        hr = IDXGIFactory1_EnumAdapters1(factory, ai, &ad);
        if (FAILED(hr))
            break;
        ID3D11Device *dev = NULL;
        ID3D11DeviceContext *ctx = NULL;
        hr = r->create_device((IDXGIAdapter *)ad, D3D_DRIVER_TYPE_UNKNOWN, NULL,
                              D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 3, D3D11_SDK_VERSION, &dev, NULL, &ctx);
        if (FAILED(hr)) {
            IDXGIAdapter1_Release(ad);
            continue;
        }
        for (UINT oi = 0; !found; oi++) {
            IDXGIOutput *out = NULL;
            hr = IDXGIAdapter1_EnumOutputs(ad, oi, &out);
            if (FAILED(hr))
                break;
            DXGI_OUTPUT_DESC d;
            if (SUCCEEDED(IDXGIOutput_GetDesc(out, &d)) && d.AttachedToDesktop &&
                (d.Monitor == mon || rect_inside(&d.DesktopCoordinates, region.left, region.top))) {
                IDXGIOutput1 *out1 = NULL;
                if (SUCCEEDED(IDXGIOutput_QueryInterface(out, &k_iid_output1, (void **)&out1))) {
                    IDXGIOutputDuplication *dupl = NULL;
                    hr = IDXGIOutput1_DuplicateOutput(out1, (IUnknown *)dev, &dupl);
                    IDXGIOutput1_Release(out1);
                    if (SUCCEEDED(hr)) {
                        DXGI_OUTDUPL_DESC dd = {0};
                        IDXGIOutputDuplication_GetDesc(dupl, &dd);
                        if (dd.ModeDesc.Format != DXGI_FORMAT_B8G8R8A8_UNORM) {
                            IDXGIOutputDuplication_Release(dupl);
                            IDXGIOutput_Release(out);
                            continue;
                        }
                        int tw = d.DesktopCoordinates.right - d.DesktopCoordinates.left;
                        int th = d.DesktopCoordinates.bottom - d.DesktopCoordinates.top;
                        int x0 = CLAMPI(region.left - d.DesktopCoordinates.left, 0, tw);
                        int y0 = CLAMPI(region.top - d.DesktopCoordinates.top, 0, th);
                        int x1 = CLAMPI(region.right - d.DesktopCoordinates.left, 0, tw);
                        int y1 = CLAMPI(region.bottom - d.DesktopCoordinates.top, 0, th);
                        int ow = (x1 - x0) & ~1, oh = (y1 - y0) & ~1;
                        if (ow >= 2 && oh >= 2) {
                            r->dev = dev;
                            r->ctx = ctx;
                            r->dupl = dupl;
                            r->tex_w = tw;
                            r->tex_h = th;
                            r->mon_x = d.DesktopCoordinates.left;
                            r->mon_y = d.DesktopCoordinates.top;
                            r->src_x = x0;
                            r->src_y = y0;
                            r->out_w = ow;
                            r->out_h = oh;
                            found = true;
                        } else {
                            IDXGIOutputDuplication_Release(dupl);
                        }
                    }
                }
            }
            IDXGIOutput_Release(out);
        }
        IDXGIAdapter1_Release(ad);
        if (!found) {
            ID3D11DeviceContext_Release(ctx);
            ID3D11Device_Release(dev);
        }
    }
    IDXGIFactory1_Release(factory);
    return found ? S_OK : E_FAIL;
}

static HRESULT rec_open_gdi(Rec *r, HMONITOR mon, RECT region)
{
    MONITORINFO mi = {sizeof mi};
    if (!GetMonitorInfoW(mon, &mi))
        return E_FAIL;
    RECT selected;
    if (!IntersectRect(&selected, &region, &mi.rcMonitor))
        return E_INVALIDARG;
    int w = (selected.right - selected.left) & ~1;
    int h = (selected.bottom - selected.top) & ~1;
    if (w < 2 || h < 2)
        return E_INVALIDARG;
    if (!img_create(&r->gdi, w, h))
        return E_OUTOFMEMORY;
    r->gdi_mode = true;
    r->out_w = w;
    r->out_h = h;
    r->mon_x = mi.rcMonitor.left;
    r->mon_y = mi.rcMonitor.top;
    r->src_x = selected.left - r->mon_x;
    r->src_y = selected.top - r->mon_y;
    r->region = (RECT){selected.left, selected.top, selected.left + w, selected.top + h};
    return S_OK;
}

static HRESULT rec_grab_gdi(Rec *r, bool *got)
{
    *got = false;
    HDC dc = GetDC(NULL);
    if (!dc)
        return E_FAIL;
    bool ok = BitBlt(r->gdi.dc, 0, 0, r->out_w, r->out_h, dc,
                     r->region.left, r->region.top, SRCCOPY) != FALSE;
    ReleaseDC(NULL, dc);
    if (!ok || !GdiFlush())
        return E_FAIL;
    /* Keep the desktop separate: both encoders use the existing optional cursor/ripple compositor. */
    memcpy(r->clean_bgra, r->gdi.px, (size_t)r->out_w * (size_t)r->out_h * 4);
    *got = true;
    return S_OK;
}

static void rec_release_display(Rec *r)
{
    if (r->dupl) { IDXGIOutputDuplication_Release(r->dupl); r->dupl = NULL; }
    if (r->staging) { ID3D11Texture2D_Release(r->staging); r->staging = NULL; }
    if (r->ctx) { ID3D11DeviceContext_Release(r->ctx); r->ctx = NULL; }
    if (r->dev) { ID3D11Device_Release(r->dev); r->dev = NULL; }
}

static HRESULT rec_open_staging(Rec *r)
{
    D3D11_TEXTURE2D_DESC d = {0};
    d.Width = (UINT)r->tex_w;
    d.Height = (UINT)r->tex_h;
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_STAGING;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    return ID3D11Device_CreateTexture2D(r->dev, &d, NULL, &r->staging);
}

static HRESULT rec_open_capture(Rec *r)
{
    HRESULT hr = rec_open_output(r, r->mon, r->region);
    if (SUCCEEDED(hr))
        hr = rec_open_staging(r);
    if (FAILED(hr)) {
        rec_log(L"DXGI unavailable, trying GDI", hr);
        rec_release_display(r);
        hr = rec_open_gdi(r, r->mon, r->region);
    }
    return hr;
}

static HRESULT rec_reopen(Rec *r)
{
    int w = r->out_w, h = r->out_h;
    rec_release_display(r);
    HRESULT hr = rec_open_capture(r);
    if (SUCCEEDED(hr) && (r->out_w != w || r->out_h != h))
        hr = E_ABORT;
    r->out_w = w;
    r->out_h = h;
    if (FAILED(hr))
        rec_release_display(r);
    return hr;
}

/* Copies only the cropped desktop rect into clean_bgra when a new desktop image arrived. */
static HRESULT rec_grab(Rec *r, UINT timeout, bool *got)
{
    if (r->gdi_mode)
        return rec_grab_gdi(r, got);
    *got = false;
    DXGI_OUTDUPL_FRAME_INFO fi = {0};
    IDXGIResource *res = NULL;
    HRESULT hr = IDXGIOutputDuplication_AcquireNextFrame(r->dupl, timeout, &fi, &res);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT)
        return S_FALSE;
    if (FAILED(hr))
        return hr;
    ID3D11Texture2D *tex = NULL;
    bool copied = false;
    if (res && fi.LastPresentTime.QuadPart != 0 &&
        SUCCEEDED(IDXGIResource_QueryInterface(res, &k_iid_texture2d, (void **)&tex))) {
        ID3D11DeviceContext_CopyResource(r->ctx, (ID3D11Resource *)r->staging, (ID3D11Resource *)tex);
        ID3D11Texture2D_Release(tex);
        copied = true;
    }
    if (res)
        IDXGIResource_Release(res);
    IDXGIOutputDuplication_ReleaseFrame(r->dupl);
    if (!copied)
        return S_FALSE;

    D3D11_MAPPED_SUBRESOURCE map;
    hr = ID3D11DeviceContext_Map(r->ctx, (ID3D11Resource *)r->staging, 0, D3D11_MAP_READ, 0, &map);
    if (FAILED(hr))
        return hr;
    const uint8_t *src = (const uint8_t *)map.pData;
    const size_t row_bytes = (size_t)r->out_w * 4;
    for (int j = 0; j < r->out_h; j++) {
        const uint32_t *srow = (const uint32_t *)(src + (size_t)(r->src_y + j) * (size_t)map.RowPitch) + r->src_x;
        memcpy(r->clean_bgra + (size_t)j * (size_t)r->out_w, srow, row_bytes);
    }
    ID3D11DeviceContext_Unmap(r->ctx, (ID3D11Resource *)r->staging, 0);
    *got = true;
    return S_OK;
}

/* ---- WASAPI audio (loopback & microphone -> 48kHz stereo PCM16 ring) ------------ */

static void rec_aud_src_close(RecAudSrc *s)
{
    if (s->client) {
        IAudioClient_Stop(s->client);
        IAudioClient_Release(s->client);
        s->client = NULL;
    }
    if (s->cap) {
        IAudioCaptureClient_Release(s->cap);
        s->cap = NULL;
    }
    mem_free(s->ring);
    s->ring = NULL;
    s->rd = s->wr = s->count = 0;
}

static bool rec_aud_src_open(Rec *r, RecAudSrc *s, IMMDeviceEnumerator *en, bool loopback)
{
    memset(s, 0, sizeof *s);
    IMMDevice *dev = NULL;
    HRESULT hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, loopback ? eRender : eCapture, eConsole, &dev);
    if (FAILED(hr) || !dev)
        return false;
    hr = IMMDevice_Activate(dev, &k_iid_ac, CLSCTX_ALL, NULL, (void **)&s->client);
    IMMDevice_Release(dev);
    if (FAILED(hr) || !s->client)
        return false;
    WAVEFORMATEX *wf = NULL;
    hr = IAudioClient_GetMixFormat(s->client, &wf);
    if (FAILED(hr) || !wf) {
        rec_aud_src_close(s);
        return false;
    }
    bool fmt_ok = false;
    if (wf->wFormatTag == WAVE_FORMAT_IEEE_FLOAT && wf->wBitsPerSample == 32) {
        s->is_float = true;
        fmt_ok = true;
    } else if (wf->wFormatTag == WAVE_FORMAT_PCM && wf->wBitsPerSample == 16) {
        s->is_float = false;
        fmt_ok = true;
    } else if (wf->wFormatTag == WAVE_FORMAT_EXTENSIBLE && wf->cbSize >= 22) {
        WAVEFORMATEXTENSIBLE *ex = (WAVEFORMATEXTENSIBLE *)wf;
        if (!memcmp(&ex->SubFormat, &k_sub_float, sizeof(GUID)) && wf->wBitsPerSample == 32) {
            s->is_float = true;
            fmt_ok = true;
        } else if (!memcmp(&ex->SubFormat, &k_sub_pcm, sizeof(GUID)) && wf->wBitsPerSample == 16) {
            s->is_float = false;
            fmt_ok = true;
        }
    }
    s->rate = (int)wf->nSamplesPerSec;
    s->ch = (int)wf->nChannels;
    s->bits = (int)wf->wBitsPerSample;
    if (fmt_ok && s->rate >= 8000 && s->rate <= 192000 && s->ch >= 1) {
        DWORD flags = loopback ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0;
        hr = IAudioClient_Initialize(s->client, AUDCLNT_SHAREMODE_SHARED, flags, 2000000, 0, wf, NULL);
    } else {
        hr = E_FAIL;
    }
    r->co_free(wf);
    if (FAILED(hr)) {
        rec_aud_src_close(s);
        return false;
    }
    hr = IAudioClient_GetService(s->client, &k_iid_acc, (void **)&s->cap);
    if (FAILED(hr) || !s->cap) {
        rec_aud_src_close(s);
        return false;
    }
    s->ring = mem_alloc((size_t)REC_AUD_RING * 2 * sizeof(int16_t));
    if (!s->ring || FAILED(IAudioClient_Start(s->client))) {
        rec_aud_src_close(s);
        return false;
    }
    return true;
}

static inline int16_t f32_to_i16(float v)
{
    int x = (int)lroundf(fmaxf(-1.f, fminf(1.f, v)) * 32767.f);
    return (int16_t)CLAMPI(x, -32768, 32767);
}

static void rec_aud_push(RecAudSrc *s, int16_t l, int16_t r)
{
    if (s->count >= REC_AUD_RING) {
        s->rd = (s->rd + 1) % REC_AUD_RING;
        s->count--;
    }
    s->ring[s->wr * 2] = l;
    s->ring[s->wr * 2 + 1] = r;
    s->wr = (s->wr + 1) % REC_AUD_RING;
    s->count++;
}

static void rec_aud_src_drain(RecAudSrc *s, bool discard)
{
    if (!s->cap)
        return;
    const double step = (double)s->rate / (double)REC_AUD_RATE;
    UINT32 pkt = 0;
    while (SUCCEEDED(IAudioCaptureClient_GetNextPacketSize(s->cap, &pkt)) && pkt > 0) {
        BYTE *data = NULL;
        UINT32 nf = 0;
        DWORD flags = 0;
        if (FAILED(IAudioCaptureClient_GetBuffer(s->cap, &data, &nf, &flags, NULL, NULL)))
            break;
        if (!discard && nf > 0) {
            bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || !data;
            for (UINT32 i = 0; i < nf; i++) {
                float fl = 0.f, fr = 0.f;
                if (!silent) {
                    if (s->is_float) {
                        const float *p = (const float *)data + (size_t)i * (size_t)s->ch;
                        fl = p[0];
                        fr = s->ch > 1 ? p[1] : fl;
                    } else {
                        const int16_t *p = (const int16_t *)data + (size_t)i * (size_t)s->ch;
                        fl = (float)p[0] / 32768.f;
                        fr = s->ch > 1 ? (float)p[1] / 32768.f : fl;
                    }
                }
                while (s->frac < 1.0) {
                    float t = (float)s->frac;
                    float ol = s->prev_l + (fl - s->prev_l) * t;
                    float orv = s->prev_r + (fr - s->prev_r) * t;
                    rec_aud_push(s, f32_to_i16(ol), f32_to_i16(orv));
                    s->frac += step;
                }
                s->frac -= 1.0;
                s->prev_l = fl;
                s->prev_r = fr;
            }
            /* Cap buffered latency at 250ms. */
            if (s->count > REC_AUD_RATE / 4) {
                int drop = s->count - REC_AUD_RATE / 8;
                s->rd = (s->rd + drop) % REC_AUD_RING;
                s->count -= drop;
            }
        }
        IAudioCaptureClient_ReleaseBuffer(s->cap, nf);
    }
}

static bool rec_aud_pop(RecAudSrc *s, int16_t *l, int16_t *r)
{
    if (!s->cap || s->count <= 0)
        return false;
    *l = s->ring[s->rd * 2];
    *r = s->ring[s->rd * 2 + 1];
    s->rd = (s->rd + 1) % REC_AUD_RING;
    s->count--;
    return true;
}

static bool rec_aud_open(Rec *r, int mode)
{
    if (mode == REC_AUD_OFF || !r->co_create || !r->co_free)
        return false;
    IMMDeviceEnumerator *en = NULL;
    if (FAILED(r->co_create(&k_clsid_mmdev, NULL, CLSCTX_ALL, &k_iid_mmdev, (void **)&en)) || !en)
        return false;
    bool ok = false;
    if (mode == REC_AUD_SYS || mode == REC_AUD_BOTH)
        ok |= rec_aud_src_open(r, &r->aud_sys, en, true);
    if (mode == REC_AUD_MIC || mode == REC_AUD_BOTH)
        ok |= rec_aud_src_open(r, &r->aud_mic, en, false);
    IMMDeviceEnumerator_Release(en);
    return ok;
}

/* ---- WIC animated GIF writer ---------------------------------------------------- */

static HRESULT rec_gif_open(Rec *r, const WCHAR *path)
{
    HRESULT hr = r->co_create(&k_clsid_wic, NULL, CLSCTX_INPROC_SERVER, &k_iid_wic, (void **)&r->wic);
    if (FAILED(hr))
        return hr;
    hr = IWICImagingFactory_CreateStream(r->wic, &r->gstream);
    if (FAILED(hr))
        return hr;
    hr = IWICStream_InitializeFromFilename(r->gstream, path, GENERIC_WRITE);
    if (FAILED(hr))
        return hr;
    hr = IWICImagingFactory_CreateEncoder(r->wic, &k_fmt_gif, NULL, &r->genc);
    if (FAILED(hr))
        return hr;
    hr = IWICBitmapEncoder_Initialize(r->genc, (IStream *)r->gstream, WICBitmapEncoderNoCache);
    if (FAILED(hr))
        return hr;
    IWICMetadataQueryWriter *mqw = NULL;
    if (SUCCEEDED(IWICBitmapEncoder_GetMetadataQueryWriter(r->genc, &mqw)) && mqw) {
        static const BYTE kApp[11] = {'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0'};
        static const BYTE kData[5] = {3, 1, 0, 0, 0};
        PROPVARIANT pv;
        memset(&pv, 0, sizeof pv);
        pv.vt = VT_UI1 | VT_VECTOR;
        pv.caub.cElems = 11;
        pv.caub.pElems = (BYTE *)kApp;
        IWICMetadataQueryWriter_SetMetadataByName(mqw, L"/appext/Application", &pv);
        pv.caub.cElems = 5;
        pv.caub.pElems = (BYTE *)kData;
        IWICMetadataQueryWriter_SetMetadataByName(mqw, L"/appext/Data", &pv);
        IWICMetadataQueryWriter_Release(mqw);
    }
    return S_OK;
}

static HRESULT rec_gif_write_frame(Rec *r)
{
    IWICBitmapFrameEncode *frame = NULL;
    IWICBitmap *bmp = NULL;
    IWICPalette *pal = NULL;
    IWICFormatConverter *conv = NULL;
    HRESULT hr = IWICBitmapEncoder_CreateNewFrame(r->genc, &frame, NULL);
    if (FAILED(hr))
        goto done;
    hr = IWICBitmapFrameEncode_Initialize(frame, NULL);
    if (FAILED(hr))
        goto done;
    IWICMetadataQueryWriter *mqw = NULL;
    if (SUCCEEDED(IWICBitmapFrameEncode_GetMetadataQueryWriter(frame, &mqw)) && mqw) {
        PROPVARIANT pv;
        memset(&pv, 0, sizeof pv);
        pv.vt = VT_UI2;
        pv.uiVal = (USHORT)MAXI(2, (100 + r->fps / 2) / r->fps);
        IWICMetadataQueryWriter_SetMetadataByName(mqw, L"/grctlext/Delay", &pv);
        pv.vt = VT_UI1;
        pv.bVal = 1; /* do not dispose */
        IWICMetadataQueryWriter_SetMetadataByName(mqw, L"/grctlext/Disposal", &pv);
        IWICMetadataQueryWriter_Release(mqw);
    }
    UINT stride = (UINT)r->out_w * 4;
    hr = IWICImagingFactory_CreateBitmapFromMemory(r->wic, (UINT)r->out_w, (UINT)r->out_h, &k_wic_bgr32, stride,
                                                   stride * (UINT)r->out_h, (BYTE *)r->work_bgra, &bmp);
    if (FAILED(hr))
        goto done;
    hr = IWICImagingFactory_CreatePalette(r->wic, &pal);
    if (FAILED(hr))
        goto done;
    hr = IWICPalette_InitializeFromBitmap(pal, (IWICBitmapSource *)bmp, 256, FALSE);
    if (FAILED(hr))
        goto done;
    hr = IWICImagingFactory_CreateFormatConverter(r->wic, &conv);
    if (FAILED(hr))
        goto done;
    hr = IWICFormatConverter_Initialize(conv, (IWICBitmapSource *)bmp, &k_wic_idx8,
                                        WICBitmapDitherTypeErrorDiffusion, pal, 0.0, WICBitmapPaletteTypeCustom);
    if (FAILED(hr))
        goto done;
    hr = IWICBitmapFrameEncode_SetSize(frame, (UINT)r->out_w, (UINT)r->out_h);
    if (SUCCEEDED(hr))
        hr = IWICBitmapFrameEncode_SetPalette(frame, pal);
    if (SUCCEEDED(hr))
        hr = IWICBitmapFrameEncode_WriteSource(frame, (IWICBitmapSource *)conv, NULL);
    if (SUCCEEDED(hr))
        hr = IWICBitmapFrameEncode_Commit(frame);
done:
    if (conv) IWICFormatConverter_Release(conv);
    if (pal) IWICPalette_Release(pal);
    if (bmp) IWICBitmap_Release(bmp);
    if (frame) IWICBitmapFrameEncode_Release(frame);
    return hr;
}

/* ---- Media Foundation H.264 + optional AAC writer ------------------------------- */

static HRESULT rec_open_writer_try(Rec *r, const WCHAR *path, int fps, bool with_audio)
{
    IMFMediaType *vout = NULL, *vin = NULL, *aout = NULL, *ain = NULL;
    HRESULT hr = r->create_writer(path, NULL, NULL, &r->writer);
    if (FAILED(hr))
        goto done;
    hr = r->create_media_type(&vout);
    if (FAILED(hr))
        goto done;
    IMFMediaType_SetGUID(vout, &k_mt_major, &k_mt_video);
    IMFMediaType_SetGUID(vout, &k_mt_subtype, &k_fmt_h264);
    IMFMediaType_SetUINT32(vout, &k_mt_bitrate,
                           (UINT32)CLAMPI((int)((int64_t)r->out_w * r->out_h * fps / 10), 1000000, 40000000));
    IMFMediaType_SetUINT32(vout, &k_mt_interlace, 2);
    IMFMediaType_SetUINT64(vout, &k_mt_frame_size, ((UINT64)r->out_w << 32) | (UINT32)r->out_h);
    IMFMediaType_SetUINT64(vout, &k_mt_frame_rate, ((UINT64)fps << 32) | 1);
    IMFMediaType_SetUINT64(vout, &k_mt_par, (1ULL << 32) | 1);
    hr = IMFSinkWriter_AddStream(r->writer, vout, &r->vstream);
    if (FAILED(hr))
        goto done;

    hr = r->create_media_type(&vin);
    if (FAILED(hr))
        goto done;
    IMFMediaType_SetGUID(vin, &k_mt_major, &k_mt_video);
    IMFMediaType_SetGUID(vin, &k_mt_subtype, &k_fmt_nv12);
    IMFMediaType_SetUINT32(vin, &k_mt_interlace, 2);
    IMFMediaType_SetUINT32(vin, &k_mt_stride, (UINT32)r->out_w);
    IMFMediaType_SetUINT32(vin, &k_mt_indep, 1);
    IMFMediaType_SetUINT32(vin, &k_mt_fixed, 1);
    IMFMediaType_SetUINT64(vin, &k_mt_frame_size, ((UINT64)r->out_w << 32) | (UINT32)r->out_h);
    IMFMediaType_SetUINT64(vin, &k_mt_frame_rate, ((UINT64)fps << 32) | 1);
    IMFMediaType_SetUINT64(vin, &k_mt_par, (1ULL << 32) | 1);
    hr = IMFSinkWriter_SetInputMediaType(r->writer, r->vstream, vin, NULL);
    if (FAILED(hr))
        goto done;

    if (with_audio) {
        hr = r->create_media_type(&aout);
        if (FAILED(hr))
            goto done;
        IMFMediaType_SetGUID(aout, &k_mt_major, &k_mt_audio);
        IMFMediaType_SetGUID(aout, &k_mt_subtype, &k_fmt_aac);
        IMFMediaType_SetUINT32(aout, &k_mt_aud_ch, 2);
        IMFMediaType_SetUINT32(aout, &k_mt_aud_rate, REC_AUD_RATE);
        IMFMediaType_SetUINT32(aout, &k_mt_aud_bits, 16);
        IMFMediaType_SetUINT32(aout, &k_mt_aud_avg, 16000); /* 128 kbps */
        IMFMediaType_SetUINT32(aout, &k_mt_aac_pt, 0);
        hr = IMFSinkWriter_AddStream(r->writer, aout, &r->astream);
        if (FAILED(hr))
            goto done;

        hr = r->create_media_type(&ain);
        if (FAILED(hr))
            goto done;
        IMFMediaType_SetGUID(ain, &k_mt_major, &k_mt_audio);
        IMFMediaType_SetGUID(ain, &k_mt_subtype, &k_fmt_pcm);
        IMFMediaType_SetUINT32(ain, &k_mt_aud_ch, 2);
        IMFMediaType_SetUINT32(ain, &k_mt_aud_rate, REC_AUD_RATE);
        IMFMediaType_SetUINT32(ain, &k_mt_aud_bits, 16);
        IMFMediaType_SetUINT32(ain, &k_mt_aud_align, 4);
        IMFMediaType_SetUINT32(ain, &k_mt_aud_avg, REC_AUD_RATE * 4);
        hr = IMFSinkWriter_SetInputMediaType(r->writer, r->astream, ain, NULL);
        if (FAILED(hr))
            goto done;
    }

    hr = IMFSinkWriter_BeginWriting(r->writer);
    if (FAILED(hr))
        goto done;

    hr = r->create_sample(&r->vsample);
    if (SUCCEEDED(hr))
        hr = r->create_memory_buffer((DWORD)((size_t)r->out_w * (size_t)r->out_h * 3 / 2), &r->vbuf);
    if (SUCCEEDED(hr))
        hr = IMFSample_AddBuffer(r->vsample, r->vbuf);
    if (SUCCEEDED(hr) && with_audio) {
        hr = r->create_sample(&r->asample);
        if (SUCCEEDED(hr))
            hr = r->create_memory_buffer(REC_AUD_CHUNK * 4, &r->abuf);
        if (SUCCEEDED(hr))
            hr = IMFSample_AddBuffer(r->asample, r->abuf);
    }
    if (SUCCEEDED(hr))
        r->audio_on = with_audio;
done:
    if (ain) IMFMediaType_Release(ain);
    if (aout) IMFMediaType_Release(aout);
    if (vin) IMFMediaType_Release(vin);
    if (vout) IMFMediaType_Release(vout);
    if (FAILED(hr)) {
        if (r->vsample) { IMFSample_Release(r->vsample); r->vsample = NULL; }
        if (r->vbuf) { IMFMediaBuffer_Release(r->vbuf); r->vbuf = NULL; }
        if (r->asample) { IMFSample_Release(r->asample); r->asample = NULL; }
        if (r->abuf) { IMFMediaBuffer_Release(r->abuf); r->abuf = NULL; }
        if (r->writer) { IMFSinkWriter_Release(r->writer); r->writer = NULL; }
    }
    return hr;
}

static HRESULT rec_write_video(Rec *r, LONGLONG ts)
{
    const DWORD len = (DWORD)((size_t)r->out_w * (size_t)r->out_h * 3 / 2);
    BYTE *p = NULL;
    DWORD max = 0, cur = 0;
    HRESULT hr = IMFMediaBuffer_Lock(r->vbuf, &p, &max, &cur);
    if (FAILED(hr))
        return hr;
    memcpy(p, r->nv12, len);
    IMFMediaBuffer_SetCurrentLength(r->vbuf, len);
    IMFMediaBuffer_Unlock(r->vbuf);
    IMFSample_SetSampleTime(r->vsample, ts);
    IMFSample_SetSampleDuration(r->vsample, 10000000LL / r->fps);
    return IMFSinkWriter_WriteSample(r->writer, r->vstream, r->vsample);
}

static void rec_audio_pump(Rec *r, double elapsed_ms, bool paused, bool muted)
{
    if (!r->audio_on)
        return;
    rec_aud_src_drain(&r->aud_sys, paused || muted);
    rec_aud_src_drain(&r->aud_mic, paused || muted);
    if (paused)
        return;
    while ((double)(r->aud_written + REC_AUD_CHUNK) * 1000.0 / (double)REC_AUD_RATE <= elapsed_ms) {
        int16_t mix[REC_AUD_CHUNK * 2];
        if (muted) {
            memset(mix, 0, sizeof mix);
        } else {
            for (int i = 0; i < REC_AUD_CHUNK; i++) {
                int16_t sl = 0, sr = 0, ml = 0, mr = 0;
                rec_aud_pop(&r->aud_sys, &sl, &sr);
                rec_aud_pop(&r->aud_mic, &ml, &mr);
                mix[i * 2] = (int16_t)CLAMPI((int)sl + (int)ml, -32768, 32767);
                mix[i * 2 + 1] = (int16_t)CLAMPI((int)sr + (int)mr, -32768, 32767);
            }
        }
        BYTE *p = NULL;
        DWORD max = 0, cur = 0;
        if (SUCCEEDED(IMFMediaBuffer_Lock(r->abuf, &p, &max, &cur))) {
            memcpy(p, mix, sizeof mix);
            IMFMediaBuffer_SetCurrentLength(r->abuf, sizeof mix);
            IMFMediaBuffer_Unlock(r->abuf);
            LONGLONG ts = r->aud_written * 10000000LL / REC_AUD_RATE;
            IMFSample_SetSampleTime(r->asample, ts);
            IMFSample_SetSampleDuration(r->asample, (LONGLONG)REC_AUD_CHUNK * 10000000LL / REC_AUD_RATE);
            IMFSinkWriter_WriteSample(r->writer, r->astream, r->asample);
        }
        r->aud_written += REC_AUD_CHUNK;
    }
}

/* ---- lifecycle ------------------------------------------------------------------- */

static HRESULT rec_close(Rec *r)
{
    HRESULT result = S_OK;
    if (r->writer) {
        HRESULT hr = IMFSinkWriter_Finalize(r->writer);
        if (FAILED(hr)) {
            rec_log(L"finalize", hr);
            result = hr;
        }
        IMFSinkWriter_Release(r->writer);
        r->writer = NULL;
    }
    if (r->genc) {
        HRESULT hr = IWICBitmapEncoder_Commit(r->genc);
        if (FAILED(hr)) {
            rec_log(L"gif_commit", hr);
            result = hr;
        }
        IWICBitmapEncoder_Release(r->genc);
        r->genc = NULL;
    }
    if (r->gstream) { IWICStream_Release(r->gstream); r->gstream = NULL; }
    if (r->wic) { IWICImagingFactory_Release(r->wic); r->wic = NULL; }
    rec_aud_src_close(&r->aud_sys);
    rec_aud_src_close(&r->aud_mic);
    if (r->vsample) { IMFSample_Release(r->vsample); r->vsample = NULL; }
    if (r->vbuf) { IMFMediaBuffer_Release(r->vbuf); r->vbuf = NULL; }
    if (r->asample) { IMFSample_Release(r->asample); r->asample = NULL; }
    if (r->abuf) { IMFMediaBuffer_Release(r->abuf); r->abuf = NULL; }
    rec_release_display(r);
    img_destroy(&r->gdi);
    r->gdi_mode = false;
    mem_free(r->clean_bgra);
    mem_free(r->work_bgra);
    mem_free(r->nv12);
    r->clean_bgra = r->work_bgra = NULL;
    r->nv12 = NULL;
    rec_cursor_free(&r->cur);
    if (r->mf_started && r->mf_shutdown) r->mf_shutdown();
    if (r->com_owned && r->co_uninit) r->co_uninit();
    if (r->mfreadwrite) FreeLibrary(r->mfreadwrite);
    if (r->mfplat) FreeLibrary(r->mfplat);
    if (r->d3d11) FreeLibrary(r->d3d11);
    if (r->dxgi) FreeLibrary(r->dxgi);
    if (r->ole32) FreeLibrary(r->ole32);
    return result;
}

static HRESULT rec_open(Rec *r, const RecParams *p)
{
    memset(r, 0, sizeof *r);
    r->format = p->format;
    r->fps = CLAMPI(p->fps, 5, 60);
    r->ole32 = LoadLibraryW(L"ole32.dll");
    r->dxgi = LoadLibraryW(L"dxgi.dll");
    r->d3d11 = LoadLibraryW(L"d3d11.dll");
    if (!r->ole32)
        return HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND);
    PFN_CoInitializeEx co_init = (PFN_CoInitializeEx)(void *)GetProcAddress(r->ole32, "CoInitializeEx");
    r->co_uninit = (PFN_CoUninitialize)(void *)GetProcAddress(r->ole32, "CoUninitialize");
    r->co_create = (PFN_CoCreateInstance)(void *)GetProcAddress(r->ole32, "CoCreateInstance");
    r->co_free = (PFN_CoTaskMemFree)(void *)GetProcAddress(r->ole32, "CoTaskMemFree");
    if (r->dxgi)
        r->create_factory = (PFN_CreateDXGIFactory1)(void *)GetProcAddress(r->dxgi, "CreateDXGIFactory1");
    if (r->d3d11)
        r->create_device = (PFN_D3D11CreateDevice)(void *)GetProcAddress(r->d3d11, "D3D11CreateDevice");
    if (!co_init || !r->co_uninit || !r->co_create)
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);

    HRESULT hr = co_init(NULL, COINIT_MULTITHREADED);
    r->com_owned = hr == S_OK || hr == S_FALSE;
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE)
        return hr;

    if (r->format == REC_FMT_MP4) {
        r->mfplat = LoadLibraryW(L"mfplat.dll");
        r->mfreadwrite = LoadLibraryW(L"mfreadwrite.dll");
        if (!r->mfplat || !r->mfreadwrite)
            return HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND);
        PFN_MFStartup mf_start = (PFN_MFStartup)(void *)GetProcAddress(r->mfplat, "MFStartup");
        r->mf_shutdown = (PFN_MFShutdown)(void *)GetProcAddress(r->mfplat, "MFShutdown");
        r->create_media_type = (PFN_MFCreateMediaType)(void *)GetProcAddress(r->mfplat, "MFCreateMediaType");
        r->create_memory_buffer = (PFN_MFCreateMemoryBuffer)(void *)GetProcAddress(r->mfplat, "MFCreateMemoryBuffer");
        r->create_sample = (PFN_MFCreateSample)(void *)GetProcAddress(r->mfplat, "MFCreateSample");
        r->create_writer =
            (PFN_MFCreateSinkWriterFromURL)(void *)GetProcAddress(r->mfreadwrite, "MFCreateSinkWriterFromURL");
        if (!mf_start || !r->mf_shutdown || !r->create_media_type || !r->create_memory_buffer ||
            !r->create_sample || !r->create_writer)
            return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
        hr = mf_start(REC_MF_VERSION, 0);
        if (FAILED(hr))
            return hr;
        r->mf_started = true;
    }

    POINT mid = {p->region.left + (p->region.right - p->region.left) / 2,
                 p->region.top + (p->region.bottom - p->region.top) / 2};
    r->scale = dpi_scale_at(mid);
    if (r->scale < 1.f)
        r->scale = 1.f;
    r->mon = MonitorFromRect(&p->region, MONITOR_DEFAULTTONEAREST);
    r->region = p->region;
    hr = rec_open_capture(r);
    if (FAILED(hr))
        return hr;

    size_t npx = (size_t)r->out_w * (size_t)r->out_h;
    r->clean_bgra = mem_alloc(npx * 4);
    r->work_bgra = mem_alloc(npx * 4);
    if (!r->clean_bgra || !r->work_bgra)
        return E_OUTOFMEMORY;

    if (r->format == REC_FMT_GIF)
        return rec_gif_open(r, p->path);

    r->nv12 = mem_alloc(npx * 3 / 2);
    if (!r->nv12)
        return E_OUTOFMEMORY;
    bool want_aud = rec_aud_open(r, p->audio);
    hr = rec_open_writer_try(r, p->path, r->fps, want_aud);
    if (FAILED(hr) && want_aud) {
        /* Graceful degradation to video-only if AAC stream setup fails. */
        rec_aud_src_close(&r->aud_sys);
        rec_aud_src_close(&r->aud_mic);
        DeleteFileW(p->path);
        hr = rec_open_writer_try(r, p->path, r->fps, false);
    }
    return hr;
}

HRESULT rec_session_run(const RecParams *p, HANDLE stop, HANDLE pause, int max_ms,
                        HWND notify_wnd, UINT msg_started, bool *out_audio_active)
{
    Rec r;
    HRESULT hr = rec_open(&r, p);
    if (FAILED(hr)) {
        rec_log(L"open", hr);
        (void)rec_close(&r);
        DeleteFileW(p->path);
        return hr;
    }
    if (out_audio_active)
        *out_audio_active = r.audio_on;
    if (notify_wnd && msg_started)
        PostMessageW(notify_wnd, msg_started, r.audio_on ? 1 : 0, 0);

    double start = now_ms(), paused_at = 0, paused_total = 0, retry_at = 0;
    int last = -1;
    bool have = false, paused = false;
    r.btn_l = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    r.btn_r = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;

    for (;;) {
        bool stopping = stop && WaitForSingleObject(stop, 0) == WAIT_OBJECT_0;
        bool want_paused = pause && WaitForSingleObject(pause, 0) == WAIT_OBJECT_0;
        double now = now_ms();
        if (want_paused != paused) {
            if (want_paused)
                paused_at = now;
            else
                paused_total += now - paused_at;
            paused = want_paused;
        }
        bool muted = p->mute && InterlockedCompareExchange((volatile LONG *)p->mute, 0, 0) != 0;
        if (paused) {
            rec_audio_pump(&r, now - start - paused_total, true, muted);
            if (stopping)
                break;
            Sleep(10);
            continue;
        }
        double elapsed = now - start - paused_total;
        if (max_ms > 0 && elapsed >= max_ms)
            break;
        if (have)
            rec_audio_pump(&r, elapsed, false, muted);

        int frame = (int)(elapsed * r.fps / 1000.0);
        if (frame <= last) {
            if (stopping)
                break;
            Sleep(1);
            continue;
        }
        bool got = false;
        hr = (r.gdi_mode || r.dupl) ? rec_grab(&r, have ? 0 : 100, &got) : DXGI_ERROR_ACCESS_LOST;
        if (hr == DXGI_ERROR_ACCESS_LOST) {
            if (now_ms() >= retry_at) {
                retry_at = now_ms() + 250;
                if (rec_reopen(&r) == E_ABORT)
                    break;
            }
            if (!have) {
                if (stopping)
                    break;
                Sleep(10);
                continue;
            }
            hr = S_OK;
        }
        if (FAILED(hr))
            break;
        if (got)
            have = true;
        if (!have) {
            if (stopping)
                break;
            continue;
        }
        /* Composite onto clean frame every tick so cursor & ripples stay fluid on static screens. */
        memcpy(r.work_bgra, r.clean_bgra, (size_t)r.out_w * (size_t)r.out_h * 4);
        bool show_cur = !p->cursor || InterlockedCompareExchange((volatile LONG *)p->cursor, 0, 0) != 0;
        rec_ripple_poll_and_draw(&r, p->click_fx && show_cur, now);
        if (show_cur)
            rec_cursor_composite(&r);

        if (r.format == REC_FMT_GIF) {
            hr = rec_gif_write_frame(&r);
        } else {
            bgra_to_nv12(&r, r.work_bgra);
            hr = rec_write_video(&r, (LONGLONG)frame * 10000000LL / r.fps);
        }
        if (FAILED(hr))
            break;
        last = frame;
        if (stopping)
            break;
    }

    if (SUCCEEDED(hr) && !have)
        hr = E_FAIL;
    HRESULT close_hr = rec_close(&r);
    if (SUCCEEDED(hr))
        hr = close_hr;
    if (FAILED(hr)) {
        rec_log(L"run", hr);
        DeleteFileW(p->path);
    }
    return hr;
}
