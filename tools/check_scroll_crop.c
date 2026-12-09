/* Feed synthetic viewports through the real stitcher, without reading the desktop. */
#include "../src/scroll.c"
#include "../src/util.c"
#include <stdio.h>

enum { WIDTH = 64, HEIGHT = 64, LIMIT = 112, TW = 16 };
static int failures;

static void check(bool ok, const char *what, int at, int foot)
{
    if (!ok) {
        fprintf(stderr, "FAIL: %s (position %d, footer %d)\n", what, at, foot);
        failures++;
    }
}

static uint32_t body(int row, int changed_from)
{
    unsigned shade = (unsigned)(row + 32 + (row >= changed_from ? 64 : 0)) & 255;
    return shade * 0x010101u;
}

static void frame(int at, int foot, int changed_from)
{
    for (int y = 0; y < HEIGHT; y++) {
        uint32_t color = y >= HEIGHT - foot ? 0xaa0000u + y : body(at + y, changed_from);
        for (int x = 0; x < WIDTH; x++)
            L.shot.px[y * WIDTH + x] = color;
    }
    stitch_frame();
    thumb_update();
}

static void verify(int at, int foot, int changed_from)
{
    int end = MINI(MAXI(at, 0) + HEIGHT - foot, LIMIT);
    check(!L.lost && L.pos == at && L.rows == end, "matched viewport and canvas height", at, foot);
    if (L.rows != end)
        return;
    for (int y = 0; y < end; y++)
        check(L.canvas[y * WIDTH] == body(y, changed_from), "canvas row", at, foot);
    check(L.trows == end / 4, "preview height", at, foot);
    for (int y = 0; y < L.trows; y++) {
        unsigned sum = 0;
        for (int i = 0; i < 4; i++)
            sum += body(y * 4 + i, changed_from) & 255;
        check(L.thumb[y * TW] == (sum / 4) * 0x010101u, "preview row", at, foot);
    }
    stitch_finish();
    check(L.rows == MINI(MAXI(at, 0) + HEIGHT, LIMIT), "output height", at, foot);
    for (int y = end; y < L.rows; y++)
        check(L.canvas[y * WIDTH] == 0xaa0000u + y - MAXI(at, 0), "output footer", at, foot);
    L.rows = end; /* resume after OCR or a cancelled save */
}

static bool run(int foot)
{
    uint32_t thumb[TW * (LIMIT / 4)];
    if (!stitch_start(WIDTH, HEIGHT))
        return false;
    L.max_rows = LIMIT;
    L.thumb = thumb;
    L.tw = TW;
    L.trows = 0;
    L.tcap = LIMIT / 4;
    frame(0, foot, LIMIT);
    frame(24, foot, LIMIT);
    verify(24, foot, LIMIT);
    frame(52, foot, LIMIT);
    frame(62, foot, LIMIT);
    verify(62, foot, LIMIT);
    frame(17, foot, LIMIT);
    verify(17, foot, LIMIT);

    check(!stitch_frame() && !L.lost, "stationary frame keeps the crop", 17, foot);
    memset(L.shot.px, 0xab, WIDTH * HEIGHT * sizeof(uint32_t));
    stitch_frame();
    check(L.lost && L.rows == 17 + HEIGHT - foot, "unmatched frame preserves the end", 17, foot);
    check(!stitch_frame() && L.lost, "stationary unmatched frame", 17, foot);
    frame(10, foot, LIMIT);
    verify(10, foot, LIMIT);
    int changed_from = L.rows;
    frame(33, foot, changed_from);
    verify(33, foot, changed_from);
    frame(0, foot, changed_from);
    verify(0, foot, changed_from);
    frame(-8, foot, changed_from);
    verify(-8, foot, changed_from);
    frame(14, foot, changed_from);
    verify(14, foot, changed_from);
    stitch_free();
    return true;
}

int main(void)
{
    if (!run(0) || !run(6) || failures)
        return 1;
    puts("Scroll crop checks passed.");
    return 0;
}
