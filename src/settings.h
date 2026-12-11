/* Preferences window. Runs as `CapGo.exe --settings` so its DLLs (comctl32,
 * COM, shell) never load into the background process. */
#pragma once
#include "config.h"

/* Window properties that mark the two dialogs for ipc_find_dialog. */
#define SETTINGS_MARK L"CapGo.settings"
#define SHORTCUTS_MARK L"CapGo.shortcuts"

/* Private scalar message to the daemon. Query and reload return the two-bit registration
 * states in HK_* order, starting with HK_CAPTURE in the low bits. */
#define WM_APP_PREFERENCES (WM_APP + 9)
enum {
    SETTINGS_QUERY_KEYS,
    SETTINGS_RELOAD,
    SETTINGS_RELEASE_KEYS,
    SETTINGS_TOOLBAR,
    SETTINGS_TOOLBAR_ACTIONS,
    SETTINGS_TOOLBAR_MORE,
    SETTINGS_TOOLBAR_KEY
};
/* A switch notification carries its control ID and checked state. */
bool settings_read_toolbar(ToolbarLayout *layout, uint64_t packed);
bool settings_read_toolbar_actions(ToolbarLayout *layout, uint64_t packed);
bool settings_read_toolbar_more(ToolbarLayout *layout, uint64_t packed);
bool settings_set_switch(Config *cfg, int id, bool on);

int settings_main(HINSTANCE inst, const WCHAR *page); /* `CapGo.exe --settings [update|ocr|translate|...]` */
/* main.c, in the background program: open that window; page: NULL, "update" or "ocr". */
bool settings_open(const WCHAR *page);
void settings_translate_manage(HWND owner); /* modal themed Translation Services manager */
int shortcuts_main(HINSTANCE inst); /* `CapGo.exe --shortcuts`: the short shortcut list */
