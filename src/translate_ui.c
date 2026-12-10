/* Native helper windows; workers never access controls or their lifetime. */
#include "translate.h"
#include "translate_offline.h"
#include "lang.h"
#include "image.h"
#include "resource.h"
#include <windowsx.h>

#define TR_DONE (WM_APP + 70)
typedef struct Job {
    HWND window;
    HANDLE cancel;
    TrService service;
    WCHAR *text, source[32], target[32];
    TrResult result;
    bool install;
} Job;
typedef struct View {
    struct View *next;
    HWND hwnd;
    HFONT font;
    float scale;
    bool editor, loading;
    int scroll, selected;
    Job *job;
    TrService service;
} View;
static HWND hub;
static View *views;
static int jobs;
const WCHAR *const tr_codes[TR_CODES] = {L"auto", L"zh-CN", L"zh-TW", L"en", L"ja", L"ko", L"fr", L"de", L"es", L"ru"};
#define codes tr_codes
const WCHAR *tr_code_name(int i) { return i == 0 ? T(TR_AUTO) : i <= 8 ? lang_name(i - 1) : L"Русский"; }

static int dp(View *v, int n) { return (int)(n * v->scale + .5f); }
static HWND ctl(View *v, int id) { return GetDlgItem(v->hwnd, id); }
static void text_set(View *v, int id, const WCHAR *text) { SetWindowTextW(ctl(v, id), text); }
static void read_text(View *v, int id, WCHAR *out, int cap) { GetWindowTextW(ctl(v, id), out, cap); }
static WCHAR *text_get(View *v, int id)
{
    int n = GetWindowTextLengthW(ctl(v, id));
    WCHAR *s = mem_alloc(((size_t)n + 1) * sizeof(WCHAR));
    if (s) GetWindowTextW(ctl(v, id), s, n + 1);
    return s;
}
static HWND control(View *v, int id, const WCHAR *cls, const WCHAR *text, DWORD style)
{
    HWND h = CreateWindowExW(!lstrcmpW(cls, L"EDIT") ? WS_EX_CLIENTEDGE : 0, cls, text,
                            WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, v->hwnd, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)v->font, FALSE);
    return h;
}
static void button(View *v, int id, const WCHAR *text) { control(v, id, L"BUTTON", text, WS_TABSTOP | BS_PUSHBUTTON); }
static void edit(View *v, int id, bool multi, int limit)
{
    HWND h = control(v, id, L"EDIT", L"", WS_TABSTOP | (multi ? ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL : ES_AUTOHSCROLL));
    SendMessageW(h, EM_SETLIMITTEXT, limit, 0);
}
static void combo(View *v, int id) { control(v, id, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL); }
static void label(View *v, int id, const WCHAR *text) { control(v, id, L"STATIC", text, SS_LEFT); }
static void move(View *v, int id, int x, int y, int w, int h)
{
    MoveWindow(ctl(v, id), dp(v, x), dp(v, y) - v->scroll, dp(v, MAXI(1, w)), dp(v, h), TRUE);
}
static void new_font(View *v)
{
    if (v->font) DeleteObject(v->font);
    v->font = CreateFontW(-dp(v, 14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    for (HWND h = GetWindow(v->hwnd, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT)) SendMessageW(h, WM_SETFONT, (WPARAM)v->font, TRUE);
}
static void layout(View *v)
{
    RECT rc; GetClientRect(v->hwnd, &rc);
    int w = (int)(rc.right / v->scale), h = (int)(rc.bottom / v->scale);
    if (!v->editor) {
        int col = (w - 42) / 2;
        move(v, TR_LABEL, 14, 10, w - 28, 22);
        bool offline = v->service.type == TR_OFFLINE;
        move(v, TR_SERVICE, 14, 36, w - (offline ? 410 : 220), 220); move(v, TR_MANAGE, w - 194, 36, 180, 30);
        move(v, TR_OFFLINE_GET, w - 394, 36, 190, 30); ShowWindow(ctl(v, TR_OFFLINE_GET), offline ? SW_SHOW : SW_HIDE);
        move(v, TR_SOURCE, 14, 80, col - 40, 240); move(v, TR_SWAP, 14 + col - 30, 80, 60, 28);
        move(v, TR_TARGET, 28 + col + 30, 80, col - 30, 240);
        move(v, TR_LABEL + 1, 14, 119, col, 22); move(v, TR_LABEL + 2, 28 + col, 119, col, 22);
        move(v, TR_INPUT, 14, 144, col, h - 244); move(v, TR_OUTPUT, 28 + col, 144, col, h - 244);
        move(v, TR_STATUS_TEXT, 14, h - 90, w - 28, 40);
        move(v, TR_SEND, 14, h - 42, 160, 30); move(v, TR_COPY, w - 214, h - 42, 200, 30);
    } else {
        int content = dp(v, 904);
        SCROLLINFO si = {sizeof si, SIF_RANGE | SIF_PAGE | SIF_POS, 0, content - 1, (UINT)rc.bottom, v->scroll};
        SetScrollInfo(v->hwnd, SB_VERT, &si, TRUE);
        v->scroll = GetScrollPos(v->hwnd, SB_VERT);
        move(v, TR_SERVICE, 14, 12, w - 28, 220);
        int bw = (w - 52) / 4;
        int ids[] = {TR_ADD_CHAT, TR_ADD_HTTP, TR_DUPLICATE, TR_DELETE};
        for (int i = 0; i < 4; i++) move(v, ids[i], 14 + i * (bw + 8), 54, bw, 30);
        const int fields[] = {TR_NAME, TR_TYPE, TR_URL, TR_MODEL, TR_AUTH, TR_HEADER, TR_KEY, TR_TIMEOUT};
        for (int i = 0; i < COUNTOF(fields); i++) {
            move(v, TR_LABEL + i, 14, 100 + i * 40, 176, 38);
            move(v, fields[i], 198, 96 + i * 40, w - 212, fields[i] == TR_AUTH ? 200 : 30);
        }
        move(v, TR_CLEAR_KEY, 198, 418, w - 212, 28);
        move(v, TR_LABEL + 8, 14, 460, w - 28, 52);
        move(v, TR_OPTIONS, 14, 518, w - 28, 190);
        move(v, TR_LABEL + 9, 14, 720, w - 28, 44);
        move(v, TR_STATUS_TEXT, 14, 770, w - 28, 64);
        move(v, TR_SAVE, 14, 852, bw, 32); move(v, TR_DEFAULT, 22 + bw, 852, bw, 32);
        move(v, TR_TEST, 30 + bw * 2, 852, bw, 32); move(v, IDCANCEL, 38 + bw * 3, 852, bw, 32);
    }
}
static void cancel(View *v)
{
    if (v->job) { SetEvent(v->job->cancel); v->job = NULL; }
    text_set(v, v->editor ? TR_TEST : TR_SEND, v->editor ? T(TR_TEST_LABEL) : T(TR_TRANSLATE));
}
static void changed(View *v)
{
    if (v->loading || v->editor) return;
    cancel(v); text_set(v, TR_OUTPUT, L""); text_set(v, TR_STATUS_TEXT, T(TR_READY));
    EnableWindow(ctl(v, TR_COPY), FALSE);
}
static int selected_service(View *v)
{
    LRESULT i = SendMessageW(ctl(v, TR_SERVICE), CB_GETCURSEL, 0, 0);
    return i == CB_ERR ? -1 : (int)SendMessageW(ctl(v, TR_SERVICE), CB_GETITEMDATA, i, 0);
}
static void remember(View *v)
{
    int id = selected_service(v);
    int src = (int)SendMessageW(ctl(v, TR_SOURCE), CB_GETCURSEL, 0, 0);
    int dst = (int)SendMessageW(ctl(v, TR_TARGET), CB_GETCURSEL, 0, 0) + 1;
    if (id < 0 || src < 0 || dst < 1) return;
    WCHAR source[32], target[32];
    lstrcpyW(source, codes[src]); lstrcpyW(target, codes[dst]);
    if (!tr_preferences(&id, source, target, true)) text_set(v, TR_STATUS_TEXT, T(SETTINGS_SAVE_FAILED));
}
static void services(View *v, int id)
{
    v->loading = true;
    SendMessageW(ctl(v, TR_SERVICE), CB_RESETCONTENT, 0, 0);
    TrService *s = mem_alloc(sizeof *s);
    if (s) for (int k = 0; k <= TR_INDEX_ID; k++) if (tr_load(k, s)) {
        LRESULT i = SendMessageW(ctl(v, TR_SERVICE), CB_ADDSTRING, 0, (LPARAM)s->name);
        SendMessageW(ctl(v, TR_SERVICE), CB_SETITEMDATA, i, k);
        if (k == id) SendMessageW(ctl(v, TR_SERVICE), CB_SETCURSEL, i, 0);
    }
    mem_free(s); v->selected = id;
    if (!v->editor && !tr_load(id, &v->service)) { memset(&v->service, 0, sizeof v->service); v->service.id = -1; }
    v->loading = false;
}
static void editor_fill(View *v)
{
    v->loading = true;
    TrService *s = &v->service;
    text_set(v, TR_NAME, s->name); text_set(v, TR_TYPE, tr_provider_name(s->type));
    text_set(v, TR_URL, s->url); text_set(v, TR_MODEL, s->type >= TR_AZURE ? s->account : s->model); text_set(v, TR_HEADER, s->header);
    text_set(v, TR_KEY, L""); text_set(v, TR_OPTIONS, s->options);
    WCHAR number[16]; wsprintfW(number, L"%d", s->timeout); text_set(v, TR_TIMEOUT, number);
    HWND auth = ctl(v, TR_AUTH);
    SendMessageW(auth, CB_RESETCONTENT, 0, 0);
    if (s->type >= TR_AZURE && s->type <= TR_BAIDU) {
        const WCHAR *protocol = s->type == TR_AZURE ? L"Ocp-Apim-Subscription-Key" :
                                s->type == TR_YOUDAO ? L"SHA-256 (v3)" : L"MD5";
        SendMessageW(auth, CB_ADDSTRING, 0, (LPARAM)protocol);
        SendMessageW(auth, CB_SETCURSEL, 0, 0);
    } else {
        const WCHAR *methods[] = {T(TR_NO_AUTH), L"Bearer", L"Header API Key"};
        for (int i = 0; i < COUNTOF(methods); i++) SendMessageW(auth, CB_ADDSTRING, 0, (LPARAM)methods[i]);
        SendMessageW(auth, CB_SETCURSEL, s->auth, 0);
    }
    SendMessageW(ctl(v, TR_CLEAR_KEY), BM_SETCHECK, BST_UNCHECKED, 0);
    bool official = s->type >= TR_AZURE && s->type <= TR_BAIDU;
    bool custom = s->id != TR_INDEX_ID && (official || s->type == TR_CHAT || s->type == TR_HTTP);
    text_set(v, TR_LABEL + 3, official ? (s->type == TR_AZURE ? T(TR_REGION) : T(TR_APP_ID)) : T(TR_MODEL));
    int fields[] = {TR_NAME, TR_URL, TR_MODEL, TR_AUTH, TR_HEADER, TR_KEY, TR_TIMEOUT, TR_OPTIONS, TR_SAVE, TR_CLEAR_KEY};
    for (int i = 0; i < COUNTOF(fields); i++) EnableWindow(ctl(v, fields[i]), custom);
    if (official) {
        const int fixed[] = {TR_URL, TR_AUTH, TR_HEADER, TR_OPTIONS};
        for (int i = 0; i < COUNTOF(fixed); i++) EnableWindow(ctl(v, fixed[i]), FALSE);
    }
    EnableWindow(ctl(v, TR_DELETE), custom && s->id > 0);
    EnableWindow(ctl(v, TR_DUPLICATE), custom);
    EnableWindow(ctl(v, TR_DEFAULT), s->id >= 0);
    text_set(v, TR_STATUS_TEXT, s->secret[0] ? T(TR_KEY_STORED) : T(TR_READY));
    v->loading = false;
}
static void endpoint_status(View *v)
{
    if (v->service.type != TR_CHAT && v->service.type != TR_HTTP) return;
    TrService *s = mem_alloc(sizeof *s);
    if (!s) return;
    *s = v->service;
    read_text(v, TR_URL, s->url, COUNTOF(s->url));
    read_text(v, TR_OPTIONS, s->options, COUNTOF(s->options));
    Str url = {0}; tr_endpoint(s, &url);
    text_set(v, TR_STATUS_TEXT, url.p ? url.p : L"");
    str_free(&url); mem_free(s);
}
static bool editor_read(View *v, TrService *s)
{
    *s = v->service;
    if (s->type == TR_GOOGLE || s->type == TR_OFFLINE || s->id == TR_INDEX_ID) return true;
#define FIELD(field, id) read_text(v, id, s->field, COUNTOF(s->field))
    FIELD(name, TR_NAME); FIELD(url, TR_URL); if (s->type >= TR_AZURE) { FIELD(account, TR_MODEL); } else { FIELD(model, TR_MODEL); } FIELD(header, TR_HEADER); FIELD(options, TR_OPTIONS);
#undef FIELD
    s->auth = (int)SendMessageW(ctl(v, TR_AUTH), CB_GETCURSEL, 0, 0);
    BOOL valid; s->timeout = GetDlgItemInt(v->hwnd, TR_TIMEOUT, &valid, FALSE);
    if (!valid || !tr_validate(s)) { text_set(v, TR_STATUS_TEXT, T(TR_CONFIG_ERROR)); return false; }
    WCHAR *key = text_get(v, TR_KEY); if (!key) return false;
    bool ok = true;
    if (*key || SendMessageW(ctl(v, TR_CLEAR_KEY), BM_GETCHECK, 0, 0) == BST_CHECKED) ok = tr_set_secret(s, key);
    SecureZeroMemory(key, (lstrlenW(key) + 1) * sizeof(WCHAR)); mem_free(key);
    if (!ok) text_set(v, TR_STATUS_TEXT, T(TR_KEY_ERROR));
    return ok;
}
static DWORD WINAPI worker(void *arg)
{
    Job *j = arg;
    if (j->install) tr_offline_install(j->source, j->target, j->cancel, &j->result);
    else tr_run(&j->service, j->text, j->source, j->target, j->cancel, &j->result);
    PostMessageW(hub, TR_DONE, 0, (LPARAM)j);
    return 0;
}
static void start_request(View *v, bool install)
{
    if (v->job) { cancel(v); text_set(v, TR_STATUS_TEXT, T(TR_CANCELLED)); return; }
    Job *j = mem_alloc(sizeof *j); if (!j) return;
    j->install = install;
    bool ok = v->editor ? editor_read(v, &j->service) : tr_load(selected_service(v), &j->service);
    if (!ok) { text_set(v, TR_STATUS_TEXT, T(TR_CONFIG_ERROR)); mem_free(j); return; }
    if (!v->editor && memcmp(&j->service, &v->service, sizeof j->service)) {
        services(v, selected_service(v)); changed(v);
        text_set(v, TR_STATUS_TEXT, T(TR_CONFIG_CHANGED)); mem_free(j); return;
    }
    j->text = v->editor ? wcs_dup(L"Hello, world!", -1) : text_get(v, TR_INPUT);
    if (v->editor) lstrcpyW(j->source, L"en"), lstrcpyW(j->target, L"zh-CN");
    else {
        int source = (int)SendMessageW(ctl(v, TR_SOURCE), CB_GETCURSEL, 0, 0);
        int target = (int)SendMessageW(ctl(v, TR_TARGET), CB_GETCURSEL, 0, 0) + 1;
        if (source < 0 || source >= COUNTOF(codes) || target < 1 || target >= COUNTOF(codes)) ok = false;
        else {
            lstrcpyW(j->source, codes[source]); lstrcpyW(j->target, codes[target]);
            int id = selected_service(v);
            if (!tr_preferences(&id, j->source, j->target, true)) text_set(v, TR_STATUS_TEXT, T(SETTINGS_SAVE_FAILED));
        }
    }
    j->window = v->hwnd; j->cancel = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!ok || !j->text || !j->cancel) {
        if (j->cancel) CloseHandle(j->cancel);
        mem_free(j->text); mem_free(j); return;
    }
    HANDLE t = CreateThread(NULL, 0, worker, j, 0, NULL);
    if (!t) { CloseHandle(j->cancel); mem_free(j->text); mem_free(j); text_set(v, TR_STATUS_TEXT, T(TR_NETWORK)); return; }
    CloseHandle(t); jobs++; v->job = j;
    if (!v->editor) {
        text_set(v, TR_OUTPUT, L"");
        EnableWindow(ctl(v, TR_COPY), FALSE);
    }
    text_set(v, TR_STATUS_TEXT, install ? T(TR_OFFLINE_INSTALLING) : T(TR_WORKING)); text_set(v, v->editor ? TR_TEST : TR_SEND, T(TR_CANCEL));
}
static void start(View *v) { start_request(v, false); }
static LRESULT CALLBACK hub_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == TR_DONE) {
        Job *j = (Job *)lp;
        View *v = NULL;
        for (View *p = views; p; p = p->next) if (p->hwnd == j->window && p->job == j) { v = p; break; }
        if (v) {
            v->job = NULL;
            text_set(v, v->editor ? TR_TEST : TR_SEND, v->editor ? T(TR_TEST_LABEL) : T(TR_TRANSLATE));
            Str status = {0};
            if (j->install && j->result.code == TR_OK) {
                str_add(&status, T(TR_OFFLINE_INSTALLED));
            } else if (j->result.code == TR_OK || j->result.code == TR_LAYOUT) {
                str_add(&status, j->result.code == TR_LAYOUT ? T(TR_PIC_LAYOUT) : T(TR_SUCCESS)); str_add(&status, L" · "); str_add_ms(&status, j->result.ms); str_add(&status, L" ms");
                if (v->editor) { str_add(&status, L"\r\n"); str_addn(&status, j->result.text.p, MINI(120, j->result.text.n)); }
                else { text_set(v, TR_OUTPUT, j->result.text.p); EnableWindow(ctl(v, TR_COPY), TRUE); }
            } else {
                str_add(&status, tr_error(j->result.code));
                if (j->result.status) str_addf(&status, L" (HTTP %u)", j->result.status);
                else if (j->result.error) str_addf(&status, L" (%u)", j->result.error);
            }
            text_set(v, TR_STATUS_TEXT, status.p ? status.p : L""); str_free(&status);
        }
        str_free(&j->result.text); mem_free(j->text); CloseHandle(j->cancel); mem_free(j); jobs--;
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static void editor_command(View *v, int id)
{
    if (id == TR_TEST) { start(v); return; }
    if (id == TR_CLEAR_KEY) { cancel(v); text_set(v, TR_STATUS_TEXT, T(TR_READY)); return; }
    if (id == IDCANCEL) { DestroyWindow(v->hwnd); return; }
    if (id == TR_ADD_CHAT || id == TR_ADD_HTTP) {
        int type = TR_CHAT;
        if (id == TR_ADD_HTTP) {
            HMENU menu = CreatePopupMenu();
            if (!menu) return;
            int types[] = {TR_HTTP, TR_AZURE, TR_YOUDAO, TR_BAIDU};
            for (int i = 0; i < COUNTOF(types); i++) AppendMenuW(menu, MF_STRING, types[i], tr_provider_name(types[i]));
            RECT at; GetWindowRect(ctl(v, id), &at);
            type = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, at.left, at.bottom, 0, v->hwnd, NULL);
            DestroyMenu(menu);
            if (!type) return;
        }
        cancel(v); tr_defaults(&v->service, type);
        SendMessageW(ctl(v, TR_SERVICE), CB_SETCURSEL, -1, 0); editor_fill(v);
    } else if (id == TR_DUPLICATE) {
        if (!editor_read(v, &v->service)) return;
        cancel(v); v->service.id = -1; v->service.secret[0] = 0;
        SendMessageW(ctl(v, TR_SERVICE), CB_SETCURSEL, -1, 0); editor_fill(v);
    } else if (id == TR_SAVE) {
        TrService *s = mem_alloc(sizeof *s); if (!s) return;
        if (editor_read(v, s)) {
            if (tr_save(s)) { cancel(v); v->service = *s; services(v, s->id); editor_fill(v); text_set(v, TR_STATUS_TEXT, T(P_SAVED)); }
            else text_set(v, TR_STATUS_TEXT, T(SETTINGS_SAVE_FAILED));
        }
        mem_free(s);
    } else if (id == TR_DELETE && v->service.id > 0) {
        if (MessageBoxW(v->hwnd, T(TR_DELETE_CONFIRM), T(TR_SERVICES_LABEL), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
        if (tr_delete(v->service.id)) { cancel(v); services(v, 0); tr_load(0, &v->service); editor_fill(v); }
        else text_set(v, TR_STATUS_TEXT, T(SETTINGS_SAVE_FAILED));
    } else if (id == TR_DEFAULT && v->service.id >= 0) {
        WCHAR src[32], dst[32]; int chosen;
        tr_preferences(&chosen, src, dst, false); chosen = v->service.id;
        text_set(v, TR_STATUS_TEXT, tr_preferences(&chosen, src, dst, true) ? T(P_SAVED) : T(SETTINGS_SAVE_FAILED));
    }
}
static LRESULT CALLBACK view_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    View *v = (View *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_NCCREATE) { v = ((CREATESTRUCTW *)lp)->lpCreateParams; v->hwnd = h; SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)v); }
    if (!v) return DefWindowProcW(h, m, wp, lp);
    switch (m) {
    case WM_SIZE: layout(v); return 0;
    case WM_DPICHANGED:
        v->scale = HIWORD(wp) / 96.f; v->scroll = 0; new_font(v);
        RECT *r = (RECT *)lp; SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        layout(v); return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lp)->ptMinTrackSize.x = dp(v, 640);
        ((MINMAXINFO *)lp)->ptMinTrackSize.y = dp(v, v->editor ? 360 : 410); return 0;
    case WM_VSCROLL:
    case WM_MOUSEWHEEL:
        if (v->editor) {
            SCROLLINFO si = {sizeof si, SIF_ALL}; GetScrollInfo(h, SB_VERT, &si);
            int n = si.nPos;
            if (m == WM_MOUSEWHEEL) n -= GET_WHEEL_DELTA_WPARAM(wp) * dp(v, 72) / WHEEL_DELTA;
            else switch (LOWORD(wp)) {
                case SB_LINEUP: n -= dp(v, 32); break; case SB_LINEDOWN: n += dp(v, 32); break;
                case SB_PAGEUP: n -= si.nPage; break; case SB_PAGEDOWN: n += si.nPage; break;
                case SB_THUMBTRACK: n = si.nTrackPos; break;
            }
            v->scroll = CLAMPI(n, 0, MAXI(0, si.nMax - (int)si.nPage + 1)); layout(v);
        }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp), notification = HIWORD(wp);
        if (v->loading) return 0;
        if (id == TR_SERVICE && notification == CBN_SELCHANGE) {
            cancel(v);
            if (v->editor) { if (tr_load(selected_service(v), &v->service)) editor_fill(v); }
            else { tr_load(selected_service(v), &v->service); changed(v);
                text_set(v, TR_LABEL, v->service.type == TR_OFFLINE ? T(TR_OFFLINE_NOTICE) : T(TR_SERVICE_NOTICE)); layout(v); }
        } else if (!v->editor && ((id == TR_INPUT && notification == EN_CHANGE) ||
                   ((id == TR_SOURCE || id == TR_TARGET) && notification == CBN_SELCHANGE))) changed(v);
        else if (v->editor && (notification == EN_CHANGE || (id == TR_AUTH && notification == CBN_SELCHANGE))) {
            cancel(v); text_set(v, TR_STATUS_TEXT, T(TR_READY));
            if (id == TR_URL || id == TR_OPTIONS) endpoint_status(v);
        }
        else if (notification == BN_CLICKED) {
            if (v->editor) { editor_command(v, id); return 0; }
            else if (id == TR_SEND) start(v);
            else if (id == TR_OFFLINE_GET) start_request(v, true);
            else if (id == TR_MANAGE) {
                cancel(v); translate_manage(h);
                /* OCR may replace its selection while the nested editor loop is running. */
                if ((View *)GetWindowLongPtrW(h, GWLP_USERDATA) != v) return 0;
                int selected; WCHAR src[32], dst[32]; tr_preferences(&selected, src, dst, false); services(v, selected); changed(v);
                text_set(v, TR_LABEL, v->service.type == TR_OFFLINE ? T(TR_OFFLINE_NOTICE) : T(TR_SERVICE_NOTICE)); layout(v);
            } else if (id == TR_COPY) {
                WCHAR *text = text_get(v, TR_OUTPUT);
                if (text && !clip_put_text(h, text)) text_set(v, TR_STATUS_TEXT, T(COPY_FAILED));
                mem_free(text);
            } else if (id == TR_SWAP) {
                int src = (int)SendMessageW(ctl(v, TR_SOURCE), CB_GETCURSEL, 0, 0);
                int dst = (int)SendMessageW(ctl(v, TR_TARGET), CB_GETCURSEL, 0, 0);
                if (src > 0) { SendMessageW(ctl(v, TR_SOURCE), CB_SETCURSEL, dst + 1, 0); SendMessageW(ctl(v, TR_TARGET), CB_SETCURSEL, src - 1, 0); changed(v); }
            } else if (id == IDCANCEL) { DestroyWindow(h); return 0; }
        }
        if (!v->editor && (((id == TR_SERVICE || id == TR_SOURCE || id == TR_TARGET) && notification == CBN_SELCHANGE) ||
                           (id == TR_SWAP && notification == BN_CLICKED))) remember(v);
        return 0;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: {
        cancel(v);
        View **p = &views; while (*p && *p != v) p = &(*p)->next; if (*p) *p = v->next;
        if (v->font) DeleteObject(v->font);
        SetWindowLongPtrW(h, GWLP_USERDATA, 0); mem_free(v); return 0;
    }
    }
    return DefWindowProcW(h, m, wp, lp);
}
static View *create_view(HWND owner, bool editor)
{
    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSW wc = {0}; wc.hInstance = inst; wc.lpfnWndProc = hub_proc; wc.lpszClassName = L"CapGo.translate.hub";
    RegisterClassW(&wc);
    if (!hub) hub = CreateWindowExW(0, wc.lpszClassName, NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, inst, NULL);
    if (!hub) return NULL;
    wc.lpfnWndProc = view_proc; wc.lpszClassName = TRANSLATE_CLASS; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW); RegisterClassW(&wc);
    View *v = mem_alloc(sizeof *v); if (!v) return NULL;
    v->editor = editor;
    POINT pt; GetCursorPos(&pt); v->scale = dpi_scale_at(pt);
    MONITORINFO mi = {sizeof mi}; GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    int width = MINI(dp(v, 840), mi.rcWork.right - mi.rcWork.left);
    int height = MINI(dp(v, editor ? 960 : 580), mi.rcWork.bottom - mi.rcWork.top);
    HWND h = CreateWindowExW(WS_EX_CONTROLPARENT, wc.lpszClassName, editor ? T(TR_SERVICES_LABEL) : T(TR_TRANSLATE),
                             WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | (editor ? WS_VSCROLL : 0),
                             mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - width) / 2,
                             mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - height) / 2,
                             width, height, owner, NULL, inst, v);
    if (!h) { mem_free(v); return NULL; }
    v->next = views; views = v; new_font(v); v->loading = true;
    combo(v, TR_SERVICE); label(v, TR_STATUS_TEXT, L"");
    if (!editor) {
        label(v, TR_LABEL, T(TR_SERVICE_NOTICE)); label(v, TR_LABEL + 1, T(TR_ORIGINAL)); label(v, TR_LABEL + 2, T(TR_RESULT));
        button(v, TR_MANAGE, T(TR_SERVICES_LABEL)); combo(v, TR_SOURCE); combo(v, TR_TARGET); button(v, TR_SWAP, L"⇄");
        for (int i = 0; i < COUNTOF(codes); i++) {
            const WCHAR *name = tr_code_name(i);
            SendMessageW(ctl(v, TR_SOURCE), CB_ADDSTRING, 0, (LPARAM)name);
            if (i) SendMessageW(ctl(v, TR_TARGET), CB_ADDSTRING, 0, (LPARAM)name);
        }
        /* Let the request boundary report oversize text instead of silently truncating a paste. */
        edit(v, TR_INPUT, true, 1024 * 1024); edit(v, TR_OUTPUT, true, 2 * 1024 * 1024);
        SendMessageW(ctl(v, TR_OUTPUT), EM_SETREADONLY, TRUE, 0);
        button(v, TR_OFFLINE_GET, T(TR_OFFLINE_GET));
        button(v, TR_SEND, T(TR_TRANSLATE)); button(v, TR_COPY, T(TR_COPY_RESULT)); EnableWindow(ctl(v, TR_COPY), FALSE);
    } else {
        button(v, TR_ADD_CHAT, T(TR_ADD_CHAT)); button(v, TR_ADD_HTTP, T(TR_ADD_PROVIDER)); button(v, TR_DUPLICATE, T(TR_DUPLICATE)); button(v, TR_DELETE, T(TR_DELETE));
        const int names[] = {S_TR_NAME, S_TR_TYPE, S_TR_URL, S_TR_MODEL, S_TR_AUTH, S_TR_HEADER, S_TR_KEY, S_TR_TIMEOUT};
        const int fields[] = {TR_NAME, TR_TYPE, TR_URL, TR_MODEL, TR_AUTH, TR_HEADER, TR_KEY, TR_TIMEOUT};
        const int limits[] = {95, 0, 2047, 127, 0, 127, 512, 3};
        for (int i = 0; i < COUNTOF(names); i++) {
            label(v, TR_LABEL + i, g_tr[names[i]]);
            if (fields[i] == TR_AUTH) combo(v, fields[i]); else edit(v, fields[i], false, limits[i]);
        }
        SendMessageW(ctl(v, TR_TYPE), EM_SETREADONLY, TRUE, 0); SendMessageW(ctl(v, TR_KEY), EM_SETPASSWORDCHAR, 0x25cf, 0);
        control(v, TR_CLEAR_KEY, L"BUTTON", T(TR_CLEAR_KEY), WS_TABSTOP | BS_AUTOCHECKBOX);
        label(v, TR_LABEL + 8, T(TR_OPTIONS_HINT)); edit(v, TR_OPTIONS, true, 8191);
        label(v, TR_LABEL + 9, T(TR_TEST_HINT));
        button(v, TR_SAVE, T(TR_SAVE)); button(v, TR_DEFAULT, T(TR_DEFAULT)); button(v, TR_TEST, T(TR_TEST_LABEL)); button(v, IDCANCEL, T(TR_CLOSE));
    }
    int id; WCHAR source[32], target[32]; tr_preferences(&id, source, target, false); services(v, id);
    if (editor) { if (!tr_load(id, &v->service)) tr_defaults(&v->service, TR_CHAT); editor_fill(v); }
    else {
        SendMessageW(ctl(v, TR_SOURCE), CB_SETCURSEL, 0, 0); SendMessageW(ctl(v, TR_TARGET), CB_SETCURSEL, 0, 0);
        for (int i = 0; i < COUNTOF(codes); i++) {
            if (arg_eq(codes[i], source)) SendMessageW(ctl(v, TR_SOURCE), CB_SETCURSEL, i, 0);
            if (i && arg_eq(codes[i], target)) SendMessageW(ctl(v, TR_TARGET), CB_SETCURSEL, i - 1, 0);
        }
    }
    if (!editor) text_set(v, TR_LABEL, v->service.type == TR_OFFLINE ? T(TR_OFFLINE_NOTICE) : T(TR_SERVICE_NOTICE));
    v->loading = false; layout(v); ShowWindow(h, SW_SHOWNORMAL); SetForegroundWindow(h);
    return v;
}
HWND translate_window(HWND owner, const WCHAR *text)
{
    View *v = create_view(owner, false); if (!v) return NULL;
    text_set(v, TR_INPUT, text ? text : L""); SetFocus(ctl(v, TR_INPUT)); return v->hwnd;
}
HWND translate_text(HWND owner, const WCHAR *text)
{
    HWND window = translate_window(owner, text);
    if (window) start((View *)GetWindowLongPtrW(window, GWLP_USERDATA));
    return window;
}
bool translate_busy(void) { return views || jobs; }
bool translate_message(MSG *m)
{
    for (View *v = views; v; v = v->next) if (m->hwnd == v->hwnd || IsChild(v->hwnd, m->hwnd)) {
        if (m->message == WM_KEYDOWN && GetKeyState(VK_CONTROL) < 0) {
            if (m->wParam == 'A') {
                WCHAR cls[20]; GetClassNameW(m->hwnd, cls, COUNTOF(cls));
                if (arg_eq(cls, L"Edit")) { SendMessageW(m->hwnd, EM_SETSEL, 0, -1); return true; }
            }
            if (m->wParam == VK_RETURN) { start(v); return true; }
        }
        HWND window = v->hwnd;
        bool handled = IsDialogMessageW(window, m) != 0;
        v = IsWindow(window) ? (View *)GetWindowLongPtrW(window, GWLP_USERDATA) : NULL;
        if (handled && v && v->editor) {
            HWND focus = GetFocus();
            if (focus && IsChild(window, focus)) {
                RECT r, client; GetWindowRect(focus, &r); MapWindowPoints(NULL, window, (POINT *)&r, 2);
                GetClientRect(window, &client);
                int shift = r.top < dp(v, 8) ? r.top - dp(v, 8) : r.bottom > client.bottom - dp(v, 8) ? r.bottom - client.bottom + dp(v, 8) : 0;
                if (shift) { v->scroll = MAXI(0, v->scroll + shift); layout(v); }
            }
        }
        return handled;
    }
    return false;
}
void translate_manage(HWND owner)
{
    View *v = create_view(owner, true); if (!v) return;
    HWND h = v->hwnd; if (owner) EnableWindow(owner, FALSE);
    MSG msg;
    while (IsWindow(h) && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (translate_message(&msg)) continue;
        TranslateMessage(&msg); DispatchMessageW(&msg);
    }
    if (owner && IsWindow(owner)) { EnableWindow(owner, TRUE); SetForegroundWindow(owner); }
}
bool translate_launch(bool clipboard)
{
    WCHAR exe[MAX_PATH]; if (!GetModuleFileNameW(NULL, exe, COUNTOF(exe))) return false;
    Str cmd = {0}; str_add_quoted(&cmd, exe); str_add(&cmd, clipboard ? L" --translate --clipboard" : L" --translate");
    STARTUPINFOW si = {sizeof si}; PROCESS_INFORMATION pi;
    bool ok = CreateProcessW(exe, cmd.p, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi) != 0;
    if (ok) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    str_free(&cmd); return ok;
}
int translate_main(HINSTANCE inst, bool clipboard)
{
    Str text = {0};
    int code = clipboard ? tr_clipboard(&text) : EXIT_OK;
    HWND window = clipboard && code == EXIT_OK ? translate_text(NULL, text.p) : translate_window(NULL, NULL);
    str_free(&text);
    if (!window) return EXIT_FAIL;
    if (clipboard && code != EXIT_OK)
        SetDlgItemTextW(window, TR_STATUS_TEXT, code == EXIT_USAGE ? T(TR_LIMIT) : T(TR_CLIP_EMPTY));
    MSG msg;
    while (translate_busy() && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (translate_message(&msg)) continue;
        TranslateMessage(&msg); DispatchMessageW(&msg);
    }
    return EXIT_OK;
}
