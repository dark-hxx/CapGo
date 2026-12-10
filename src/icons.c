/* Vector icon interpreter (24x24 Lucide grid, 0.1-unit uint8 coordinates).
 * Dispatches anti-aliased primitives from draw.S without CRT dependencies. */
#include "draw.h"
#include "icons_data.h"

_Static_assert(IC_DATA_COUNT == IC_TR_BERGAMOT + 1, "icons_data.h matches draw.h enum");

static inline int ic_round(float v)
{
    return (int)(v + (v < 0.f ? -0.49999997f : 0.49999997f));
}

void d_icon(const Surf *s, int icon, float x, float y, float size, uint32_t c)
{
    static const uint8_t kAlpha[4] = {255, 110, 70, 180};
    static const float kWidth[4] = {1.0f, 1.15f, 0.85f, 2.5f};

    if ((unsigned)icon >= (unsigned)IC_DATA_COUNT || size <= 0.f)
        return;

    const float u = size * (1.f / 24.f);
    const float q = size * (1.f / 240.f);
    float sw = 1.95f * u;
    if (sw < 1.25f)
        sw = 1.25f;

    const uint8_t *p = kIconData + kIconOff[icon];
    float pts[64 * 2];

    for (;;) {
        uint8_t op = *p++;
        if (op == IC_OP_END)
            return;

        if (op == IC_OP_POLY || op == IC_OP_CONVEX) {
            int n = *p++;
            uint8_t fl = *p++;
            int m = n < 64 ? n : 64;
            for (int i = 0; i < m; i++) {
                pts[i * 2] = x + (float)p[i * 2] * q;
                pts[i * 2 + 1] = y + (float)p[i * 2 + 1] * q;
            }
            p += n * 2;
            int a = kAlpha[(fl >> 4) & 3];
            if (op == IC_OP_POLY)
                d_polyline(s, pts, m, sw * kWidth[fl & 3], c, a, false);
            else
                d_convex(s, pts, m, c, a);
        } else if (op == IC_OP_ELLIPSE) {
            uint8_t fl = *p++;
            float cx = x + (float)p[0] * q;
            float cy = y + (float)p[1] * q;
            float rx = (float)p[2] * q;
            float ry = (float)p[3] * q;
            p += 4;
            d_ellipse(s, cx, cy, rx, ry, sw * kWidth[fl & 3], c, kAlpha[(fl >> 4) & 3]);
        } else if (op == IC_OP_DISC) {
            uint8_t fl = *p++;
            float cx = x + (float)p[0] * q;
            float cy = y + (float)p[1] * q;
            float r = (float)p[2] * q;
            p += 3;
            d_disc(s, cx, cy, r, c, kAlpha[(fl >> 4) & 3]);
        } else if (op == IC_OP_RECT) {
            uint8_t fl = *p++;
            RECT r = {
                ic_round(x + (float)p[0] * q),
                ic_round(y + (float)p[1] * q),
                ic_round(x + (float)p[2] * q),
                ic_round(y + (float)p[3] * q),
            };
            p += 4;
            d_fill_alpha(s, r, c, kAlpha[(fl >> 4) & 3]);
        } else {
            return;
        }
    }
}
