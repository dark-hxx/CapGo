/* Local WeChat/QQ screenshot analysis. The chat background separates the avatar,
 * sender label and bubble, independently of the avatar's shape or picture. */
#include "privacy.h"

typedef struct {
    PrivacyMasks *masks;
    RECT bounds;
    int count;
    const Img *im;
} Regions;

static void add_region(Regions *r, RECT box, int margin)
{
    box = rect_isect(rect_inflate(box, margin), r->bounds);
    if (rect_empty(&box) || r->count < 0) return;
    for (int i = 0; i < r->count; ++i) {
        RECT overlap = rect_isect(box, r->masks->rect[i]);
        if (rect_eq(&overlap, &box)) return;
    }
    if (r->count == PRIVACY_MAX_RECTS) r->count = -1;
    else r->masks->rect[r->count++] = box;
}

static bool digit(WCHAR c)
{
    return (c >= L'0' && c <= L'9') || (c >= L'０' && c <= L'９');
}

static bool word_char(WCHAR c)
{
    return digit(c) || (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || c == L'_' || c == L'-';
}

static bool han(WCHAR c) { return c >= 0x3400 && c <= 0x9fff; }
static bool space(WCHAR c) { return c == L' ' || c == 0x3000 || c == L'\t'; }

static bool starts(const WCHAR *s, int n, const WCHAR *word)
{
    int k = lstrlenW(word);
    return n >= k && !memcmp(s, word, k * sizeof *s);
}

/* URLs are opaque: neither their user info nor numeric path or query is a match. */
static int url_end(const WCHAR *s, int n)
{
    static const WCHAR *const prefixes[] = {L"https://", L"http://", L"www."};
    for (int i = 0; i < COUNTOF(prefixes); ++i) {
        int k = lstrlenW(prefixes[i]);
        if (n < k || CompareStringOrdinal(s, k, prefixes[i], k, TRUE) != CSTR_EQUAL) continue;
        while (k < n && (word_char(s[k]) || (s[k] >= 33 && s[k] <= 126 && s[k] != L'<' && s[k] != L'>') || han(s[k]))) ++k;
        return k;
    }
    return 0;
}

/* The CTC peaks are in recognizer reading order (top to bottom for turned text).
 * Split between adjacent peaks, including the outer OCR padding at either end. */
static int boundary(const WCHAR *centers, int n, int at, int extent)
{
    if (!at) return 0;
    if (at == n) return extent;
    return (int)(((int64_t)centers[at-1] + centers[at]) * extent / 131070);
}

static bool foreground(uint32_t pixel, uint32_t bg);

/* OCR peaks localize a glyph but may fall slightly off its optical center.
 * On a chat bubble, a blank column between glyphs gives the exact cut. */
static int glyph_cut(const Img *im, RECT line, int x, int pad, bool left)
{
    int radius = MAXI(2, (line.bottom - line.top) / 4);
    for (int d = 0; d <= radius; ++d) {
        for (int side = 0; side < (d ? 2 : 1); ++side) {
            int col = x + (side == left ? d : -d);
            if (col < line.left || col >= line.right) continue;
            const uint32_t *p = im->px + (size_t)line.top * im->w + col;
            uint32_t bg = *p;
            int y = line.top + 1;
            for (; y < line.bottom; ++y) {
                p += im->w;
                if (foreground(*p, bg)) break;
            }
            if (y == line.bottom) return col;
        }
    }
    return x + (left ? -pad : pad);
}

static void mask_span(Regions *regions, const OcrLine *line, const WCHAR *centers, int first, int end)
{
    RECT box = line->rc;
    int w = box.right - box.left, h = box.bottom - box.top;
    int pad = MAXI(2, MINI(w, h) / 7);
    if (centers && line->direction != OCR_HORIZONTAL && line->quad[0].x != line->quad[1].x) {
        int from = boundary(centers,line->len,first,65535), to = boundary(centers,line->len,end,65535);
        RECT span = {box.right,box.bottom,box.left,box.top};
        for (int edge = 0; edge < 2; edge++) {
            POINT a = line->quad[edge ? 3 : 0], b = line->quad[edge ? 2 : 1];
            for (int k = 0; k < 2; k++) {
                int t = k ? to : from;
                int x = a.x + (int)((int64_t)(b.x-a.x)*t/65535);
                int y = a.y + (int)((int64_t)(b.y-a.y)*t/65535);
                span.left = MINI(span.left,x); span.right = MAXI(span.right,x+1);
                span.top = MINI(span.top,y); span.bottom = MAXI(span.bottom,y+1);
            }
        }
        add_region(regions,span,pad);
        return;
    }
    if (centers) {
        if (h * 2 >= w * 3) {
            box.bottom = box.top + boundary(centers, line->len, end, h);
            box.top += boundary(centers, line->len, first, h);
        } else {
            box.right = end == line->len ? box.right + pad :
                glyph_cut(regions->im, line->rc, box.left + boundary(centers, line->len, end, w), pad, false);
            box.left = !first ? box.left - pad :
                glyph_cut(regions->im, line->rc, box.left + boundary(centers, line->len, first, w), pad, true);
            box.top -= pad;
            box.bottom += pad;
            pad = 0;
        }
    }
    add_region(regions, box, pad);
}

static int number_end(const WCHAR *s, int n, int min_digits)
{
    int digits = 0, end = 0;
    for (int i = 0; i < n; ++i) {
        if (digit(s[i])) { ++digits; end = i + 1; }
        else if (!space(s[i]) && s[i] != L'-' && s[i] != L'(' && s[i] != L')') break;
    }
    return digits >= min_digits ? end : 0;
}

/* Prefer a sender name seen elsewhere on this screenshot. OCR often removes
 * the visible space between a Chinese @mention and the following sentence. */
static int mention_end(const OcrOut *ocr, const WCHAR *s, int n)
{
    if (!n) return 0;
    if (digit(s[0])) return number_end(s, n, 1);
    int best = 0;
    for (int i = 0; i < ocr->n; ++i) {
        const OcrLine *ln = &ocr->line[i];
        const WCHAR *name = ocr->chars.p + ln->text;
        int k = 0;
        while (k < ln->len && k < n && name[k] == s[k]) ++k;
        if (k > best && (k == ln->len || space(name[k]))) best = k;
    }
    if (best) return best;
    int k = 0;
    while (k < n && (han(s[k]) || word_char(s[k]) || s[k] == L'(' || s[k] == L')')) ++k;
    return k;
}

typedef enum { VALUE_NAME, VALUE_ID, VALUE_TEXT, VALUE_CODE } ValueKind;
static int labeled_value(const WCHAR *s, int n, int *first)
{
    static const struct { const WCHAR *label; ValueKind kind; } labels[] = {
        {L"我叫", VALUE_NAME}, {L"姓名", VALUE_NAME}, {L"名字叫", VALUE_NAME}, {L"名字是", VALUE_NAME},
        {L"电话号码", VALUE_ID}, {L"電話號碼", VALUE_ID}, {L"电话", VALUE_ID}, {L"電話", VALUE_ID},
        {L"手机号", VALUE_ID}, {L"手機號", VALUE_ID}, {L"微信号", VALUE_ID}, {L"微信號", VALUE_ID},
        {L"QQ号", VALUE_ID}, {L"QQ號", VALUE_ID}, {L"身份证号", VALUE_ID}, {L"身份證號", VALUE_ID},
        {L"身份证", VALUE_ID}, {L"身份證", VALUE_ID}, {L"银行卡", VALUE_ID}, {L"銀行卡", VALUE_ID},
        {L"验证码", VALUE_CODE}, {L"驗證碼", VALUE_CODE}, {L"住址", VALUE_TEXT},
        {L"收货地址", VALUE_TEXT}, {L"收貨地址", VALUE_TEXT}, {L"密码", VALUE_TEXT}, {L"密碼", VALUE_TEXT},
        {L"我是", VALUE_NAME}
    };
    for (int i = 0; i < COUNTOF(labels); ++i) {
        if (!starts(s, n, labels[i].label)) continue;
        int k = lstrlenW(labels[i].label);
        if (labels[i].label[0] == L'我' && labels[i].label[1] == L'是' &&
            (n < 4 || n > 7 || !han(s[k]))) continue;
        while (k < n && (space(s[k]) || s[k] == L'是' || s[k] == L'为' || s[k] == L'為' ||
                         s[k] == L':' || s[k] == L'：' || s[k] == L'=')) ++k;
        *first = k;
        if (k == n || url_end(s+k, n-k)) return 0;
        if (labels[i].kind == VALUE_CODE) {
            int digits = number_end(s+k, n-k, 4);
            return digits ? k + digits : 0;
        }
        if (labels[i].kind == VALUE_ID && digit(s[k])) {
            k += number_end(s+k, n-k, 1);
            if (k < n && (s[k] == L'X' || s[k] == L'x')) ++k;
        } else {
            while (k < n && (word_char(s[k]) || (labels[i].kind != VALUE_ID && han(s[k])) ||
                   (labels[i].kind == VALUE_TEXT && s[k] > 32 && s[k] < 127 && s[k] != L',' && s[k] != L';'))) ++k;
        }
        return k > *first ? k : 0;
    }
    return 0;
}

static void mask_text(Regions *r, const OcrOut *ocr, const OcrLine *line, bool whole_line)
{
    const WCHAR *s = ocr->chars.p + line->text;
    const WCHAR *centers = whole_line ? NULL : ocr->centers.p + line->text;
    int n = line->len;
    for (int i = 0; i < n;) {
        int url = url_end(s+i, n-i);
        if (url) { i += url; continue; }
        int first = i, end = i;
        if (s[i] == L'@' || s[i] == L'＠') {
            int name = mention_end(ocr, s+i+1, n-i-1);
            if (name) {
                end = i + 1 + name;
                /* An email local part, or a quoted sender immediately before ": @". */
                while (first && (word_char(s[first-1]) || s[first-1] == L'.' || s[first-1] == L'+')) --first;
                if (first < i)
                    while (end < n && (word_char(s[end]) || s[end] == L'.')) ++end;
                int colon = first;
                while (colon && space(s[colon-1])) --colon;
                if (colon && (s[colon-1] == L'：' || s[colon-1] == L':')) {
                    first = colon-1;
                    while (first && (word_char(s[first-1]) || han(s[first-1]))) --first;
                }
            }
        } else if (digit(s[i])) {
            end += number_end(s+i, n-i, 5);
        } else if (starts(s+i, n-i, L"wxid_")) {
            end += 5;
            while (end < n && word_char(s[end])) ++end;
        } else {
            int offset = 0;
            end += labeled_value(s+i, n-i, &offset);
            first += offset;
        }
        if (end <= i) { ++i; continue; }
        mask_span(r, line, centers, first, end);
        if (whole_line) return;
        i = end;
    }
}

static bool foreground(uint32_t pixel, uint32_t bg)
{
    for (int shift = 0; shift <= 16; shift += 8) {
        int delta = (int)((pixel >> shift) & 255) - (int)((bg >> shift) & 255);
        if (delta < -3 || delta > 3) return true;
    }
    return false;
}

static void vote_color(uint32_t colors[8], int votes[8], uint32_t c)
{
    c &= 0xffffff;
    int i = 0;
    while (i < 8 && votes[i] && colors[i] != c) ++i;
    if (i < 8) { colors[i] = c; ++votes[i]; }
    else for (i = 0; i < 8; ++i) --votes[i];
}

/* Sample chat margins and interior. Exact colors retain the small difference
 * between the white/grey bubbles and background in the light themes. */
static uint32_t background(const Img *im)
{
    uint32_t colors[8] = {0};
    int votes[8] = {0};
    for (int y = 0; y < im->h; y += MAXI(1, im->h / 40))
        for (int x = 0; x < im->w; x += MAXI(1, im->w / 64))
            vote_color(colors, votes, im->px[(size_t)y * im->w + x]);
    int best = 0;
    for (int i = 1; i < 8; ++i)
        if (votes[i] > votes[best]) best = i;
    return colors[best];
}

static bool beside_line(RECT a, RECT t, bool left)
{
    int size = a.bottom - a.top;
    int gap = left ? t.left - a.right : a.left - t.right;
    int mid = (t.top + t.bottom) / 2 - a.top;
    return gap >= -size / 12 && gap <= size * 3 / 2 && mid >= -size / 8 && mid <= size * 3 / 2;
}

/* Require text next to the candidate at avatar height (or just below the
 * nickname). This rejects standalone square icons elsewhere in the window. */
static bool beside_message(RECT a, const OcrOut *ocr, bool left)
{
    for (int i = 0; i < ocr->n; ++i)
        if (beside_line(a, ocr->line[i].rc, left)) return true;
    return false;
}

/* A group label sits on the plain chat background with a blank row before
 * the bubble. Walk its ink columns, including short names missed by OCR. */
static void sender_label(const Img *im, uint32_t bg, RECT a, bool left, Regions *r)
{
    int size = a.bottom - a.top, dir = left ? 1 : -1;
    int origin = left ? a.right + size / 8 : a.left - size / 8 - 1;
    int reach = left ? im->w - origin : origin + 1;
    int probe = MINI(reach, size * 3 / 2), split = -1;
    for (int y = a.top + size / 2; y >= a.top + size / 4; --y) {
        int x = 0;
        for (; x < probe; ++x)
            if (foreground(im->px[(size_t)y * im->w + origin + dir * x], bg)) break;
        if (x == probe) { split = y; break; }
    }
    if (split <= a.top || probe <= 0) return;
    int first = -1, last = -1;
    for (int x = 0; x < reach; ++x) {
        if (x - last > (last < 0 ? size * 3 / 2 : size / 2)) break;
        for (int y = a.top; y < split; ++y) {
            if (foreground(im->px[(size_t)y * im->w + origin + dir * x], bg)) {
                if (first < 0) first = x;
                last = x;
                break;
            }
        }
    }
    if (first >= 0) {
        int x1 = origin + dir * first, x2 = origin + dir * last;
        add_region(r, (RECT){MINI(x1,x2), a.top, MAXI(x1,x2) + 1, split}, MAXI(2, size / 16));
    }
}

typedef struct {
    RECT rc;
    uint32_t bg;
    bool left;
} Avatar;

typedef struct {
    RECT rc;
    uint32_t bg;
} Cand;

static bool rect_overlaps(RECT a, RECT b)
{
    RECT ov = rect_isect(a, b);
    return !rect_empty(&ov);
}

static bool line_matched(RECT t, const Avatar *found, int nfound)
{
    for (int i = 0; i < nfound; ++i)
        if (rect_overlaps(found[i].rc, t) || beside_line(found[i].rc, t, found[i].left))
            return true;
    return false;
}

static bool sample_line_bg(const Img *im, RECT rc, uint32_t *out)
{
    uint32_t colors[8] = {0};
    int votes[8] = {0};
    int x0 = MAXI(0, rc.left), x1 = MINI(im->w, rc.right);
    int y0 = MAXI(0, rc.top), y1 = MINI(im->h, rc.bottom);
    int sx = MAXI(1, (x1 - x0) / 32), sy = MAXI(1, (y1 - y0) / 8);
    int ys[2] = {rc.top - 3, rc.bottom + 3};
    int xs[2] = {rc.left - 4, rc.right + 4};
    for (int k = 0; k < 2; ++k) {
        if (ys[k] >= 0 && ys[k] < im->h)
            for (int x = x0; x < x1; x += sx)
                vote_color(colors, votes, im->px[(size_t)ys[k] * im->w + x]);
        if (xs[k] >= 0 && xs[k] < im->w)
            for (int y = y0; y < y1; y += sy)
                vote_color(colors, votes, im->px[(size_t)y * im->w + xs[k]]);
    }
    int best = 0;
    for (int i = 1; i < 8; ++i)
        if (votes[i] > votes[best]) best = i;
    if (votes[best] <= 0) return false;
    uint32_t bg = colors[best];
    int total = 0, match = 0;
    for (int k = 0; k < 2; ++k) {
        if (ys[k] >= 0 && ys[k] < im->h)
            for (int x = x0; x < x1; x += sx) {
                ++total;
                if (!foreground(im->px[(size_t)ys[k] * im->w + x], bg)) ++match;
            }
        if (xs[k] >= 0 && xs[k] < im->w)
            for (int y = y0; y < y1; y += sy) {
                ++total;
                if (!foreground(im->px[(size_t)y * im->w + xs[k]], bg)) ++match;
            }
    }
    if (!total || match * 100 < total * 60) return false;
    *out = bg;
    return true;
}

static bool row_has_bg(const Img *im, int y, int x0, int x1, uint32_t bg)
{
    const uint32_t *row = im->px + (size_t)y * im->w;
    int total = 0, match = 0;
    for (int x = x0; x < x1; x += 2) {
        ++total;
        if (!foreground(row[x], bg)) ++match;
    }
    return total > 0 && match * 2 >= total;
}

static bool band_has_bg(const Img *im, int y0, int y1, int dir, int x0, int x1, uint32_t bg)
{
    int run = 0;
    for (int y = y0; dir > 0 ? y <= y1 : y >= y1; y += 2 * dir) {
        if (y < 0 || y >= im->h) break;
        if (row_has_bg(im, y, x0, x1, bg)) {
            if (++run >= 2) return true;
        } else {
            run = 0;
        }
    }
    return false;
}

/* Reject floating bubbles/cards enclosed on all four sides by the primary
 * background, while keeping pinned/selected chat-list rows and full panes. */
static bool on_panel_bg(const Img *im, RECT box, int min_side, uint32_t bg0)
{
    int rows[3] = {
        CLAMPI(box.top, 0, im->h - 1),
        CLAMPI((box.top + box.bottom) / 2, 0, im->h - 1),
        CLAMPI(box.bottom - 1, 0, im->h - 1),
    };
    int lmax = 0, rmax = 0;
    for (int i = 0; i < 3; ++i) {
        const uint32_t *row = im->px + (size_t)rows[i] * im->w;
        int lcnt = 0, rcnt = 0;
        for (int x = 0; x < box.left; ++x)
            if (!foreground(row[x], bg0)) ++lcnt;
        for (int x = MAXI(0, box.right); x < im->w; ++x)
            if (!foreground(row[x], bg0)) ++rcnt;
        lmax = MAXI(lmax, lcnt);
        rmax = MAXI(rmax, rcnt);
    }
    if (lmax < min_side || rmax < min_side) return true;
    int x0 = CLAMPI(box.left, 0, im->w - 1);
    int x1 = CLAMPI(box.right, x0 + 1, im->w);
    int span = MAXI(120, (box.bottom - box.top) * 3);
    bool above = band_has_bg(im, box.top - 2, MAXI(0, box.top - span), -1, x0, x1, bg0);
    bool below = band_has_bg(im, box.bottom + 1, MINI(im->h - 1, box.bottom + span), 1, x0, x1, bg0);
    return !(above && below);
}

static bool beside_content(const Img *im, uint32_t bg, RECT a, bool left)
{
    int size = a.bottom - a.top;
    int sx0 = left ? a.right + 2 : MAXI(0, a.left - size);
    int sx1 = left ? MINI(im->w, a.right + size) : MAXI(0, a.left - 2);
    int sy0 = MAXI(0, a.top), sy1 = MINI(im->h, a.bottom + size / 4);
    if (sx1 <= sx0 || sy1 <= sy0) return false;
    int x0 = sx1, x1 = sx0, y0 = sy1, y1 = sy0, hits = 0;
    for (int y = sy0; y < sy1; y += 2) {
        const uint32_t *row = im->px + (size_t)y * im->w;
        for (int x = sx0; x < sx1; x += 2) {
            if (!foreground(row[x], bg)) continue;
            x0 = MINI(x0, x); x1 = MAXI(x1, MINI(sx1, x + 2));
            y0 = MINI(y0, y); y1 = MAXI(y1, MINI(sy1, y + 2));
            ++hits;
        }
    }
    if (!hits) return false;
    int gap = left ? x0 - sx0 : sx1 - x1;
    int need = MAXI(8, size / 4);
    return gap <= size / 2 && x1 - x0 >= need && y1 - y0 >= need &&
        hits * 4 >= MAXI(16, size * size / 24);
}

static bool outer_clear(const Img *im, uint32_t bg, RECT a, bool left)
{
    int size = a.bottom - a.top, pad = MAXI(4, size / 8), dir = left ? -1 : 1;
    int x0 = left ? a.left - pad - 1 : a.right + pad, hit = -1;
    int y_end = MINI(im->h, a.bottom);
    for (int x = x0; x >= 0 && x < im->w; x += dir) {
        int cnt = 0;
        for (int y = MAXI(0, a.top); y < y_end; y += 2)
            if (foreground(im->px[(size_t)y * im->w + x], bg)) ++cnt;
        if (cnt * 2 >= MAXI(4, size / 4)) { hit = x; break; }
    }
    if (hit < 0) return true;
    int dist = left ? a.left - hit : hit - a.right;
    if (dist > size) return false;
    int top_y = MAXI(0, a.top - size / 2);
    int bot_y = MINI(im->h - 1, a.bottom + size / 2);
    return foreground(im->px[(size_t)top_y * im->w + hit], bg) &&
        foreground(im->px[(size_t)bot_y * im->w + hit], bg);
}

/* Four-connected foreground components on a reduced grid. A one-cell border
 * keeps the flood fill bounded. Both round and rounded-square avatars have
 * a near-square bounding box with substantial foreground coverage. */
static void scan_avatars(const Img *im, const OcrOut *ocr, BYTE *grid, int *queue,
                         int step, int cols, int rows, uint32_t bg, uint32_t bg0,
                         bool primary, Avatar *found, int *nfound,
                         Cand *cands, int *ncands, Regions *r)
{
    int cells = cols * rows;
    memset(grid, 0, (size_t)cells);
    for (int y = 0; y < im->h; y += step)
        for (int x = 0; x < im->w; x += step)
            grid[(y / step + 1) * cols + x / step + 1] = foreground(im->px[(size_t)y * im->w + x], bg);
    int offset[] = {-1, 1, -cols, cols};
    for (int seed = cols; seed < cells - cols; ++seed) {
        if (!grid[seed]) continue;
        int n = 1, x0 = cols, x1 = 0, y0 = rows, y1 = 0;
        grid[seed] = 0;
        queue[0] = seed;
        for (int i = 0; i < n; ++i) {
            int p = queue[i], x = p % cols, y = p / cols;
            x0 = MINI(x0,x); x1 = MAXI(x1,x); y0 = MINI(y0,y); y1 = MAXI(y1,y);
            for (int j = 0; j < 4; ++j) {
                int next = p + offset[j];
                if (grid[next]) { grid[next] = 0; queue[n++] = next; }
            }
        }
        int w = x1 - x0 + 1, h = y1 - y0 + 1;
        if (h * step < 16 || h * step > 256 || w * 100 < h * 85 || w * 100 > h * 116 ||
            n * 100 < w * h * 53) continue;
        RECT a = {(x0 - 1) * step, (y0 - 1) * step, MINI(im->w, x1 * step), MINI(im->h, y1 * step)};
        if (!primary) {
            if (!on_panel_bg(im, a, (a.bottom - a.top) / 2, bg0)) continue;
            bool dup = false;
            for (int i = 0; i < *nfound && !dup; ++i)
                dup = rect_overlaps(found[i].rc, a);
            if (dup) continue;
        }
        bool left = a.left + a.right < im->w;
        if (!beside_message(a, ocr, left)) {
            left = !left; /* a sidebar or an asymmetric crop can move the chat column */
            if (!beside_message(a, ocr, left)) {
                if (*ncands < PRIVACY_MAX_RECTS) cands[(*ncands)++] = (Cand){a, bg};
                continue;
            }
        }
        if (*nfound < PRIVACY_MAX_RECTS) found[(*nfound)++] = (Avatar){a, bg, left};
        add_region(r, a, step);
        sender_label(im, bg, a, left, r);
    }
}

/* Match avatars beside non-OCR messages (images, stickers, voice bubbles, or
 * short tokens missed by OCR) using established avatar columns or opposite side. */
static void match_column_candidates(const Img *im, int step, const Cand *cands, int ncands,
                                    Avatar *found, int *nfound, Regions *r)
{
    for (int pass = 0; pass < 3; ++pass) {
        for (int i = 0; i < ncands; ++i) {
            Cand c = cands[i];
            bool dup = false;
            for (int j = 0; j < *nfound && !dup; ++j)
                dup = rect_overlaps(found[j].rc, c.rc);
            if (dup) continue;
            int ch = c.rc.bottom - c.rc.top;
            bool side = false, ok = false;
            if (pass != 1) {
                for (int j = 0; j < *nfound; ++j) {
                    Avatar f = found[j];
                    if (foreground(c.bg, f.bg)) continue;
                    int fh = f.rc.bottom - f.rc.top, tol = MAXI(4, fh / 4);
                    int dl = c.rc.left - f.rc.left, dr = c.rc.right - f.rc.right, dh = ch - fh;
                    if (dl < -tol || dl > tol || dr < -tol || dr > tol || dh < -tol || dh > tol) continue;
                    if (!beside_content(im, c.bg, c.rc, f.left)) continue;
                    side = f.left;
                    ok = true;
                    break;
                }
            } else {
                side = c.rc.left + c.rc.right < im->w;
                bool has_side = false, has_other = false;
                for (int j = 0; j < *nfound; ++j) {
                    Avatar f = found[j];
                    if (foreground(c.bg, f.bg)) continue;
                    if (f.left == side) { has_side = true; break; }
                    int fh = f.rc.bottom - f.rc.top, tol = MAXI(4, fh / 4), dh = ch - fh;
                    if (dh >= -tol && dh <= tol) has_other = true;
                }
                if (!has_side && has_other && outer_clear(im, c.bg, c.rc, side) &&
                    beside_content(im, c.bg, c.rc, side))
                    ok = true;
            }
            if (!ok) continue;
            if (*nfound < PRIVACY_MAX_RECTS) found[(*nfound)++] = (Avatar){c.rc, c.bg, side};
            add_region(r, c.rc, step);
            sender_label(im, c.bg, c.rc, side, r);
        }
    }
}

/* Recover avatars whose outer fill matches the surrounding background (e.g. a
 * white-background avatar on a #FFFFFF theme) using the established avatar column. */
static void recover_column_avatars(const Img *im, const OcrOut *ocr, int step, uint32_t bg0,
                                   Avatar *found, int *nfound, Regions *r)
{
    int base = *nfound;
    for (int i = 0; i < ocr->n; ++i) {
        RECT t = ocr->line[i].rc;
        if (line_matched(t, found, *nfound)) continue;
        uint32_t lbg = 0;
        bool have_lbg = sample_line_bg(im, t, &lbg) && on_panel_bg(im, t, MAXI(20, t.bottom - t.top), bg0);
        for (int k = 0; k < base; ++k) {
            bool left = found[k].left;
            int ref_sz = found[k].rc.bottom - found[k].rc.top;
            int gap = left ? t.left - found[k].rc.right : found[k].rc.left - t.right;
            if (gap < -ref_sz / 12 || gap > ref_sz * 3 / 2) continue;

            bool seen_col = false;
            for (int p = 0; p < k && !seen_col; ++p)
                seen_col = found[p].left == left &&
                    found[p].rc.left - found[k].rc.left >= -ref_sz / 4 &&
                    found[p].rc.left - found[k].rc.left <= ref_sz / 4 &&
                    found[p].rc.right - found[k].rc.right >= -ref_sz / 4 &&
                    found[p].rc.right - found[k].rc.right <= ref_sz / 4;
            if (seen_col) continue;

            int sum_l = 0, sum_r = 0, sum_h = 0, cnt = 0;
            for (int m = 0; m < base; ++m) {
                if (found[m].left != left) continue;
                int dl = found[m].rc.left - found[k].rc.left;
                int dr = found[m].rc.right - found[k].rc.right;
                if (dl < -ref_sz / 4 || dl > ref_sz / 4 || dr < -ref_sz / 4 || dr > ref_sz / 4) continue;
                sum_l += found[m].rc.left;
                sum_r += found[m].rc.right;
                sum_h += found[m].rc.bottom - found[m].rc.top;
                ++cnt;
            }
            int col_l = CLAMPI(sum_l / cnt, 0, im->w);
            int col_r = CLAMPI(sum_r / cnt, col_l, im->w);
            int size = MAXI(16, sum_h / cnt);
            if (col_r - col_l < 16) continue;

            uint32_t slot_bg = have_lbg ? lbg : found[k].bg;
            int sy0 = MAXI(0, t.top - size / 2);
            int sy1 = MINI(im->h, MAXI(t.bottom + size / 2, t.top + size) + 2);
            bool blocked = false;
            for (int j = 0; j < *nfound && !blocked; ++j) {
                if (found[j].rc.right <= col_l || found[j].rc.left >= col_r) continue;
                if (found[j].rc.bottom <= t.top) sy0 = MAXI(sy0, found[j].rc.bottom + 2);
                else if (found[j].rc.top >= t.bottom) sy1 = MINI(sy1, found[j].rc.top - 2);
                else blocked = true;
            }
            if (blocked || sy1 - sy0 < MAXI(8, size / 5)) continue;

            int ix0 = col_r, ix1 = col_l, iy0 = sy1, iy1 = sy0, ink = 0;
            for (int y = sy0; y < sy1; ++y) {
                const uint32_t *row = im->px + (size_t)y * im->w;
                for (int x = col_l; x < col_r; ++x) {
                    if (!foreground(row[x], slot_bg)) continue;
                    ix0 = MINI(ix0, x); ix1 = MAXI(ix1, x + 1);
                    iy0 = MINI(iy0, y); iy1 = MAXI(iy1, y + 1);
                    ++ink;
                }
            }
            if (ink < MAXI(16, size * size / 64)) continue;
            if (ix1 - ix0 < MAXI(8, size / 5) || iy1 - iy0 < MAXI(8, size / 5)) continue;
            if ((iy0 == sy0 && sy0 > 0) || (iy1 == sy1 && sy1 < im->h) || iy1 - iy0 > size + size / 8) continue;

            int top = MINI(t.top, iy0);
            if (iy1 - top > size) top = (iy0 + iy1 - size) / 2;
            top = CLAMPI(top, 0, MAXI(0, im->h - size));
            RECT cand = {col_l, top, col_r, MINI(im->h, top + size)};
            if (!beside_line(cand, t, left)) continue;
            bool dup = false;
            for (int j = 0; j < *nfound && !dup; ++j)
                dup = rect_overlaps(found[j].rc, cand);
            if (dup) continue;

            int sep_l = left ? MAXI(col_r, ix1) : t.right;
            int sep_r = left ? t.left : MINI(col_l, ix0);
            bool has_sep = false;
            for (int x = sep_l; x < sep_r && !has_sep; ++x) {
                int y = cand.top;
                for (; y < cand.bottom; ++y)
                    if (foreground(im->px[(size_t)y * im->w + x], slot_bg)) break;
                if (y == cand.bottom) has_sep = true;
            }
            if (!has_sep) continue;

            if (*nfound < PRIVACY_MAX_RECTS) found[(*nfound)++] = (Avatar){cand, slot_bg, left};
            add_region(r, cand, step);
            sender_label(im, slot_bg, cand, left, r);
            break;
        }
    }
}

static bool avatars(const Img *im, const OcrOut *ocr, Regions *r)
{
    int step = MAXI(2, (MAXI(im->w, im->h) + 1599) / 1600);
    int cols = (im->w + step - 1) / step + 2, rows = (im->h + step - 1) / step + 2;
    int cells = cols * rows;
    BYTE *grid = mem_alloc(cells);
    int *queue = mem_alloc((size_t)cells * sizeof(int));
    Avatar *found = mem_alloc(PRIVACY_MAX_RECTS * sizeof *found);
    Cand *cands = mem_alloc(PRIVACY_MAX_RECTS * sizeof *cands);
    if (!grid || !queue || !found || !cands) {
        mem_free(cands); mem_free(found); mem_free(queue); mem_free(grid);
        return false;
    }
    uint32_t bgs[12] = {background(im)};
    int nbg = 1, nfound = 0, ncands = 0;
    scan_avatars(im, ocr, grid, queue, step, cols, rows, bgs[0], bgs[0], true, found, &nfound, cands, &ncands, r);
    for (int i = 0; i < ocr->n && nbg < COUNTOF(bgs); ++i) {
        RECT t = ocr->line[i].rc;
        if (line_matched(t, found, nfound)) continue;
        uint32_t lbg = 0;
        if (!sample_line_bg(im, t, &lbg)) continue;
        bool seen = false;
        for (int j = 0; j < nbg && !seen; ++j)
            seen = !foreground(lbg, bgs[j]);
        if (seen || !on_panel_bg(im, t, MAXI(20, t.bottom - t.top), bgs[0])) continue;
        bgs[nbg++] = lbg;
    }
    for (int k = 1; k < nbg; ++k)
        scan_avatars(im, ocr, grid, queue, step, cols, rows, bgs[k], bgs[0], false, found, &nfound, cands, &ncands, r);
    if (nfound > 0 && ncands > 0) match_column_candidates(im, step, cands, ncands, found, &nfound, r);
    if (nfound > 0) recover_column_avatars(im, ocr, step, bgs[0], found, &nfound, r);
    mem_free(cands);
    mem_free(found);
    mem_free(queue);
    mem_free(grid);
    return true;
}

int privacy_detect(const Img *im, const OcrOut *ocr, bool whole_line, PrivacyMasks *masks)
{
    Regions r = {masks, {0, 0, im->w, im->h}, 0, im};
    if (!avatars(im, ocr, &r)) return -1;
    if (!whole_line && ocr->centers.n != ocr->chars.n) return -1;
    for (int i = 0; i < ocr->n; ++i) mask_text(&r, ocr, &ocr->line[i], whole_line);
    return r.count;
}
