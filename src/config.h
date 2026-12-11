/* Settings (CapGo.ini next to the exe) and hotkey text <-> key codes. */
#pragma once
#include "common.h"
#include "annotation_tools.h"

/* OCR hotkeys require the optional module; translation window/clipboard keys do not. */
enum { HK_CAPTURE = 1, HK_COPY, HK_QUICK, HK_PIN, HK_TOGGLE, HK_PICK, HK_RECORD, HK_OCR, HK_OCRCOPY, HK_TRANSLATE, HK_TRANSLATE_CLIP, HK_TRANSLATE_CAPTURE, HK_SHELF_TOGGLE, HK_SHELF_ADD, HK_COUNT };
enum { THEME_AUTO, THEME_LIGHT, THEME_DARK }; /* the capture's bars: as Windows is set, or always one */
enum { REC_FMT_MP4 = 0, REC_FMT_GIF = 1 };
enum { REC_AUD_OFF = 0, REC_AUD_SYS = 1, REC_AUD_MIC = 2, REC_AUD_BOTH = 3 };
/* the file names to choose from; at most so many characters of a program's name in front of one; room for the
 * longest, the program's name and its "_" included, with its 0 */
enum { NAME_COUNT = 7, APP_CAP = 40, NAME_CAP = APP_CAP + 1 + 32 };

enum {
    TB_ACT_PIN,
    TB_ACT_SAVE,
    TB_ACT_TRANSLATE,
    TB_ACT_OCR,
    TB_ACT_OCRCOPY,
    TB_ACT_LONG,
    TB_ACT_REC,
    TB_ACT_GIF,
    TB_ACT_PRIVACY,
    TB_ACT_COUNT
};

typedef struct {
    uint8_t mod; /* MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_WIN */
    uint8_t vk;  /* Win32 virtual-key code; 0 = none */
} TbKey;

typedef struct {
    TbKey tool[T_COUNT];              /* resolved T_RECT..T_LAST */
    TbKey action[TB_ACT_COUNT];       /* resolved TB_ACT_* */
    unsigned tool_auto;               /* bit 1 << tool ID: currently using dynamic Ctrl+1..9 */
} ToolbarKeys;

typedef struct {
    uint8_t order[T_LAST];            /* includes disabled tools, so enabling restores their position */
    unsigned enabled;                 /* bit 1 << tool ID */
    unsigned folded;                  /* bit 1 << tool ID: shown in More menu when fold is on */
    uint8_t action_order[TB_ACT_COUNT];
    unsigned action_enabled;          /* bit 1 << TB_ACT_* */
    unsigned action_folded;           /* bit 1 << TB_ACT_*: shown in More menu when fold is on */
    bool fold;                        /* fold overflow tools and secondary actions into the more menu */
    TbKey tool_key[T_COUNT];          /* custom shortcuts for T_RECT..T_LAST when tool_key_custom bit set */
    unsigned tool_key_custom;         /* bit 1 << tool ID: customized (vk 0 = explicitly cleared) */
    TbKey action_key[TB_ACT_COUNT];   /* shortcuts for TB_ACT_* */
    unsigned action_key_custom;       /* bit 1 << TB_ACT_*: differs from default */
} ToolbarLayout;

typedef struct {
    UINT mod[HK_COUNT], vk[HK_COUNT]; /* index HK_*; vk 0 = no hotkey */
    bool gdi;                         /* GDI capture instead of DXGI */
    bool tray;                        /* show the notification-area icon */
    bool pin_top;                     /* every pin stays above other windows */
    bool pin_frame;                   /* show drop shadow and border on pinned windows */
    bool pin_text;                    /* a clipboard that holds text and no picture can be pinned too */
    bool shelf_enabled;               /* top-edge pin shelf helper enabled */
    bool shelf_auto_capture;          /* automatically add copied/saved captures to the shelf */
    int shelf_max_items;              /* LRU capacity of the shelf (5..100, default 24) */
    bool auto_update;                 /* look for a newer release after start-up, then daily */
    bool exit_ask;                    /* ask before a capture with a selection is left (Esc, the close button) */
    bool cli_capture;                 /* allow headless CLI capture (--full/--window/--rect) */
    bool also_save;                   /* a capture that is copied or pinned goes into a file as well */
    bool color_hex;                    /* a picked color is copied as #RRGGBB (else R, G, B) */
    bool block_fullscreen;            /* no hotkeys while the window in front fills its screen */
    uint32_t cross_color;             /* edge ruler crosshair and coordinate box, 0xRRGGBB */
    int theme;                        /* THEME_* */
    ToolbarLayout toolbar;
    int detect;                       /* DETECT_* (ov_layout.inc) */
    bool ocr_small;
    int privacy_whole_line;           /* 0: sensitive values only, 1: their whole OCR line */
    int name;                         /* which of the NAME_COUNT file names (name_format) */
    bool app_name;                    /* the program whose window was captured goes in front of the file's name */
    int app_title;                    /* and by what: 0 the program's name, 1 the window's title */
    bool open_capture;                /* CapGo opened by hand starts a capture, and quits when it is done */
    bool debug_log;                   /* write diagnostic log to CapGo.log next to the INI file */
    WCHAR save_dir[MAX_PATH];         /* default save location; empty: config_default_dir */
    WCHAR rec_dir[MAX_PATH];          /* where recordings go; empty: save_dir, then config_default_dir */
    int rec_format;                   /* REC_FMT_MP4, REC_FMT_GIF */
    int rec_fps;                      /* 10, 15, 30, 60 */
    int rec_countdown;                /* 0 or 3 seconds */
    bool rec_cursor;                  /* capture mouse pointer */
    bool rec_click_fx;                /* mouse click ripple highlight */
    int rec_audio;                    /* REC_AUD_* */
    WCHAR last_dir[MAX_PATH];         /* the folder of the file last saved through the save dialog */
    WCHAR block_apps[256];            /* no hotkeys while a program of these is in front: file names, | between them */
} Config;

void config_defaults(Config *c);             /* Snipaste-compatible: F1 / F3 / Shift+F3; Shift+F1 quick; for text F4 / Shift+F4 */
bool config_load(Config *c);                 /* defaults + CapGo.ini if present */
bool config_save(const Config *c);
void config_set_pin_top(bool on);            /* that one setting, changed from a pin's menu: into the file */
void config_set_pin_frame(bool on);          /* and pin shadow/border, changed from a pin's menu */
void config_set_exit_ask(bool on);           /* and that one, from the question itself */
void config_set_last_dir(const WCHAR *dir);  /* and the save dialog's folder, after it closed */
void config_set_color_hex(bool on);          /* and the picker's HEX / RGB, from the picker */
void config_set_rec(int format, int fps, int countdown, bool cursor, bool click_fx, int audio);
void config_path(WCHAR *out, int cap);
void config_log_path(WCHAR *out, int cap);
/* Where captures (record: recordings) go when the settings name no folder: Downloads\CapGo\Screenshots or
 * \Recordings, made when make is set. dir: MAX_PATH characters; false (and empty) when Downloads is not known. */
bool config_default_dir(bool record, bool make, WCHAR *dir);
/* The name of a file made at that time, without its ending. app: a program's file name or a window's title to put in
 * front of it with a "_", or NULL; as name_app makes it. out: NAME_CAP characters; returns its length. */
int name_format(int name, const SYSTEMTIME *t, const WCHAR *app, WCHAR *out);
/* That text as it goes into a file's name: a final ".exe" and what a file name cannot hold left out, a run of white
 * space made one space, no spaces or dots at either end, at most APP_CAP characters. out: APP_CAP characters, not
 * ended with a 0; returns its length, 0 when nothing is left (or app is NULL). */
int name_app(const WCHAR *app, WCHAR *out);

bool hotkey_parse(const WCHAR *s, UINT *mod, UINT *vk); /* "Ctrl+Alt+A", "F1", "none" */
void hotkey_format(UINT mod, UINT vk, WCHAR *out);      /* out: >= 40 chars; "none" if vk == 0 */
TbKey toolbar_action_default_key(int act);
void toolbar_resolve_keys(const ToolbarLayout *layout, ToolbarKeys *out);
uint64_t toolbar_pack_key(bool actions, int item, bool custom, TbKey key);
bool toolbar_unpack_key(ToolbarLayout *layout, uint64_t packed);
