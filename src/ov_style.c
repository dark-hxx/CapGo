/* Fill styles and drawing colors. Capture, rendering and undo still use the
 * overlay's annotations; screen sampling reads the frozen shot, never the UI. */
#include "ov_style.h"
#include "ov_more.h"
#include "ui_chrome.h"
#include "privacy.h"
#include "shot.h"
#include "lang.h"
#include <commdlg.h>
#include <math.h>
#include <xmmintrin.h>

extern unsigned char O[OV_BYTES];
extern uint32_t kColors[9];
extern const uint32_t *ui_pal;
extern bool anno_copy(OvAnno *dst, const OvAnno *src);
extern bool op_push(int kind, int index, OvAnno *old);
extern void pick_clear(void);
extern int prop_tool(void);
extern int prop_color_idx(void);
extern int anno_at(POINT p);
extern int tb_hit(POINT p);
extern void pick_set(int index);
extern bool canvas_rebuild(void);
extern void pick_style(int size_idx, int color_idx);
extern void text_caret_create(void);
extern void draw_text_in(const RECT *B, const RECT *r, const WCHAR *t, uint32_t color);

typedef struct {
    int min, max, def, step;
} SizeSpec;

enum { SZ_STROKE, SZ_MARKER, SZ_MOSAIC, SZ_TEXT, SZ_NUMBER, SZ_LENS, SZ_COUNT };

static const SizeSpec kSizeSpec[SZ_COUNT] = {
    [SZ_STROKE] = {1, 30, 4, 1},
    [SZ_MARKER] = {4, 60, 16, 2},
    [SZ_MOSAIC] = {3, 40, 10, 1},
    [SZ_TEXT]   = {10, 72, 24, 2},
    [SZ_NUMBER] = {8, 32, 13, 1},
    [SZ_LENS]   = {2, 6, 3, 1},
};

static int tool_size[SZ_COUNT] = {4, 16, 10, 24, 13, 3};
static int mosaic_style;
static unsigned color_revision;
static COLORREF custom_colors[16];
static bool preview_on;
static POINT preview_pt;

static int get_int(int at) { int v; memcpy(&v, O + at, sizeof v); return v; }
static void put_int(int at, int v) { memcpy(O + at, &v, sizeof v); }

/* Reserve everything before committing the first mask. Each mask then uses
 * the normal annotation undo, rendering and export paths. */
static bool reserve_list(int ptr, int cap, int needed, size_t stride)
{
    if (get_int(cap) >= needed) return true;
    void *items;
    memcpy(&items, O + ptr, sizeof items);
    items = mem_grow(items, (size_t)needed * stride);
    if (!items) return false;
    memcpy(O + ptr, &items, sizeof items);
    put_int(cap, needed);
    return true;
}

bool ov_privacy_add(const RECT *boxes, int count, RECT selection)
{
    extern void commit_anno(OvAnno *a, bool pick);
    extern void canvas_cover_sel(int mode);
    if (!reserve_list(OV_ANN, OV_ANN_CAP, get_int(OV_NANN) + count, AN_BYTES) ||
        !reserve_list(OV_OPS, OV_OPS_CAP, get_int(OV_NOPS) + count, OPR_BYTES)) return false;
    OvAnno *ann = mem_alloc((size_t)count * sizeof *ann);
    if (!ann) return false;
    int n = 0;
    for (; n < count; ++n) {
        RECT box = boxes[n];
        POINT *pt = mem_alloc(2 * sizeof *pt);
        if (!pt) break;
        pt[0] = (POINT){selection.left + box.left, selection.top + box.top};
        pt[1] = (POINT){selection.left + box.right - 1, selection.top + box.bottom - 1};
        ann[n] = (OvAnno){.tool = T_MOSAIC, .size = privacy_block(box), .pt = pt, .cap = 2, .npt = 2};
    }
    if (n == count) canvas_cover_sel(1);
    bool ready = n == count && O[OV_CANVAS_OK];
    if (ready) {
        for (int i = 0; i < count; ++i) commit_anno(&ann[i], false);
    } else {
        for (int i = 0; i < n; ++i) mem_free(ann[i].pt);
    }
    mem_free(ann);
    return ready;
}
static HWND owner(void) { HWND h; memcpy(&h, O + OV_HWND, sizeof h); return h; }
static int floor_int(float x) { int n = (int)x; return n - (n > x); }
static int ceil_int(float x) { int n = (int)x; return n + (n < x); }
static float fast_sqrt(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x > 0.f ? x : 0.f))); }

static bool preview_tool_ok(int tool)
{
    return (tool >= T_RECT && tool <= T_NUMBER) || tool == T_MOSAIC || tool == T_PEN || tool == T_MARKER ||
           tool == T_ARROW || tool == T_LINE || tool == T_TEXT;
}

void ov_preview_hide(void)
{
    if (!preview_on) return;
    preview_on = false;
    HWND h = owner();
    if (h) KillTimer(h, TIMER_PREVIEW);
    put_int(OV_ACT_VER, get_int(OV_ACT_VER) + 1);
}

void ov_preview_track(POINT p)
{
    if (!preview_on) return;
    RECT sel;
    memcpy(&sel, O + OV_SEL, sizeof sel);
    if (!rect_has(&sel, p.x, p.y) || tb_hit(p) != 0) {
        ov_preview_hide();
        return;
    }
    if (p.x != preview_pt.x || p.y != preview_pt.y) {
        preview_pt = p;
        put_int(OV_ACT_VER, get_int(OV_ACT_VER) + 1);
    }
}

static float ov_scale(void)
{
    float s;
    memcpy(&s, O + OV_S, sizeof s);
    return s > 0.f ? s : 1.f;
}

static int size_cat(int tool)
{
    switch (tool) {
    case T_MARKER: return SZ_MARKER;
    case T_MOSAIC: return SZ_MOSAIC;
    case T_TEXT:   return SZ_TEXT;
    case T_NUMBER: return SZ_NUMBER;
    case T_LENS:   return SZ_LENS;
    case T_RECT:
    case T_ELLIPSE:
    case T_LINE:
    case T_ARROW:
    case T_PEN:    return SZ_STROKE;
    default:       return -1;
    }
}

void ov_style_reset(void)
{
    ov_preview_hide();
    mosaic_style = 0;
    O[OV_HIGHLIGHT] = 0;
    put_int(OV_STROKE, 0);
    for (int i = 0; i < SZ_COUNT; ++i)
        tool_size[i] = kSizeSpec[i].def;
}

int ov_style_tool_px(int tool)
{
    int cat = size_cat(tool);
    if (cat < 0) return 0;
    if (tool == T_LENS) return tool_size[SZ_LENS];
    return MAXI(1, (int)lroundf((float)tool_size[cat] * ov_scale()));
}

static OvAnno *picked(void)
{
    int index = get_int(OV_PICK);
    OvAnno *ann;
    memcpy(&ann, O + OV_ANN, sizeof ann);
    return index >= 0 && index < get_int(OV_NANN) ? ann + index : NULL;
}

int ov_style_prop_size(void)
{
    if (O[OV_TE_ON]) {
        const SizeSpec *sp = &kSizeSpec[SZ_TEXT];
        return CLAMPI((int)lroundf((float)get_int(OV_TE_PX) / ov_scale()), sp->min, sp->max);
    }
    const OvAnno *a = picked();
    if (a) {
        int cat = size_cat(a->tool);
        if (cat < 0) return 0;
        const SizeSpec *sp = &kSizeSpec[cat];
        if (a->tool == T_LENS) return CLAMPI(a->size, sp->min, sp->max);
        return CLAMPI((int)lroundf((float)a->size / ov_scale()), sp->min, sp->max);
    }
    int cat = size_cat(get_int(OV_TOOL));
    return cat >= 0 ? tool_size[cat] : 0;
}

static void ov_style_wheel(int dir)
{
    int step_dir = dir > 0 ? 1 : -1;
    if (O[OV_TE_ON]) {
        const SizeSpec *sp = &kSizeSpec[SZ_TEXT];
        float s = ov_scale();
        int cur = CLAMPI((int)lroundf((float)get_int(OV_TE_PX) / s), sp->min, sp->max);
        int v = CLAMPI(cur + step_dir * sp->step, sp->min, sp->max);
        tool_size[SZ_TEXT] = v;
        int px = MAXI(1, (int)lroundf((float)v * s));
        if (px != get_int(OV_TE_PX)) {
            put_int(OV_TE_PX, px);
            DestroyCaret();
            text_caret_create();
            put_int(OV_ACT_VER, get_int(OV_ACT_VER) + 1);
        }
        return;
    }
    int tool = prop_tool();
    int cat = size_cat(tool);
    if (cat < 0) return;
    const SizeSpec *sp = &kSizeSpec[cat];
    float s = ov_scale();
    OvAnno *a = picked();
    if (a && get_int(OV_DRAG) == DR_NONE) {
        int cur = (tool == T_LENS) ? CLAMPI(a->size, sp->min, sp->max)
                                   : CLAMPI((int)lroundf((float)a->size / s), sp->min, sp->max);
        int v = CLAMPI(cur + step_dir * sp->step, sp->min, sp->max);
        tool_size[cat] = v;
        int px = (tool == T_LENS) ? v : MAXI(1, (int)lroundf((float)v * s));
        if (px != a->size) {
            OvAnno old = {0};
            if (!anno_copy(&old, a) || !op_push(OP_EDIT, get_int(OV_PICK), &old)) return;
            a->size = px;
            put_int(OV_ACT_VER, get_int(OV_ACT_VER) + 1);
        }
    } else {
        int v = CLAMPI(tool_size[cat] + step_dir * sp->step, sp->min, sp->max);
        tool_size[cat] = v;
        if (get_int(OV_DRAG) == DR_DRAW && O[OV_HAS_ACT]) {
            OvAnno *act = (OvAnno *)(O + OV_ACT);
            act->size = ov_style_tool_px(act->tool);
            put_int(OV_ACT_VER, get_int(OV_ACT_VER) + 1);
        }
    }
}

void ov_style_wheel_at(int dir, POINT screen)
{
    if (!O[OV_TE_ON] && get_int(OV_DRAG) == DR_NONE) {
        POINT p = {screen.x - get_int(OV_SHOT + SHOT_VX), screen.y - get_int(OV_SHOT + SHOT_VY)};
        if (!tb_hit(p)) {
            int index = anno_at(p);
            OvAnno *ann;
            memcpy(&ann, O + OV_ANN, sizeof ann);
            if (index >= 0 && ann[index].tool == T_MOSAIC && ann[index].fill == MOSAIC_BLUR) {
                const OvAnno *a = &ann[index];
                RECT r = rect_corners(a->pt[0], a->pt[a->npt - 1]);
                if (rect_has(&r, p.x, p.y)) {
                    pick_set(index);
                    ov_style_wheel(dir);
                    return;
                }
            }
            const OvAnno *a = picked();
            if (a && a->tool == T_MOSAIC && a->fill == MOSAIC_BLUR) return;
        }
    }
    ov_style_wheel(dir);
    if (!O[OV_TE_ON] && get_int(OV_DRAG) == DR_NONE && get_int(OV_PICK) < 0 && !O[OV_STYLE_PICK]) {
        int tool = get_int(OV_TOOL);
        POINT p = {screen.x - get_int(OV_SHOT + SHOT_VX), screen.y - get_int(OV_SHOT + SHOT_VY)};
        RECT sel;
        memcpy(&sel, O + OV_SEL, sizeof sel);
        if (preview_tool_ok(tool) && rect_has(&sel, p.x, p.y) && !tb_hit(p)) {
            preview_on = true;
            preview_pt = p;
            SetTimer(owner(), TIMER_PREVIEW, 850, NULL);
            put_int(OV_ACT_VER, get_int(OV_ACT_VER) + 1);
            return;
        }
    }
    ov_preview_hide();
}

bool ov_style_disabled(int id)
{
    if (id != B_SIZE && id != B_SIZE + 2) return false;
    int cat = size_cat(O[OV_TE_ON] ? T_TEXT : prop_tool());
    if (cat < 0) return true;
    const SizeSpec *sp = &kSizeSpec[cat];
    int sz = ov_style_prop_size();
    return id == B_SIZE ? sz <= sp->min : sz >= sp->max;
}

static bool is_shape(const OvAnno *a) { return a && (a->tool == T_RECT || a->tool == T_ELLIPSE); }

static int fill_style(void)
{
    const OvAnno *a = picked();
    int tool = prop_tool();
    if (tool == T_ARROW) return a ? a->stroke : get_int(OV_STROKE);
    if (tool == T_LINE) return (a ? a->stroke : get_int(OV_STROKE)) & STROKE_GRADIENT;
    if (tool == T_MOSAIC) return a ? a->fill : mosaic_style;
    return is_shape(a) ? a->fill : get_int(OV_FILL);
}

/* Upper sampling tools need a fully composited source when editing a lower
 * blur, or when the upper blur itself samples the live selection. */
bool ov_blur_stack_needed(void)
{
    const OvAnno *a = picked();
    if (!a) return false;
    bool blur = a->tool == T_MOSAIC && a->fill == MOSAIC_BLUR;
    int remaining = get_int(OV_NANN) - get_int(OV_PICK) - 1;
    while (remaining-- > 0) {
        ++a;
        if (a->tool == T_MOSAIC && a->fill == MOSAIC_BLUR) return true;
        if (blur && (a->tool == T_MOSAIC || a->tool == T_LENS)) return true;
    }
    return false;
}

void ov_style_begin(OvAnno *a)
{
    if (a->tool == T_ARROW) a->stroke = get_int(OV_STROKE);
    if (a->tool == T_LINE) a->stroke = get_int(OV_STROKE) & STROKE_GRADIENT;
    if (is_shape(a)) a->fill = get_int(OV_FILL);
    if (a->tool == T_MOSAIC) a->fill = mosaic_style;
    if (a->tool == T_SPOT && O[OV_HIGHLIGHT]) {
        a->tool = T_HIGHLIGHT;
        a->radius = (int)lroundf(4.f * ov_scale());
    }
}

static uint32_t current_color(void)
{
    if (O[OV_TE_ON]) return (uint32_t)get_int(OV_TE_COLOR);
    const OvAnno *a = picked();
    return a ? a->color : kColors[CLAMPI(get_int(OV_COLOR_IDX), 0, 8)];
}

static void apply_color(uint32_t color)
{
    kColors[8] = color & 0xFFFFFF;
    ++color_revision;
    put_int(OV_COLOR_IDX, 8);
    if (O[OV_TE_ON]) {
        put_int(OV_TE_COLOR, (int)kColors[8]);
        put_int(OV_ACT_VER, get_int(OV_ACT_VER) + 1);
    } else {
        pick_style(-1, 8);
    }
}

bool ov_style_command(int id)
{
    if (id == B_MORE) {
        ov_more_toggle();
        return true;
    }
    if (id == B_SPOT_MODE || id == B_HIGHLIGHT_MODE) {
        /* Choose the tool for the next drag, leaving existing regions in place. */
        pick_clear();
        put_int(OV_TOOL, T_SPOT);
        O[OV_HIGHLIGHT] = id == B_HIGHLIGHT_MODE;
        return true;
    }
    if (id == B_SIZE) {
        ov_style_wheel(-1);
        return true;
    }
    if (id == B_SIZE + 1)
        return true;
    if (id == B_SIZE + 2) {
        ov_style_wheel(1);
        return true;
    }
    if (id == B_CUSTOM) {
        HMODULE dll = LoadLibraryW(L"comdlg32.dll");
        if (!dll) return true;
        BOOL (WINAPI *choose)(LPCHOOSECOLORW) = (void *)GetProcAddress(dll, "ChooseColorW");
        uint32_t c = current_color();
        CHOOSECOLORW cc = {0};
        cc.lStructSize = sizeof cc;
        cc.hwndOwner = owner();
        cc.rgbResult = RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
        cc.lpCustColors = custom_colors;
        cc.Flags = CC_FULLOPEN | CC_RGBINIT;
        if (choose && choose(&cc))
            apply_color((GetRValue(cc.rgbResult) << 16) | (GetGValue(cc.rgbResult) << 8) | GetBValue(cc.rgbResult));
        FreeLibrary(dll);
        return true;
    }
    if (id == B_SAMPLE) {
        O[OV_STYLE_PICK] = !O[OV_STYLE_PICK];
        O[OV_STYLE_SKIP] = 0;
        put_int(OV_HOVER, 0);
        put_int(OV_TIP, 0);
        return true;
    }
    bool mosaic = id >= B_PIXELATE && id <= B_MOSAIC_BRUSH;
    bool arrow = id == B_ARROW_SOLID || id == B_ARROW_DASHED;
    bool gradient = id == B_STROKE_GRADIENT;
    if (gradient || arrow || mosaic || (id >= B_FILL && id <= B_FILL + SHAPE_GRADIENT)) {
        int tool = prop_tool();
        int fill;
        int mask = gradient ? STROKE_GRADIENT : STROKE_DASHED;
        if (gradient) {
            if (tool != T_ARROW && tool != T_LINE) return true;
            fill = fill_style() ^ mask;
        } else if (arrow) {
            if (tool != T_ARROW) return true;
            fill = (fill_style() & STROKE_GRADIENT) | (id == B_ARROW_DASHED ? STROKE_DASHED : 0);
        } else if (mosaic) {
            if (tool != T_MOSAIC) return true;
            fill = id - B_PIXELATE;
        } else {
            if (tool != T_RECT && tool != T_ELLIPSE) return true;
            fill = id - B_FILL;
        }
        OvAnno *a = picked();
        if (a && mosaic && (a->fill == MOSAIC_BRUSH) != (fill == MOSAIC_BRUSH)) {
            pick_clear();
            put_int(OV_TOOL, T_MOSAIC);
            a = NULL;
        }
        if (a && a->fill != fill) {
            OvAnno old = {0};
            if (!anno_copy(&old, a) || !op_push(OP_EDIT, get_int(OV_PICK), &old)) return true;
            a->fill = fill;
            put_int(OV_ACT_VER, get_int(OV_ACT_VER) + 1);
            if (mosaic && !get_int(OV_BLUR_STACK) && ov_blur_stack_needed()) canvas_rebuild();
        }
        if (gradient || arrow) put_int(OV_STROKE, (get_int(OV_STROKE) & ~mask) | (fill & mask));
        else if (mosaic) mosaic_style = fill;
        else put_int(OV_FILL, fill);
        return true;
    }
    return false;
}

/* on_dblclick has selected the four-point arrow under the mouse. */
void ov_arrow_straighten(void)
{
    OvAnno *a = picked();
    OvAnno old = {0};
    if (!anno_copy(&old, a) || !op_push(OP_EDIT, get_int(OV_PICK), &old)) return;
    a->pt[1] = a->pt[3];
    a->npt = 2;
    put_int(OV_ACT_VER, get_int(OV_ACT_VER) + 1);
}

void ov_style_sample(POINT p)
{
    const Shot *shot = (const Shot *)(O + OV_SHOT);
    /* A virtual desktop can contain gaps between monitors. They have no color. */
    for (int i = 0; i < shot->ntile; ++i) {
        if (shot->tile[i].bits && rect_has(&shot->tile[i].rc, p.x, p.y)) {
            apply_color(shot_pixel(shot, p.x, p.y));
            O[OV_STYLE_PICK] = 0;
            O[OV_STYLE_SKIP] = 1;
            return;
        }
    }
}

uint64_t ov_style_key(void)
{
    /* Bits 0..38 belong to place_toolbar. High bits track style and size changes too. */
    uint32_t ch = (color_revision * 2654435761u) ^ current_color();
    if (ov_more_visible()) ch ^= 0x9E3779B9u;
    if (ov_more_has_tool(get_int(OV_TOOL))) ch ^= 0x85EBCA6Bu;
    uint32_t color_tag = (ch ^ (ch >> 16)) & 0x7FFFu;
    uint32_t sz = (uint32_t)ov_style_prop_size() & 0x7Fu;
    return ((uint64_t)fill_style() << 39) | ((uint64_t)(O[OV_STYLE_PICK] != 0) << 41) |
           ((uint64_t)color_tag << 42) | ((uint64_t)sz << 57);
}

bool ov_style_active(int id)
{
    if (id == B_MORE) return ov_more_visible() || ov_more_has_tool(get_int(OV_TOOL));
    if (id == B_STROKE_GRADIENT) return (fill_style() & STROKE_GRADIENT) != 0;
    if (id == B_ARROW_SOLID || id == B_ARROW_DASHED) return !!(fill_style() & STROKE_DASHED) == (id == B_ARROW_DASHED);
    if (id >= B_PIXELATE && id <= B_MOSAIC_BRUSH) return fill_style() == id - B_PIXELATE;
    if (id == B_SPOT_MODE || id == B_HIGHLIGHT_MODE) {
        const OvAnno *a = picked();
        bool highlight = a ? a->tool == T_HIGHLIGHT : O[OV_HIGHLIGHT] != 0;
        return highlight == (id == B_HIGHLIGHT_MODE);
    }
    if (id == B_CUSTOM) return prop_color_idx() == 8;
    if (id >= B_FILL && id <= B_FILL + SHAPE_GRADIENT) return fill_style() == id - B_FILL;
    return id == B_SAMPLE && O[OV_STYLE_PICK];
}

const WCHAR *ov_style_tip(int id)
{
    switch (id) {
    case B_STROKE_GRADIENT: return T(GRADIENT_STROKE);
    case B_ARROW_SOLID: return T(ARROW_SOLID);
    case B_ARROW_DASHED: return T(ARROW_DASHED);
    case B_PIXELATE: return T(MOSAIC_PIXELATE);
    case B_MOSAIC_BRUSH: return T(MOSAIC_BRUSH_LABEL);
    case B_BLUR: return T(MOSAIC_GAUSSIAN);
    case B_SPOT_MODE: return T(TIP_TOOL10);
    case B_HIGHLIGHT_MODE: return T(AREA_HIGHLIGHTER);
    case B_CUSTOM: return T(COLOR_CUSTOM);
    case B_SAMPLE: return T(COLOR_SAMPLE);
    case B_FILL: return T(SHAPE_OUTLINE);
    case B_FILL + SHAPE_SOLID: return T(SHAPE_FILL);
    case B_FILL + SHAPE_GRADIENT: return T(SHAPE_GRADIENT_OUTLINE);
    case B_MORE: return T(TIP_MORE);
    default: return L"";
    }
}

bool ov_style_button(const Surf *s, int id, const RECT *button, const RECT *band)
{
    if (id == B_MORE) {
        float sc = ov_scale();
        float cx = (button->left + button->right) * 0.5f;
        float cy = (button->top + button->bottom) * 0.5f;
        float step = 4.6f * sc;
        float r = MAXI(1.3f, 1.5f * sc);
        uint32_t fg = ui_pal[ov_style_active(id) ? P_ICON_ON : P_ICON];
        d_disc(s, cx - step, cy, r, fg, 255);
        d_disc(s, cx, cy, r, fg, 255);
        d_disc(s, cx + step, cy, r, fg, 255);
        return true;
    }
    if (id >= B_SIZE && id <= B_SIZE + 2) {
        float sc = ov_scale();
        if (id == B_SIZE || id == B_SIZE + 2) {
            float cx = (button->left + button->right) * 0.5f;
            float cy = (button->top + button->bottom) * 0.5f;
            float arm = (button->right - button->left) * 0.22f;
            float w = 1.5f * sc;
            if (w < 1.5f) w = 1.5f;
            uint32_t fg = ui_pal[ov_style_disabled(id) ? P_ICON_OFF : P_ICON];
            d_line(s, cx - arm, cy, cx + arm, cy, w, fg, 255);
            if (id == B_SIZE + 2)
                d_line(s, cx, cy - arm, cx, cy + arm, w, fg, 255);
            return true;
        }
        int tool = O[OV_TE_ON] ? T_TEXT : prop_tool();
        int cat = size_cat(tool);
        int sz = ov_style_prop_size();
        if (cat < 0 || sz <= 0)
            return true;
        const SizeSpec *sp = &kSizeSpec[cat];
        float t = sp->max > sp->min ? (float)(sz - sp->min) / (float)(sp->max - sp->min) : 0.5f;
        t = t < 0.f ? 0.f : t > 1.f ? 1.f : t;
        float r = (1.8f + t * 4.2f) * sc;
        ui_size_dot_draw(s, (float)button->left + 11.5f * sc, (button->top + button->bottom) * 0.5f, r,
                         ui_pal[P_ICON_ON], ui_pal[P_ON], 2.5f * sc, true);
        int text_x = button->left + (int)lroundf(22.f * sc);
        int pad = (int)lroundf(3.f * sc);
        RECT tr = {text_x, button->top, button->right - pad, button->bottom};
        WCHAR txt[16];
        wsprintfW(txt, tool == T_LENS ? L"\x00D7%d" : L"%dpx", sz);
        draw_text_in(band, &tr, txt, ui_pal[P_NOTE]);
        GdiFlush();
        return true;
    }
    if (id == B_STROKE_GRADIENT) {
        int pad = (button->right - button->left) / 4;
        int left = button->left + pad, right = button->right - pad;
        int cy = (button->top + button->bottom) / 2, h = MAXI(1, pad / 3);
        for (int x = left; x < right; ++x)
            d_fill(s, (RECT){x, cy - h, x + 1, cy + h}, ov_gradient_color(x - left, right - left));
        return true;
    }
    if (id == B_ARROW_SOLID || id == B_ARROW_DASHED) {
        uint32_t ink = ui_pal[ov_style_active(id) ? P_ICON_ON : P_ICON];
        float pad = (button->right - button->left) * .25f;
        float left = button->left + pad, right = button->right - pad;
        float y = (button->top + button->bottom) * .5f, w = 2.f * ov_scale();
        if (id == B_ARROW_SOLID) d_line(s, left, y, right, y, w, ink, 255);
        else {
            float dash = (right - left) * .32f;
            d_line(s, left, y, left + dash, y, w, ink, 255);
            d_line(s, right - dash, y, right, y, w, ink, 255);
        }
        return true;
    }
    if (id >= B_PIXELATE && id <= B_MOSAIC_BRUSH) {
        uint32_t ink = ui_pal[ov_style_active(id) ? P_ICON_ON : P_ICON];
        float width = (float)(button->right - button->left);
        float cx = button->left + width * .5f, cy = (button->top + button->bottom) * .5f;
        if (id != B_BLUR) {
            d_icon(s, id == B_PIXELATE ? IC_MOSAIC : IC_PEN, cx - width * .3f, cy - width * .3f, width * .6f, ink);
        } else {
            for (int i = 5; i > 0; --i)
                d_disc(s, cx, cy, width * .065f * i, ink, (6 - i) * 25);
        }
        return true;
    }
    if (id == B_SPOT_MODE || id == B_HIGHLIGHT_MODE) {
        float cell = (float)(button->right - button->left), side = cell * .6f;
        float pad = (cell - side) * .5f;
        d_icon(s, id == B_SPOT_MODE ? IC_SPOT : IC_MARKER, button->left + pad,
               button->top + pad, side, ui_pal[ov_style_active(id) ? P_ICON_ON : P_ICON]);
        return true;
    }
    if (id != B_SAMPLE && id != B_CUSTOM && (id < B_FILL || id > B_FILL + SHAPE_GRADIENT)) return false;
    RECT r = *button;
    int pad = id == B_CUSTOM ? MAXI(3, (r.right - r.left) / 5) : MAXI(3, (r.right - r.left) / 4);
    r = rect_inflate(r, -pad);
    float sc = ov_scale();
    uint32_t color = ui_pal[ov_style_active(id) ? P_ICON_ON : P_ICON];
    if (id == B_CUSTOM) {
        int bw = button->right - button->left, bh = button->bottom - button->top;
        int want = (int)lroundf(15.f * sc);
        int lim = MINI(bw, bh) - 2;
        int side = MINI(lim, MAXI(5, want));
        int sx = button->left + (bw - side) / 2, sy = button->top + (bh - side) / 2;
        RECT sr = {sx, sy, sx + side, sy + side};
        ui_swatch_draw(s, sr, 4.f * sc, kColors[8], ui_pal[P_SWATCH],
                       ui_pal[P_BG], ui_pal[P_RING], ov_style_active(B_CUSTOM), sc);
        float x = (sr.left + sr.right) * .5f, y = (sr.top + sr.bottom) * .5f;
        uint32_t ink = ((kColors[8] >> 16 & 255) * 3 + (kColors[8] >> 8 & 255) * 6 + (kColors[8] & 255)) > 1275 ? 0 : 0xFFFFFF;
        float arm = (sr.right - sr.left) * .25f;
        d_line(s, x - arm, y, x + arm, y, 1.5f * sc, ink, 255);
        d_line(s, x, y - arm, x, y + arm, 1.5f * sc, ink, 255);
        return true;
    }
    if (id == B_SAMPLE) {
        float bs = (float)(button->right - button->left), isz = bs * 0.6f, off = (bs - isz) * 0.5f;
        d_icon(s, IC_EYEDROPPER, (float)button->left + off, (float)button->top + off, isz, color);
        return true;
    }
    if (id == B_FILL + SHAPE_GRADIENT) {
        POINT pt[2] = {{r.left, r.top}, {r.right - 1, r.bottom - 1}};
        OvAnno a = {.tool = prop_tool(), .size = MAXI(2, pad / 3), .pt = pt, .npt = 2};
        ov_style_gradient(&a, s);
    } else if (prop_tool() == T_ELLIPSE) {
        if (id == B_FILL + SHAPE_SOLID) {
            POINT pt[2] = {{r.left, r.top}, {r.right - 1, r.bottom - 1}};
            OvAnno a = {.tool = T_ELLIPSE, .color = color, .pt = pt, .npt = 2, .fill = SHAPE_SOLID};
            ov_style_ellipse(&a, s);
        } else {
            d_ellipse(s, (r.left + r.right)*.5f, (r.top + r.bottom)*.5f,
                      (r.right - r.left)*.5f - 1, (r.bottom - r.top)*.5f - 1, 2, color, 255);
        }
    } else if (id == B_FILL + SHAPE_SOLID) {
        ui_round_fill(s, r, 2.5f * sc, color, 255);
    } else {
        ui_round_border(s, r, 2.5f * sc, 2.f * sc, color, 255);
    }
    return true;
}

/* Reference swatches run left to right in the shape's own coordinate space. */
uint32_t ov_gradient_color(int offset, int width)
{
    static const struct { int pos, r, g, b; } stops[] = {
        {0, 0, 198, 255}, {20, 69, 160, 255}, {42, 234, 87, 233},
        {66, 255, 88, 95}, {100, 255, 164, 0}
    };
    int pos = offset * 100, span = MAXI(1, width - 1);
    int i = 1;
    while (pos > stops[i].pos * span) ++i;
    int den = (stops[i].pos - stops[i-1].pos) * span;
    int t = pos - stops[i-1].pos * span;
    int u = den - t;
    int r = (stops[i-1].r * u + stops[i].r * t + den / 2) / den;
    int g = (stops[i-1].g * u + stops[i].g * t + den / 2) / den;
    int b = (stops[i-1].b * u + stops[i].b * t + den / 2) / den;
    return (r << 16) | (g << 8) | b;
}

static float ellipse_height(float dx, float rx, float ry)
{
    if (dx <= -rx || dx >= rx || ry <= 0.f) return 0.f;
    float v = dx / rx;
    return ry * _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(1.f - v*v)));
}

static float pixel_overlap(float y, float extent)
{
    return MAXI(0.f, MINI(y + 1.f, extent) - MAXI(y, -extent));
}

void ov_style_gradient(const OvAnno *a, const Surf *s)
{
    RECT r = rect_corners(a->pt[0], a->pt[a->npt - 1]);
    RECT clip = rect_isect(r, s->clip);
    if (rect_empty(&clip)) return;
    int width = r.right - r.left;
    float rx = width * .5f, ry = (r.bottom - r.top) * .5f;
    float cx = r.left + rx, cy = r.top + ry;
    for (int x = clip.left; x < clip.right; ++x) {
        uint32_t color = ov_gradient_color(x - r.left, width);
        if (a->tool == T_RECT) {
            RECT col = {x, clip.top, x + 1, clip.bottom};
            if (x < r.left + a->size || x >= r.right - a->size ||
                2 * a->size >= r.bottom - r.top) {
                d_fill(s, col, color);
            } else {
                col.bottom = MINI(clip.bottom, r.top + a->size);
                d_fill(s, col, color);
                col.top = MAXI(clip.top, r.bottom - a->size);
                col.bottom = clip.bottom;
                d_fill(s, col, color);
            }
            continue;
        }

        /* Four subpixel columns, each with an outer and inner ellipse.
         * Skip the entire hole and blend only the two visible arcs. */
        float outer[4], inner[4], extent = 0.f, hole = ry;
        for (int i = 0; i < 4; ++i) {
            float dx = x - cx + (i + .5f) * .25f;
            outer[i] = ellipse_height(dx, rx, ry);
            inner[i] = ellipse_height(dx, rx - a->size, ry - a->size);
            extent = MAXI(extent, outer[i]);
            hole = MINI(hole, inner[i]);
        }
        int end = MINI(clip.bottom, floor_int(cy + extent) + 1);
        int hole_start = floor_int(cy - hole) + 1, hole_end = floor_int(cy + hole);
        for (int y = MAXI(clip.top, floor_int(cy - extent)); y < end; ++y) {
            if (y >= hole_start && y < hole_end) { y = hole_end - 1; continue; }
            float coverage = 0.f;
            for (int i = 0; i < 4; ++i)
                coverage += pixel_overlap(y - cy, outer[i]) - pixel_overlap(y - cy, inner[i]);
            int alpha = (int)(coverage * 63.75f + .5f);
            if (alpha == 255) *surf_at(s, x, y) = 0xFF000000u | color;
            else if (alpha > 0) d_fill_alpha(s, (RECT){x, y, x + 1, y + 1}, color, alpha);
        }
    }
}

/* Four vertical samples give a smooth boundary, with solid spans in between.
 * sqrtss is available on every x64 CPU and needs no C runtime. */
void ov_style_ellipse(const OvAnno *a, const Surf *s)
{
    if (a->npt < 2) return;
    RECT r = rect_corners(a->pt[0], a->pt[a->npt - 1]);
    RECT clip = rect_isect(r, s->clip);
    if (rect_empty(&clip)) return;
    float rx = (r.right - r.left)*.5f, ry = (r.bottom - r.top)*.5f;
    float cx = (r.left + r.right)*.5f, cy = (r.top + r.bottom)*.5f;
    for (int y = clip.top; y < clip.bottom; ++y) {
        float spans[4], narrow = rx, wide = 0;
        for (int i = 0; i < 4; ++i) {
            float v = (y + (i + .5f)*.25f - cy) / ry;
            float w = MAXI(0.f, 1.f - v*v);
            spans[i] = rx * _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(w)));
            narrow = MINI(narrow, spans[i]);
            wide = MAXI(wide, spans[i]);
        }
        int left = MAXI(clip.left, floor_int(cx - wide));
        int right = MINI(clip.right, (int)(cx + wide) + 1);
        int inner_l = CLAMPI((int)(cx - narrow) + 1, left, right);
        int inner_r = CLAMPI((int)(cx + narrow), inner_l, right);
        RECT span = {inner_l, y, inner_r, y + 1};
        d_fill(s, span, a->color);
        for (int x = left; x < right; ++x) {
            if (x == inner_l && inner_r > inner_l) { x = inner_r - 1; continue; }
            float coverage = 0;
            for (int i = 0; i < 4; ++i)
                coverage += MAXI(0.f, MINI((float)x + 1, cx + spans[i]) - MAXI((float)x, cx - spans[i]));
            int alpha = CLAMPI((int)(coverage * 63.75f + .5f), 0, 255);
            if (alpha) {
                RECT pixel = {x, y, x + 1, y + 1};
                d_fill_alpha(s, pixel, a->color, alpha);
            }
        }
    }
}

static int max_radius(RECT r)
{
    return MINI(r.right - r.left, r.bottom - r.top) / 2;
}

static bool radius_handle(POINT *center, int *dot)
{
    const OvAnno *a = picked();
    if (!a || (a->tool != T_RECT && a->tool != T_HIGHLIGHT) || a->npt < 2)
        return false;
    RECT r = rect_corners(a->pt[0], a->pt[a->npt - 1]);
    int limit = max_radius(r);
    if (limit < 4) return false;
    int size = (int)lroundf(4.f * ov_scale());
    *dot = CLAMPI(size, 1, limit / 3);
    int pad = MINI(*dot * 3, limit - 1);
    center->x = r.right - 1 - pad - MINI(a->radius, limit);
    center->y = r.top + pad;
    return true;
}

void ov_radius_draw(const Surf *s)
{
    POINT p;
    int dot;
    if (!radius_handle(&p, &dot)) return;
    d_disc(s, p.x + .5f, p.y + .5f, dot, ACCENT, 255);
    d_disc(s, p.x + .5f, p.y + .5f, MAXI(.5f, dot * .65f), 0xFFFFFF, 255);
}

bool ov_radius_hit(POINT p)
{
    POINT center;
    int dot;
    if (!radius_handle(&center, &dot)) return false;
    int d = dot + 1;
    int dx = p.x - center.x, dy = p.y - center.y;
    return dx >= -d && dx <= d && dy >= -d && dy <= d;
}

void ov_radius_drag(OvAnno *a, int dx)
{
    RECT r = rect_corners(a->pt[0], a->pt[a->npt - 1]);
    int limit = max_radius(r);
    const OvAnno *orig = (const OvAnno *)(O + OV_ORIG);
    a->radius = CLAMPI(MINI(orig->radius, limit) - dx, 0, limit);
}

/* Half-width of one horizontal slice through the rounded box. */
static float round_extent(float half_w, float edge_y, float radius)
{
    if (edge_y < 0.f || half_w <= 0.f) return 0.f;
    if (edge_y >= radius) return half_w;
    float arc = edge_y * (2.f * radius - edge_y);
    return half_w - radius + _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(arc)));
}

static uint32_t multiply_pixel(uint32_t pixel, uint32_t color)
{
    uint32_t r = ((pixel >> 16 & 255) * (color >> 16 & 255) + 127) / 255;
    uint32_t g = ((pixel >> 8 & 255) * (color >> 8 & 255) + 127) / 255;
    uint32_t b = ((pixel & 255) * (color & 255) + 127) / 255;
    return (r << 16) | (g << 8) | b;
}

void ov_style_region(const OvAnno *a, const Surf *s)
{
    RECT r = rect_corners(a->pt[0], a->pt[a->npt - 1]);
    RECT clip = rect_isect(r, s->clip);
    if (rect_empty(&clip)) return;
    int width = r.right - r.left;
    float half_w = width * .5f, cx = r.left + half_w;
    int radius = MINI(a->radius, max_radius(r));
    bool highlight = a->tool == T_HIGHLIGHT;
    bool outline = !highlight && a->fill != SHAPE_SOLID;
    /* Mix the ink with white before multiplying, preserving dark lettering. */
    uint32_t ink = ((a->color & 0xFEFEFEu) >> 1) + 0x808080u;
    for (int y = clip.top; y < clip.bottom; ++y) {
        float outer[4], inner[4], wide = 0, solid = half_w, hole = half_w, hole_edge = 0;
        for (int i = 0; i < 4; ++i) {
            float sy = y + (i + .5f) * .25f;
            float edge = MINI(sy - r.top, r.bottom - sy);
            outer[i] = round_extent(half_w, edge, radius);
            inner[i] = outline ? round_extent(half_w - a->size, edge - a->size,
                                               MAXI(0, radius - a->size)) : 0.f;
            wide = MAXI(wide, outer[i]);
            solid = MINI(solid, outer[i]);
            hole = MINI(hole, inner[i]);
            hole_edge = MAXI(hole_edge, inner[i]);
        }
        int end = MINI(clip.right, floor_int(cx + wide) + 1);
        int skip = floor_int(cx + hole);
        int ink_end = MINI(end, floor_int(cx + solid));
        for (int x = MAXI(clip.left, floor_int(cx - wide)); x < end; ++x) {
            if (x >= cx - hole && x < skip) { x = skip - 1; continue; }
            uint32_t *dst = surf_at(s, x, y);
            if (highlight && x >= cx - solid && x < ink_end) {
                /* The fully covered span only needs the channel multiply. */
                for (; x < ink_end; ++x, ++dst)
                    *dst = 0xFF000000u | multiply_pixel(*dst, ink);
                --x;
                continue;
            }
            uint32_t c = highlight ? multiply_pixel(*dst, ink) :
                         a->fill == SHAPE_GRADIENT ? ov_gradient_color(x - r.left, width) : a->color;
            float left = x - cx;
            if (left >= -solid && left + 1.f <= solid &&
                (!outline || hole_edge == 0.f || left >= hole_edge || left + 1.f <= -hole_edge)) {
                *dst = 0xFF000000u | c;
            } else {
                float coverage = 0.f;
                for (int i = 0; i < 4; ++i)
                    coverage += pixel_overlap(left, outer[i]) - pixel_overlap(left, inner[i]);
                int alpha = (int)(coverage * 63.75f + .5f);
                if (alpha) d_fill_alpha(s, (RECT){x, y, x+1, y+1}, c, alpha);
            }
        }
    }
}

static bool in_round_box(RECT r, int radius, POINT p, int expand)
{
    r = rect_inflate(r, expand);
    if (!rect_has(&r, p.x, p.y)) return false;
    if (!radius) return true;
    float rad = CLAMPI(radius + expand, 0, max_radius(r));
    float x = p.x + .5f, y = p.y + .5f;
    float dx = MAXI(0.f, MAXI(r.left + rad - x, x - (r.right - rad)));
    float dy = MAXI(0.f, MAXI(r.top + rad - y, y - (r.bottom - rad)));
    return dx*dx + dy*dy <= rad*rad;
}

bool ov_style_hit(const OvAnno *a, POINT p, int margin)
{
    if (a->npt < 2) return false;
    RECT r = rect_corners(a->pt[0], a->pt[a->npt - 1]);
    if (a->tool == T_RECT || a->tool == T_HIGHLIGHT) {
        int rad = MINI(a->radius, max_radius(r));
        if (!in_round_box(r, rad, p, margin)) return false;
        return a->tool == T_HIGHLIGHT || a->fill == SHAPE_SOLID ||
               !in_round_box(r, rad, p, -a->size - margin);
    }
    RECT outer = rect_inflate(r, margin);
    if (!rect_has(&outer, p.x, p.y)) return false;
    float rx = (r.right - r.left)*.5f + margin, ry = (r.bottom - r.top)*.5f + margin;
    float dx = (p.x + .5f - (r.left + r.right)*.5f) / rx;
    float dy = (p.y + .5f - (r.top + r.bottom)*.5f) / ry;
    return dx*dx + dy*dy <= 1.f;
}

/* ---- Wheel size focus preview (premultiplied-safe pure C rasterizer for PASS_TOP & GDI) ---- */

static inline void pm_blend(uint32_t *dst, uint32_t rgb, int a)
{
    if (a <= 0) return;
    if (a >= 255) {
        *dst = 0xFF000000u | (rgb & 0xFFFFFFu);
        return;
    }
    uint32_t sr = (rgb >> 16) & 255u, sg = (rgb >> 8) & 255u, sb = rgb & 255u;
    uint32_t d = *dst, da = d >> 24, dr = (d >> 16) & 255u, dg = (d >> 8) & 255u, db = d & 255u;
    uint32_t ia = (uint32_t)(255 - a);
    uint32_t oa = (uint32_t)a + (da * ia + 127u) / 255u;
    uint32_t or_ = (sr * (uint32_t)a + dr * ia + 127u) / 255u;
    uint32_t og = (sg * (uint32_t)a + dg * ia + 127u) / 255u;
    uint32_t ob = (sb * (uint32_t)a + db * ia + 127u) / 255u;
    *dst = (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static void pm_disc(const Surf *s, float cx, float cy, float r, uint32_t rgb, int alpha)
{
    int x0 = MAXI(s->clip.left, floor_int(cx - r - 1.f));
    int y0 = MAXI(s->clip.top, floor_int(cy - r - 1.f));
    int x1 = MINI(s->clip.right, ceil_int(cx + r + 1.f));
    int y1 = MINI(s->clip.bottom, ceil_int(cy + r + 1.f));
    for (int y = y0; y < y1; ++y) {
        float dy = y + .5f - cy;
        uint32_t *row = surf_at(s, x0, y);
        for (int x = x0; x < x1; ++x, ++row) {
            float dx = x + .5f - cx;
            float cov = CLAMPI(r + .5f - fast_sqrt(dx * dx + dy * dy), 0.f, 1.f);
            if (cov > 0.f) pm_blend(row, rgb, (int)(cov * alpha + .5f));
        }
    }
}

static void pm_ring(const Surf *s, float cx, float cy, float r_in, float r_out, uint32_t rgb, int alpha,
                    bool grad, float gx0, float gw)
{
    int x0 = MAXI(s->clip.left, floor_int(cx - r_out - 1.f));
    int y0 = MAXI(s->clip.top, floor_int(cy - r_out - 1.f));
    int x1 = MINI(s->clip.right, ceil_int(cx + r_out + 1.f));
    int y1 = MINI(s->clip.bottom, ceil_int(cy + r_out + 1.f));
    int wgrad = MAXI(1, (int)lroundf(gw));
    for (int y = y0; y < y1; ++y) {
        float dy = y + .5f - cy;
        uint32_t *row = surf_at(s, x0, y);
        for (int x = x0; x < x1; ++x, ++row) {
            float dx = x + .5f - cx;
            float d = fast_sqrt(dx * dx + dy * dy);
            float cov = CLAMPI(r_out + .5f - d, 0.f, 1.f) - (r_in > 0.f ? CLAMPI(r_in + .5f - d, 0.f, 1.f) : 0.f);
            if (cov > 0.f) {
                uint32_t c = grad ? ov_gradient_color(CLAMPI((int)lroundf((float)x - gx0), 0, wgrad - 1), wgrad) : rgb;
                pm_blend(row, c, (int)(cov * alpha + .5f));
            }
        }
    }
}

static void pm_line(const Surf *s, float ax, float ay, float bx, float by, float half_w, uint32_t rgb, int alpha,
                    bool grad, float gx0, float gw)
{
    float vx = bx - ax, vy = by - ay, len2 = vx * vx + vy * vy;
    int x0 = MAXI(s->clip.left, floor_int(MINI(ax, bx) - half_w - 1.f));
    int y0 = MAXI(s->clip.top, floor_int(MINI(ay, by) - half_w - 1.f));
    int x1 = MINI(s->clip.right, ceil_int(MAXI(ax, bx) + half_w + 1.f));
    int y1 = MINI(s->clip.bottom, ceil_int(MAXI(ay, by) + half_w + 1.f));
    int wgrad = MAXI(1, (int)lroundf(gw));
    for (int y = y0; y < y1; ++y) {
        float py = y + .5f;
        uint32_t *row = surf_at(s, x0, y);
        for (int x = x0; x < x1; ++x, ++row) {
            float px = x + .5f;
            float t = len2 > 0.f ? CLAMPI(((px - ax) * vx + (py - ay) * vy) / len2, 0.f, 1.f) : 0.f;
            float dx = ax + t * vx - px, dy = ay + t * vy - py;
            float cov = CLAMPI(half_w + .5f - fast_sqrt(dx * dx + dy * dy), 0.f, 1.f);
            if (cov > 0.f) {
                uint32_t c = grad ? ov_gradient_color(CLAMPI((int)lroundf((float)x - gx0), 0, wgrad - 1), wgrad) : rgb;
                pm_blend(row, c, (int)(cov * alpha + .5f));
            }
        }
    }
}

static void pm_tri(const Surf *s, float ax, float ay, float bx, float by, float cx, float cy,
                   uint32_t rgb, int alpha, bool grad, float gx0, float gw)
{
    if ((bx - ax) * (cy - ay) - (by - ay) * (cx - ax) < 0.f) {
        float tx = bx, ty = by;
        bx = cx; by = cy; cx = tx; cy = ty;
    }
    int x0 = MAXI(s->clip.left, floor_int(MINI(ax, MINI(bx, cx))));
    int y0 = MAXI(s->clip.top, floor_int(MINI(ay, MINI(by, cy))));
    int x1 = MINI(s->clip.right, ceil_int(MAXI(ax, MAXI(bx, cx))) + 1);
    int y1 = MINI(s->clip.bottom, ceil_int(MAXI(ay, MAXI(by, cy))) + 1);
    int wgrad = MAXI(1, (int)lroundf(gw));
    for (int y = y0; y < y1; ++y) {
        uint32_t *row = surf_at(s, x0, y);
        for (int x = x0; x < x1; ++x, ++row) {
            int hits = 0;
            for (int sy = 0; sy < 4; ++sy) {
                float py = (float)y + (sy + .5f) * .25f;
                for (int sx = 0; sx < 4; ++sx) {
                    float px = (float)x + (sx + .5f) * .25f;
                    if ((bx - ax) * (py - ay) - (by - ay) * (px - ax) >= 0.f &&
                        (cx - bx) * (py - by) - (cy - by) * (px - bx) >= 0.f &&
                        (ax - cx) * (py - cy) - (ay - cy) * (px - cx) >= 0.f)
                        hits++;
                }
            }
            if (hits) {
                uint32_t c = grad ? ov_gradient_color(CLAMPI((int)lroundf((float)x - gx0), 0, wgrad - 1), wgrad) : rgb;
                pm_blend(row, c, (hits * alpha + 8) / 16);
            }
        }
    }
}

static void pm_round_box(const Surf *s, RECT r, float rad, float ring, uint32_t rgb, int alpha)
{
    float l = (float)r.left, t = (float)r.top, ri = (float)r.right, b = (float)r.bottom;
    float cx = (l + ri) * .5f, cy = (t + b) * .5f, hw = (ri - l) * .5f, hh = (b - t) * .5f;
    rad = CLAMPI(rad, 0.f, MINI(hw, hh));
    int x0 = MAXI(s->clip.left, r.left - 1), y0 = MAXI(s->clip.top, r.top - 1);
    int x1 = MINI(s->clip.right, r.right + 1), y1 = MINI(s->clip.bottom, r.bottom + 1);
    for (int y = y0; y < y1; ++y) {
        float qy = fabsf(y + .5f - cy) - (hh - rad);
        uint32_t *row = surf_at(s, x0, y);
        for (int x = x0; x < x1; ++x, ++row) {
            float qx = fabsf(x + .5f - cx) - (hw - rad), d;
            if (qx <= 0.f && qy <= 0.f) d = MAXI(qx, qy) - rad;
            else {
                float u = MAXI(qx, 0.f), v = MAXI(qy, 0.f);
                d = fast_sqrt(u * u + v * v) - rad;
            }
            float cov = CLAMPI(.5f - d, 0.f, 1.f);
            if (ring > 0.f) cov -= CLAMPI(.5f - d - ring, 0.f, 1.f);
            if (cov > 0.f) pm_blend(row, rgb, (int)(cov * alpha + .5f));
        }
    }
}

static void pm_rect(const Surf *s, RECT r, uint32_t rgb, int alpha)
{
    RECT cl = rect_isect(r, s->clip);
    for (int y = cl.top; y < cl.bottom; ++y) {
        uint32_t *row = surf_at(s, cl.left, y);
        for (int x = cl.left; x < cl.right; ++x, ++row)
            pm_blend(row, rgb, alpha);
    }
}

static void pm_digit(const Surf *s, int x0, int y0, int ps, int d, uint32_t rgb, int alpha)
{
    static const uint16_t kGlyph[10] = {075557, 026227, 071747, 071717, 055711, 074717, 074757, 071122, 075757, 075717};
    uint16_t bits = kGlyph[CLAMPI(d, 0, 9)];
    for (int r = 0; r < 5; ++r)
        for (int c = 0; c < 3; ++c)
            if (bits & (1u << (14 - (r * 3 + c))))
                pm_rect(s, (RECT){x0 + c * ps, y0 + r * ps, x0 + (c + 1) * ps, y0 + (r + 1) * ps}, rgb, alpha);
}

typedef struct {
    int tool, px, sz, style, ps;
    int px0, py0;
    float sc, cx, cy;
    uint32_t color;
    bool blur, dashed, grad, solid;
    RECT shape, badge, total;
} PreviewGeom;

static void preview_geom(PreviewGeom *g)
{
    g->tool = get_int(OV_TOOL);
    g->px = ov_style_tool_px(g->tool);
    g->sz = ov_style_prop_size();
    g->style = fill_style();
    g->sc = ov_scale();
    g->ps = MAXI(1, (int)lroundf(g->sc));
    g->px0 = preview_pt.x;
    g->py0 = preview_pt.y;
    g->cx = g->px0 + .5f;
    g->cy = g->py0 + .5f;
    g->color = current_color();
    g->blur = g->tool == T_MOSAIC && g->style == MOSAIC_BLUR;
    g->dashed = g->tool == T_ARROW && (g->style & STROKE_DASHED) != 0;
    g->grad = ((g->tool == T_ARROW || g->tool == T_LINE) && (g->style & STROKE_GRADIENT) != 0) ||
              ((g->tool == T_RECT || g->tool == T_ELLIPSE) && g->style == SHAPE_GRADIENT);
    g->solid = (g->tool == T_RECT || g->tool == T_ELLIPSE) && g->style == SHAPE_SOLID;

    if (g->tool == T_PEN || g->tool == T_MARKER || g->tool == T_NUMBER) {
        float r = g->tool == T_NUMBER ? (float)g->px : MAXI(.5f, g->px * .5f);
        int e = ceil_int(r + 2.5f);
        g->shape = (RECT){g->px0 - e, g->py0 - e, g->px0 + e + 1, g->py0 + e + 1};
    } else if (g->tool == T_LINE) {
        float r = MAXI(.5f, g->px * .5f), hl = MAXI(14.f * g->sc, g->px * 1.25f);
        int hw = ceil_int(hl + r + 2.5f), hh = ceil_int(r + 2.5f);
        g->shape = (RECT){g->px0 - hw, g->py0 - hh, g->px0 + hw + 1, g->py0 + hh + 1};
    } else if (g->tool == T_ARROW) {
        float r = MAXI(.5f, g->px * .5f), head = 3.f * g->px + 8.f;
        float shaft = MAXI(20.f * g->sc, head * .7f), hr = head * .5f;
        int hw = ceil_int((shaft + head) * .5f + r + 2.5f);
        int hh = ceil_int(MAXI(hr, r) + 2.5f);
        g->shape = (RECT){g->px0 - hw, g->py0 - hh, g->px0 + hw + 1, g->py0 + hh + 1};
    } else if (g->tool == T_RECT || g->tool == T_ELLIPSE) {
        float half = MAXI(14.f * g->sc, g->px + 6.f * g->sc);
        int e = ceil_int(half + 2.5f);
        g->shape = (RECT){g->px0 - e, g->py0 - e, g->px0 + e + 1, g->py0 + e + 1};
    } else if (g->tool == T_MOSAIC) {
        if (g->blur) {
            float r = MAXI(10.f * g->sc, g->px * .85f);
            int e = ceil_int(r + 2.5f);
            g->shape = (RECT){g->px0 - e, g->py0 - e, g->px0 + e + 1, g->py0 + e + 1};
        } else {
            g->shape = (RECT){g->px0 - g->px - 1, g->py0 - g->px - 1, g->px0 + g->px + 2, g->py0 + g->px + 2};
        }
    } else {
        float hh = MAXI(5.f, g->px * .5f), lw = MAXI(1.f, g->sc);
        int ex = ceil_int(4.f * g->sc + lw + 2.5f), ey = ceil_int(hh + lw + 2.5f);
        g->shape = (RECT){g->px0 - ex, g->py0 - ey, g->px0 + ex + 1, g->py0 + ey + 1};
    }

    int digits = g->sz >= 100 ? 3 : g->sz >= 10 ? 2 : 1;
    int tw = digits * 3 * g->ps + (digits - 1) * g->ps, th = 5 * g->ps;
    int bw = tw + 8 * g->ps, bh = th + 4 * g->ps;
    int gap = MAXI(3, (int)lroundf(4.f * g->sc));
    int bt = g->shape.bottom + gap;
    int vh = get_int(OV_SHOT + SHOT_VH);
    if (bt + bh + 2 > vh && g->shape.top - gap - bh >= 0)
        bt = g->shape.top - gap - bh;
    int bl = g->px0 - bw / 2;
    g->badge = (RECT){bl, bt, bl + bw, bt + bh};
    UnionRect(&g->total, &g->shape, &g->badge);
    InflateRect(&g->total, 2, 2);
}

void ov_preview_bounds(RECT *out)
{
    if (!preview_on) {
        *out = (RECT){0};
        return;
    }
    PreviewGeom g;
    preview_geom(&g);
    *out = g.total;
}

void ov_preview_draw(const Surf *s)
{
    if (!preview_on) return;
    PreviewGeom g;
    preview_geom(&g);
    RECT ov = rect_isect(g.total, s->clip);
    if (rect_empty(&ov)) return;

    int luma = (int)(((g.color >> 16) & 255u) * 3u + ((g.color >> 8) & 255u) * 6u + (g.color & 255u));
    uint32_t contrast = luma > 1275 ? 0x000000 : 0xFFFFFF;

    switch (g.tool) {
    case T_PEN: {
        float r = MAXI(.5f, g.px * .5f);
        pm_disc(s, g.cx, g.cy, r, g.color, 255);
        pm_ring(s, g.cx, g.cy, r, r + 1.f, 0x000000, 150, false, 0.f, 0.f);
        pm_ring(s, g.cx, g.cy, r + 1.f, r + 2.f, 0xFFFFFF, 210, false, 0.f, 0.f);
        break;
    }
    case T_MARKER: {
        float r = MAXI(1.f, g.px * .5f);
        pm_disc(s, g.cx, g.cy, r, g.color, 145);
        pm_ring(s, g.cx, g.cy, MAXI(0.f, r - 1.f), r, g.color, 225, false, 0.f, 0.f);
        pm_ring(s, g.cx, g.cy, r, r + 1.2f, 0xFFFFFF, 175, false, 0.f, 0.f);
        break;
    }
    case T_LINE: {
        float r = MAXI(.5f, g.px * .5f), hl = MAXI(14.f * g.sc, g.px * 1.25f);
        float x0 = g.cx - hl, x1 = g.cx + hl;
        if (g.px <= 3)
            pm_line(s, x0, g.cy, x1, g.cy, r + 1.2f, g.grad ? 0x000000 : contrast, 130, false, 0.f, 0.f);
        pm_line(s, x0, g.cy, x1, g.cy, r, g.color, 255, g.grad, x0, x1 - x0);
        break;
    }
    case T_ARROW: {
        float r = MAXI(.5f, g.px * .5f), head = 3.f * g.px + 8.f;
        float shaft = MAXI(20.f * g.sc, head * .7f), tot = shaft + head;
        float x0 = g.cx - tot * .5f, tip = g.cx + tot * .5f, base = tip - head, hr = head * .5f;
        if (g.dashed) {
            float seg = MAXI(2.f, (base - x0) * .42f);
            pm_line(s, x0, g.cy, x0 + seg, g.cy, r, g.color, 255, g.grad, x0, tot);
            if (base - (x0 + seg * 1.45f) > 1.f)
                pm_line(s, x0 + seg * 1.45f, g.cy, base + 1.5f, g.cy, r, g.color, 255, g.grad, x0, tot);
        } else {
            pm_line(s, x0, g.cy, base + 2.f, g.cy, r, g.color, 255, g.grad, x0, tot);
        }
        pm_tri(s, tip, g.cy, base, g.cy + hr, base, g.cy - hr, g.color, 255, g.grad, x0, tot);
        break;
    }
    case T_RECT: {
        int half = MAXI(14, (int)lroundf(MAXI(14.f * g.sc, g.px + 6.f * g.sc)));
        RECT box = {g.px0 - half, g.py0 - half, g.px0 + half + 1, g.py0 + half + 1};
        int bw = box.right - box.left;
        if (g.grad) {
            for (int x = MAXI(box.left, s->clip.left); x < MINI(box.right, s->clip.right); ++x) {
                uint32_t col = ov_gradient_color(x - box.left, bw);
                if (x < box.left + g.px || x >= box.right - g.px || 2 * g.px >= box.bottom - box.top) {
                    pm_rect(s, (RECT){x, box.top, x + 1, box.bottom}, col, 255);
                } else {
                    pm_rect(s, (RECT){x, box.top, x + 1, box.top + g.px}, col, 255);
                    pm_rect(s, (RECT){x, box.bottom - g.px, x + 1, box.bottom}, col, 255);
                }
            }
        } else if (g.solid) {
            pm_rect(s, box, g.color, 255);
        } else {
            int t = MINI(g.px, half);
            pm_rect(s, (RECT){box.left, box.top, box.right, box.top + t}, g.color, 255);
            pm_rect(s, (RECT){box.left, box.bottom - t, box.right, box.bottom}, g.color, 255);
            pm_rect(s, (RECT){box.left, box.top + t, box.left + t, box.bottom - t}, g.color, 255);
            pm_rect(s, (RECT){box.right - t, box.top + t, box.right, box.bottom - t}, g.color, 255);
        }
        break;
    }
    case T_ELLIPSE: {
        float outer = MAXI(14.f * g.sc, g.px + 6.f * g.sc);
        float inner = g.solid ? 0.f : MAXI(0.f, outer - g.px);
        pm_ring(s, g.cx, g.cy, inner, outer, g.color, 255, g.grad, g.cx - outer, outer * 2.f);
        break;
    }
    case T_MOSAIC:
        if (g.style == MOSAIC_BRUSH) {
            float r = g.px * .5f;
            pm_ring(s, g.cx, g.cy, MAXI(0.f, r - 1.f), r, 0x1C1C1E, 220, false, 0.f, 0.f);
            pm_ring(s, g.cx, g.cy, r, r + 1.f, 0xFFFFFF, 220, false, 0.f, 0.f);
        } else if (g.blur) {
            float r = MAXI(10.f * g.sc, g.px * .85f);
            for (int i = 4; i >= 1; --i)
                pm_disc(s, g.cx, g.cy, r * i * .25f, 0xD8D8DE, 45);
            pm_ring(s, g.cx, g.cy, r, r + 1.f, 0xFFFFFF, 190, false, 0.f, 0.f);
        } else {
            int d = g.px;
            pm_rect(s, (RECT){g.px0 - d, g.py0 - d, g.px0, g.py0}, 0xE5E5EA, 215);
            pm_rect(s, (RECT){g.px0, g.py0 - d, g.px0 + d, g.py0}, 0x6E6E73, 215);
            pm_rect(s, (RECT){g.px0 - d, g.py0, g.px0, g.py0 + d}, 0x6E6E73, 215);
            pm_rect(s, (RECT){g.px0, g.py0, g.px0 + d, g.py0 + d}, 0xE5E5EA, 215);
            pm_rect(s, (RECT){g.px0 - d - 1, g.py0 - d - 1, g.px0 + d + 1, g.py0 - d}, 0x1C1C1E, 180);
            pm_rect(s, (RECT){g.px0 - d - 1, g.py0 + d, g.px0 + d + 1, g.py0 + d + 1}, 0x1C1C1E, 180);
            pm_rect(s, (RECT){g.px0 - d - 1, g.py0 - d, g.px0 - d, g.py0 + d}, 0x1C1C1E, 180);
            pm_rect(s, (RECT){g.px0 + d, g.py0 - d, g.px0 + d + 1, g.py0 + d}, 0x1C1C1E, 180);
        }
        break;
    case T_NUMBER: {
        float r = (float)g.px;
        pm_disc(s, g.cx, g.cy, r, g.color, 255);
        pm_ring(s, g.cx, g.cy, r, r + 1.2f, 0xFFFFFF, 210, false, 0.f, 0.f);
        int ds = MAXI(1, (int)lroundf(r * .14f));
        pm_digit(s, g.px0 - (3 * ds) / 2, g.py0 - (5 * ds) / 2, ds, 1, contrast, 255);
        break;
    }
    case T_TEXT: {
        float hh = MAXI(5.f, g.px * .5f), serif = 4.f * g.sc, lw = MAXI(1.f, g.sc);
        pm_line(s, g.cx, g.cy - hh, g.cx, g.cy + hh, lw + 1.f, contrast, 170, false, 0.f, 0.f);
        pm_line(s, g.cx - serif, g.cy - hh, g.cx + serif, g.cy - hh, lw + .8f, contrast, 170, false, 0.f, 0.f);
        pm_line(s, g.cx - serif, g.cy + hh, g.cx + serif, g.cy + hh, lw + .8f, contrast, 170, false, 0.f, 0.f);
        pm_line(s, g.cx, g.cy - hh, g.cx, g.cy + hh, lw, g.color, 255, false, 0.f, 0.f);
        pm_line(s, g.cx - serif, g.cy - hh, g.cx + serif, g.cy - hh, lw * .85f, g.color, 255, false, 0.f, 0.f);
        pm_line(s, g.cx - serif, g.cy + hh, g.cx + serif, g.cy + hh, lw * .85f, g.color, 255, false, 0.f, 0.f);
        break;
    }
    }

    float rad = (g.badge.bottom - g.badge.top) * .45f;
    pm_round_box(s, g.badge, rad, 0.f, 0x0F172A, 235);
    pm_round_box(s, g.badge, rad, 1.f, 0x334155, 255);
    int digits = g.sz >= 100 ? 3 : g.sz >= 10 ? 2 : 1;
    int tx = g.badge.left + 4 * g.ps, ty = g.badge.top + 2 * g.ps;
    if (digits == 3) {
        pm_digit(s, tx, ty, g.ps, g.sz / 100, 0xFFFFFF, 255);
        tx += 4 * g.ps;
    }
    if (digits >= 2) {
        pm_digit(s, tx, ty, g.ps, (g.sz / 10) % 10, 0xFFFFFF, 255);
        tx += 4 * g.ps;
    }
    pm_digit(s, tx, ty, g.ps, g.sz % 10, 0xFFFFFF, 255);
}
