/* Frozen, row-interleaved OCR lines. Draw only the fixture, never the desktop. */
#include "line2para.h"

int wmain(int argc, WCHAR **argv)
{
    if (!ocr_load(NULL, 2)) return 1;
    Img image = {0};
    if (!img_create(&image, 920, 194)) return 2;
    RECT page = {0, 0, image.w, image.h};
    FillRect(image.dc, &page, GetStockObject(WHITE_BRUSH));
    HFONT font = CreateFontW(-22, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    if (!font) return 2;
    HGDIOBJ old = SelectObject(image.dc, font);
    const WCHAR *texts[] = {L"After the morning train arrived,", L"Before the clouds moved east,",
        L"the last passengers walked slowly", L"the afternoon light had already",
        L"along the platform to the exit.", L"reached the floor of the valley."};
    OcrLine lines[6] = {0};
    for (int i = 0; i < 6; i++) {
        int x = i % 2 ? 490 : 24, y = 35 + i / 2 * 30;
        SIZE size; int len = lstrlenW(texts[i]);
        if (!GetTextExtentPoint32W(image.dc, texts[i], len, &size) ||
            !TextOutW(image.dc, x, y, texts[i], len)) return 2;
        lines[i].rc = (RECT){x, y, x + size.cx, y + size.cy};
    }
    GdiFlush();
    SelectObject(image.dc, old); DeleteObject(font);
    OcrOut layout = {.line = lines, .n = 6};
    int ids[6];
    HANDLE cancel = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!cancel) return 2;
    bool ok = para_group(&image, &layout, false, cancel, ids);
    for (int i = 0; ok && i < 6; i++) ok = ids[i] == i % 2;
    SetEvent(cancel);
    ok = ok && !para_group(&image, &layout, false, cancel, ids);
    CloseHandle(cancel); img_destroy(&image);
    return ok ? 0 : 3;
}
