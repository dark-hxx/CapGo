/* OCR snapshots, paragraph translation and full-resolution image rendering. */
#include "translate_picture.h"
#include "line2para.h"
#include <math.h>

static bool image_copy(Img *dst, const Img *src)
{
    if (!img_create(dst, src->w, src->h)) return false;
    memcpy(dst->px, src->px, (size_t)src->w * src->h * 4);
    return true;
}
TrPicture *tr_picture_create(const Img *image, const OcrOut *layout)
{
    TrPicture *p = mem_alloc(sizeof *p);
    if (!p) return NULL;
    p->refs = 1;
    if (!image_copy(&p->original, image)) { tr_picture_release(p); return NULL; }
    p->layout.line = mem_alloc((size_t)layout->n * sizeof(OcrLine));
    str_addn(&p->layout.chars, layout->chars.p, layout->chars.n);
    if (!p->layout.line || p->layout.chars.n != layout->chars.n) { tr_picture_release(p); return NULL; }
    memcpy(p->layout.line, layout->line, (size_t)layout->n * sizeof(OcrLine));
    p->layout.n = layout->n;
    p->layout.system = layout->system;
    return p;
}
void tr_picture_release(TrPicture *p)
{
    if (!p || InterlockedDecrement(&p->refs)) return;
    img_destroy(&p->original); mem_free(p->layout.line); str_free(&p->layout.chars); mem_free(p);
}
static COLORREF background(const Img *im, RECT r)
{
    /* Sample the border rather than the glyphs; quantization tolerates antialiasing. */
    unsigned *bins = mem_alloc(4096 * sizeof(unsigned));
    if (!bins) return RGB(255, 255, 255);
    unsigned count = 0; COLORREF color = RGB(255, 255, 255);
    for (int y = MAXI(0, r.top - 2); y < MINI(im->h, r.bottom + 2); y++)
        for (int x = MAXI(0, r.left - 2); x < MINI(im->w, r.right + 2); x++) {
            if (y > r.top && y < r.bottom - 1 && x > r.left && x < r.right - 1) continue;
            uint32_t c = im->px[(size_t)y * im->w + x];
            unsigned b = ((c >> 12) & 0xf00) | ((c >> 8) & 0xf0) | ((c >> 4) & 15);
            if (++bins[b] > count) { count = bins[b]; color = RGB((c >> 16) & 255, (c >> 8) & 255, c & 255); }
        }
    mem_free(bins);
    return color;
}
/* Return one UTF-16 character and any combining marks that follow it. */
static int glyph_length(const WCHAR *s)
{
    int n = IS_HIGH_SURROGATE(s[0]) && IS_LOW_SURROGATE(s[1]) ? 2 : 1;
    WORD kind;
    while (s[n] && GetStringTypeW(CT_CTYPE3,s+n,1,&kind) && (kind & (C3_NONSPACING|C3_DIACRITIC))) n++;
    return n;
}

static bool vertical_text(HDC dc, RECT box, const WCHAR *s, bool draw)
{
    TEXTMETRICW tm;
    if (!GetTextMetricsW(dc,&tm) || tm.tmHeight <= 0) return false;
    int rows = (box.bottom-box.top)/tm.tmHeight;
    if (!rows) return false;
    int right = box.right;
    while (*s) {
        int width = 0, count = 0;
        const WCHAR *col = s;
        while (*s && count < rows && *s != '\r' && *s != '\n') {
            SIZE dim; int n = glyph_length(s);
            if (!GetTextExtentPoint32W(dc,s,n,&dim)) return false;
            width = MAXI(width,dim.cx); count++; s += n;
        }
        if (*s == '\r') s++;
        if (*s == '\n') s++;
        right -= MAXI(1,width);
        if (right < box.left) return false;
        if (draw) for (int i = 0; i < count; i++) {
            int n = glyph_length(col);
            if (!TextOutW(dc,right,box.top+i*tm.tmHeight,col,n)) return false;
            col += n;
        }
    }
    return true;
}

static bool render(HDC dc, RECT box, COLORREF bg, const WCHAR *text, int line_height, bool vertical)
{
    if (rect_empty(&box)) return false;
    HBRUSH brush = CreateSolidBrush(bg);
    if (!brush) return false;
    bool filled = FillRect(dc, &box, brush) != 0; DeleteObject(brush);
    if (!filled) return false;
    SetTextColor(dc, GetRValue(bg) * 299 + GetGValue(bg) * 587 + GetBValue(bg) * 114 > 140000 ? RGB(0,0,0) : RGB(255,255,255));
    SetBkMode(dc, TRANSPARENT);
    int lo = 6, hi = MAXI(6, MINI(256, line_height)), fit = 0;
    while (lo <= hi) {
        int size = (lo + hi) / 2;
        HFONT font = CreateFontW(-size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        if (!font) return false;
        HGDIOBJ old = SelectObject(dc, font);
        RECT measure = {0, 0, box.right - box.left, 0};
        bool fits;
        if (vertical) fits = vertical_text(dc,box,text,false);
        else {
            fits = DrawTextW(dc, text, -1, &measure, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL) &&
                   measure.bottom <= box.bottom - box.top && measure.right <= box.right - box.left;
        }
        SelectObject(dc, old); DeleteObject(font);
        if (fits) fit = size, lo = size + 1; else hi = size - 1;
    }
    if (!fit) return false;
    HFONT font = CreateFontW(-fit, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    if (!font) return false;
    HGDIOBJ old = SelectObject(dc, font);
    bool drawn = vertical ? vertical_text(dc,box,text,true) :
        DrawTextW(dc, text, -1, &box, DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL) != 0;
    SelectObject(dc, old); DeleteObject(font); return drawn;
}
static int distance(POINT a, POINT b)
{
    float dx = (float)a.x-b.x, dy = (float)a.y-b.y;
    return (int)(sqrtf(dx*dx+dy*dy)+.5f);
}

static bool render_line(HDC dc, const Img *image, RECT box, const OcrLine *line, const WCHAR *text, int height)
{
    RECT bounds = {0,0,image->w,image->h};
    box = rect_isect(box,bounds);
    if (rect_empty(&box)) return false;
    COLORREF bg = background(image,box);
    if (!line) return render(dc,box,bg,text,height,false);
    const POINT *q = line->quad;
    bool vertical = line->direction == OCR_VERTICAL;
    POINT origin = vertical ? q[3] : q[0], x = vertical ? q[0] : q[1], y = vertical ? q[2] : q[3];
    int width = distance(origin,x), high = distance(origin,y);
    if (!width || !high) return false;
    XFORM world = {(float)(x.x-origin.x)/width,(float)(x.y-origin.y)/width,
                   (float)(y.x-origin.x)/high,(float)(y.y-origin.y)/high,origin.x,origin.y};
    int saved = SaveDC(dc);
    if (!saved) return false;
    HRGN region = CreatePolygonRgn(q,4,WINDING);
    bool fits = region && ExtSelectClipRgn(dc,region,RGN_AND) != ERROR &&
        SetGraphicsMode(dc,GM_ADVANCED) && SetWorldTransform(dc,&world) &&
        render(dc,(RECT){0,0,width,high},bg,text,vertical ? width : high,vertical);
    RestoreDC(dc,saved);
    if (region) DeleteObject(region);
    return fits;
}

/* Only horizontal PP-OCR lines are inputs of the existing paragraph model.
 * Keep the compact paragraph IDs ordered by their first line in the image. */
static bool picture_groups(TrPicture *p, bool online, HANDLE cancel, int *ids)
{
    int n = p->layout.n, horizontal = 0;
    for (int i = 0; i < n; i++) {
        ids[i] = i;
        horizontal += p->layout.line[i].direction == OCR_HORIZONTAL;
    }
    if (p->layout.system || horizontal < 2) return true;
    if (horizontal == n) return para_group(&p->original,&p->layout,online,cancel,ids);
    OcrOut subset = p->layout;
    subset.line = mem_alloc(horizontal*sizeof *subset.line);
    if (!subset.line) return false;
    subset.n = 0;
    int groups[PARA_MAX_LINES], dense[PARA_MAX_LINES];
    for (int i = 0; i < n; i++) if (!p->layout.line[i].direction)
        subset.line[subset.n++] = p->layout.line[i];
    bool ok = para_group(&p->original,&subset,online,cancel,groups);
    if (ok) {
        for (int i = 0; i < horizontal; i++) dense[i] = -1;
        int next = 0, at = 0;
        for (int i = 0; i < n; i++) {
            if (p->layout.line[i].direction) ids[i] = next++;
            else {
                int group = groups[at++];
                if (dense[group] < 0) dense[group] = next++;
                ids[i] = dense[group];
            }
        }
    }
    mem_free(subset.line);
    return ok;
}

static bool cjk(WCHAR c)
{
    return (c >= 0x3000 && c <= 0x30ff) || (c >= 0x3400 && c <= 0x9fff) ||
           (c >= 0xf900 && c <= 0xfaff) || (c >= 0xff01 && c <= 0xff60);
}

static WCHAR paragraph_separator(const Str *text, const WCHAR *next, int len)
{
    if (!text->n || !len) return 0;
    WCHAR last = text->p[text->n - 1], first = next[0];
    /* Preserve explicit bullets inside a predicted list. Ordinary OCR line breaks
     * are soft wraps: avoid splitting words/phrases for the translation service. */
    if (first == 0x2022 || ((first == '-' || first == '*') && len > 1 && next[1] == ' '))
        return '\n';
    if (last <= ' ' || first <= ' ' || last == '-' || (cjk(last) && cjk(first))) return 0;
    return ' ';
}

void tr_picture_run(TrPicture *p, const TrService *service, const WCHAR *source, const WCHAR *target,
                    HANDLE cancel, TrResult *result, Img *image)
{
    double began = now_ms(); result->code = TR_EMPTY;
    if (!p->layout.n) return;
    if (p->layout.n > PARA_MAX_LINES) { result->code = TR_LIMIT; return; }
    BITMAPINFO info = {0}; info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = p->original.w; info.bmiHeader.biHeight = -p->original.h;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
    void *pixels = NULL; HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, NULL, 0);
    if (!dc || !bitmap) { if (bitmap) DeleteObject(bitmap); if (dc) DeleteDC(dc); result->code = TR_NETWORK; return; }
    HGDIOBJ old = SelectObject(dc, bitmap);
    memcpy(pixels, p->original.px, (size_t)p->original.w * p->original.h * 4);
    typedef struct { Str text; RECT box; int height; const OcrLine *oriented; } Paragraph;
    Paragraph *paragraphs = mem_alloc(p->layout.n * sizeof *paragraphs);
    TrResult *translated = mem_alloc(p->layout.n * sizeof *translated);
    const WCHAR **texts = mem_alloc(p->layout.n * sizeof *texts);
    int count = 0;
    bool fits = true; result->code = TR_OK;
    if (!paragraphs || !translated || !texts) result->code = TR_NETWORK;
    int ids[PARA_MAX_LINES];
    if (result->code == TR_OK && !picture_groups(p, service->type != TR_OFFLINE, cancel, ids))
        result->code = TR_PARAGRAPH;
    for (int i = 0; result->code == TR_OK && i < p->layout.n; i++) {
        OcrLine *line = &p->layout.line[i];
        Paragraph *para = &paragraphs[ids[i]];
        const WCHAR *chars = p->layout.chars.p + line->text;
        int before = para->text.n;
        WCHAR join = 0;
        if (!para->height) {
            para->height = line->rc.bottom - line->rc.top;
            para->box = line->rc;
            if (line->direction) para->oriented = line;
            count++;
        } else {
            para->box = rect_union(para->box, line->rc);
            join = paragraph_separator(&para->text, chars, line->len);
            if (join) str_addn(&para->text, &join, 1);
        }
        str_addn(&para->text, chars, line->len);
        if (para->text.n - before != line->len + (join != 0)) result->code = TR_NETWORK;
        texts[ids[i]] = para->text.p;
    }
    if (result->code == TR_OK)
        tr_picture_batch(service, texts, count, source, target, cancel, translated);
    for (int i = 0; result->code == TR_OK && i < count; i++) {
        TrResult *r = &translated[i];
        if (r->code != TR_OK) {
            result->code = r->code; result->status = r->status; result->error = r->error; break;
        }
        if (result->text.n) str_add(&result->text, L"\r\n");
        str_add(&result->text, r->text.p);
        fits = render_line(dc, &p->original, paragraphs[i].box, paragraphs[i].oriented, r->text.p, paragraphs[i].height) && fits;
    }
    if (result->code == TR_OK && fits) {
        GdiFlush(); /* GDI clears alpha only in the regions it painted. */
        RECT bounds = {0, 0, p->original.w, p->original.h};
        for (int i = 0; i < count; i++) {
            RECT box = rect_isect(paragraphs[i].box, bounds);
            for (int y = box.top; y < box.bottom; y++) for (int x = box.left; x < box.right; x++)
                ((uint32_t *)pixels)[(size_t)y * p->original.w + x] |= 0xff000000;
        }
    }
    for (int i = 0; i < count; i++) { str_free(&paragraphs[i].text); str_free(&translated[i].text); }
    mem_free(texts); mem_free(translated); mem_free(paragraphs);
    if (WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) result->code = TR_CANCEL;
    if (result->code == TR_OK) {
        if (!fits) result->code = TR_LAYOUT;
        else if (!img_create(image, p->original.w, p->original.h)) result->code = TR_NETWORK;
        else {
            GdiFlush(); memcpy(image->px, pixels, (size_t)image->w * image->h * 4);
        }
    }
    SelectObject(dc, old); DeleteObject(bitmap); DeleteDC(dc); result->ms = now_ms() - began;
}
