/* Pinned images: borderless topmost windows. */
#pragma once
#include "common.h"

bool pin_init(HINSTANCE inst, HWND daemon);
/* Takes ownership of img. at_cursor: center on the cursor and shrink to fit the monitor;
 * otherwise the top-left goes to (x, y) at 100%. */
bool pin_add(Img *img, int x, int y, bool at_cursor);
int pin_add_id(Img *img, int x, int y, bool at_cursor, RECT *out_rc);
bool pin_close_id(int id);
void pin_list(bool json, Str *out);
/* helper -> daemon; does not change the clipboard or write a file. at: the pin's top-left, or NULL for the cursor */
bool pin_send(const Img *img, const POINT *at);
bool pin_receive(const COPYDATASTRUCT *data); /* daemon side, validates the image before pin_add */
void pin_also_save(int x, int y); /* right after pin_add pinned a capture at (x, y): also_save for its picture */
void pin_toggle_all(void);
void pin_top_all(bool on); /* the setting: every pin above other windows; off, only those switched on by themselves */
void pin_set_frame(bool on); /* the setting: show drop shadow and border on pinned windows */
void pin_set_shelf(bool enabled, int max_items, int theme);
bool pin_any_visible(void);
void pin_close_all(void);
int pin_count(void);
