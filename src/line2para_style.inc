/* Appearance inputs for the signed line2para export. See docs/line2para.md.
 * OCR supplies upright rectangles. The long edge is sampled left-to-right
 * for horizontal text and top-to-bottom for vertical text. */
typedef struct {
    short gray[3 * 32 * 64];
    unsigned short horizontal[32][64], distance[32][64];
    int histogram[256], radii[257];
} StrokeWork;

static int luminance(unsigned b, unsigned g, unsigned r)
{
    return (3735 * b + 19235 * g + 9798 * r + 16384) >> 15;
}

static int otsu(const int *hist, int bins, int n)
{
    int total = 0, partial = 0, weight = 0, best = 0;
    double high = 0;
    for (int i = 0; i < bins; i++)
        total += i * hist[i];
    for (int i = 0; i < bins; i++) {
        partial += i * hist[i];
        weight += hist[i];
        double delta = (double)partial * n - (double)total * weight;
        double score = delta * delta / MAXI(1, weight * (n - weight));
        if (score > high) {
            high = score;
            best = i;
        }
    }
    return best;
}

static bool sample_position(const Img *im, RECT r, float u, float v, float *x, float *y)
{
    if (r.right - r.left < r.bottom - r.top) {
        float t = u;
        u = 1 - v;
        v = t;
    }
    *x = r.left + u * (r.right - r.left);
    *y = r.top + v * (r.bottom - r.top);
    return *x >= 0 && *y >= 0 && *x <= im->w - 1 && *y <= im->h - 1;
}

static int nearest_int(float v)
{
    return _mm_cvtss_si32(_mm_set_ss(v));
}

static void region_color(const unsigned *sum, int n, float *out)
{
    double b = sum[0] / (255.0 * n), g = sum[1] / (255.0 * n), r = sum[2] / (255.0 * n);
    double value = MAXI(r, MAXI(g, b)), chroma = value - MINI(r, MINI(g, b));
    double saturation = chroma / (value + 1.1920929e-7);
    double factor = 60 / (chroma + 1.1920929e-7);
    double hue = value == r ? (g - b) * factor : value == g ? (b - r) * factor + 120 : (r - g) * factor + 240;
    double angle = hue * (3.141592653589793 / 180);
    out[0] = saturation * para_cos(angle);
    out[1] = saturation * para_sin(angle);
    out[2] = value;
}

static void line_colors(const Img *im, RECT r, float *out)
{
    uint32_t pixels[320];
    int hist[32] = {0}, count = 0;
    for (int i = 0; i < 320; i++) {
        float u, v, x, y;
        if (i < 256) {
            int col = i % 32, row = i / 32;
            u = (col + (row + 0.5f) / 8) / 32;
            v = (row + (col + 0.5f) / 32) / 8;
        } else {
            float t = ((i % 16) + 0.5f) / 16;
            int side = (i - 256) / 16;
            u = side == 1 ? 1 : side == 3 ? 0 : t;
            v = side == 0 ? 0 : side == 2 ? 1 : t;
        }
        pixels[i] = 0xffffffff;
        if (!sample_position(im, r, u, v, &x, &y)) continue;
        uint32_t c = im->px[(size_t)nearest_int(y) * im->w + nearest_int(x)] & 0xffffff;
        int bin = luminance(c & 255, (c >> 8) & 255, c >> 16) >> 3;
        pixels[i] = c | ((unsigned)bin << 24);
        hist[bin]++;
        count++;
    }
    int threshold = otsu(hist, 32, count), totals[2] = {0}, border[2] = {0};
    unsigned sums[2][3] = {{0}};
    for (int i = 0; i < 320; i++) {
        uint32_t c = pixels[i];
        if (c == 0xffffffff) continue;
        int tone = (int)(c >> 24) > threshold;
        totals[tone]++;
        border[tone] += i >= 256;
        for (int j = 0; j < 3; j++)
            sums[tone][j] += (c >> (8 * j)) & 255;
    }
    int *votes = border[0] + border[1] ? border : totals;
    int bg = votes[1] >= votes[0];
    for (int i = 0; i < 2; i++) {
        int tone = i ? bg : !bg;
        if (totals[tone]) {
            region_color(sums[tone], totals[tone], out + 3 * i);
            out[7 + i] = 1;
        }
    }
}

static int gray_bilinear(const Img *im, float x, float y)
{
    int fx = nearest_int(x * 32), fy = nearest_int(y * 32);
    const uint32_t *row = im->px + (size_t)(fy >> 5) * im->w;
    const uint32_t *next = (fy >> 5) + 1 < im->h ? row + im->w : row;
    int l = fx >> 5, r = MINI(l + 1, im->w - 1);
    fx &= 31;
    fy &= 31;
    unsigned rgb[3];
    for (int j = 0; j < 3; j++) {
        int s = 8 * j;
        unsigned top = ((row[l] >> s) & 255) * (32 - fx) + ((row[r] >> s) & 255) * fx;
        unsigned bottom = ((next[l] >> s) & 255) * (32 - fx) + ((next[r] >> s) & 255) * fx;
        rgb[j] = (top * (32 - fy) + bottom * fy + 512) >> 10;
    }
    return luminance(rgb[0], rgb[1], rgb[2]);
}

/* Squared Euclidean distance to background including a one-pixel border.
 * Horizontal runs delimit the small vertical search around each ink pixel. */
static void stroke_radii(StrokeWork *w, const short *patch, int threshold, int bg)
{
    for (int y = 0; y < 32; y++) {
        int run = 0;
        for (int x = 0; x < 64; x++) {
            int gray = patch[y * 64 + x];
            run = gray >= 0 && (gray > threshold) != bg ? run + 1 : 0;
            w->horizontal[y][x] = run;
        }
        run = 0;
        for (int x = 63; x >= 0; x--) {
            int left = w->horizontal[y][x];
            run = left ? run + 1 : 0;
            int d = MINI(left, run);
            w->horizontal[y][x] = d * d;
        }
    }
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            int border = MINI(y + 1, 32 - y);
            int best = MINI(w->horizontal[y][x], border * border);
            for (int d = 1; d * d < best; d++) {
                if (d <= y) best = MINI(best, d * d + w->horizontal[y - d][x]);
                if (y + d < 32) best = MINI(best, d * d + w->horizontal[y + d][x]);
            }
            w->distance[y][x] = best;
        }
    for (int y = 1; y < 31; y++)
        for (int x = 1; x < 63; x++) {
            int r = w->distance[y][x];
            if (!r) continue;
            bool peak = true;
            for (int j = y - 1; j <= y + 1; j++)
                for (int i = x - 1; i <= x + 1; i++)
                    if (w->distance[j][i] > r) peak = false;
            if (peak) w->radii[r]++;
        }
}

static void appearance(const Img *im, RECT r, StrokeWork *w, float *out)
{
    line_colors(im, r, out);
    int width = r.right - r.left, height = r.bottom - r.top, thick = MINI(width, height);
    float fraction = MINI(1.0f, 2.0f * thick / MAXI(width, height));
    memset(w->histogram, 0, sizeof w->histogram);
    memset(w->radii, 0, sizeof w->radii);
    int count = 0;
    for (int k = 0; k < 3; k++) {
        float center = CLAMPI((2 * k + 1) / 6.0f, fraction * 0.5f, 1 - fraction * 0.5f);
        for (int j = 0; j < 32; j++)
            for (int i = 0; i < 64; i++) {
                float u = center + fraction * ((i + 0.5f) / 64 - 0.5f), x, y;
                int value = -1;
                if (sample_position(im, r, u, (j + 0.5f) / 32, &x, &y)) {
                    value = gray_bilinear(im, x, y);
                    w->histogram[value]++;
                    count++;
                }
                w->gray[(k * 32 + j) * 64 + i] = value;
            }
    }
    if (count < 32) return;
    int threshold = otsu(w->histogram, 256, count), votes[2] = {0};
    for (int k = 0; k < 3; k++)
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 64; x++) {
                int value = w->gray[(k * 32 + y) * 64 + x];
                if (value >= 0 && (x == 0 || x == 63 || y == 0 || y == 31)) votes[value > threshold]++;
            }
    for (int k = 0; k < 3; k++)
        stroke_radii(w, w->gray + k * 2048, threshold, votes[1] >= votes[0]);
    int n = 0;
    double sum = 0, square = 0;
    for (int i = 1; i <= 256; i++)
        if (w->radii[i]) {
            double diameter = 2 * sqrt((double)i);
            n += w->radii[i];
            sum += w->radii[i] * diameter;
            square += w->radii[i] * (4 * i);
        }
    if (!n) return;
    int seen = 0;
    for (int i = 1; i <= 256; i++) {
        int end = seen + w->radii[i];
        if (seen <= (n - 1) / 2 && (n - 1) / 2 < end) out[6] += sqrt((double)i) / 32;
        if (seen <= n / 2 && n / 2 < end) out[6] += sqrt((double)i) / 32;
        seen = end;
    }
    if (n >= 8) {
        double mean = sum / n, variance = MAXI(0.0, square / n - mean * mean);
        out[9] = out[7] * (count / 6144.0) * MINI(thick / 16.0, 1.0) * para_exp(-sqrt(variance) / mean);
    }
}
