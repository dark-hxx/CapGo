/* Drawing styles shared with the assembly overlay. */
#pragma once
#include "draw.h"
#include "ov_layout.inc"
#include <stddef.h>

typedef struct {
    int tool;
    uint32_t color;
    int size, radius;
    POINT *pt;
    int npt, cap;
    WCHAR *text;
    int ntext;
    union { int num, fill, stroke, style; };
} OvAnno;

_Static_assert(sizeof(OvAnno) == AN_BYTES, "annotation layout");
_Static_assert(offsetof(OvAnno, radius) == AN_RADIUS, "annotation radius");
_Static_assert(offsetof(OvAnno, pt) == AN_PT, "annotation points");
_Static_assert(offsetof(OvAnno, fill) == AN_FILL, "annotation fill");

_Static_assert(offsetof(OvAnno, stroke) == AN_STROKE, "stroke style");

int ov_arrow_handles(POINT *handles, int *codes, const OvAnno *a);
void ov_arrow_bend(OvAnno *a, const OvAnno *orig, int code, POINT delta);
void ov_stroke_draw(const OvAnno *a, const Surf *s);
bool ov_arrow_hit(const OvAnno *a, POINT p, int margin);

void ov_arrow_straighten(void);
void ov_style_reset(void);
bool ov_privacy_add(const RECT *boxes, int count, RECT selection);
int ov_style_tool_px(int tool);
int ov_style_prop_size(void);
void ov_style_wheel_at(int dir, POINT screen);
bool ov_style_disabled(int id);
bool ov_blur_stack_needed(void);
void ov_style_begin(OvAnno *a);
bool ov_style_command(int id);
void ov_style_sample(POINT p);
uint64_t ov_style_key(void);
bool ov_style_active(int id);
bool ov_style_button(const Surf *s, int id, const RECT *r, const RECT *band);
const WCHAR *ov_style_tip(int id);
uint32_t ov_gradient_color(int offset, int width);
void ov_style_gradient(const OvAnno *a, const Surf *s);
void ov_style_ellipse(const OvAnno *a, const Surf *s);
void ov_style_region(const OvAnno *a, const Surf *s);
void ov_radius_draw(const Surf *s);
bool ov_radius_hit(POINT p);
void ov_radius_drag(OvAnno *a, int dx);
bool ov_style_hit(const OvAnno *a, POINT p, int margin);
void ov_preview_hide(void);
void ov_preview_track(POINT p);
void ov_preview_bounds(RECT *out);
void ov_preview_draw(const Surf *s);
