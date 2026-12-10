/* Isolated OCR fixtures. The companion script keeps all models and settings in build/. */
#include "ocr.h"
#include "lang.h"

static void cancel_download(int percent, void *arg)
{
    if (percent > 0) InterlockedExchange((volatile LONG *)arg, 1);
}

static int download_small(void)
{
    volatile LONG cancel = 0;
    if (!ocr_small_installed()) {
        if (ocr_small_get(&cancel,cancel_download,(void *)&cancel) != OCR_GET_CANCEL || ocr_small_installed()) return 11;
    }
    cancel = 0;
    int code = ocr_small_get(&cancel,NULL,NULL);
    return code == OCR_GET_OK && ocr_small_verified() ? 0 : 20 + code;
}

static bool sample(Img *im, bool japanese, bool angled)
{
    RECT page = {0,0,im->w,im->h};
    FillRect(im->dc,&page,GetStockObject(WHITE_BRUSH));
    HFONT font = CreateFontW(-36,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei");
    if (!font) return false;
    SetGraphicsMode(im->dc,GM_ADVANCED);
    int saved = SaveDC(im->dc);
    XFORM tilt = {.95106f,-.30902f,.30902f,.95106f,26,140};
    if (angled) SetWorldTransform(im->dc,&tilt);
    SelectObject(im->dc,font); SetBkMode(im->dc,TRANSPARENT);
    const WCHAR *text = japanese ? L"こんにちは 世界" : L"English text 2026";
    bool ok = TextOutW(im->dc,16,18,text,lstrlenW(text)) != 0;
    RestoreDC(im->dc,saved); DeleteObject(font); GdiFlush();
    return ok;
}

int wmain(int argc, WCHAR **argv)
{
    if (argc != 2) return 1;
    if (arg_eq(argv[1],L"download")) return download_small();
    bool system = arg_eq(argv[1],L"system"), small = arg_eq(argv[1],L"small");
    if (system && !ocr_system_probe()) return 77;
    Img image = {0};
    if (!img_create(&image,480,230)) return 2;
    for (int i = 0; i < (small ? 3 : 2); i++) {
        if (!sample(&image,i == 2,i == 1)) return 3;
        for (int repeat = 0; repeat < 2; repeat++) {
            double start = now_ms(); OcrOut out;
            bool ok = system ? ocr_system_read(image.px,image.w,image.w,image.h,&out) :
                ocr_run(image.px,image.w,image.w,image.h,1,false,&out);
            if (!ok || !out.n) return 4;
            Str text = {0}; ocr_text(&out,L' ',&text);
            ok = text.p && wcsstr(text.p,i == 2 ? L"こんにちは" : L"2026");
            if (!system && i == 1) ok = ok && out.line[0].direction == OCR_SLANTED;
            int ms = (int)(now_ms()-start);
            char msg[160]; int n = wsprintfA(msg,"%s %s %s: %d ms\r\n",system ? "Windows" : small ? "Small" : "Tiny",
                i == 2 ? "kana" : i == 1 ? "18 degrees" : "horizontal",repeat ? "repeat" : "first",ms);
            DWORD written; WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),msg,n,&written,NULL);
            str_free(&text); ocr_free(&out);
            if (!ok) return 5+i;
        }
    }
    img_destroy(&image);
    return 0;
}
