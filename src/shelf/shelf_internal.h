/* Private state and rendering declarations for src/shelf/. */
#pragma once
#include "shelf/shelf.h"
#include "draw.h"

#define SHELF_MAX_EDGES 16
#define SHELF_WIRE_LIMIT (128u * 1024u * 1024u)

typedef struct {
    int32_t w, h, auto_peek;
    uint32_t pixels[];
} ShelfPixWire;

typedef struct {
    int32_t max_items;
    int32_t theme;
} ShelfConfigWire;

typedef struct {
    int32_t active;
    int32_t x, y;
} ShelfDragWire;

typedef struct {
    WCHAR path[MAX_PATH];
    int orig_w, orig_h;
    Img thumb;
    int thumb_w, thumb_h;
    RECT card_rc;
    RECT clip_rc;
    RECT del_rc;
    DWORD drag_tick;
    bool thumb_ready;
} ShelfItem;

typedef struct {
    HMONITOR mon;
    HWND hwnd;
    RECT mon_rc;
    RECT work_rc;
    RECT edge_rc;
    bool fs_hidden;
    bool hover_armed;
} ShelfEdge;

typedef struct {
    uint32_t bg;
    uint32_t border;
    uint32_t preview_border;
    uint32_t divider;
    uint32_t header_pill;
    uint32_t header_pill_hover;
    uint32_t card_bg;
    uint32_t card_well;
    uint32_t card_shadow;
    uint32_t card_hover;
    uint32_t card_border;
    uint32_t accent;
    uint32_t accent_soft;
    uint32_t on_accent;
    uint32_t danger;
    uint32_t danger_soft;
    uint32_t text;
    uint32_t subtle;
    uint32_t muted;
    uint32_t overlay_bg;
    uint32_t overlay_fg;
} ShelfPalette;

typedef struct {
    HINSTANCE inst;
    HWND hwnd;
    HWND preview_hwnd;
    HWINEVENTHOOK fg_hook;
    HANDLE mutex;
    HANDLE ready_ev;

    ShelfEdge edges[SHELF_MAX_EDGES];
    int edge_count;

    ShelfItem *items;
    int count;
    int cap;

    HMONITOR active_mon;
    RECT work_rc;
    float scale;
    int bar_w, bar_h;
    int win_x, win_y;
    int scroll_x, max_scroll;
    RECT prev_rc, next_rc;
    RECT btn_dir_rc, btn_clear_rc, btn_close_rc;
    bool hdr_dir_text, hdr_clear_text;

    float expand, target_expand;
    bool animating;
    bool pinned_open;
    bool drop_cue;
    bool in_menu;
    bool dragging;
    POINT drag_start;
    int drag_idx;

    int hover_idx;
    bool hover_clip;
    bool hover_del;
    int hover_nav; /* -1 prev, 0 none, +1 next */
    int hover_hdr; /* 0 none, 1 dir, 2 clear, 3 close */
    int preview_idx;
    Img preview_img;
    Img preview_buf;
    int preview_w, preview_h;
    int preview_orig_w, preview_orig_h;
    int preview_x, preview_y, preview_win_w, preview_win_h;

    Img buf;
    WCHAR toast[64];
    WCHAR hotkey_hint[48];
    int max_items;
    int theme;
    bool dark;
    int dwm_dark;
    int preview_dwm_dark;
    WCHAR cache_dir[MAX_PATH];
} Shelf;

extern Shelf g_shelf;

/* ole_drag.c */
bool shelf_ole_init(void);
void shelf_ole_uninit(void);
bool shelf_ole_drag_file(const WCHAR *png_path);

/* shelf_ui.c */
void shelf_palette(bool dark, ShelfPalette *pal);
int shelf_px(const Shelf *s, float v);
HFONT shelf_font(float s, float size);
void shelf_sync_dwm(Shelf *s);
void shelf_layout(Shelf *s);
void shelf_paint(Shelf *s, HDC dst_dc);
void shelf_present(Shelf *s);
void shelf_preview_show(Shelf *s, int idx);
void shelf_preview_hide(Shelf *s);
void shelf_preview_paint(Shelf *s, HDC dst_dc);
void shelf_preview_present(Shelf *s);
