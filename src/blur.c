/* Gaussian approximation by three separable box convolutions. The running
 * sums make the work per output pixel independent of the blur radius. */
#include "draw.h"
#include <emmintrin.h>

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
