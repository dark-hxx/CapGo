/* Synthetic chat layout, no desktop capture, OCR files or personal data. */
#include "privacy.h"
#include "draw.h"

static bool covered(const PrivacyMasks *masks, int n, RECT target)
{
    for (int i = 0; i < n; ++i) {
        RECT overlap = rect_isect(masks->rect[i], target);
        if (rect_eq(&overlap, &target)) return true;
    }
    return false;
}

static bool overlaps_any(const PrivacyMasks *masks, int n, RECT target)
{
    for (int i = 0; i < n; ++i) {
        RECT overlap = rect_isect(masks->rect[i], target);
        if (!rect_empty(&overlap)) return true;
    }
    return false;
}

enum { MAX_W = 640, MAX_H = 320 };
static uint32_t pixels[MAX_W * MAX_H];
static PrivacyMasks masks;

int wmain(int argc, WCHAR **argv)
{
    enum { W = 480, H = 160 };
    Img im = {.px = pixels, .w = W, .h = H};
    Surf s = surf_img(&im, 0, 0);
    RECT left = {8, 8, 48, 48}, right = {432, 90, 472, 130};
    RECT nick = {58, 11, 82, 22}, ordinary = {66, 37, 112, 49}, phone = {300, 102, 410, 117};
    OcrLine lines[] = {{.rc = ordinary, .len = 2}, {.rc = phone, .text = 2, .len = 11}};
    OcrOut ocr = {.line = lines, .n = 2, .chars = {.p = L"你好10000000000"}};
    for (int dark = 0; dark <= 1; ++dark) {
        d_fill(&s, s.clip, dark ? 0x202020 : 0xf1f1f1);
        d_fill(&s, left, 0xa68535);
        d_fill(&s, nick, 0x999999);
        d_fill(&s, (RECT){58, 30, 125, 60}, dark ? 0x353535 : 0xffffff);
        d_fill(&s, ordinary, 0x646464);
        d_fill(&s, right, 0x479591);
        d_fill(&s, (RECT){280, 90, 423, 130}, 0x699aff);
        d_fill(&s, phone, 0xffffff);
        int n = privacy_detect(&im, &ocr, true, &masks);
        if (n != 4 || !covered(&masks, n, left) || !covered(&masks, n, right) ||
            !covered(&masks, n, nick) || !covered(&masks, n, phone) || covered(&masks, n, ordinary))
            return 1;
    }
    d_fill(&s, s.clip, 0xf1f1f1);
    ocr.n = 1;
    if (privacy_detect(&im, &ocr, true, &masks) != 0) return 2;
    WCHAR text[] = L"HTTPS://example.org/@test/123456 手机号是12345678901。你好";
    WCHAR centers[COUNTOF(text)];
    int len = COUNTOF(text) - 1, width = 8;
    for (int i = 0; i < len; ++i) centers[i] = (WCHAR)((2*i+1)*65535/(2*len));
    lines[0] = (OcrLine){.rc = {10, 30, 10+len*width, 46}, .len = len};
    ocr.chars = (Str){.p = text, .n = len};
    ocr.centers = (Str){.p = centers, .n = len};
    int at = (int)(wcsstr(text, L"12345678901") - text);
    if (privacy_detect(&im, &ocr, false, &masks) != 1 ||
        masks.rect[0].left < 10+at*width-2 || masks.rect[0].left > 10+at*width+1 ||
        masks.rect[0].right < 10+(at+11)*width-1 || masks.rect[0].right > 10+(at+11)*width+2) return 3;
    if (privacy_detect(&im, &ocr, true, &masks) != 1 || !covered(&masks, 1, lines[0].rc)) return 4;
    lines[0].len = (int)(wcschr(text, L' ') - text);
    for (int mode = 0; mode < 2; ++mode)
        if (privacy_detect(&im, &ocr, mode != 0, &masks) != 0) return 5;

    /* 6: WeChat #FAFAFA chat background + #FFFFFF white-background avatar. */
    im = (Img){.px = pixels, .w = 640, .h = 320};
    s = surf_img(&im, 0, 0);
    d_fill(&s, s.clip, 0xfafafa);
    RECT wa = {20, 20, 68, 68}, wnick = {80, 22, 160, 34}, wimg = {80, 48, 180, 148};
    d_fill(&s, wa, 0xffffff);
    d_fill(&s, (RECT){32, 34, 56, 38}, 0x222222);
    d_fill(&s, (RECT){38, 42, 42, 54}, 0x222222);
    d_fill(&s, wnick, 0x999999);
    d_fill(&s, wimg, 0x305070);
    OcrLine wlines[] = {{.rc = wnick, .len = 3}};
    ocr = (OcrOut){.line = wlines, .n = 1, .chars = {.p = L"用户A"}};
    int wn = privacy_detect(&im, &ocr, true, &masks);
    if (wn != 2 || !covered(&masks, wn, wa) || !covered(&masks, wn, wnick) ||
        overlaps_any(&masks, wn, wimg)) return 6;

    /* 7: Pure #FFFFFF background + pure #FFFFFF avatar (delta == 0) via column recovery. */
    d_fill(&s, s.clip, 0xffffff);
    RECT pa1 = {20, 20, 68, 68}, pnick1 = {80, 22, 140, 34}, pbub1 = {80, 44, 180, 74};
    RECT pa2 = {20, 110, 68, 158}, pnick2 = {80, 112, 190, 124};
    RECT pimg = {80, 134, 180, 234}, pimg_txt = {100, 196, 160, 212};
    d_fill(&s, pa1, 0xa68535);
    d_fill(&s, pnick1, 0x999999);
    d_fill(&s, pbub1, 0xeeeeee);
    d_fill(&s, (RECT){28, 128, 56, 132}, 0x222222);
    d_fill(&s, (RECT){32, 132, 36, 148}, 0x222222);
    d_fill(&s, pnick2, 0x999999);
    d_fill(&s, pimg, 0x305070);
    d_fill(&s, pimg_txt, 0xffffff);
    OcrLine plines[] = {
        {.rc = pnick1, .text = 0, .len = 2},
        {.rc = pnick2, .text = 2, .len = 2},
        {.rc = pimg_txt, .text = 4, .len = 2},
    };
    ocr = (OcrOut){.line = plines, .n = 3, .chars = {.p = L"张三李四表情"}};
    int pn = privacy_detect(&im, &ocr, true, &masks);
    if (pn < 4 || !covered(&masks, pn, pa1) || !covered(&masks, pn, pnick1) ||
        !covered(&masks, pn, pa2) || !covered(&masks, pn, pnick2) ||
        overlaps_any(&masks, pn, pimg_txt)) return 7;

    /* 8: Chat list with pinned (#E6E6E8), normal (#EEEEF0), and selected (#15AC70) rows. */
    im = (Img){.px = pixels, .w = 320, .h = 260};
    s = surf_img(&im, 0, 0);
    d_fill(&s, s.clip, 0xeeeef0);
    d_fill(&s, (RECT){0, 0, 320, 72}, 0xe6e6e8);
    d_fill(&s, (RECT){0, 144, 320, 216}, 0x15ac70);
    RECT la1 = {10, 12, 58, 60}, ln1 = {70, 14, 130, 28}, lt1 = {270, 14, 310, 26}, lp1 = {70, 42, 140, 56};
    RECT la2 = {10, 84, 58, 132}, ln2 = {70, 86, 130, 100}, lt2 = {270, 86, 310, 98}, lp2 = {70, 114, 150, 128};
    RECT la3 = {10, 156, 58, 204}, ln3 = {82, 158, 142, 172}, lt3 = {270, 158, 310, 170}, lp3 = {70, 186, 160, 200};
    d_fill(&s, la1, 0x557799); d_fill(&s, ln1, 0x111111); d_fill(&s, lt1, 0x888888); d_fill(&s, lp1, 0x888888);
    d_fill(&s, la2, 0x996633); d_fill(&s, ln2, 0x111111); d_fill(&s, lt2, 0x888888); d_fill(&s, lp2, 0x888888);
    d_fill(&s, la3, 0xf0e080); d_fill(&s, ln3, 0xffffff); d_fill(&s, lt3, 0xd0f0e0); d_fill(&s, lp3, 0xd0f0e0);
    OcrLine llines[] = {
        {.rc = ln1, .text = 0, .len = 2}, {.rc = lp1, .text = 2, .len = 2}, {.rc = lt1, .text = 4, .len = 5},
        {.rc = ln2, .text = 9, .len = 2}, {.rc = lp2, .text = 11, .len = 2}, {.rc = lt2, .text = 13, .len = 5},
        {.rc = ln3, .text = 18, .len = 2}, {.rc = lp3, .text = 20, .len = 2}, {.rc = lt3, .text = 22, .len = 5},
    };
    ocr = (OcrOut){.line = llines, .n = COUNTOF(llines), .chars = {.p = L"张三好的19:40李四收到20:00王五在吗20:48"}};
    int lcnt = privacy_detect(&im, &ocr, true, &masks);
    if (lcnt < 6 || !covered(&masks, lcnt, la1) || !covered(&masks, lcnt, ln1) ||
        !covered(&masks, lcnt, la2) || !covered(&masks, lcnt, ln2) ||
        !covered(&masks, lcnt, la3) || !covered(&masks, lcnt, ln3) ||
        overlaps_any(&masks, lcnt, lp1) || overlaps_any(&masks, lcnt, lt1) ||
        overlaps_any(&masks, lcnt, lp2) || overlaps_any(&masks, lcnt, lt2) ||
        overlaps_any(&masks, lcnt, lp3) || overlaps_any(&masks, lcnt, lt3)) return 8;

    /* 9: Multi-pane QQ NT layout + floating #FFFFFF link card with square thumbnail. */
    im = (Img){.px = pixels, .w = 640, .h = 320};
    s = surf_img(&im, 0, 0);
    d_fill(&s, s.clip, 0xf2f2f2);
    d_fill(&s, (RECT){60, 0, 260, 320}, 0xffffff);
    d_fill(&s, (RECT){66, 74, 254, 138}, 0x0099ff);
    RECT q_al = {72, 16, 116, 60}, q_nl = {126, 18, 186, 32}, q_sl = {126, 44, 180, 56};
    RECT q_as = {72, 84, 116, 128}, q_ns = {126, 86, 186, 100}, q_ss = {126, 112, 180, 124};
    RECT q_ac = {276, 20, 320, 64}, q_nc = {332, 22, 392, 36};
    RECT q_card = {332, 46, 560, 146}, q_ctitle = {346, 58, 460, 74};
    RECT q_cdesc = {346, 92, 480, 108}, q_cthumb = {500, 86, 544, 130};
    d_fill(&s, q_al, 0x6688aa); d_fill(&s, q_nl, 0x111111); d_fill(&s, q_sl, 0x888888);
    d_fill(&s, q_as, 0xeeaa44); d_fill(&s, q_ns, 0xffffff); d_fill(&s, q_ss, 0xe0f0ff);
    d_fill(&s, q_ac, 0x448866); d_fill(&s, q_nc, 0x777777);
    d_fill(&s, q_card, 0xffffff); d_fill(&s, q_ctitle, 0x111111);
    d_fill(&s, q_cdesc, 0x888888); d_fill(&s, q_cthumb, 0x3366cc);
    OcrLine qlines[] = {
        {.rc = q_nl, .text = 0, .len = 2}, {.rc = q_sl, .text = 2, .len = 2},
        {.rc = q_ns, .text = 4, .len = 2}, {.rc = q_ss, .text = 6, .len = 2},
        {.rc = q_nc, .text = 8, .len = 2}, {.rc = q_ctitle, .text = 10, .len = 2},
        {.rc = q_cdesc, .text = 12, .len = 2},
    };
    ocr = (OcrOut){.line = qlines, .n = COUNTOF(qlines), .chars = {.p = L"群聊消息好友你好群友标题简介"}};
    int qn = privacy_detect(&im, &ocr, true, &masks);
    if (qn < 6 || !covered(&masks, qn, q_al) || !covered(&masks, qn, q_nl) ||
        !covered(&masks, qn, q_as) || !covered(&masks, qn, q_ns) ||
        !covered(&masks, qn, q_ac) || !covered(&masks, qn, q_nc) ||
        overlaps_any(&masks, qn, q_cthumb)) return 9;

    /* 10: Same-column avatars beside non-OCR messages (missed short bubble + image). */
    im = (Img){.px = pixels, .w = 640, .h = 320};
    s = surf_img(&im, 0, 0);
    d_fill(&s, s.clip, 0xfafafa);
    RECT ra1 = {580, 12, 624, 56}, rb1 = {490, 12, 570, 56}, rt1 = {500, 26, 560, 42};
    RECT la = {16, 70, 60, 114}, lb = {70, 70, 180, 114}, lt = {80, 84, 170, 100};
    RECT ra2 = {580, 128, 624, 172}, rb2 = {510, 128, 570, 172};
    RECT ra3 = {580, 186, 624, 230}, rimg = {360, 186, 570, 300};
    RECT solo = {260, 140, 304, 184};
    d_fill(&s, ra1, 0x779988); d_fill(&s, rb1, 0x95ec69);
    d_fill(&s, la, 0x885544);  d_fill(&s, lb, 0xffffff);
    d_fill(&s, ra2, 0x779988); d_fill(&s, rb2, 0x95ec69);
    d_fill(&s, ra3, 0x779988); d_fill(&s, rimg, 0x223344);
    d_fill(&s, solo, 0x557799);
    OcrLine mlines[] = {
        {.rc = rt1, .text = 0, .len = 4},
        {.rc = lt, .text = 4, .len = 5},
    };
    ocr = (OcrOut){.line = mlines, .n = 2, .chars = {.p = L"这么快?用了多少M"}};
    int mn = privacy_detect(&im, &ocr, true, &masks);
    if (mn != 4 || !covered(&masks, mn, ra1) || !covered(&masks, mn, la) ||
        !covered(&masks, mn, ra2) || !covered(&masks, mn, ra3) ||
        overlaps_any(&masks, mn, rb2) || overlaps_any(&masks, mn, rimg) ||
        overlaps_any(&masks, mn, solo)) return 10;

    /* 11: Opposite-side non-OCR avatars when that side has no OCR-verified avatar yet. */
    d_fill(&s, ra1, 0xfafafa);
    d_fill(&s, rb1, 0xfafafa);
    mlines[0] = (OcrLine){.rc = lt, .text = 4, .len = 5};
    ocr.n = 1;
    int on = privacy_detect(&im, &ocr, true, &masks);
    if (on != 3 || !covered(&masks, on, la) || !covered(&masks, on, ra2) ||
        !covered(&masks, on, ra3) || overlaps_any(&masks, on, rb2) ||
        overlaps_any(&masks, on, rimg) || overlaps_any(&masks, on, solo)) return 11;
    return 0;
}
