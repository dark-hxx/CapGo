/* Real capture toolbar and HMENU construction with synthetic module/pin/ruler/recorder state. */
#include "../src/common.h"
static HWND fixture_recorder;
static HWND fixture_find(const WCHAR *cls, const WCHAR *title) { return fixture_recorder; }
#define FindWindowW fixture_find
#define pin_count fixture_pin_count
#define pin_any_visible fixture_pin_visible
#define edge_ruler_visible fixture_edge_visible
#define edge_ruler_cross_visible fixture_cross_visible
#define wWinMain production_main
#include "../src/main.c"
#undef wWinMain

static int fixture_pins, fixture_record_state;
static bool fixture_visible, fixture_edge, fixture_cross;
int fixture_pin_count(void) { return fixture_pins; }
bool fixture_pin_visible(void) { return fixture_visible; }
bool fixture_edge_visible(void) { return fixture_edge; }
bool fixture_cross_visible(void) { return fixture_cross; }

static int checks, failures;
void tray_check(bool ok, const char *message)
{
    checks++;
    if (!ok) {
        DWORD n;
        failures++;
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), message, lstrlenA(message), &n, NULL);
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), "\r\n", 2, &n, NULL);
    }
}

static LRESULT CALLBACK fixture_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    return m == REC_WM_STATE ? fixture_record_state : DefWindowProcW(h, m, w, l);
}
void check_record_controls(void);

typedef struct { int id; RECT rc; } ToolbarItem;
extern int tb_items(const void *visual, ToolbarItem *items);
extern int tb_hit(POINT p);

static void check_toolbar_hits(void)
{
    uint8_t saved_visual[VIS_BYTES], visual[VIS_BYTES] = {0};
    float saved_scale;
    memcpy(saved_visual, O + OV_VIS, sizeof saved_visual);
    memcpy(&saved_scale, O + OV_S, sizeof saved_scale);
    RECT bar = {0, 0, 2000, 100};
    memcpy(visual + VIS_TB, &bar, sizeof bar);
    memcpy(O + OV_VIS, visual, sizeof visual);
    for (int dpi = 0; dpi < 3; dpi++) {
        float scale = 1.f + .5f * dpi;
        memcpy(O + OV_S, &scale, sizeof scale);
        ToolbarItem items[TB_ITEMS + 20];
        int n = tb_items(visual, items), at = 0;
        bool matches = true;
        for (int i = 0; i < tb_count; i++) {
            if (tb_order[i] < 0)
                continue;
            if (at >= n) {
                matches = false;
                break;
            }
            RECT r = items[at].rc;
            POINT center = {(r.left + r.right) / 2, (r.top + r.bottom) / 2};
            matches = matches && items[at].id == tb_order[i] && tb_hit(center) == tb_order[i] &&
                      tb_hit((POINT){r.right - 1, r.bottom - 1}) == tb_order[i] &&
                      tb_hit((POINT){r.right, center.y}) != tb_order[i];
            at++;
        }
        tray_check(matches && at == n, "Toolbar drawing and hit testing disagree at 100/150/200% scale");
    }
    memcpy(O + OV_VIS, saved_visual, sizeof saved_visual);
    memcpy(O + OV_S, &saved_scale, sizeof saved_scale);
}

static int toolbar_index(int id)
{
    for (int i = 0; i < tb_count; i++)
        if (tb_order[i] == id)
            return i;
    return -1;
}

static void check_capture_toolbar(void)
{
    Config saved = D.cfg;
    bool saved_ocr = ocr_there;
    static const int expected[] = {
        T_RECT, T_ELLIPSE, T_LINE, T_ARROW, T_PEN, T_MARKER, T_MOSAIC, T_TEXT,
        -1, B_UNDO, -1, B_OCR, B_LONG, B_REC, B_PRIVACY, B_MORE, B_PIN, B_SAVE, B_CLOSE, B_OK
    };
    for (int ocr = 0; ocr < 2; ocr++) {
        ocr_there = ocr != 0;
        config_defaults(&D.cfg);
        ov_toolbar_begin();
        int at = 0;
        bool matches = true;
        for (int i = 0; i < COUNTOF(expected); i++) {
            if (!ocr && expected[i] == B_OCR)
                continue;
            matches = matches && at < tb_count && tb_order[at] == expected[i];
            at++;
        }
        tray_check(matches && at == tb_count, "Default capture toolbar order is incorrect");
        tray_check(tb_more_tools_count == 3 && tb_more_tools[0] == T_NUMBER &&
                   tb_more_tools[1] == T_SPOT && tb_more_tools[2] == T_LENS,
                   "Default More menu hides a common annotation tool");
        tray_check(toolbar_index(B_REDO) < 0 && tb_more_actions[0] == B_REDO,
                   "Redo must be in More while Undo stays on the toolbar");
        check_toolbar_hits();

        D.cfg.toolbar.folded = 0;
        D.cfg.toolbar.action_folded = 0;
        ov_toolbar_begin();
        tray_check(tb_count <= TB_ITEMS && toolbar_index(B_MORE) == tb_count - 5 &&
                   tb_more_actions_count == 1 && tb_more_actions[0] == B_REDO,
                   "More must still expose Redo when all configured items are unfolded");

        D.cfg.toolbar.action_folded = 1u << TB_ACT_PIN;
        ov_toolbar_begin();
        tray_check(toolbar_index(B_PIN) < 0 && tb_more_actions_count == 2 &&
                   tb_more_actions[1] == B_PIN, "Folding Pin lost its More-menu entry");

        D.cfg.toolbar.action_enabled &= ~(1u << TB_ACT_PIN);
        ov_toolbar_begin();
        tray_check(toolbar_index(B_PIN) < 0 && tb_more_actions_count == 1,
                   "Disabling Pin left a toolbar or More-menu entry");

        D.cfg.toolbar.action_enabled |= 1u << TB_ACT_PIN;
        D.cfg.toolbar.action_folded = 1u << TB_ACT_SAVE;
        ov_toolbar_begin();
        tray_check(toolbar_index(B_SAVE) < 0 && tb_more_actions_count == 2 &&
                   tb_more_actions[1] == B_SAVE, "Folding Save lost its More-menu entry");

        D.cfg.toolbar.action_enabled &= ~(1u << TB_ACT_SAVE);
        ov_toolbar_begin();
        tray_check(toolbar_index(B_SAVE) < 0 && tb_more_actions_count == 1,
                   "Disabling Save left a toolbar or More-menu entry");

        config_defaults(&D.cfg);
        D.cfg.toolbar.fold = false;
        ov_toolbar_begin();
        tray_check(tb_count <= TB_ITEMS && toolbar_index(B_MORE) < 0 && toolbar_index(B_REDO) >= 0 &&
                   toolbar_index(B_PIN) == tb_count - 4 && toolbar_index(B_SAVE) == tb_count - 3 &&
                   tb_more_tools_count == 0 && tb_more_actions_count == 0,
                   "Expanded toolbar lost Redo or the Pin/Save/Cancel/Copy ending");
        check_toolbar_hits();

        D.cfg.toolbar.enabled = 0;
        D.cfg.toolbar.action_enabled = 0;
        D.cfg.toolbar.fold = true;
        ov_toolbar_begin();
        static const int empty[] = {B_UNDO, -1, B_MORE, B_CLOSE, B_OK};
        tray_check(tb_count == COUNTOF(empty) && !memcmp(tb_order, empty, sizeof empty),
                   "Disabling configurable items lost history or completion commands");
    }
    D.cfg = saved;
    ocr_there = saved_ocr;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, WCHAR *cmd, int show)
{
    lang_choose(LG_ZH_CN);
    check_capture_toolbar();
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = fixture_proc;
    wc.hInstance = inst;
    wc.lpszClassName = L"CapGo.test.recorder";
    RegisterClassW(&wc);
    fixture_recorder = CreateWindowW(wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, inst, NULL);
    D.hk[HK_CAPTURE].vk = VK_F1;
    lstrcpyW(D.hk[HK_CAPTURE].text, L"F1");
    for (int pins = 0; pins < 3; pins++) {
        fixture_pins = pins != 0;
        fixture_visible = pins == 1;
        for (int state = REC_IDLE; state <= REC_ON_PAUSE; state++) {
            fixture_record_state = state;
            g_rec_busy = state != REC_IDLE;
            fixture_edge = state == REC_ON;
            fixture_cross = state == REC_ON_PAUSE;
            D.hk_disabled = pins == 2;
            HWND recorder = NULL;
            int actual = -1;
            HMENU menu = tray_build_menu(&recorder, &actual);
            tray_check(menu != NULL, "Tray menu could not be created");
            tray_check(actual == state, "Tray recorder state is incorrect");
            tray_check(GetMenuDefaultItem(menu, FALSE, 0) == TM_CAPTURE, "Capture is not the default command");
            WCHAR text[128];
            GetMenuStringW(menu, TM_CAPTURE, text, COUNTOF(text), MF_BYCOMMAND);
            tray_check(wcsstr(text, L"\tF1") != NULL, "Capture hotkey is missing");
            tray_check((GetMenuState(menu, TM_RECORD, MF_BYCOMMAND) & MF_GRAYED) == (state ? MF_GRAYED : 0),
                       "Recording entry enabled state is incorrect");
            tray_check((GetMenuState(menu, TM_REC_PAUSE, MF_BYCOMMAND) != (UINT)-1) == (state == REC_ON),
                       "Pause action does not match recorder state");
            tray_check((GetMenuState(menu, TM_REC_RESUME, MF_BYCOMMAND) != (UINT)-1) == (state == REC_ON_PAUSE),
                       "Resume action does not match recorder state");
            tray_check((GetMenuState(menu, TM_REC_END, MF_BYCOMMAND) != (UINT)-1) == (state != REC_IDLE),
                       "Stop action does not match recorder state");
            tray_check(GetMenuState(menu, TM_PRIVACY, MF_BYCOMMAND) != (UINT)-1, "Privacy capture is missing");
            HMENU rulers = GetSubMenu(menu, state ? 7 : 5);
            tray_check(rulers && GetMenuItemCount(rulers) == 3, "Fork ruler submenu is missing");
            tray_check((GetMenuState(rulers, TM_EDGE_RULER, MF_BYCOMMAND) & MF_CHECKED) == (fixture_edge ? MF_CHECKED : 0),
                       "Edge ruler checkmark is incorrect");
            tray_check((GetMenuState(rulers, TM_EDGE_CROSS, MF_BYCOMMAND) & MF_CHECKED) == (fixture_cross ? MF_CHECKED : 0),
                       "Crosshair checkmark is incorrect");
            tray_check((GetMenuState(menu, TM_TOGGLE, MF_BYCOMMAND) != (UINT)-1) == (pins != 0),
                       "Pin submenu must only exist when pins exist");
            if (pins) {
                GetMenuStringW(menu, TM_TOGGLE, text, COUNTOF(text), MF_BYCOMMAND);
                tray_check(!lstrcmpW(text, fixture_visible ? T(M_HIDE_PINS) : T(M_SHOW_PINS)),
                           "Pin show/hide caption is incorrect");
            }
            tray_check((GetMenuState(menu, TM_DISABLE_HK, MF_BYCOMMAND) & MF_CHECKED) == (D.hk_disabled ? MF_CHECKED : 0),
                       "Disable-hotkeys checkmark is incorrect");
            DestroyMenu(menu);
        }
    }
    D.cfg.shelf_enabled = true;
    {
        HWND recorder = NULL;
        int actual = -1;
        HMENU menu = tray_build_menu(&recorder, &actual);
        tray_check(menu != NULL && GetMenuState(menu, TM_SHELF_TOGGLE, MF_BYCOMMAND) != (UINT)-1 &&
                   GetMenuState(menu, TM_SHELF_ADD, MF_BYCOMMAND) != (UINT)-1,
                   "Pin shelf submenu items missing when shelf_enabled is true");
        if (menu)
            DestroyMenu(menu);
    }
    D.cfg.shelf_enabled = false;
    DestroyWindow(fixture_recorder);
    fixture_recorder = NULL;
    tray_check(tray_rec_state(NULL) == REC_IDLE, "Missing recorder must be idle");
    check_record_controls();
    char result[96]; DWORD n;
    int length = wsprintfA(result, "%d checks, %d failures\r\n", checks, failures);
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), result, length, &n, NULL);
    return failures ? 1 : 0;
}
