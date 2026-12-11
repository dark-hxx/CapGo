/* Fast SDF anti-aliased rounded chrome helpers for the capture overlay. */
#pragma once
#include "draw.h"

void ui_round_fill(const Surf *s, RECT r, float radius, uint32_t col, int alpha);
void ui_round_border(const Surf *s, RECT r, float radius, float width, uint32_t col, int alpha);
void ui_round_panel(const Surf *s, RECT r, float radius, uint32_t fill, uint32_t border, bool dc_premul);
void ui_round_mask_alpha(const Surf *s, RECT r, float radius, int max_alpha);
void ui_handle_draw(const Surf *s, RECT r, float radius, float border_w, uint32_t fill, uint32_t border,
                    bool dc_premul);
void ui_swatch_draw(const Surf *s, RECT r, float radius, uint32_t col, uint32_t border,
                    uint32_t ring_in, uint32_t ring_out, bool active, float scale);
void ui_size_dot_draw(const Surf *s, float cx, float cy, float r, uint32_t col,
                      uint32_t halo_col, float halo_w, bool active);
