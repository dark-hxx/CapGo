/* Batch headless image annotation (`CapGo.exe --annotate <in> <spec.json> <out> [--json]`). */
#include "annotate.h"
#include "draw.h"
#include "image.h"
#include "json.h"
#include "lang.h"

static void ann_write_utf8(const WCHAR *p, int len)
{
    if (!p || len <= 0)
        return;
    int n = WideCharToMultiByte(CP_UTF8, 0, p, len, NULL, 0, NULL, NULL);
    char *u = n > 0 ? mem_alloc((size_t)n + 1) : NULL;
    DWORD wr;
    if (u) {
        WideCharToMultiByte(CP_UTF8, 0, p, len, u, n, NULL, NULL);
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), u, (DWORD)n, &wr, NULL);
        mem_free(u);
    }
}

static void ann_err(bool json, int code, const WCHAR *kind, const WCHAR *msg)
{
    if (!json) {
        if (msg && *msg)
            ann_write_utf8(msg, lstrlenW(msg));
        return;
    }
    Str clean = {0}, j = {0};
    int mlen = msg ? lstrlenW(msg) : 0;
    while (mlen > 0 && (msg[mlen - 1] == L'\n' || msg[mlen - 1] == L'\r'))
        mlen--;
    if (mlen > 0)
        str_addn(&clean, msg, mlen);
    str_addf(&j, L"{\"ok\":false,\"code\":%d,\"error\":", code);
    str_add_json(&j, kind);
    str_add(&j, L",\"message\":");
    str_add_json(&j, clean.p ? clean.p : L"");
    str_add(&j, L"}\n");
    ann_write_utf8(j.p, j.n);
    str_free(&clean);
    str_free(&j);
}

static bool read_utf8_file(const WCHAR *path, WCHAR **out)
{
    *out = NULL;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(f, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 16 * 1024 * 1024) {
        CloseHandle(f);
        return false;
    }
    DWORD len = (DWORD)sz.QuadPart;
    char *buf = mem_alloc((size_t)len + 1);
    DWORD rd = 0;
    bool ok = buf && ReadFile(f, buf, len, &rd, NULL) && rd == len;
    CloseHandle(f);
    if (!ok) {
        mem_free(buf);
        return false;
    }
    const char *p = buf;
    DWORD plen = rd;
    if (plen >= 3 && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) {
        p += 3;
        plen -= 3;
    }
    if (!plen) {
        mem_free(buf);
        return false;
    }
    int wlen = MultiByteToWideChar(CP_UTF8, 0, p, (int)plen, NULL, 0);
    WCHAR *w = wlen > 0 ? mem_alloc(((size_t)wlen + 1) * sizeof(WCHAR)) : NULL;
    if (!w || MultiByteToWideChar(CP_UTF8, 0, p, (int)plen, w, wlen) != wlen) {
        mem_free(w);
        mem_free(buf);
        return false;
    }
    w[wlen] = 0;
    mem_free(buf);
    *out = w;
    return true;
}

static int obj_find(const Json *j, int obj, const WCHAR *key)
{
    if (obj < 0 || obj >= j->n || j->v[obj].type != JSON_OBJECT)
        return -1;
    for (int k = obj + 1; k < j->v[obj].next;) {
        Str name = {0};
        bool match = json_string(j, k, &name) && !lstrcmpW(name.p ? name.p : L"", key);
        str_free(&name);
        int val = k + 1;
        if (match)
            return val;
        k = j->v[val].next;
    }
    return -1;
}

static bool tok_int(const Json *j, int tok, int *out)
{
    if (tok < 0 || tok >= j->n || j->v[tok].type != JSON_VALUE)
        return false;
    int s = j->v[tok].start, e = j->v[tok].end;
    if (s >= e)
        return false;
    int sign = 1;
    if (j->text[s] == L'-') {
        sign = -1;
        s++;
    }
    if (s >= e || j->text[s] < L'0' || j->text[s] > L'9')
        return false;
    long long v = 0;
    while (s < e && j->text[s] >= L'0' && j->text[s] <= L'9') {
        if (v > 100000000LL)
            return false;
        v = v * 10 + (j->text[s++] - L'0');
    }
    if (s < e && j->text[s] == L'.') {
        s++;
        if (s < e && j->text[s] >= L'5' && j->text[s] <= L'9')
            v++;
        while (s < e && j->text[s] >= L'0' && j->text[s] <= L'9')
            s++;
    }
    if (s != e)
        return false;
    *out = (int)(v * sign);
    return true;
}

static bool tok_bool(const Json *j, int tok, bool *out)
{
    if (tok < 0 || tok >= j->n || j->v[tok].type != JSON_VALUE)
        return false;
    int s = j->v[tok].start, e = j->v[tok].end;
    if (e - s == 4 && !wcsncmp(j->text + s, L"true", 4)) {
        *out = true;
        return true;
    }
    if (e - s == 5 && !wcsncmp(j->text + s, L"false", 5)) {
        *out = false;
        return true;
    }
    return false;
}

static bool obj_int(const Json *j, int obj, const WCHAR *k1, const WCHAR *k2, int *out)
{
    int tok = obj_find(j, obj, k1);
    if (tok < 0 && k2)
        tok = obj_find(j, obj, k2);
    return tok_int(j, tok, out);
}

static bool parse_hex_color(const WCHAR *s, uint32_t *out)
{
    static const struct { const WCHAR *name; uint32_t rgb; } named[] = {
        {L"red", 0xFF3B30}, {L"green", 0x34C759}, {L"blue", 0x007AFF},
        {L"yellow", 0xFFCC00}, {L"orange", 0xFF9500}, {L"purple", 0xAF52DE},
        {L"cyan", 0x32ADE6}, {L"pink", 0xFF2D55}, {L"white", 0xFFFFFF},
        {L"black", 0x111111}, {L"gray", 0x8E8E93}, {L"grey", 0x8E8E93},
    };
    if (!s || !*s)
        return false;
    for (int i = 0; i < COUNTOF(named); i++) {
        if (arg_eq(s, named[i].name)) {
            *out = named[i].rgb;
            return true;
        }
    }
    if (s[0] == L'#')
        s++;
    else if (s[0] == L'0' && (s[1] == L'x' || s[1] == L'X'))
        s += 2;
    if (lstrlenW(s) != 6)
        return false;
    uint32_t v = 0;
    for (int i = 0; i < 6; i++) {
        WCHAR c = s[i];
        uint32_t d;
        if (c >= L'0' && c <= L'9') d = (uint32_t)(c - L'0');
        else if (c >= L'a' && c <= L'f') d = (uint32_t)(10 + c - L'a');
        else if (c >= L'A' && c <= L'F') d = (uint32_t)(10 + c - L'A');
        else return false;
        v = (v << 4) | d;
    }
    *out = v;
    return true;
}

static bool obj_color(const Json *j, int obj, const WCHAR *key, uint32_t *out)
{
    int tok = obj_find(j, obj, key);
    if (tok < 0)
        return true;
    Str s = {0};
    bool ok = json_string(j, tok, &s) && s.p && parse_hex_color(s.p, out);
    str_free(&s);
    return ok;
}

static bool read_box(const Json *j, int obj, RECT *out)
{
    int x, y, w, h;
    if (obj_int(j, obj, L"x", NULL, &x) && obj_int(j, obj, L"y", NULL, &y) &&
        obj_int(j, obj, L"width", L"w", &w) && obj_int(j, obj, L"height", L"h", &h)) {
        if (w <= 0 || h <= 0)
            return false;
        SetRect(out, x, y, x + w, y + h);
        return true;
    }
    int x1, y1, x2, y2;
    if (obj_int(j, obj, L"x1", NULL, &x1) && obj_int(j, obj, L"y1", NULL, &y1) &&
        obj_int(j, obj, L"x2", NULL, &x2) && obj_int(j, obj, L"y2", NULL, &y2)) {
        out->left = MINI(x1, x2);
        out->top = MINI(y1, y2);
        out->right = MAXI(x1, x2);
        out->bottom = MAXI(y1, y2);
        return out->right > out->left && out->bottom > out->top;
    }
    return false;
}

static COLORREF cref_of(uint32_t c)
{
    return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
}

static uint32_t contrast_ink(uint32_t c)
{
    int luma = ((c >> 16 & 255) * 299 + (c >> 8 & 255) * 587 + (c & 255) * 114) / 1000;
    return luma > 150 ? 0x111111u : 0xFFFFFFu;
}

static void gdi_draw_text(HDC dc, const WCHAR *text, RECT rc, int fsz, bool bold, uint32_t col, UINT flags)
{
    HFONT f = CreateFontW(-fsz, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH, T(FONT));
    HGDIOBJ old = SelectObject(dc, f ? f : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, cref_of(col));
    DrawTextW(dc, text, -1, &rc, flags);
    SelectObject(dc, old);
    if (f)
        DeleteObject(f);
    GdiFlush();
}

static bool apply_op(const Json *j, int op, Img *img, const Surf *dst, const Surf *orig_s, int *next_num)
{
    if (op < 0 || op >= j->n || j->v[op].type != JSON_OBJECT)
        return false;
    int ttok = obj_find(j, op, L"type");
    Str type = {0};
    if (!json_string(j, ttok, &type) || !type.p) {
        str_free(&type);
        return false;
    }

    uint32_t color = 0xFF3B30u;
    if (!obj_color(j, op, L"color", &color)) {
        str_free(&type);
        return false;
    }
    int stroke = 3;
    bool has_stroke = obj_int(j, op, L"stroke", L"thickness", &stroke) || obj_int(j, op, L"size", NULL, &stroke);
    stroke = CLAMPI(stroke, 1, 128);
    int alpha = 255;
    bool has_alpha = obj_int(j, op, L"alpha", NULL, &alpha);
    alpha = CLAMPI(alpha, 0, 255);

    bool ok = true;
    if (arg_eq(type.p, L"rect")) {
        RECT r;
        bool fill = false;
        tok_bool(j, obj_find(j, op, L"fill"), &fill);
        if (!read_box(j, op, &r))
            ok = false;
        else {
            if (fill)
                d_fill_alpha(dst, r, color, has_alpha ? alpha : 96);
            if (!fill || has_stroke)
                d_frame(dst, r, stroke, color);
        }
    } else if (arg_eq(type.p, L"ellipse")) {
        RECT r;
        if (!read_box(j, op, &r))
            ok = false;
        else {
            float w = (float)stroke, hw = w * 0.5f;
            float rx = (float)(r.right - r.left) * 0.5f - hw;
            float ry = (float)(r.bottom - r.top) * 0.5f - hw;
            if (rx > 0.f && ry > 0.f)
                d_ellipse(dst, (float)(r.left + r.right) * 0.5f, (float)(r.top + r.bottom) * 0.5f,
                          rx, ry, w, color, alpha);
            else
                d_frame(dst, r, stroke, color);
        }
    } else if (arg_eq(type.p, L"line") || arg_eq(type.p, L"arrow")) {
        int x1, y1, x2, y2;
        if (!obj_int(j, op, L"x1", NULL, &x1) || !obj_int(j, op, L"y1", NULL, &y1) ||
            !obj_int(j, op, L"x2", NULL, &x2) || !obj_int(j, op, L"y2", NULL, &y2))
            ok = false;
        else if (arg_eq(type.p, L"line"))
            d_line(dst, (float)x1 + 0.5f, (float)y1 + 0.5f, (float)x2 + 0.5f, (float)y2 + 0.5f,
                   (float)stroke, color, alpha);
        else
            d_arrow(dst, (float)x1 + 0.5f, (float)y1 + 0.5f, (float)x2 + 0.5f, (float)y2 + 0.5f,
                    (float)stroke, color);
    } else if (arg_eq(type.p, L"highlight") || arg_eq(type.p, L"marker") || arg_eq(type.p, L"pen")) {
        bool marker = !arg_eq(type.p, L"pen");
        int w_val = has_stroke ? stroke : (marker ? 18 : 3);
        int a_val = has_alpha ? alpha : (marker ? 110 : 255);
        int ptok = obj_find(j, op, L"points");
        if (ptok >= 0 && j->v[ptok].type == JSON_ARRAY && j->v[ptok].count > 0) {
            int npts = j->v[ptok].count;
            float *xy = mem_alloc((size_t)npts * 2 * sizeof(float));
            if (!xy) {
                ok = false;
            } else {
                int idx = 0, el = ptok + 1;
                for (int k = 0; k < npts && ok; k++) {
                    if (el >= j->n || j->v[el].type != JSON_ARRAY || j->v[el].count < 2) {
                        ok = false;
                        break;
                    }
                    int px_tok = el + 1, py_tok = j->v[px_tok].next;
                    int pxv, pyv;
                    if (!tok_int(j, px_tok, &pxv) || !tok_int(j, py_tok, &pyv)) {
                        ok = false;
                        break;
                    }
                    xy[idx++] = (float)pxv + 0.5f;
                    xy[idx++] = (float)pyv + 0.5f;
                    el = j->v[el].next;
                }
                if (ok) {
                    if (npts == 1)
                        d_disc(dst, xy[0], xy[1], (float)w_val * 0.5f, color, a_val);
                    else
                        d_polyline(dst, xy, npts, (float)w_val, color, a_val, marker);
                }
                mem_free(xy);
            }
        } else {
            RECT r;
            if (!read_box(j, op, &r))
                ok = false;
            else
                d_fill_alpha(dst, r, color, has_alpha ? alpha : 96);
        }
    } else if (arg_eq(type.p, L"mosaic")) {
        RECT r;
        int blk = has_stroke ? stroke : 12;
        obj_int(j, op, L"block", L"strength", &blk);
        blk = CLAMPI(blk, 2, 64);
        if (!read_box(j, op, &r))
            ok = false;
        else
            d_mosaic(dst, orig_s, r, blk);
    } else if (arg_eq(type.p, L"blur")) {
        RECT r;
        int bsz = has_stroke ? stroke : 14;
        obj_int(j, op, L"radius", L"strength", &bsz);
        bsz = CLAMPI(bsz, 2, 64);
        if (!read_box(j, op, &r))
            ok = false;
        else
            d_gaussian_blur(dst, orig_s, r, bsz);
    } else if (arg_eq(type.p, L"spot")) {
        int htok = obj_find(j, op, L"holes");
        if (htok >= 0 && j->v[htok].type == JSON_ARRAY && j->v[htok].count > 0) {
            int nh = j->v[htok].count;
            RECT *hs = mem_alloc((size_t)nh * sizeof(RECT));
            if (!hs) {
                ok = false;
            } else {
                int el = htok + 1;
                for (int k = 0; k < nh && ok; k++) {
                    if (!read_box(j, el, &hs[k]))
                        ok = false;
                    el = j->v[el].next;
                }
                if (ok)
                    d_spot(dst, hs, nh);
                mem_free(hs);
            }
        } else {
            RECT r;
            if (!read_box(j, op, &r))
                ok = false;
            else
                d_spot(dst, &r, 1);
        }
    } else if (arg_eq(type.p, L"number")) {
        int x, y;
        if (!obj_int(j, op, L"x", NULL, &x) || !obj_int(j, op, L"y", NULL, &y)) {
            ok = false;
        } else {
            int num = (*next_num)++;
            obj_int(j, op, L"value", L"num", &num);
            int rad = has_stroke ? stroke : 14;
            obj_int(j, op, L"radius", NULL, &rad);
            rad = CLAMPI(rad, 6, 64);
            uint32_t fg = contrast_ink(color);
            if (!obj_color(j, op, L"text_color", &fg))
                ok = false;
            else {
                d_disc(dst, (float)x + 0.5f, (float)y + 0.5f, (float)rad, color, 255);
                WCHAR nbuf[16];
                wsprintfW(nbuf, L"%d", num);
                RECT tr = {x - rad, y - rad, x + rad + 1, y + rad + 1};
                gdi_draw_text(img->dc, nbuf, tr, MAXI(8, rad * 13 / 10), true, fg,
                              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_NOCLIP);
            }
        }
    } else if (arg_eq(type.p, L"text")) {
        int x, y;
        Str txt = {0};
        if (!obj_int(j, op, L"x", NULL, &x) || !obj_int(j, op, L"y", NULL, &y) ||
            !json_string(j, obj_find(j, op, L"text"), &txt) || !txt.n) {
            ok = false;
        } else {
            int fsz = has_stroke ? stroke : 20;
            obj_int(j, op, L"font_size", NULL, &fsz);
            fsz = CLAMPI(fsz, 8, 200);
            bool bold = false;
            tok_bool(j, obj_find(j, op, L"bold"), &bold);
            int max_w = 0;
            obj_int(j, op, L"max_width", NULL, &max_w);
            int bg_tok = obj_find(j, op, L"bg");
            if (bg_tok < 0)
                bg_tok = obj_find(j, op, L"background");
            uint32_t bg_col = 0;
            bool has_bg = false;
            if (bg_tok >= 0) {
                Str bgs = {0};
                has_bg = json_string(j, bg_tok, &bgs) && bgs.p && parse_hex_color(bgs.p, &bg_col);
                str_free(&bgs);
                if (!has_bg)
                    ok = false;
            }
            if (ok) {
                UINT fmt = DT_LEFT | DT_TOP | DT_NOPREFIX | (max_w > 0 ? DT_WORDBREAK : DT_NOCLIP);
                RECT calc = {x, y, max_w > 0 ? x + max_w : x + 1, y + 1};
                HFONT f = CreateFontW(-fsz, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH, T(FONT));
                HGDIOBJ old = SelectObject(img->dc, f ? f : GetStockObject(DEFAULT_GUI_FONT));
                DrawTextW(img->dc, txt.p, txt.n, &calc, fmt | DT_CALCRECT);
                SelectObject(img->dc, old);
                if (f) DeleteObject(f);

                if (has_bg) {
                    int bga = 200;
                    obj_int(j, op, L"bg_alpha", NULL, &bga);
                    bga = CLAMPI(bga, 0, 255);
                    RECT bgr = {calc.left - 6, calc.top - 4, calc.right + 6, calc.bottom + 4};
                    d_fill_alpha(dst, bgr, bg_col, bga);
                }
                RECT tr = {x, y, max_w > 0 ? x + max_w : calc.right + 2, calc.bottom + 2};
                gdi_draw_text(img->dc, txt.p, tr, fsz, bold, color, fmt);
            }
        }
        str_free(&txt);
    } else {
        ok = false;
    }

    str_free(&type);
    return ok;
}

int annotate_cli_main(int argc, WCHAR **argv)
{
    bool json = false, bad = argc < 5;
    for (int i = 5; i < argc; i++) {
        if (arg_eq(argv[i], L"--json") && !json)
            json = true;
        else
            bad = true;
    }
    if (bad) {
        ann_err(json, EXIT_USAGE, L"usage", L"Invalid --annotate arguments\n");
        return EXIT_USAGE;
    }

    WCHAR *spec_text = NULL;
    if (!read_utf8_file(argv[3], &spec_text)) {
        ann_err(json, EXIT_USAGE, L"bad_spec", T(ERR_BAD_SPEC));
        return EXIT_USAGE;
    }
    Json j;
    if (!json_parse(&j, spec_text) || j.n <= 0) {
        mem_free(spec_text);
        ann_err(json, EXIT_USAGE, L"bad_spec", T(ERR_BAD_SPEC));
        return EXIT_USAGE;
    }
    int ops = -1;
    if (j.v[0].type == JSON_ARRAY)
        ops = 0;
    else if (j.v[0].type == JSON_OBJECT)
        ops = obj_find(&j, 0, L"ops");
    if (ops < 0 || j.v[ops].type != JSON_ARRAY) {
        json_free(&j);
        mem_free(spec_text);
        ann_err(json, EXIT_USAGE, L"bad_spec", T(ERR_BAD_SPEC));
        return EXIT_USAGE;
    }

    Img img;
    if (!image_load(argv[2], &img)) {
        json_free(&j);
        mem_free(spec_text);
        Str msg = {0};
        str_addf(&msg, T(ERR_READ_IMAGE), argv[2]);
        ann_err(json, EXIT_FAIL, L"read_image", msg.p ? msg.p : L"");
        str_free(&msg);
        return EXIT_FAIL;
    }
    int iw = img.w, ih = img.h;
    size_t npx = (size_t)iw * (size_t)ih;
    uint32_t *orig_px = mem_alloc(npx * 4);
    if (orig_px)
        memcpy(orig_px, img.px, npx * 4);

    Surf dst = surf_img(&img, 0, 0);
    Surf orig_s = orig_px ? (Surf){orig_px, iw, 0, 0, {0, 0, iw, ih}} : dst;

    int count = j.v[ops].count;
    int el = ops + 1;
    int next_num = 1;
    for (int i = 0; i < count; i++) {
        if (!apply_op(&j, el, &img, &dst, &orig_s, &next_num)) {
            mem_free(orig_px);
            img_destroy(&img);
            json_free(&j);
            mem_free(spec_text);
            ann_err(json, EXIT_USAGE, L"bad_spec", T(ERR_BAD_SPEC));
            return EXIT_USAGE;
        }
        el = j.v[el].next;
    }
    mem_free(orig_px);
    json_free(&j);
    mem_free(spec_text);

    GdiFlush();
    for (size_t i = 0; i < npx; i++)
        img.px[i] |= 0xFF000000u;

    bool saved = image_save(argv[4], img.px, iw, iw, ih);
    img_destroy(&img);
    if (!saved) {
        Str msg = {0};
        str_addf(&msg, T(SAVE_FAILED), argv[4]);
        ann_err(json, EXIT_FAIL, L"save_failed", msg.p ? msg.p : L"");
        str_free(&msg);
        return EXIT_FAIL;
    }
    if (json) {
        Str out = {0};
        str_add(&out, L"{\"ok\":true,\"path\":");
        str_add_json(&out, argv[4]);
        str_addf(&out, L",\"applied\":%d,\"width\":%d,\"height\":%d}\n", count, iw, ih);
        ann_write_utf8(out.p, out.n);
        str_free(&out);
    } else {
        Str m = {0};
        str_addf(&m, T(ANNOTATE_DONE), count, argv[4]);
        ann_write_utf8(m.p, m.n);
        str_free(&m);
    }
    return EXIT_OK;
}
