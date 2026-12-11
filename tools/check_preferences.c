/* Exercise the real preferences controls against an isolated INI. The daemon lookup
 * only returns the test receiver, so checks and --preview never touch a user's instance. */
#define ipc_find preferences_test_daemon
#define ipc_find_dialog preferences_test_dialog
#include "../src/common.h"
#define AGENT_HOME_DIR
static bool agent_home_dir(WCHAR *out, int cap)
{
    WCHAR exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, exe, COUNTOF(exe));
    WCHAR *sl = (n && n < COUNTOF(exe)) ? wcsrchr(exe, L'\\') : NULL;
    if (!sl || (int)(sl - exe) + 16 >= cap)
        return false;
    int dlen = (int)(sl - exe);
    memcpy(out, exe, (size_t)dlen * sizeof(WCHAR));
    lstrcpynW(out + dlen, L"\\agent-home", cap - dlen);
    CreateDirectoryW(out, NULL);
    return true;
}
#include "../src/translate.h"
static bool mock_translation;
static void preferences_test_run(const TrService *s, const WCHAR *text, const WCHAR *source, const WCHAR *target,
                                 HANDLE cancel, TrResult *result)
{
    if (!mock_translation) {
        tr_run(s, text, source, target, cancel, result);
        return;
    }
    result->code = TR_OK;
    str_add(&result->text, L"Hello!");
}
#define tr_run preferences_test_run
#include "../src/settings.c"
#undef tr_run

static HWND test_daemon;
HWND preferences_test_daemon(void) { return test_daemon; }
HWND preferences_test_dialog(const WCHAR *mark) { return NULL; }
HRESULT com_create(const CLSID *cls, const IID *iid, void **out) { *out = NULL; return E_NOTIMPL; }
/* Translation settings can create a test window, but this check never writes the clipboard. */
bool clip_put_text(HWND owner, const WCHAR *text) { return false; }

bool clip_put_image(HWND owner, const uint32_t *px, int stride, int w, int h) { return false; }
bool image_save(const WCHAR *path, const uint32_t *px, int stride, int w, int h) { return false; }
bool save_dialog(WCHAR *path, int cap, int x, int y) { return false; }
bool pin_init(HINSTANCE inst, HWND daemon) { return true; }
bool pin_add(Img *image, int x, int y, bool cursor) { img_destroy(image); return false; }
bool pin_send(const Img *image) { return false; }
int pin_count(void) { return 0; }

static int checks, failures;
static void check(bool ok, const char *message)
{
    checks++;
    if (!ok) {
        DWORD n;
        failures++;
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), message, (DWORD)lstrlenA(message), &n, NULL);
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), "\r\n", 2, &n, NULL);
    }
}

static void pump(void)
{
    MSG message;
    while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

static void choose(int page, int id, int value)
{
    select_page(page);
    HWND control = GetDlgItem(S.page[page], id);
    SendMessageW(control, CB_SETCURSEL, value, 0);
    page_command(S.page[page], id, CBN_SELCHANGE, control);
}

static void click(int page, int id)
{
    select_page(page);
    SendDlgItemMessageW(S.page[page], id, BM_CLICK, 0, 0);
}

static void tool_tab_click(HWND page, int tab)
{
    HWND tabs = GetDlgItem(page, PREF_TOOL_TABS);
    RECT rc;
    GetClientRect(tabs, &rc);
    int x = tab == 0 ? rc.right / 4 : (rc.right * 3) / 4;
    LPARAM pos = MAKELPARAM(x, rc.bottom / 2);
    SendMessageW(tabs, WM_LBUTTONDOWN, MK_LBUTTON, pos);
    SendMessageW(tabs, WM_LBUTTONUP, 0, pos);
}

static void tool_row_set_seg(HWND list, int row, int part)
{
    int rh = toollist_row_height(list);
    RECT rc;
    GetClientRect(list, &rc);
    int seg = part == HIT_SEG_BAR ? 0 : (part == HIT_SEG_MORE && S.cfg.toolbar.fold) ? 1 : (S.cfg.toolbar.fold ? 2 : 1);
    RECT sr = toollist_seg_rect(list, (RECT){0, row * rh, rc.right, (row + 1) * rh}, seg);
    LPARAM pos = MAKELPARAM((sr.left + sr.right) / 2, (sr.top + sr.bottom) / 2);
    SendMessageW(list, WM_LBUTTONDOWN, MK_LBUTTON, pos);
    SendMessageW(list, WM_LBUTTONUP, 0, pos);
}

static void tool_row_move_btn(HWND list, int row, bool down)
{
    int rh = toollist_row_height(list);
    RECT rc;
    GetClientRect(list, &rc);
    RECT ar = toollist_arrow_rect(list, (RECT){0, row * rh, rc.right, (row + 1) * rh}, down);
    LPARAM pos = MAKELPARAM((ar.left + ar.right) / 2, (ar.top + ar.bottom) / 2);
    SendMessageW(list, WM_LBUTTONDOWN, MK_LBUTTON, pos);
    SendMessageW(list, WM_LBUTTONUP, 0, pos);
}

static void tool_row_toggle(HWND list, int row)
{
    int item = list_order(list)[row];
    bool en = (*list_enabled(list) & (1u << item)) != 0;
    tool_row_set_seg(list, row, en ? HIT_SEG_OFF : HIT_SEG_BAR);
}

static void tool_row_fold_toggle(HWND list, int row)
{
    int item = list_order(list)[row];
    bool fd = (*list_folded(list) & (1u << item)) != 0;
    tool_row_set_seg(list, row, fd ? HIT_SEG_BAR : HIT_SEG_MORE);
}

static void tool_row_drag(HWND list, int from, int to)
{
    int rh = toollist_row_height(list);
    int y0 = from * rh + rh / 2, y1 = to * rh + rh / 2;
    int kick = y0 + (to >= from ? dip(list, 6) : -dip(list, 6));
    SendMessageW(list, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(dip(list, 30), y0));
    SendMessageW(list, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(dip(list, 30), kick));
    SendMessageW(list, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(dip(list, 30), y1));
    SendMessageW(list, WM_LBUTTONUP, 0, MAKELPARAM(dip(list, 30), y1));
}

static void tool_key(HWND list, UINT vk, bool alt)
{
    SendMessageW(list, alt ? WM_SYSKEYDOWN : WM_KEYDOWN, vk, alt ? (1L << 29) : 0);
}

static void check_toolbar(void)
{
    select_page(PG_TOOLBAR);
    HWND page = S.page[PG_TOOLBAR], list = GetDlgItem(page, PREF_TOOL_LIST);
    HWND act_list = GetDlgItem(page, PREF_ACTION_LIST);
    HWND preview = GetDlgItem(page, PREF_TOOL_PREVIEW);
    HWND tabs = GetDlgItem(page, PREF_TOOL_TABS);
    check(list != NULL && act_list != NULL && preview != NULL && tabs != NULL &&
              GetDlgItem(page, PREF_TOOL_FOLD) != NULL,
          "Toolbar preview, tabs, fold, tool list, or action list control missing");
    check((GetWindowLongPtrW(list, GWL_STYLE) & WS_VISIBLE) != 0 &&
              (GetWindowLongPtrW(act_list, GWL_STYLE) & WS_VISIBLE) == 0,
          "Initial toolbar tab visibility mismatch");
    check(IsDlgButtonChecked(page, PREF_TOOL_FOLD) == BST_CHECKED && S.cfg.toolbar.fold,
          "Fold toolbar switch did not default to checked");
    click(PG_TOOLBAR, PREF_TOOL_FOLD);
    Config disk;
    config_load(&disk);
    check(!disk.toolbar.fold, "Fold toolbar switch did not persist disabled state");
    click(PG_TOOLBAR, PREF_TOOL_FOLD);
    config_load(&disk);
    check(disk.toolbar.fold, "Fold toolbar switch did not persist re-enabled state");

    unsigned def_tools_more = 0;
    for (int t = T_NUMBER; t <= T_LAST; t++)
        def_tools_more |= 1u << t;
    unsigned def_act_more = (1u << TB_ACT_TRANSLATE) | (1u << TB_ACT_OCRCOPY) | (1u << TB_ACT_GIF);
    check(disk.toolbar.folded == def_tools_more && disk.toolbar.action_folded == def_act_more &&
          !(disk.toolbar.action_folded & ((1u << TB_ACT_PIN) | (1u << TB_ACT_SAVE) |
                                          (1u << TB_ACT_OCR) | (1u << TB_ACT_LONG) | (1u << TB_ACT_REC) |
                                          (1u << TB_ACT_PRIVACY))),
          "Default More-menu fold masks missed keeping OCR/Long/Record/Privacy unfolded");

    tool_row_set_seg(list, 6, HIT_SEG_MORE); /* fold mosaic */
    tool_tab_click(page, 1);
    check(S.toolbar_tab == 1 && (GetWindowLongPtrW(act_list, GWL_STYLE) & WS_VISIBLE) != 0 &&
              (GetWindowLongPtrW(list, GWL_STYLE) & WS_VISIBLE) == 0,
          "Switching to action tab did not toggle list visibility");
    tool_row_set_seg(act_list, TB_ACT_REC, HIT_SEG_MORE); /* fold record */
    tool_row_set_seg(act_list, TB_ACT_TRANSLATE, HIT_SEG_BAR); /* unfold translate */
    config_load(&disk);
    check(disk.toolbar.folded == (def_tools_more | (1u << T_MOSAIC)) &&
          disk.toolbar.action_folded == ((def_act_more & ~(1u << TB_ACT_TRANSLATE)) | (1u << TB_ACT_REC)),
          "Segmented Bar/More toggles did not persist");

    /* Hover up/down micro-buttons reorder items cleanly. */
    tool_row_move_btn(act_list, 1, false); /* move save to 0 */
    config_load(&disk);
    check(disk.toolbar.action_order[0] == TB_ACT_SAVE && disk.toolbar.action_order[1] == TB_ACT_PIN,
          "Hover up button did not move action up");
    tool_row_move_btn(act_list, 0, true); /* move save back to 1 */
    config_load(&disk);
    check(disk.toolbar.action_order[0] == TB_ACT_PIN && disk.toolbar.action_order[1] == TB_ACT_SAVE,
          "Hover down button did not move action down");

    /* Preview bar renders slots and clicking a main-bar tool jumps back to tab 0. */
    HDC pdc = GetDC(preview);
    if (pdc) {
        paint_control(preview, pdc, draw_tool_preview);
        ReleaseDC(preview, pdc);
    }
    ToolPreviewState *pst = (ToolPreviewState *)GetWindowLongPtrW(preview, GWLP_USERDATA);
    check(pst && pst->nslots > 0, "Live toolbar preview produced no clickable slots");
    if (pst && pst->nslots > 0) {
        POINT pt = {(pst->slots[0].rc.left + pst->slots[0].rc.right) / 2,
                    (pst->slots[0].rc.top + pst->slots[0].rc.bottom) / 2};
        SendMessageW(preview, WM_LBUTTONUP, 0, MAKELPARAM(pt.x, pt.y));
        check(S.toolbar_tab == 0, "Clicking a tool in live preview did not switch to tools tab");
    }

    for (int i = 0; i < T_LAST; i++)
        if (S.cfg.toolbar.folded & (1u << S.cfg.toolbar.order[i]))
            tool_row_set_seg(list, i, HIT_SEG_BAR);
    for (int i = 0; i < TB_ACT_COUNT; i++)
        if (S.cfg.toolbar.action_folded & (1u << S.cfg.toolbar.action_order[i]))
            tool_row_set_seg(act_list, i, HIT_SEG_BAR);
    config_load(&disk);
    check(!disk.toolbar.folded && !disk.toolbar.action_folded,
          "Setting all items to Bar did not persist empty fold masks");

    tool_row_set_seg(list, 1, HIT_SEG_OFF); /* disable ellipse */
    tool_row_drag(list, 1, 0); /* drag ellipse to first slot */
    config_load(&disk);
    check(disk.toolbar.order[0] == T_ELLIPSE && disk.toolbar.order[1] == T_RECT &&
          !(disk.toolbar.enabled & (1u << T_ELLIPSE)), "Disabled tool lost its order or enabled state on disk");

    /* Canceling a drag with Esc must keep the existing order. */
    int rh = toollist_row_height(list);
    SendMessageW(list, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(dip(list, 30), rh / 2));
    SendMessageW(list, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(dip(list, 30), rh / 2 + dip(list, 8)));
    SendMessageW(list, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(dip(list, 30), 2 * rh + rh / 2));
    SendMessageW(list, WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessageW(list, WM_LBUTTONUP, 0, MAKELPARAM(dip(list, 30), 2 * rh + rh / 2));
    check(S.cfg.toolbar.order[0] == T_ELLIPSE, "Canceling tool drag with Esc changed the order");

    for (int i = 0; i < T_LAST; i++)
        tool_key(list, VK_DOWN, false);
    tool_key(list, VK_DOWN, true); /* Alt+Down at last row must be a no-op */
    check(S.cfg.toolbar.order[T_LAST - 1] == T_LENS, "Last tool can move past the list");

    for (int i = 1; i < T_LAST; i++)
        tool_row_set_seg(list, i, HIT_SEG_OFF);
    config_load(&disk);
    check(!disk.toolbar.enabled, "All annotation tools can be disabled");

    for (int i = 0; i < T_LAST; i++)
        tool_key(list, VK_UP, false);
    tool_key(list, VK_SPACE, false); /* re-enable ellipse at row 0 */
    tool_key(list, VK_RIGHT, false); /* switch row 0 to More via keyboard */
    check((S.cfg.toolbar.enabled & (1u << T_ELLIPSE)) && (S.cfg.toolbar.folded & (1u << T_ELLIPSE)),
          "Right arrow did not move focused tool to More");
    tool_key(list, VK_LEFT, false); /* back to Bar */
    tool_key(list, VK_DOWN, true); /* Alt+Down back to row 1 */
    config_load(&disk);
    check(disk.toolbar.enabled == (1u << T_ELLIPSE) && !(disk.toolbar.folded & (1u << T_ELLIPSE)) &&
          disk.toolbar.order[1] == T_ELLIPSE && disk.toolbar.order[0] == T_RECT,
          "Re-enabling or moving a tool changed another tool");

    /* Right-side action list: toggle, drag, Esc cancel, disable all, keyboard reorder/toggle. */
    tool_tab_click(page, 1);
    tool_row_set_seg(act_list, 1, HIT_SEG_OFF); /* disable save */
    tool_row_drag(act_list, 1, 0); /* drag save to first slot */
    config_load(&disk);
    check(disk.toolbar.action_order[0] == TB_ACT_SAVE && disk.toolbar.action_order[1] == TB_ACT_PIN &&
          !(disk.toolbar.action_enabled & (1u << TB_ACT_SAVE)),
          "Disabled action lost its order or enabled state on disk");

    int arh = toollist_row_height(act_list);
    SendMessageW(act_list, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(dip(act_list, 30), arh / 2));
    SendMessageW(act_list, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(dip(act_list, 30), arh / 2 + dip(act_list, 8)));
    SendMessageW(act_list, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(dip(act_list, 30), 2 * arh + arh / 2));
    SendMessageW(act_list, WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessageW(act_list, WM_LBUTTONUP, 0, MAKELPARAM(dip(act_list, 30), 2 * arh + arh / 2));
    check(S.cfg.toolbar.action_order[0] == TB_ACT_SAVE, "Canceling action drag with Esc changed the order");

    for (int i = 0; i < TB_ACT_COUNT; i++)
        tool_key(act_list, VK_DOWN, false);
    tool_key(act_list, VK_DOWN, true);
    check(S.cfg.toolbar.action_order[TB_ACT_COUNT - 1] == TB_ACT_PRIVACY, "Last action can move past the list");

    for (int i = 1; i < TB_ACT_COUNT; i++)
        tool_row_set_seg(act_list, i, HIT_SEG_OFF);
    config_load(&disk);
    check(!disk.toolbar.action_enabled, "All right-side actions can be disabled");

    for (int i = 0; i < TB_ACT_COUNT; i++)
        tool_key(act_list, VK_UP, false);
    tool_key(act_list, VK_SPACE, false); /* re-enable save at row 0 */
    tool_key(act_list, VK_DOWN, true); /* Alt+Down back to row 1 */
    config_load(&disk);
    check(disk.toolbar.action_enabled == (1u << TB_ACT_SAVE) && disk.toolbar.action_order[1] == TB_ACT_SAVE &&
          disk.toolbar.action_order[0] == TB_ACT_PIN, "Re-enabling or moving an action changed another action");

    tool_tab_click(page, 0);
    click(PG_TOOLBAR, IDC_DEFAULTS);
    ToolbarLayout restored = S.cfg.toolbar;
    config_load(&disk);
    unsigned all = (1u << T_COUNT) - 2;
    unsigned all_act = (1u << TB_ACT_COUNT) - 1u;
    bool ordered = true, act_ordered = true;
    for (int i = 0; i < T_LAST; i++)
        ordered = ordered && disk.toolbar.order[i] == i + T_RECT;
    for (int i = 0; i < TB_ACT_COUNT; i++)
        act_ordered = act_ordered && disk.toolbar.action_order[i] == i;
    check(ordered && disk.toolbar.enabled == all && disk.toolbar.fold &&
          disk.toolbar.folded == def_tools_more &&
          act_ordered && disk.toolbar.action_enabled == all_act &&
          disk.toolbar.action_folded == def_act_more &&
          restored.enabled == all && restored.action_enabled == all_act && restored.fold &&
          restored.folded == def_tools_more && restored.action_folded == def_act_more,
          "Capture reset missed toolbar or action defaults");

    WCHAR path[MAX_PATH];
    config_path(path, COUNTOF(path));
    WritePrivateProfileStringW(L"CapGo", L"toolbar_tools", NULL, path);
    WritePrivateProfileStringW(L"CapGo", L"toolbar_actions", NULL, path);
    WritePrivateProfileStringW(L"CapGo", L"toolbar_tools_more", NULL, path);
    WritePrivateProfileStringW(L"CapGo", L"toolbar_actions_more", NULL, path);
    WritePrivateProfileStringW(L"CapGo", L"toolbar_fold", NULL, path);
    config_load(&disk);
    check(disk.toolbar.enabled == restored.enabled && disk.toolbar.action_enabled == restored.action_enabled &&
          disk.toolbar.folded == def_tools_more && disk.toolbar.action_folded == def_act_more &&
          disk.toolbar.fold && !memcmp(disk.toolbar.order, restored.order, sizeof restored.order) &&
          !memcmp(disk.toolbar.action_order, restored.action_order, sizeof restored.action_order),
          "Legacy INI changed the default toolbar or actions");
    WritePrivateProfileStringW(L"CapGo", L"toolbar_tools", L"-pen,unknown,ellipse,pen", path);
    WritePrivateProfileStringW(L"CapGo", L"toolbar_actions", L"-save,unknown,ocr,save", path);
    WritePrivateProfileStringW(L"CapGo", L"toolbar_tools_more", L"rect,unknown,rect", path);
    WritePrivateProfileStringW(L"CapGo", L"toolbar_actions_more", L"unknown,rec,rec", path);
    WritePrivateProfileStringW(L"CapGo", L"toolbar_fold", L"0", path);
    config_load(&disk);
    check(disk.toolbar.order[0] == T_PEN && disk.toolbar.order[1] == T_ELLIPSE &&
          disk.toolbar.order[2] == T_RECT && disk.toolbar.order[T_LAST - 1] == T_LENS &&
          disk.toolbar.enabled == (all & ~(1u << T_PEN)) &&
          disk.toolbar.folded == (1u << T_RECT) &&
          disk.toolbar.action_order[0] == TB_ACT_SAVE && disk.toolbar.action_order[1] == TB_ACT_OCR &&
          disk.toolbar.action_order[2] == TB_ACT_PIN && disk.toolbar.action_order[TB_ACT_COUNT - 1] == TB_ACT_PRIVACY &&
          disk.toolbar.action_enabled == (all_act & ~(1u << TB_ACT_SAVE)) &&
          disk.toolbar.action_folded == (1u << TB_ACT_REC) && !disk.toolbar.fold,
          "Partial or repeated toolbar/action entries corrupted the order or fold setting");

    /* Customizable toolbar shortcuts + dynamic Ctrl+1..9 order-following. */
    click(PG_TOOLBAR, IDC_DEFAULTS);
    ToolbarKeys tk;
    toolbar_resolve_keys(&S.cfg.toolbar, &tk);
    check(tk.tool[T_RECT].mod == MOD_CONTROL && tk.tool[T_RECT].vk == '1' &&
          tk.tool[T_ELLIPSE].mod == MOD_CONTROL && tk.tool[T_ELLIPSE].vk == '2' &&
          tk.tool[T_NUMBER].mod == MOD_CONTROL && tk.tool[T_NUMBER].vk == '9' &&
          tk.tool[T_SPOT].vk == 0 && tk.tool[T_LENS].vk == 0 &&
          (tk.tool_auto & (1u << T_RECT)) && !(tk.tool_auto & (1u << T_SPOT)) &&
          tk.action[TB_ACT_PIN].mod == MOD_CONTROL && tk.action[TB_ACT_PIN].vk == 'T' &&
          tk.action[TB_ACT_TRANSLATE].vk == 0,
          "Default toolbar shortcuts did not resolve as expected");

    /* Reordering updates dynamic Ctrl+1..9 for auto tools. */
    tool_row_drag(list, 1, 0); /* Ellipse now row 0, Rect row 1 */
    toolbar_resolve_keys(&S.cfg.toolbar, &tk);
    check(tk.tool[T_ELLIPSE].vk == '1' && tk.tool[T_RECT].vk == '2',
          "Dynamic Ctrl+1..9 did not follow toolbar reorder");

    /* Customizing a tool pins its shortcut across reorders; auto tools flow around claimed Ctrl+2. */
    ToolListState *lst = (ToolListState *)GetWindowLongPtrW(list, GWLP_USERDATA);
    check(lst != NULL, "Tool list state missing");
    check(toollist_try_bind(list, lst, 9, MOD_ALT, 'S'), "Customizing Spotlight to Alt+S failed");
    check(toollist_try_bind(list, lst, 10, MOD_CONTROL, '2'), "Customizing Magnifier to Ctrl+2 failed");
    toolbar_resolve_keys(&S.cfg.toolbar, &tk);
    check(tk.tool[T_SPOT].mod == MOD_ALT && tk.tool[T_SPOT].vk == 'S' && !(tk.tool_auto & (1u << T_SPOT)) &&
          tk.tool[T_LENS].mod == MOD_CONTROL && tk.tool[T_LENS].vk == '2' && !(tk.tool_auto & (1u << T_LENS)) &&
          tk.tool[T_ELLIPSE].vk == '1' && tk.tool[T_RECT].vk == '3' && tk.tool[T_LINE].vk == '4',
          "Custom tool shortcuts did not pin or re-flow auto Ctrl+1..9 around claimed Ctrl+2");
    tool_row_drag(list, 9, 0); /* move Spotlight to row 0: custom Alt+S must stay pinned */
    toolbar_resolve_keys(&S.cfg.toolbar, &tk);
    check(tk.tool[T_SPOT].mod == MOD_ALT && tk.tool[T_SPOT].vk == 'S' && tk.tool[T_ELLIPSE].vk == '1',
          "Reordering moved a customized tool back to auto Ctrl+1");

    /* Explicit clear stops auto-assignment; single-item reset restores auto Ctrl+1..9. */
    check(toollist_commit_key(list, lst, 1, true, (TbKey){0, 0}, false), "Clearing Ellipse shortcut failed");
    toolbar_resolve_keys(&S.cfg.toolbar, &tk);
    check(tk.tool[T_ELLIPSE].vk == 0 && (S.cfg.toolbar.tool_key_custom & (1u << T_ELLIPSE)) &&
          tk.tool[T_RECT].vk == '1',
          "Cleared tool still received an auto Ctrl+1..9 slot");
    check(toollist_commit_key(list, lst, 1, false, (TbKey){0, 0}, false), "Resetting Ellipse to auto failed");
    toolbar_resolve_keys(&S.cfg.toolbar, &tk);
    check(tk.tool[T_ELLIPSE].vk == '1' && (tk.tool_auto & (1u << T_ELLIPSE)) &&
          !(S.cfg.toolbar.tool_key_custom & (1u << T_ELLIPSE)),
          "Single-item reset did not return tool to auto Ctrl+1..9");

    /* Reserved & conflict rejection; right-side action customization & clear. */
    check(!toollist_try_bind(list, lst, 1, MOD_CONTROL, 'C'), "Reserved Ctrl+C was accepted");
    check(!toollist_try_bind(list, lst, 1, MOD_CONTROL, 'Z'), "Reserved Ctrl+Z was accepted");
    check(!toollist_try_bind(list, lst, 1, MOD_ALT, 'S'), "Duplicate custom Alt+S was accepted");
    ToolListState *alst = (ToolListState *)GetWindowLongPtrW(act_list, GWLP_USERDATA);
    check(alst != NULL, "Action list state missing");
    check(!toollist_try_bind(act_list, alst, TB_ACT_TRANSLATE, MOD_CONTROL, 'S'),
          "Duplicate action Ctrl+S was accepted");
    check(toollist_try_bind(act_list, alst, TB_ACT_TRANSLATE, MOD_CONTROL | MOD_SHIFT, 'T'),
          "Customizing Translate shortcut failed");
    check(toollist_commit_key(act_list, alst, TB_ACT_SAVE, true, (TbKey){0, 0}, false),
          "Clearing Save shortcut failed");

    /* INI roundtrip, legacy compatibility, and malformed entry resilience. */
    config_load(&disk);
    check((disk.toolbar.tool_key_custom & (1u << T_SPOT)) && disk.toolbar.tool_key[T_SPOT].mod == MOD_ALT &&
          disk.toolbar.tool_key[T_SPOT].vk == 'S' &&
          (disk.toolbar.tool_key_custom & (1u << T_LENS)) && disk.toolbar.tool_key[T_LENS].mod == MOD_CONTROL &&
          disk.toolbar.tool_key[T_LENS].vk == '2' &&
          (disk.toolbar.action_key_custom & (1u << TB_ACT_TRANSLATE)) &&
          disk.toolbar.action_key[TB_ACT_TRANSLATE].mod == (MOD_CONTROL | MOD_SHIFT) &&
          disk.toolbar.action_key[TB_ACT_TRANSLATE].vk == 'T' &&
          (disk.toolbar.action_key_custom & (1u << TB_ACT_SAVE)) && disk.toolbar.action_key[TB_ACT_SAVE].vk == 0,
          "Custom toolbar shortcuts did not survive INI save/load");

    WritePrivateProfileStringW(L"CapGo", L"toolbar_tool_keys", L"bogus=Ctrl+Q,pen=badkey,mosaic=none,rect=F2", path);
    WritePrivateProfileStringW(L"CapGo", L"toolbar_action_keys", L"bad=F5,pin=Alt+P,gif=none", path);
    config_load(&disk);
    check((disk.toolbar.tool_key_custom & (1u << T_MOSAIC)) && disk.toolbar.tool_key[T_MOSAIC].vk == 0 &&
          (disk.toolbar.tool_key_custom & (1u << T_RECT)) && disk.toolbar.tool_key[T_RECT].vk == VK_F2 &&
          !(disk.toolbar.tool_key_custom & (1u << T_PEN)) &&
          (disk.toolbar.action_key_custom & (1u << TB_ACT_PIN)) && disk.toolbar.action_key[TB_ACT_PIN].mod == MOD_ALT &&
          disk.toolbar.action_key[TB_ACT_PIN].vk == 'P' &&
          (disk.toolbar.action_key_custom & (1u << TB_ACT_GIF)) && disk.toolbar.action_key[TB_ACT_GIF].vk == 0,
          "Malformed toolbar shortcut entries corrupted valid ones");

    click(PG_TOOLBAR, IDC_DEFAULTS);
    config_load(&disk);
    check(!disk.toolbar.tool_key_custom && !disk.toolbar.action_key_custom &&
          disk.toolbar.action_key[TB_ACT_SAVE].mod == MOD_CONTROL && disk.toolbar.action_key[TB_ACT_SAVE].vk == 'S' &&
          disk.toolbar.action_key[TB_ACT_TRANSLATE].vk == 0,
          "Toolbar defaults reset did not restore default shortcuts");
    config_save(&S.cfg);
}

/* Hold the receiver outside its message loop until the actual switch has returned.
 * The timeout lets a regressed synchronous call finish and report the failure. */
static HANDLE daemon_ready, allow_reload;
static bool daemon_open_capture, daemon_exit_ask_off, daemon_debug_log;
static ToolbarLayout daemon_toolbar;
static LRESULT CALLBACK test_daemon_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_APP_PREFERENCES && wp == SETTINGS_TOOLBAR)
        return settings_read_toolbar(&daemon_toolbar, (uint64_t)lp);
    if (m == WM_APP_PREFERENCES && wp == SETTINGS_TOOLBAR_ACTIONS)
        return settings_read_toolbar_actions(&daemon_toolbar, (uint64_t)lp);
    if (m == WM_APP_PREFERENCES && wp == SETTINGS_TOOLBAR_MORE)
        return settings_read_toolbar_more(&daemon_toolbar, (uint64_t)lp);
    if (m == WM_APP_PREFERENCES && wp == SETTINGS_TOOLBAR_KEY)
        return toolbar_unpack_key(&daemon_toolbar, (uint64_t)lp);
    if (m == WM_APP_PREFERENCES && wp == IDC_OPEN_CAPTURE) {
        Config cfg;
        daemon_open_capture = lp && config_load(&cfg) && cfg.open_capture;
        return 1; /* first key registered */
    }
    if (m == WM_APP_PREFERENCES && wp == IDC_DEBUG_LOG) {
        Config cfg;
        daemon_debug_log = lp && config_load(&cfg) && cfg.debug_log;
        return 1;
    }
    if (m == WM_APP_PREFERENCES && wp == IDC_EXIT_ASK) {
        Config cfg;
        daemon_exit_ask_off = !lp && config_load(&cfg) && !cfg.exit_ask;
        return 1;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static DWORD WINAPI slow_daemon(void *unused)
{
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = test_daemon_proc;
    wc.hInstance = S.inst;
    wc.lpszClassName = L"CapGo.test.preferences";
    RegisterClassW(&wc);
    test_daemon = CreateWindowW(wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, S.inst, NULL);
    SetEvent(daemon_ready);
    if (!test_daemon)
        return 1;
    WaitForSingleObject(allow_reload, 5000);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0)
        DispatchMessageW(&m);
    DestroyWindow(test_daemon);
    return 0;
}

static void check_switch_latency(void)
{
    daemon_toolbar = S.cfg.toolbar;
    daemon_ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    allow_reload = CreateEventW(NULL, TRUE, FALSE, NULL);
    HANDLE thread = CreateThread(NULL, 0, slow_daemon, NULL, 0, NULL);
    if (thread && WaitForSingleObject(daemon_ready, 5000) == WAIT_OBJECT_0 && test_daemon) {
        S.state[HK_CAPTURE] = 2;
        double start = now_ms();
        click(PG_GENERAL, IDC_OPEN_CAPTURE);
        double elapsed = now_ms() - start;
        click(PG_GENERAL, IDC_DEBUG_LOG);
        click(PG_CAPTURE, IDC_EXIT_ASK);
        select_page(PG_TOOLBAR);
        HWND list = GetDlgItem(S.page[PG_TOOLBAR], PREF_TOOL_LIST);
        HWND act_list = GetDlgItem(S.page[PG_TOOLBAR], PREF_ACTION_LIST);
        double toolbar_start = now_ms();
        tool_row_fold_toggle(list, 6);
        tool_row_fold_toggle(act_list, TB_ACT_TRANSLATE);
        tool_row_fold_toggle(act_list, TB_ACT_REC);
        click(PG_TOOLBAR, PREF_TOOL_FOLD);
        tool_row_drag(list, 1, 0);
        tool_row_toggle(list, 0);
        tool_row_drag(act_list, 1, 0);
        tool_row_toggle(act_list, 0);
        toollist_commit_key(act_list, NULL, TB_ACT_TRANSLATE, true, (TbKey){MOD_ALT, 'T'}, false);
        check(now_ms() - toolbar_start < 1000, "Toolbar edits waited for the busy daemon");
        SetEvent(allow_reload);
        check(elapsed < 1000, "Switch waited for the busy daemon");
        double deadline = now_ms() + 5000;
        while (S.state[HK_CAPTURE] != 1 && now_ms() < deadline) {
            MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
            pump();
        }
        check(S.state[HK_CAPTURE] == 1, "Hotkey state did not reach preferences after reload");
        char timing[80];
        int length = wsprintfA(timing, "Busy-daemon switch click: %d ms\r\n", (int)elapsed);
        DWORD written;
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), timing, length, &written, NULL);
    } else {
        check(false, "Could not create the isolated daemon");
    }
    if (thread) {
        SetEvent(allow_reload);
        PostThreadMessageW(GetThreadId(thread), WM_QUIT, 0, 0);
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
    }
    check(daemon_toolbar.order[0] == T_ELLIPSE && daemon_toolbar.enabled == S.cfg.toolbar.enabled &&
          !(daemon_toolbar.enabled & (1u << T_ELLIPSE)) &&
          daemon_toolbar.folded == S.cfg.toolbar.folded && (daemon_toolbar.folded & (1u << T_MOSAIC)) &&
          daemon_toolbar.action_order[0] == TB_ACT_SAVE &&
          daemon_toolbar.action_enabled == S.cfg.toolbar.action_enabled &&
          !(daemon_toolbar.action_enabled & (1u << TB_ACT_SAVE)) &&
          daemon_toolbar.action_folded == S.cfg.toolbar.action_folded &&
          !(daemon_toolbar.action_folded & (1u << TB_ACT_TRANSLATE)) &&
          (daemon_toolbar.action_folded & (1u << TB_ACT_REC)) && !daemon_toolbar.fold &&
          (daemon_toolbar.action_key_custom & (1u << TB_ACT_TRANSLATE)) &&
          daemon_toolbar.action_key[TB_ACT_TRANSLATE].mod == MOD_ALT &&
          daemon_toolbar.action_key[TB_ACT_TRANSLATE].vk == 'T',
          "Daemon missed the saved toolbar or action edits");
    check(daemon_open_capture, "Daemon did not read the saved switch");
    check(daemon_debug_log, "Daemon did not receive debug_log switch on");
    check(daemon_exit_ask_off, "Daemon did not receive exit_ask switch off");
    test_daemon = NULL;
    click(PG_GENERAL, IDC_DEBUG_LOG); /* restore debug_log default */
    click(PG_CAPTURE, IDC_EXIT_ASK); /* restore exit_ask default */
    select_page(PG_TOOLBAR);
    HWND list = GetDlgItem(S.page[PG_TOOLBAR], PREF_TOOL_LIST);
    HWND act_list = GetDlgItem(S.page[PG_TOOLBAR], PREF_ACTION_LIST);
    tool_row_toggle(list, 0); /* restore the ellipse and its original position */
    tool_row_drag(list, 0, 1);
    tool_row_toggle(act_list, 0); /* restore save action and its original position */
    tool_row_drag(act_list, 0, 1);
    click(PG_TOOLBAR, PREF_TOOL_FOLD);
    tool_row_fold_toggle(list, 6);
    tool_row_fold_toggle(act_list, TB_ACT_TRANSLATE);
    tool_row_fold_toggle(act_list, TB_ACT_REC);
    toollist_commit_key(act_list, NULL, TB_ACT_TRANSLATE, false, (TbKey){0, 0}, false);
    CloseHandle(daemon_ready);
    CloseHandle(allow_reload);
}

static void check_layout(int page, int width)
{
    int height = compose_page(page, width, false);
    bool inside = true, text_fits = true;
    for (HWND h = GetWindow(S.page[page], GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT)) {
        if (!(GetWindowLongPtrW(h, GWL_STYLE) & WS_VISIBLE)) continue;
        RECT r;
        GetWindowRect(h, &r);
        MapWindowPoints(NULL, S.page[page], (POINT *)&r, 2);
        inside = inside && r.left >= 0 && r.right <= width && r.top >= 0 && r.bottom <= height;
        WCHAR cls[32], text[1024];
        GetClassNameW(h, cls, COUNTOF(cls));
        GetWindowTextW(h, text, COUNTOF(text));
        if (!lstrcmpW(cls, L"Static") && *text && GetDlgCtrlID(h) != IDC_INI_PATH &&
            GetDlgCtrlID(h) != IDC_SAVE_LABEL && GetDlgCtrlID(h) != PREF_AGENT_PATH &&
            GetDlgCtrlID(h) != PREF_TR_URL_RO && GetDlgCtrlID(h) != PREF_TR_ENDPOINT) {
            HDC dc = GetDC(h);
            HGDIOBJ font = SelectObject(dc, (HGDIOBJ)SendMessageW(h, WM_GETFONT, 0, 0));
            RECT fit = {0, 0, r.right - r.left, 0};
            DrawTextW(dc, text, -1, &fit, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
            if (fit.bottom > r.bottom - r.top) {
                char detail[128]; DWORD n;
                int len = wsprintfA(detail, "Text overflow: lang=%d page=%d control=%d width=%d need=%ld have=%ld\r\n",
                                    lang_choice(), page, GetDlgCtrlID(h), width, fit.bottom, r.bottom - r.top);
                WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), detail, len, &n, NULL);
                text_fits = false;
            }
            SelectObject(dc, font);
            ReleaseDC(h, dc);
        }
    }
    check(inside, "A preferences control extends outside its page");
    check(text_fits, "A localized static label is clipped vertically");
}

static void render_window(HWND window, const WCHAR *name)
{
    RECT bounds;
    GetWindowRect(window, &bounds);
    int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
    BITMAPINFO info = {0};
    info.bmiHeader = (BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER), width, height, 1, 32, BI_RGB};
    HDC dc = CreateCompatibleDC(NULL);
    void *pixels = NULL;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, NULL, 0);
    HGDIOBJ old = SelectObject(dc, bitmap);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    UpdateWindow(window);
    PrintWindow(window, dc, 2 /* PW_RENDERFULLCONTENT */);
    GdiFlush();
    WCHAR path[MAX_PATH];
    GetModuleFileNameW(NULL, path, COUNTOF(path));
    WCHAR *file = wcsrchr(path, L'\\');
    lstrcpyW(file + 1, name);
    DWORD bytes = width * height * 4, written;
    BITMAPFILEHEADER header = {0x4D42, sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + bytes,
                               0, 0, sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)};
    HANDLE output = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    WriteFile(output, &header, sizeof header, &written, NULL);
    WriteFile(output, &info.bmiHeader, sizeof info.bmiHeader, &written, NULL);
    WriteFile(output, pixels, bytes, &written, NULL);
    CloseHandle(output);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

/* The alert is modal: render or auto-confirm it from inside its own loop. */
static const WCHAR *alert_file;
static void CALLBACK render_alert(HWND window, UINT message, UINT_PTR id, DWORD time)
{
    KillTimer(NULL, id);
    HWND shown = FindWindowW(PREF_ALERT_CLASS, NULL);
    if (shown && alert_file)
        render_window(shown, alert_file);
    alert.result = IDOK;
    PostThreadMessageW(GetCurrentThreadId(), WM_NULL, 0, 0);
}

static bool ctrl_visible(HWND page, int id)
{
    HWND c = GetDlgItem(page, id);
    return c && (GetWindowLongPtrW(c, GWL_STYLE) & WS_VISIBLE) != 0;
}

static void check_translate(HWND window)
{
    select_page(PG_TRANSLATE);
    HWND p = S.page[PG_TRANSLATE];
    check(GetDlgItem(p, PREF_TR_LIST) != NULL && GetDlgItem(p, PREF_TR_ADD_CHAT) != NULL &&
              GetDlgItem(p, PREF_TR_ADD_HTTP) != NULL && GetDlgItem(p, PREF_TR_SRC) != NULL &&
              GetDlgItem(p, PREF_TR_DST) != NULL && GetDlgItem(p, PREF_TR_KEYS) != NULL,
          "Translate page missing list, add buttons, language selectors, or shortcut link");
    int index_row = -1;
    for (int i = 0; i < S.tr_list_count; ++i)
        if (S.tr_items[i].id == TR_INDEX_ID) index_row = i;
    check(index_row >= 0, "Translate service list missing Index");
    if (index_row >= 0) {
        tr_select_row(p, index_row);
        check(ctrl_visible(p, TR_DEFAULT) && !ctrl_visible(p, TR_SAVE), "Index should be a built-in service");
        HWND test = GetDlgItem(p, TR_TEST), languages = GetDlgItem(p, PREF_TR_SRC);
        SetFocus(test);
        int pos = S.scroll[SB_VERT];
        RECT button, below, current;
        GetWindowRect(test, &button);
        GetWindowRect(languages, &below);
        mock_translation = true;
        click(PG_TRANSLATE, TR_TEST);
        check(S.tr_testing && !lstrcmpW(S.tr_status, T(TR_WORKING)), "Test service did not enter working state");
        GetWindowRect(test, &current);
        check(EqualRect(&button, &current) && GetFocus() == test, "Test button moved or lost focus on start");
        DWORD began = GetTickCount();
        while (S.tr_testing && GetTickCount() - began < 2000) {
            pump();
            Sleep(1);
        }
        mock_translation = false;
        GetWindowRect(languages, &current);
        check(!S.tr_testing && wcsstr(S.tr_status, L"Hello!") && EqualRect(&below, &current) &&
                  S.scroll[SB_VERT] == pos && GetFocus() == test,
              "Test result moved the controls, focus, or scroll position");
    }
    int youdao_row = -1;
    for (int i = 0; i < S.tr_list_count; ++i)
        if (S.tr_items[i].id == TR_YOUDAO_ID) youdao_row = i;
    check(youdao_row >= 0, "Translate service list missing built-in Youdao");
    if (youdao_row < 0) return;
    tr_select_row(p, youdao_row);
    check(!ctrl_visible(p, TR_DELETE), "Built-in service should not offer deletion");
    check(ctrl_visible(p, TR_MODEL) && ctrl_visible(p, TR_KEY) && !ctrl_visible(p, TR_AUTH),
          "Official service should expose account and secret fields");
    SetDlgItemTextW(p, TR_KEY, L"fixture-secret");
    SetDlgItemTextW(p, TR_MODEL, L"");
    click(PG_TRANSLATE, TR_TEST);
    check(!S.tr_testing && wcsstr(S.tr_status, T(TR_YOUDAO_APP_ID)),
          "Youdao should identify the missing application ID when only a key is supplied");
    SetDlgItemTextW(p, TR_MODEL, L"app123");
    TrService official = {0};
    check(tr_read_form(p, &official) && !lstrcmpW(official.account, L"app123"),
          "Official service account was not preserved");
    click(PG_TRANSLATE, TR_SAVE);
    check(S.tr_cur.id == TR_YOUDAO_ID && tr_load(TR_YOUDAO_ID, &official) &&
              !lstrcmpW(official.account, L"app123") && !tr_delete(TR_YOUDAO_ID),
          "Saving built-in service lost its fixed ID or account");

    click(PG_TRANSLATE, PREF_TR_ADD_CHAT);
    check(S.tr_is_draft && S.tr_cur.type == TR_CHAT && ctrl_visible(p, TR_NAME) && ctrl_visible(p, TR_URL) &&
              ctrl_visible(p, TR_MODEL) && ctrl_visible(p, TR_KEY) && !ctrl_visible(p, TR_HEADER) &&
              !ctrl_visible(p, TR_OPTIONS),
          "Add AI service did not reveal expected fields or collapse advanced options");
    const int widths[] = {360, 620, 900};
    for (int k = 0; k < COUNTOF(widths); k++)
        check_layout(PG_TRANSLATE, dip(window, widths[k]));

    choose(PG_TRANSLATE, TR_AUTH, TR_AUTH_HEADER);
    check(ctrl_visible(p, TR_HEADER), "Header API Key auth did not show header edit");
    click(PG_TRANSLATE, PREF_TR_ADV_TOGGLE);
    check(S.tr_adv_open && ctrl_visible(p, TR_OPTIONS), "Advanced options toggle did not reveal JSON editor");
    for (int k = 0; k < COUNTOF(widths); k++)
        check_layout(PG_TRANSLATE, dip(window, widths[k]));

    SetDlgItemTextW(p, TR_NAME, L"Test OpenAI");
    SetDlgItemTextW(p, TR_URL, L"https://api.example.com/v1");
    SetDlgItemTextW(p, TR_MODEL, L"gpt-4o-mini");
    SetDlgItemTextW(p, TR_HEADER, L"X-Api-Key");
    SetDlgItemTextW(p, TR_TIMEOUT, L"30");
    WCHAR ep[256] = {0};
    GetDlgItemTextW(p, PREF_TR_ENDPOINT, ep, COUNTOF(ep));
    check(wcsstr(ep, L"/chat/completions") != NULL, "Endpoint preview did not append /chat/completions");

    click(PG_TRANSLATE, TR_SAVE);
    check(!S.tr_is_draft && S.tr_cur.id >= 1, "Saving valid AI service failed");
    int saved_id = S.tr_cur.id;
    TrService disk = {0};
    check(tr_load(saved_id, &disk) && !lstrcmpW(disk.name, L"Test OpenAI"),
          "Saved AI service could not be loaded from translate.ini");

    click(PG_TRANSLATE, TR_DEFAULT);
    int def_id = -1;
    WCHAR src[32], dst[32];
    tr_preferences(&def_id, src, dst, false);
    check(def_id == saved_id && S.tr_default_id == saved_id, "Setting custom AI service as default did not persist");

    alert_file = NULL;
    SetTimer(NULL, 0, 30, render_alert);
    click(PG_TRANSLATE, TR_DELETE);
    check(!tr_load(saved_id, &disk) && S.tr_cur.id == 0, "Deleting custom service did not remove it cleanly");
    tr_make_default(p, 0);

    click(PG_TRANSLATE, PREF_TR_KEYS);
    check(S.active_page == PG_HOTKEYS, "Translate shortcuts link did not jump to Hotkeys");
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, WCHAR *cmd, int show)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    lang_choose(LG_ZH_CN);
    if (wcsstr(GetCommandLineW(), L"--preview"))
        return settings_main(inst, NULL);
    helper_init(inst);
    if (wcsstr(GetCommandLineW(), L"--render")) {
        S.portable = false; /* the installed pages show every control */
        for (int theme = THEME_LIGHT; theme <= THEME_DARK; theme++) {
            config_defaults(&S.cfg);
            S.cfg.theme = theme;
            S.saved = S.cfg;
            HWND window = lang_dialog_create(inst, IDD_SETTINGS, NULL, main_proc);
            KillTimer(window, PREF_PREPARE_TIMER);
            static const WCHAR *const names[PG_COUNT] = {
                [PG_GENERAL] = L"general", [PG_CAPTURE] = L"capture", [PG_TOOLBAR] = L"toolbar", [PG_PIN] = L"pin",
                [PG_RECORD] = L"record",   [PG_PICKER] = L"picker",   [PG_OCR] = L"ocr",
                [PG_TRANSLATE] = L"translate", [PG_AGENT] = L"agent", [PG_HOTKEYS] = L"hotkeys",
                [PG_ABOUT] = L"about"};
            for (int page = 0; page < PG_COUNT; page++) {
                WCHAR file[64];
                select_page(page);
                wsprintfW(file, L"%s-%s.bmp", names[page], theme == THEME_LIGHT ? L"light" : L"dark");
                render_window(window, file);
            }
            const WCHAR *mode = theme == THEME_LIGHT ? L"light" : L"dark";
            WCHAR file[64];
            select_page(PG_GENERAL);
            show_tip(GetDlgItem(S.page[PG_GENERAL], PREF_HELP + S_G_OPEN_CAPTURE_NOTE), g_tr[S_G_OPEN_CAPTURE_NOTE], false);
            wsprintfW(file, L"tip-%s.bmp", mode);
            if (tip_anchor)
                render_window(pref_tip, file);
            hide_tip();
            static WCHAR alert_name[64];
            wsprintfW(alert_name, L"alert-%s.bmp", mode);
            alert_file = alert_name;
            SetTimer(NULL, 0, 50, render_alert);
            pref_alert(T(U_CONFIRM), true);
            DestroyWindow(window);
            pump();
        }
        return 0;
    }
    WCHAR ini[MAX_PATH], stale[MAX_PATH];
    config_path(ini, COUNTOF(ini));
    lstrcpyW(stale, ini);
    wsprintfW(wcsrchr(stale, L'\\') + 1, L"%08lX.tmp", GetCurrentProcessId() ^ 1u);
    HANDLE leftover = CreateFileW(stale, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    check(leftover != INVALID_HANDLE_VALUE, "Could not reserve a stale temporary filename");
    check(config_save(&S.cfg), "A stale temporary filename blocked saving");
    if (leftover != INVALID_HANDLE_VALUE) {
        CloseHandle(leftover);
        check(DeleteFileW(stale), "Save displaced the stale temporary file");
    }
    for (int variant = 0; variant < 2; variant++) {
    S.portable = variant == 0;
    for (int language = 0; language < LG_COUNT; language++) {
        lang_choose(language);
        for (int theme = THEME_LIGHT; theme <= THEME_DARK; theme++) {
            config_defaults(&S.cfg);
            S.cfg.theme = theme;
            S.saved = S.cfg;
            config_save(&S.cfg);
            S.start_page = PG_GENERAL;
            HWND window = lang_dialog_create(inst, IDD_SETTINGS, NULL, main_proc);
            check(window != NULL, "Preferences dialog creation failed");
            if (!window) return 1;
            KillTimer(window, PREF_PREPARE_TIMER);
            for (int page = 0; page < PG_COUNT; page++) {
                select_page(page);
                check(S.active_page == page && S.page[page], "Page navigation failed");
                for (int k = 0; k < PG_COUNT; k++)
                    if (S.page[k])
                        check(((GetWindowLongPtrW(S.page[k], GWL_STYLE) & WS_VISIBLE) != 0) == (k == page),
                              "Inactive page remains visible");
                const int widths[] = {360, 620, 900};
                for (int k = 0; k < COUNTOF(widths); k++)
                    check_layout(page, dip(window, widths[k]));
            }
            DestroyWindow(window);
            pump();
        }
    }
    }
    lang_choose(LG_ZH_CN);
    config_defaults(&S.cfg);
    S.saved = S.cfg;
    config_save(&S.cfg);
    HWND window = lang_dialog_create(inst, IDD_SETTINGS, NULL, main_proc);
    KillTimer(window, PREF_PREPARE_TIMER);
    DWORD dlg_style = (DWORD)GetWindowLongPtrW(window, GWL_STYLE);
    check((dlg_style & (WS_THICKFRAME | WS_MAXIMIZEBOX)) == (WS_THICKFRAME | WS_MAXIMIZEBOX),
          "Preferences dialog missing resizable frame or maximize box");
    RECT wr0, vp0, wr1, vp1;
    GetWindowRect(window, &wr0);
    GetWindowRect(S.viewport, &vp0);
    SetWindowPos(window, NULL, 0, 0, (wr0.right - wr0.left) + dip(window, 140),
                 (wr0.bottom - wr0.top) + dip(window, 110), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    pump();
    GetWindowRect(S.viewport, &vp1);
    check((vp1.right - vp1.left) > (vp0.right - vp0.left) && (vp1.bottom - vp1.top) > (vp0.bottom - vp0.top),
          "Resizing preferences window did not expand the page viewport");
    SetWindowPos(window, NULL, 0, 0, wr0.right - wr0.left, wr0.bottom - wr0.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    pump();
    GetWindowRect(S.viewport, &wr1);
    check(wr1.right - wr1.left == vp0.right - vp0.left, "Restoring preferences window size missed viewport reflow");
    check_toolbar();
    check_translate(window);
    select_page(PG_ABOUT);
    check(GetDlgItem(S.page[PG_ABOUT], IDC_VERSION) != NULL && GetDlgItem(S.page[PG_ABOUT], IDC_PROJECT) != NULL &&
              GetDlgItem(S.page[PG_ABOUT], IDC_U_VERSION) != NULL && GetDlgItem(S.page[PG_ABOUT], IDC_U_CHECK) != NULL &&
              GetDlgItem(S.page[PG_ABOUT], IDC_U_AUTO) != NULL,
          "Merged About page missing version, project, or update controls");
    select_page(PG_CAPTURE);
    HWND privacy_mode = GetDlgItem(S.page[PG_CAPTURE], PREF_PRIVACY_MODE);
    check(SendMessageW(privacy_mode, CB_GETCOUNT, 0, 0) == 2 &&
          SendMessageW(privacy_mode, CB_GETCURSEL, 0, 0) == 0, "Privacy mode should default to keywords");
    choose(PG_CAPTURE, PREF_PRIVACY_MODE, 1);
    Config privacy_cfg;
    config_load(&privacy_cfg);
    check(privacy_cfg.privacy_whole_line == 1, "Whole-line privacy setting was not saved");
    click(PG_CAPTURE, IDC_DEFAULTS);
    config_load(&privacy_cfg);
    check(!privacy_cfg.privacy_whole_line && SendMessageW(privacy_mode, CB_GETCURSEL, 0, 0) == 0,
          "Capture defaults should restore keyword privacy mode");
    check_switch_latency();
    select_page(PG_PIN);
    check(IsDlgButtonChecked(S.page[PG_PIN], IDC_PIN_FRAME) == BST_CHECKED,
          "Pin shadow and border switch should default to on");
    click(PG_PIN, IDC_PIN_FRAME);
    Config pin_cfg;
    config_load(&pin_cfg);
    check(!pin_cfg.pin_frame, "Pin shadow and border switch did not persist disabled state");
    click(PG_PIN, IDC_DEFAULTS);
    config_load(&pin_cfg);
    check(pin_cfg.pin_frame && IsDlgButtonChecked(S.page[PG_PIN], IDC_PIN_FRAME) == BST_CHECKED,
          "Pin defaults reset did not restore pin shadow and border switch");
    config_set_pin_frame(false);
    click(PG_PIN, IDC_PIN_TEXT);
    config_load(&pin_cfg);
    check(!pin_cfg.pin_frame, "Preferences overwrote external pin shadow and border change");
    SendMessageW(window, WM_ACTIVATE, WA_ACTIVE, 0);
    check(IsDlgButtonChecked(S.page[PG_PIN], IDC_PIN_FRAME) == BST_UNCHECKED,
          "Pin shadow and border switch did not refresh after pin menu change");
    click(PG_PIN, IDC_DEFAULTS);
    config_load(&pin_cfg);
    check(pin_cfg.pin_frame && pin_cfg.pin_text && IsDlgButtonChecked(S.page[PG_PIN], IDC_PIN_FRAME) == BST_CHECKED,
          "Pin defaults reset did not restore external pin shadow and border change");
    choose(PG_RECORD, PREF_REC_FORMAT, REC_FMT_GIF);
    check(!IsWindowEnabled(GetDlgItem(S.page[PG_RECORD], PREF_AUDIO)), "GIF must disable audio selection");
    choose(PG_RECORD, PREF_FPS, 3);
    click(PG_RECORD, PREF_CURSOR);
    Config disk;
    config_load(&disk);
    check(disk.rec_format == REC_FMT_GIF && disk.rec_fps == 60 && disk.rec_cursor == S.cfg.rec_cursor,
          "Recording controls did not persist to the existing configuration");
    choose(PG_RECORD, PREF_REC_FORMAT, REC_FMT_MP4);
    choose(PG_RECORD, PREF_AUDIO, REC_AUD_BOTH);
    check(IsWindowEnabled(GetDlgItem(S.page[PG_RECORD], PREF_AUDIO)), "MP4 must enable audio selection");
    config_load(&disk);
    check(disk.rec_audio == REC_AUD_BOTH, "Audio choice was not saved");
    /* Unified storage-location picker checks across General, Capture, and Record. */
    select_page(PG_GENERAL);
    check(ctrl_visible(S.page[PG_GENERAL], IDC_INI_PATH) && ctrl_visible(S.page[PG_GENERAL], IDC_OPEN_INI) &&
              ctrl_visible(S.page[PG_GENERAL], IDC_OPEN_DIR) &&
              GetWindowLongPtrW(GetDlgItem(S.page[PG_GENERAL], IDC_OPEN_DIR), GWLP_USERDATA) == LOOK_ICON,
          "General config location picker missing path well, open button, or folder icon button");
    select_page(PG_CAPTURE);
    HWND save_edit = GetDlgItem(S.page[PG_CAPTURE], IDC_SAVE_DIR);
    check(ctrl_visible(S.page[PG_CAPTURE], IDC_SAVE_DIR) && ctrl_visible(S.page[PG_CAPTURE], IDC_SAVE_PICK) &&
              ctrl_visible(S.page[PG_CAPTURE], PREF_SAVE_OPEN) &&
              GetDlgItem(S.page[PG_CAPTURE], PREF_SCREEN_APPLY) == NULL &&
              GetWindowLongPtrW(GetDlgItem(S.page[PG_CAPTURE], PREF_SAVE_OPEN), GWLP_USERDATA) == LOOK_ICON,
          "Capture location picker missing unified controls or kept stale Apply button");
    WCHAR test_dir[MAX_PATH], quoted_dir[MAX_PATH + 8];
    lstrcpynW(test_dir, ini, COUNTOF(test_dir));
    if (wcsrchr(test_dir, L'\\'))
        *wcsrchr(test_dir, L'\\') = 0;
    wsprintfW(quoted_dir, L"  \"%s\"  ", test_dir);
    SetDlgItemTextW(S.page[PG_CAPTURE], IDC_SAVE_DIR, quoted_dir);
    SendMessageW(save_edit, WM_KEYDOWN, VK_RETURN, 0);
    config_load(&disk);
    check(!lstrcmpW(disk.save_dir, test_dir) && !lstrcmpW(S.cfg.save_dir, test_dir),
          "Capture location picker did not normalize quoted path on Enter");
    SetDlgItemTextW(S.page[PG_CAPTURE], IDC_SAVE_DIR, L"Z:\\CapGo-missing-save-folder");
    SendMessageW(save_edit, WM_KEYDOWN, VK_RETURN, 0);
    check(!lstrcmpW(S.cfg.save_dir, test_dir) && style.well_error == save_edit,
          "Invalid screenshot folder was accepted or did not flag error border");
    SendMessageW(save_edit, WM_KEYDOWN, VK_ESCAPE, 0);
    WCHAR restored_dir[MAX_PATH] = {0};
    GetWindowTextW(save_edit, restored_dir, COUNTOF(restored_dir));
    check(!lstrcmpW(restored_dir, test_dir) && style.well_error == NULL,
          "Esc did not revert invalid screenshot folder or clear error border");
    SetDlgItemTextW(S.page[PG_CAPTURE], IDC_SAVE_DIR, L"");
    SendMessageW(save_edit, WM_KEYDOWN, VK_RETURN, 0);
    config_load(&disk);
    check(!*disk.save_dir && !*S.cfg.save_dir, "Clearing screenshot location did not reset to default");

    select_page(PG_RECORD);
    HWND rec_page = S.page[PG_RECORD];
    HWND rec_edit = GetDlgItem(rec_page, IDC_REC_DIR);
    check(ctrl_visible(rec_page, IDC_SAVE_LABEL) && !ctrl_visible(rec_page, IDC_REC_DIR) &&
              ctrl_visible(rec_page, IDC_REC_PICK) && IsWindowEnabled(GetDlgItem(rec_page, IDC_REC_PICK)) &&
              ctrl_visible(rec_page, PREF_REC_OPEN) &&
              GetDlgItem(rec_page, PREF_REC_APPLY) == NULL,
          "Record location picker Follow state mismatch");
    int follow_h = S.page_height[PG_RECORD];
    click(PG_RECORD, PREF_CUSTOM);
    WCHAR rec_init[MAX_PATH] = {0};
    GetWindowTextW(rec_edit, rec_init, COUNTOF(rec_init));
    check(S.custom && ctrl_visible(rec_page, IDC_REC_DIR) && !ctrl_visible(rec_page, IDC_SAVE_LABEL) &&
              !lstrcmpW(rec_init, S.shared_path) && S.page_height[PG_RECORD] == follow_h,
          "Custom recording directory did not swap cleanly in-place without height jump");
    SetDlgItemTextW(rec_page, IDC_REC_DIR, L"Z:\\CapGo-missing-test-folder");
    SendMessageW(rec_edit, WM_KEYDOWN, VK_RETURN, 0);
    check(!*S.cfg.rec_dir && style.well_error == rec_edit, "Invalid recording folder was accepted");
    SetDlgItemTextW(rec_page, IDC_REC_DIR, quoted_dir);
    SendMessageW(rec_edit, WM_KEYDOWN, VK_RETURN, 0);
    config_load(&disk);
    check(S.custom && !lstrcmpW(disk.rec_dir, test_dir),
          "Valid quoted recording folder did not persist on Enter");
    click(PG_RECORD, PREF_FOLLOW);
    check(!S.custom && !*S.cfg.rec_dir && ctrl_visible(rec_page, IDC_SAVE_LABEL) &&
              !ctrl_visible(rec_page, IDC_REC_DIR) && S.page_height[PG_RECORD] == follow_h,
          "Following screenshot folder did not clear recording override cleanly");
    click(PG_PICKER, PREF_PICK_FMT + 60);
    config_load(&disk);
    check(!disk.color_hex, "Picker RGB choice was not saved");
    config_set_rec(REC_FMT_GIF, 15, 3, false, true, REC_AUD_MIC);
    choose(PG_GENERAL, IDC_THEME, THEME_DARK);
    config_load(&disk);
    check(disk.rec_format == REC_FMT_GIF && disk.rec_fps == 15 && disk.rec_audio == REC_AUD_MIC,
          "Preferences overwrote recording helper changes");
    SendMessageW(window, WM_ACTIVATE, WA_ACTIVE, 0);
    check(SendDlgItemMessageW(S.page[PG_RECORD], PREF_FPS, CB_GETCURSEL, 0, 0) == 1,
          "Recording controls did not refresh after another helper changed the settings");
    click(PG_RECORD, IDC_DEFAULTS);
    Config defaults;
    config_defaults(&defaults);
    config_load(&disk);
    check(disk.rec_format == defaults.rec_format && disk.rec_fps == defaults.rec_fps &&
          disk.rec_audio == defaults.rec_audio && disk.theme == THEME_DARK,
          "Recording reset changed other pages or missed recording defaults");
    select_page(PG_AGENT);
    check(IsDlgButtonChecked(S.page[PG_AGENT], IDC_CLI_CAPTURE) == BST_CHECKED,
          "CLI capture switch on AI Agent page should default to on");
    click(PG_AGENT, IDC_CLI_CAPTURE);
    config_load(&disk);
    check(!disk.cli_capture, "AI Agent CLI capture switch did not persist to INI");
    click(PG_AGENT, IDC_DEFAULTS);
    config_load(&disk);
    check(disk.cli_capture && IsDlgButtonChecked(S.page[PG_AGENT], IDC_CLI_CAPTURE) == BST_CHECKED,
          "AI Agent defaults reset did not restore CLI capture switch");
    for (int i = 0; i < 6; i++) {
        click(PG_AGENT, PREF_AG_SKILL_BASE + i);
        check(IsDlgButtonChecked(S.page[PG_AGENT], PREF_AG_SKILL_BASE + i) == BST_CHECKED &&
              agent_skill_installed(i), "Toggling AI Agent skill switch did not install SKILL.md");
    }
    click(PG_AGENT, PREF_AG_SKILL_BASE + 2);
    check(IsDlgButtonChecked(S.page[PG_AGENT], PREF_AG_SKILL_BASE + 2) == BST_UNCHECKED &&
          !agent_skill_installed(2), "Unchecking AI Agent skill switch did not remove SKILL.md");
    click(PG_AGENT, PREF_AGENT_INSTALL_ALL);
    for (int i = 0; i < 6; i++) {
        check(IsDlgButtonChecked(S.page[PG_AGENT], PREF_AG_SKILL_BASE + i) == BST_CHECKED &&
              agent_skill_installed(i), "Install all did not install every Agent Skill");
        click(PG_AGENT, PREF_AG_SKILL_BASE + i);
        check(!agent_skill_installed(i), "Agent skill cleanup toggle failed");
    }
    select_page(PG_HOTKEYS);
    SCROLLINFO info;
    check(scroll_info(SB_VERT, &info), "Hotkeys page has no vertical scrolling");
    scroll_request(SB_VERT, SB_BOTTOM);
    check(S.scroll[SB_VERT] > 0, "Scroll to bottom did not move the page");
    select_page(PG_GENERAL);
    check(S.scroll[SB_VERT] == 0, "Navigation did not reset scroll position");
    HANDLE locked = CreateFileW(ini, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    check(locked != INVALID_HANDLE_VALUE, "Could not lock the test INI for save-failure checks");
    ToolbarLayout locked_before = S.cfg.toolbar;
    tool_row_fold_toggle(GetDlgItem(S.page[PG_TOOLBAR], PREF_TOOL_LIST), 6);
    tool_row_fold_toggle(GetDlgItem(S.page[PG_TOOLBAR], PREF_ACTION_LIST), TB_ACT_REC);
    click(PG_TOOLBAR, PREF_TOOL_FOLD);
    tool_row_toggle(GetDlgItem(S.page[PG_TOOLBAR], PREF_TOOL_LIST), 1);
    tool_row_toggle(GetDlgItem(S.page[PG_TOOLBAR], PREF_ACTION_LIST), 1);
    pump();
    check((S.cfg.toolbar.enabled & (1u << T_ELLIPSE)) != 0 &&
          (S.cfg.toolbar.action_enabled & (1u << TB_ACT_SAVE)) != 0 &&
          S.cfg.toolbar.folded == locked_before.folded &&
          S.cfg.toolbar.action_folded == locked_before.action_folded && S.cfg.toolbar.fold,
          "Failed save changed the annotation toolbar");
    check(IsDlgButtonChecked(S.page[PG_TOOLBAR], PREF_TOOL_FOLD) == BST_CHECKED,
          "Failed save did not restore the fold toolbar switch");
    choose(PG_GENERAL, IDC_THEME, THEME_LIGHT);
    pump();
    check(S.cfg.theme == THEME_DARK && S.saved.theme == THEME_DARK,
          "Failed save did not restore the last saved setting");
    set_language(LG_EN);
    pump();
    check(lang_choice() == LG_ZH_CN && !S.reopen, "Failed language save changed the active language");
    if (locked != INVALID_HANDLE_VALUE) CloseHandle(locked);
    DWORD attributes = GetFileAttributesW(ini);
    check(SetFileAttributesW(ini, attributes | FILE_ATTRIBUTE_READONLY), "Could not make the test INI read-only");
    bool previous = S.cfg.open_capture;
    click(PG_GENERAL, IDC_OPEN_CAPTURE);
    pump();
    check((IsDlgButtonChecked(S.page[PG_GENERAL], IDC_OPEN_CAPTURE) == BST_CHECKED) == previous &&
          S.cfg.open_capture == previous && S.saved.open_capture == previous && config_load(&disk) && disk.open_capture == previous,
          "Clicking a read-only switch did not roll back the control and preserve the INI");
    check(SetFileAttributesW(ini, attributes), "Could not restore test INI attributes");
    DestroyWindow(window);
    pump();
    char result[96]; DWORD n;
    int length = wsprintfA(result, "%d checks, %d failures\r\n", checks, failures);
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), result, length, &n, NULL);
    return failures ? 1 : 0;
}
