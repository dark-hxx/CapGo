/* Gaussian approximation by three separable box convolutions. The running
 * sums make the work per output pixel independent of the blur radius. */
#include "draw.h"
#include <emmintrin.h>

/* Draw the capsule around each pair of input points. Its horizontal slices
 * meet the two round caps and the parallel sides of the segment. */
void d_mosaic_brush(const Surf *dst, const Surf *src, const POINT *points, int count, int width)
{
    RECT clip = rect_isect(dst->clip, src->clip);
    if (!count || rect_empty(&clip)) return;
    float radius = width * .5f;
    int block = MAXI(2, (width + 1) / 3);
    for (int i = count > 1 ? 1 : 0; i < count; ++i) {
        POINT a = points[i ? i - 1 : 0], b = points[i];
        RECT bounds = rect_isect(clip, rect_inflate(rect_corners(a, b), (width + 1) / 2));
        if (rect_empty(&bounds)) continue;
        float dx = b.x - a.x, dy = b.y - a.y;
        float length = __builtin_sqrtf(dx * dx + dy * dy);
        float nx = length ? -radius * dy / length : 0.f;
        float ny = length ? radius * dx / length : 0.f;
        for (int y = bounds.top; y < bounds.bottom; ++y) {
            float left = (float)bounds.right, right = (float)bounds.left - 1.f;
            POINT ends[] = {a, b};
            for (int k = 0; k < 2; ++k) {
                float h = y - ends[k].y;
                if (h * h <= radius * radius) {
                    float w = __builtin_sqrtf(radius * radius - h * h);
                    left = MINI(left, ends[k].x - w);
                    right = MAXI(right, ends[k].x + w);
                }
                if (dy) {
                    float sign = k ? 1.f : -1.f;
                    float t = (y - a.y - sign * ny) / dy;
                    if (t >= 0.f && t <= 1.f) {
                        float x = a.x + sign * nx + t * dx;
                        left = MINI(left, x);
                        right = MAXI(right, x);
                    }
                }
            }
            int lo = (int)left, hi = (int)right;
            int x = MAXI(bounds.left, lo + (lo < left));
            int end = MINI(bounds.right, hi - (hi > right) + 1);
            /* One stable sample per grid cell, including when src aliases dst.
             * The grid is anchored in image coordinates across dirty bands. */
            int sy = y - ((y % block + block) % block) + block / 2;
            sy = CLAMPI(sy, src->clip.top, src->clip.bottom - 1);
            while (x < end) {
                int cell = x - ((x % block + block) % block);
                int sx = CLAMPI(cell + block / 2, src->clip.left, src->clip.right - 1);
                uint32_t color = *surf_at(src, sx, sy);
                int next = MINI(end, cell + block);
                uint32_t *out = surf_at(dst, x, y);
                while (x < next) {
                    *out++ = color;
                    ++x;
                }
            }
        }
    }
}

static inline __m128i channels(uint32_t pixel)
{
    __m128i bytes = _mm_cvtsi32_si128((int)pixel);
    __m128i words = _mm_unpacklo_epi8(bytes, _mm_setzero_si128());
    return _mm_unpacklo_epi16(words, _mm_setzero_si128());
}

static void box_line(uint32_t *out, const uint32_t *in, int length, int stride, int radius)
{
    __m128 reciprocal = _mm_set1_ps(1.f / (float)(2 * radius + 1));
    __m128i sum = _mm_setzero_si128();
    for (int i = -radius; i <= radius; ++i)
        sum = _mm_add_epi32(sum, channels(in[(size_t)CLAMPI(i, 0, length - 1) * stride]));

    for (int i = 0; i < length; ++i) {
        __m128i avg = _mm_cvtps_epi32(_mm_mul_ps(_mm_cvtepi32_ps(sum), reciprocal));
        __m128i words = _mm_packs_epi32(avg, avg);
        out[(size_t)i * stride] = 0xFF000000u | (uint32_t)_mm_cvtsi128_si32(_mm_packus_epi16(words, words));
        size_t leave = (size_t)MAXI(0, i - radius) * stride;
        size_t enter = (size_t)MINI(length - 1, i + radius + 1) * stride;
        sum = _mm_add_epi32(_mm_sub_epi32(sum, channels(in[leave])), channels(in[enter]));
    }
}

void d_gaussian_blur(const Surf *dst, const Surf *src, RECT r, int size)
{
    RECT area = rect_isect(r, src->clip);
    RECT output = rect_isect(area, dst->clip);
    if (rect_empty(&output)) return;

    /* Include the kernel's full support around a dirty band. Snapshot it
     * before drawing, since the committed canvas is its own source. */
    int support = size * 2;
    RECT sample = rect_isect(area, rect_inflate(output, support));
    int w = sample.right - sample.left, h = sample.bottom - sample.top;
    size_t count = (size_t)w * h;
    uint32_t *buf = mem_alloc(count * 2 * sizeof(*buf));
    if (!buf) {
        d_mosaic(dst, src, r, size);
        return;
    }
    uint32_t *tmp = buf + count;
    for (int y = 0; y < h; ++y)
        memcpy(buf + (size_t)y * w, surf_at(src, sample.left, sample.top + y), (size_t)w * sizeof(*buf));

    for (int pass = 0; pass < 3; ++pass) {
        int radius = (support + pass) / 3;
        for (int y = 0; y < h; ++y)
            box_line(tmp + (size_t)y * w, buf + (size_t)y * w, w, 1, radius);
        for (int x = 0; x < w; ++x)
            box_line(buf + x, tmp + x, h, w, radius);
    }
    for (int y = output.top; y < output.bottom; ++y) {
        const uint32_t *row = buf + (size_t)(y - sample.top) * w + (output.left - sample.left);
        memcpy(surf_at(dst, output.left, y), row, (size_t)(output.right - output.left) * sizeof(*buf));
    }
    mem_free(buf);
}
