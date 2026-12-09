/* Encode the clipboard's opaque, bottom-up DIB as an in-memory PNG. */
#include "image.h"
#include <wincodec.h>

HGLOBAL image_clip_png(HGLOBAL dib)
{
    IWICImagingFactory *factory = NULL;
    IStream *stream = NULL;
    IWICBitmapEncoder *encoder = NULL;
    IWICBitmapFrameEncode *frame = NULL;
    BITMAPINFOHEADER *bh = NULL;
    uint8_t *rows = NULL;
    HGLOBAL png = NULL;
    bool ok = false;
    if (FAILED(com_create(&CLSID_WICImagingFactory, &IID_IWICImagingFactory, (void **)&factory)))
        goto done;
    typedef HRESULT (WINAPI *CreateStreamFn)(HGLOBAL, BOOL, IStream **);
    CreateStreamFn create_stream = (CreateStreamFn)(void *)GetProcAddress(GetModuleHandleW(L"ole32.dll"),
                                                                       "CreateStreamOnHGlobal");
    if (!create_stream || FAILED(create_stream(NULL, TRUE, &stream)))
        goto done;
    if (FAILED(IWICImagingFactory_CreateEncoder(factory, &GUID_ContainerFormatPng, NULL, &encoder)) ||
        FAILED(IWICBitmapEncoder_Initialize(encoder, stream, WICBitmapEncoderNoCache)) ||
        FAILED(IWICBitmapEncoder_CreateNewFrame(encoder, &frame, NULL)) ||
        FAILED(IWICBitmapFrameEncode_Initialize(frame, NULL)))
        goto done;
    bh = GlobalLock(dib);
    if (!bh)
        goto done;
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    if (FAILED(IWICBitmapFrameEncode_SetSize(frame, bh->biWidth, bh->biHeight)) ||
        FAILED(IWICBitmapFrameEncode_SetPixelFormat(frame, &format)) ||
        memcmp(&format, &GUID_WICPixelFormat24bppBGR, sizeof format))
        goto done;
    UINT rb = ((UINT)bh->biWidth * 3 + 3) & ~3u;
    UINT height = (UINT)bh->biHeight;
    rows = mem_alloc((size_t)rb * MINI(height, 128u));
    if (!rows)
        goto done;
    const uint8_t *pixels = (const uint8_t *)bh + bh->biSize;
    for (UINT y = 0; y < height;) {
        UINT n = MINI(height - y, 128u);
        for (UINT j = 0; j < n; ++j)
            memcpy(rows + (size_t)j * rb, pixels + (size_t)(height - 1 - y - j) * rb, rb);
        if (FAILED(IWICBitmapFrameEncode_WritePixels(frame, n, rb, rb * n, rows)))
            goto done;
        y += n;
    }
    if (FAILED(IWICBitmapFrameEncode_Commit(frame)) || FAILED(IWICBitmapEncoder_Commit(encoder)))
        goto done;
    STATSTG stat;
    LARGE_INTEGER zero = {0};
    if (FAILED(IStream_Stat(stream, &stat, STATFLAG_NONAME)) || stat.cbSize.HighPart || !stat.cbSize.LowPart ||
        FAILED(IStream_Seek(stream, zero, STREAM_SEEK_SET, NULL)))
        goto done;
    png = GlobalAlloc(GMEM_MOVEABLE, stat.cbSize.LowPart);
    if (!png)
        goto done;
    void *bytes = GlobalLock(png);
    if (!bytes)
        goto done;
    ULONG read = 0;
    HRESULT hr = IStream_Read(stream, bytes, stat.cbSize.LowPart, &read);
    GlobalUnlock(png);
    ok = SUCCEEDED(hr) && read == stat.cbSize.LowPart;
done:
    mem_free(rows);
    if (bh) GlobalUnlock(dib);
    if (frame) IWICBitmapFrameEncode_Release(frame);
    if (encoder) IWICBitmapEncoder_Release(encoder);
    if (stream) IStream_Release(stream); /* also frees the stream's private HGLOBAL */
    if (factory) IWICImagingFactory_Release(factory);
    if (!ok && png) {
        GlobalFree(png);
        png = NULL;
    }
    return png;
}
