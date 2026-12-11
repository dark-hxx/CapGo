/* Every page is a column laid out as System Settings arranges a pane: a title, small
 * headings on the canvas, and rounded cards whose rows hold a label on the left and
 * its control on the right, a hairline between rows. Children and their input state
 * survive navigation. Coordinates are 96-DPI units apart from measured text. */
enum { ROW_TITLE, ROW_HEAD, ROW_TEXT, ROW_ACTION, ROW_CHECK, ROW_RADIO, ROW_EDIT, ROW_EDIT_PASS, ROW_EDIT_MULTI, ROW_COMBO, ROW_KEY, ROW_PROGRESS, ROW_TOOL_LIST, ROW_TOOL_PREVIEW, ROW_TOOL_TABS, ROW_TR_LIST };
_Static_assert(P_GLOBAL_LABEL + HK_COUNT < P_SAVE_LABEL, "global shortcut label IDs");
static const int global_labels[HK_COUNT] = {
    [HK_CAPTURE] = S_H_CAPTURE, [HK_COPY] = S_H_COPY,    [HK_QUICK] = S_H_QUICK,   [HK_PIN] = S_H_PIN,
    [HK_TOGGLE] = S_H_TOGGLE,   [HK_PICK] = S_H_PICK,    [HK_RECORD] = S_H_RECORD, [HK_OCR] = S_H_OCR,
    [HK_OCRCOPY] = S_H_OCRCOPY, [HK_TRANSLATE] = S_TR_TRANSLATE,
    [HK_TRANSLATE_CLIP] = S_TR_CLIPBOARD, [HK_TRANSLATE_CAPTURE] = S_TR_CAPTURE,
    [HK_SHELF_TOGGLE] = S_H_SHELF_TOGGLE, [HK_SHELF_ADD] = S_H_SHELF_ADD};

/* What a page paints beneath its controls, in page coordinates: made again with its layout. */
#define DECK_CARDS 12
#define DECK_LINES 40
#define DECK_WELLS 12
typedef struct {
    RECT r;
    int id;
    int icon;      /* 0 = none, else (IC_* + 1) leading icon inside well */
    bool readonly; /* read-only display well */
} DeckWell;
static struct {
    int cards, lines, wells;
    RECT card[DECK_CARDS], line[DECK_LINES];
    DeckWell well[DECK_WELLS];
    RECT icon; /* About: the program's icon */
} deck[PG_COUNT];

typedef struct {
    HWND page;
    int which;
    int left, width; /* the column */
    int x, w;        /* where rows put their content: the column, or inside a card */
    int y, serial, top, rows;
    bool create, card, center;
    HDC measure_dc;
} Flow;
static HWND widget(Flow *f, int id, int kind, const WCHAR *text, int x, int y, int width, int height)
{
    HWND h = GetDlgItem(f->page, id);
    bool fresh = !h && (f->create || f->which == PG_TRANSLATE);
    int outer_height = height + (kind == ROW_COMBO ? dip(f->page, 220) : 0);
    if (fresh) {
        const WCHAR *cls = L"Static";
        DWORD flags = WS_CHILD | WS_VISIBLE;
        switch (kind) {
        case ROW_ACTION:
        case ROW_CHECK:
        case ROW_RADIO:
            cls = L"Button";
            flags |= WS_TABSTOP | (kind == ROW_ACTION  ? BS_OWNERDRAW
                                   : kind == ROW_RADIO ? BS_AUTORADIOBUTTON
                                                       : BS_AUTOCHECKBOX | WS_CLIPSIBLINGS);
            break;
        case ROW_EDIT:
            cls = L"Edit";
            flags |= WS_TABSTOP | ES_AUTOHSCROLL;
            break;
        case ROW_EDIT_PASS:
            cls = L"Edit";
            flags |= WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD;
            break;
        case ROW_EDIT_MULTI:
            cls = L"Edit";
            flags |= WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL;
            break;
        case ROW_COMBO:
            cls = L"ComboBox";
            flags |= WS_TABSTOP | WS_CLIPCHILDREN | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL;
            break;
        case ROW_KEY:
            cls = L"CapGo.hotkey";
            flags |= WS_TABSTOP;
            break;
        case ROW_PROGRESS:
            cls = PROGRESS_CLASSW;
            break;
        case ROW_TOOL_LIST:
            cls = L"CapGo.toollist";
            flags |= WS_TABSTOP;
            break;
        case ROW_TOOL_PREVIEW:
            cls = L"CapGo.toolpreview";
            break;
        case ROW_TOOL_TABS:
            cls = L"CapGo.tooltabs";
            flags |= WS_TABSTOP;
            break;
        case ROW_TR_LIST:
            cls = L"CapGo.trlist";
            flags |= WS_TABSTOP;
            break;
        default:
            flags |= SS_NOPREFIX | (f->center ? SS_CENTER : 0);
            if (id == IDC_INI_PATH || id == IDC_SAVE_LABEL || id == PREF_AGENT_PATH || id == PREF_TR_URL_RO ||
                id == PREF_TR_ENDPOINT)
                flags |= SS_PATHELLIPSIS | SS_NOTIFY;
            break;
        }
        h = CreateWindowExW(0, cls, text, flags, x, y, MAXI(1, width), outer_height, f->page, (HMENU)(INT_PTR)id,
                            S.inst, NULL);
        if (h && S.subclass) {
            S.subclass(h, scroll_control, 1, kind != ROW_COMBO && kind != ROW_PROGRESS && kind != ROW_EDIT_MULTI);
            if (kind == ROW_COMBO) {
                S.subclass(h, pref_combo_proc, 3, 0);
                HWND cover = CreateWindowW(L"Static", NULL, WS_CHILD | WS_VISIBLE | WS_DISABLED,
                                           0, 0, 0, 0, h, (HMENU)PREF_COMBO_COVER, S.inst, NULL);
                if (cover) {
                    if (S.subclass(cover, combo_cover_proc, 4, 0))
                        fit_combo_cover(h, cover);
                    else
                        DestroyWindow(cover);
                }
            }
            if (kind == ROW_CHECK || kind == ROW_RADIO || kind == ROW_ACTION)
                S.subclass(h, pref_button_proc, 2, 0);
            if (kind == ROW_PROGRESS)
                S.subclass(h, pref_progress_proc, 5, 0);
            if (kind == ROW_EDIT || kind == ROW_EDIT_PASS || kind == ROW_EDIT_MULTI)
                S.subclass(h, pref_edit_proc, 6, (id == IDC_SAVE_DIR || id == IDC_REC_DIR) ? 1 : 0);
        }
        if (kind == ROW_EDIT || kind == ROW_EDIT_PASS || kind == ROW_EDIT_MULTI) {
            int limit = id == PREF_APPS_EDIT ? 255
                      : id == TR_NAME        ? 95
                      : id == TR_URL         ? 2047
                      : id == TR_MODEL       ? 127
                      : id == TR_HEADER      ? 127
                      : id == TR_KEY         ? 511
                      : id == TR_TIMEOUT     ? 3
                      : id == TR_OPTIONS     ? 8191
                                             : MAX_PATH - 1;
            SendMessageW(h, EM_SETLIMITTEXT, limit, 0);
            if (kind == ROW_EDIT_PASS)
                SendMessageW(h, EM_SETPASSWORDCHAR, 0x25CF, 0);
        }
    }
    if (!h)
        return NULL;
    SendMessageW(h, WM_SETFONT,
                 (WPARAM)(kind == ROW_TITLE  ? style.title
                          : kind == ROW_HEAD ? style.heading
                          : (kind == ROW_EDIT_MULTI && style.mono) ? style.mono
                                             : style.body),
                 FALSE);
    if (kind == ROW_EDIT || kind == ROW_EDIT_PASS || kind == ROW_EDIT_MULTI)
        SendMessageW(h, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(0, 0));
    if (kind == ROW_COMBO) {
        SendMessageW(h, CB_SETITEMHEIGHT, 0, dip(h, 28));
        SendMessageW(h, CB_SETITEMHEIGHT, (WPARAM)-1, MAXI(dip(h, 20), height - 6));
    }
    if (!fresh)
        SetWindowPos(h, NULL, x, y, MAXI(1, width), outer_height, SWP_NOZORDER | SWP_NOACTIVATE);
    return h;
}
static void look(HWND h, int value)
{
    if (h)
        SetWindowLongPtrW(h, GWLP_USERDATA, value);
}
static int measured(Flow *f, const WCHAR *text, int width, HFONT font)
{
    if (!text || !*text)
        return dip(f->page, 19);
    HDC dc = f->measure_dc ? f->measure_dc : GetDC(f->page);
    HGDIOBJ old = SelectObject(dc, font);
    RECT r = {0, 0, MAXI(1, width), 0};
    DrawTextW(dc, text, -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
    SelectObject(dc, old);
    if (!f->measure_dc)
        ReleaseDC(f->page, dc);
    return r.bottom;
}
static int text_width(Flow *f, const WCHAR *text, HFONT font)
{
    SIZE extent = {0};
    HGDIOBJ old = SelectObject(f->measure_dc, font);
    bool ok = GetTextExtentPoint32W(f->measure_dc, text, lstrlenW(text), &extent);
    SelectObject(f->measure_dc, old);
    return ok ? extent.cx : f->w;
}
static int action_width(Flow *f, const WCHAR *label)
{
    int w = text_width(f, label, style.body);
    if (style.nav_sel)
        w = MAXI(w, text_width(f, label, style.nav_sel));
    return MINI(f->w, MAXI(dip(f->page, 72), w + dip(f->page, 28)));
}
static void sync_text(HWND h, const WCHAR *text)
{
    if (!h || !text)
        return;
    WCHAR cur[256];
    int n = GetWindowTextW(h, cur, COUNTOF(cur));
    if (n < COUNTOF(cur) - 1 && !lstrcmpW(cur, text))
        return;
    SetWindowTextW(h, text);
}

/* ---- cards and their rows ---- */

static void card_open(Flow *f)
{
    int inset = dip(f->page, 16);
    f->card = true;
    f->rows = 0;
    f->top = f->y;
    f->y += 1; /* rows paint their own ground: keep them off the border */
    f->x = f->left + inset;
    f->w = MAXI(1, f->width - 2 * inset);
}
static void card_close(Flow *f)
{
    f->y += 1;
    if (f->card && f->y > f->top + 2 && deck[f->which].cards < DECK_CARDS)
        deck[f->which].card[deck[f->which].cards++] = (RECT){f->left, f->top, f->left + f->width, f->y};
    f->card = false;
    f->x = f->left;
    f->w = f->width;
    f->y += dip(f->page, 14);
}
/* The top of the next row; a hairline above every row but a card's first. */
static int row(Flow *f)
{
    if (f->card && f->rows++) {
        if (deck[f->which].lines < DECK_LINES)
            deck[f->which].line[deck[f->which].lines++] = (RECT){f->x, f->y, f->x + f->w, f->y + 1};
        f->y += 1;
    }
    return f->y;
}
/* A static centered in a row of height h, with room below for a longer text later. */
static HWND text_at(Flow *f, int id, int kind, const WCHAR *text, int x, int w, int y, int h, int lines)
{
    int pad = dip(f->page, 9);
    int top = y + MAXI(pad, (h - lines) / 2);
    return widget(f, id, kind, text, x, top, w, MAXI(lines + 1, y + h - pad - top));
}
/* Measure the same localized label and font we paint. Keep a separate hit target for
 * the help icon so requesting help cannot change the setting. */
static void line_text_help(Flow *f, int id, const WCHAR *text, int minimum, int hint)
{
    HWND p = f->page;
    int side = dip(p, 22), gap = dip(p, 4), y = row(f);
    int width = MAXI(1, MINI(text_width(f, text, style.body) + 1, f->w - side - gap));
    int lines = measured(f, text, width, style.body), h = MAXI(dip(p, minimum), lines + dip(p, 20));
    text_at(f, id, ROW_TEXT, text, f->x, width, y, h, lines);
    widget(f, PREF_HELP + hint, ROW_ACTION, g_tr[hint], f->x + width + gap, y + (h - side) / 2, side, side);
    f->y += h;
}
static void line_switch(Flow *f, int id, const WCHAR *label, int hint)
{
    HWND p = f->page;
    int y = row(f), side = dip(p, 22), avail = MAXI(1, f->w - dip(p, 52));
    int width = hint ? MAXI(1, MINI(text_width(f, label, style.body) + 1, avail - side - dip(p, 4))) : avail;
    int h = MAXI(dip(p, 44), measured(f, label, width, style.body) + dip(p, 18));
    HWND c = widget(f, id, ROW_CHECK, label, f->x, y, f->w + dip(p, 3), h); /* past the edge: the focus ring's room */
    look(c, LOOK_PLAIN);
    if (hint) {
        HWND help = widget(f, PREF_HELP + hint, ROW_ACTION, g_tr[hint], f->x + width + dip(p, 4), y + (h - side) / 2,
                           side, side);
        if (c) {
            SetPropW(c, kTextWidth, (HANDLE)(INT_PTR)width);
            if (help) /* the help icon lies over the row: above it, so it gets its clicks */
                SetWindowPos(c, help, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
    }
    f->y += h;
}
static void line_chip_icon(Flow *f, int id, int icon, const WCHAR *label)
{
    HWND p = f->page;
    WCHAR done_txt[48], todo_txt[48];
    skill_chip_labels(done_txt, COUNTOF(done_txt), todo_txt, COUNTOF(todo_txt));
    HFONT cf = style.small_sel ? style.small_sel : style.body;
    int dw = text_width(f, done_txt, cf) + dip(p, 14) + dip(p, 18);
    int tw = text_width(f, todo_txt, cf) + dip(p, 18);
    int chip_reserve = MINI(MAXI(dip(p, 64), MAXI(dw, tw)), f->w / 2) + dip(p, 12);
    int y = row(f), side = dip(p, 28), gap = dip(p, 10), avail = MAXI(1, f->w - chip_reserve);
    int width = MAXI(1, avail - side - gap);
    int h = MAXI(dip(p, 42), measured(f, label, width, style.body) + dip(p, 16));
    HWND c = widget(f, id, ROW_CHECK, label, f->x, y, f->w + dip(p, 3), h);
    look(c, LOOK_CHIP);
    if (c) {
        SetPropW(c, kRowIcon, (HANDLE)(INT_PTR)(icon + 1));
        SetPropW(c, kTextWidth, (HANDLE)(INT_PTR)(side + gap + width));
    }
    f->y += h;
}
/* Labels and controls use one grid. Long translations wrap without pushing the
 * value onto a different row. */
static void line_pair(Flow *f, int label, int label_kind, const WCHAR *text, int id, int kind, const WCHAR *value)
{
    HWND p = f->page;
    int y = row(f), gap = dip(p, 12);
    int field = MINI(f->w * 46 / 100, dip(p, kind == ROW_KEY ? 200 : 240));
    int width = MAXI(1, f->w - field - gap), inset = label_kind == ROW_CHECK ? dip(p, 24) : 0;
    int lines = measured(f, text, MAXI(1, width - inset), style.body);
    int h = MAXI(dip(p, 44), lines + dip(p, 18)), control = dip(p, 28);
    if (label_kind == ROW_CHECK)
        look(widget(f, label, ROW_CHECK, text, f->x, y, width, h), LOOK_BOX);
    else
        widget(f, label, ROW_TEXT, text, f->x, y + (h - lines) / 2, width, lines + 1);
    widget(f, id, kind, value, f->x + f->w - field, y + (h - control) / 2, field, control);
    f->y += h;
}
static void line_pair_text(Flow *f, int label, const WCHAR *text, int id, int kind)
{
    line_pair(f, label, ROW_TEXT, text, id, kind, NULL);
}
static void line_radio(Flow *f, int id, const WCHAR *text)
{
    HWND p = f->page;
    int y = row(f), h = MAXI(dip(p, 42), measured(f, text, MAXI(1, f->w - dip(p, 27)), style.body) + dip(p, 18));
    widget(f, id, ROW_RADIO, text, f->x, y, f->w, h);
    f->y += h;
}
/* A row that opens something: its text, and a chevron at the right. */
static void line_link(Flow *f, int id, const WCHAR *text)
{
    HWND p = f->page;
    int y = row(f), h = MAXI(dip(p, 44), measured(f, text, MAXI(1, f->w - dip(p, 22)), style.body) + dip(p, 18));
    look(widget(f, id, ROW_ACTION, text, f->x, y, f->w, h), LOOK_LINK);
    f->y += h;
}
static int button_height(Flow *f, const WCHAR *text, int width)
{
    int avail = MAXI(1, width - dip(f->page, 16));
    int th = measured(f, text, avail, style.body);
    if (style.nav_sel)
        th = MAXI(th, measured(f, text, avail, style.nav_sel));
    return MAXI(dip(f->page, 28), th + dip(f->page, 8));
}
static void line_buttons(Flow *f, int first, const WCHAR *one, int second, const WCHAR *two)
{
    int a = action_width(f, one), b = two ? action_width(f, two) : 0, gap = dip(f->page, 8);
    if (two && a + b + gap > f->w) {
        line_buttons(f, first, one, 0, NULL);
        line_buttons(f, second, two, 0, NULL);
        return;
    }
    int bh = MAXI(button_height(f, one, a), two ? button_height(f, two, b) : 0);
    int y = row(f), h = bh + dip(f->page, 18);
    sync_text(widget(f, first, ROW_ACTION, one, f->x, y + (h - bh) / 2, a, bh), one);
    if (two)
        sync_text(widget(f, second, ROW_ACTION, two, f->x + a + gap, y + (h - bh) / 2, b, bh), two);
    f->y += h;
}
/* Exact single-line height of style.body for pixel-aligned centering in wells. */
static int body_line_height(Flow *f)
{
    TEXTMETRICW tm = {0};
    HGDIOBJ old = SelectObject(f->measure_dc, style.body);
    bool ok = GetTextMetricsW(f->measure_dc, &tm);
    SelectObject(f->measure_dc, old);
    return ok && tm.tmHeight > 0 ? tm.tmHeight : dip(f->page, 18);
}
/* Unified storage-location picker: recessed rounded path well with leading icon,
 * middle-ellipsized display / inline editing, primary action button and Open-Folder icon button. */
typedef struct {
    int field_id;       /* active path control ID (Edit when editable, Static when read-only) */
    int alt_id;         /* optional hidden counterpart ID (for Follow/Custom toggle), or 0 */
    int icon;           /* leading icon inside well (e.g. IC_FOLDER_CLOSED, IC_FILE) */
    bool editable;      /* true -> ROW_EDIT, false -> ROW_TEXT (SS_PATHELLIPSIS) */
    const WCHAR *text;  /* display text for read-only Static */
    int primary_id;     /* primary trailing text button ID (e.g. IDC_SAVE_PICK, IDC_OPEN_INI) */
    const WCHAR *primary_label;
    int open_id;        /* trailing Open-Folder icon button ID (e.g. IDC_OPEN_DIR, PREF_SAVE_OPEN) */
} PrefLocation;
static void line_location(Flow *f, const PrefLocation *loc)
{
    HWND p = f->page;
    int g = dip(p, 8), bg = dip(p, 6), ch = dip(p, 34), h = dip(p, 52), y = row(f);
    int pw = loc->primary_id ? action_width(f, loc->primary_label) : 0;
    int ow = loc->open_id ? ch : 0;
    int buttons = pw + (ow ? (pw ? bg : 0) + ow : 0);
    bool stacked = buttons > 0 && f->w < buttons + g + dip(p, 160);
    int well_w = stacked ? f->w : MAXI(1, f->w - (buttons ? buttons + g : 0));
    int well_y = y + (h - ch) / 2;
    if (deck[f->which].wells < DECK_WELLS)
        deck[f->which].well[deck[f->which].wells++] =
            (DeckWell){{f->x, well_y, f->x + well_w, well_y + ch}, loc->field_id, loc->icon + 1, !loc->editable};
    int icon_pad = dip(p, 32), right_pad = dip(p, 10);
    int inner_x = f->x + icon_pad, inner_w = MAXI(1, well_w - icon_pad - right_pad);
    int th = body_line_height(f);
    int edit_h = MINI(ch - dip(p, 4), th + dip(p, 2));
    int text_y = well_y + (ch - th) / 2, edit_y = well_y + (ch - edit_h) / 2;

    if (loc->editable) {
        HWND ed = widget(f, loc->field_id, ROW_EDIT, NULL, inner_x, edit_y, inner_w, edit_h);
        if (ed)
            ShowWindow(ed, SW_SHOW);
        if (loc->alt_id) {
            HWND ro = widget(f, loc->alt_id, ROW_TEXT, loc->text, inner_x, text_y, inner_w, th);
            look(ro, LOOK_WELL_MUTED);
            if (ro)
                ShowWindow(ro, SW_HIDE);
        }
    } else {
        HWND ro = widget(f, loc->field_id, ROW_TEXT, loc->text, inner_x, text_y, inner_w, th);
        look(ro, loc->alt_id ? LOOK_WELL_MUTED : LOOK_WELL_TEXT);
        if (ro)
            ShowWindow(ro, SW_SHOW);
        if (loc->alt_id) {
            HWND ed = widget(f, loc->alt_id, ROW_EDIT, NULL, inner_x, edit_y, inner_w, edit_h);
            if (ed)
                ShowWindow(ed, SW_HIDE);
        }
    }

    int bx = f->x + well_w + g, by = well_y;
    if (stacked) {
        by = well_y + ch + dip(p, 8);
        bx = f->x;
        h = (by - y) + ch + dip(p, 9);
    }
    if (loc->primary_id) {
        HWND pb = widget(f, loc->primary_id, ROW_ACTION, loc->primary_label, bx, by, pw, ch);
        look(pb, LOOK_PLAIN);
        sync_text(pb, loc->primary_label);
        bx += pw + bg;
    }
    if (loc->open_id) {
        HWND ob = widget(f, loc->open_id, ROW_ACTION, T(G_OPEN_DIR), bx, by, ow, ch);
        look(ob, LOOK_ICON);
        if (ob) {
            SetPropW(ob, kRowIcon, (HANDLE)(INT_PTR)(IC_FOLDER + 1));
            sync_text(ob, T(G_OPEN_DIR));
        }
    }
    f->y += h;
}
/* A text field in a rounded well, with its Apply button beside it. */
static void line_input_apply(Flow *f, int field, int apply)
{
    HWND p = f->page;
    int g = dip(p, 8), ch = dip(p, 34), h = dip(p, 52), y = row(f);
    int a = action_width(f, T(P_APPLY));
    bool stacked = f->w < a + g + dip(p, 140);
    int input = stacked ? f->w : MAXI(1, f->w - a - g);
    int well_y = y + (h - ch) / 2;
    int th = body_line_height(f), edit_h = MINI(ch - dip(p, 4), th + dip(p, 2));
    if (deck[f->which].wells < DECK_WELLS)
        deck[f->which].well[deck[f->which].wells++] =
            (DeckWell){{f->x, well_y, f->x + input, well_y + ch}, field, 0, false};
    widget(f, field, ROW_EDIT, NULL, f->x + dip(p, 10), well_y + (ch - edit_h) / 2,
           MAXI(1, input - dip(p, 20)), edit_h);
    int bx = f->x + input + g, by = well_y;
    if (stacked) {
        by = well_y + ch + dip(p, 8);
        bx = f->x;
        h = (by - y) + ch + dip(p, 9);
    }
    widget(f, apply, ROW_ACTION, T(P_APPLY), bx, by, a, ch);
    f->y += h;
}
static void line_progress(Flow *f, int id)
{
    HWND p = f->page;
    int y = row(f), h = dip(p, 30), bar = dip(p, 6);
    widget(f, id, ROW_PROGRESS, NULL, f->x, y + (h - bar) / 2, f->w, bar);
    f->y += h;
}
static void line_tool_list(Flow *f, int id, int count)
{
    HWND p = f->page;
    int y = row(f), h = count * toollist_row_height(p);
    widget(f, id, ROW_TOOL_LIST, NULL, f->x, y, f->w, h);
    f->y += h;
}
static void line_row_action(Flow *f, int text_id, const WCHAR *text, int tint, int btn_id, const WCHAR *btn_label,
                            int btn_look)
{
    HWND p = f->page;
    int gap = dip(p, 12), bw = action_width(f, btn_label), bh = button_height(f, btn_label, bw);
    bool stacked = f->w < bw + gap + dip(p, 110);
    int tw = stacked ? f->w : MAXI(1, f->w - bw - gap);
    int lines = text_id == PREF_AGENT_PATH ? measured(f, L"Ag", tw, style.body) : measured(f, text, tw, style.body);
    int y = row(f);
    if (stacked) {
        int th = lines + dip(p, 16);
        HWND st = text_at(f, text_id, ROW_TEXT, text, f->x, tw, y, th, lines);
        look(st, tint);
        if (st) {
            if (text)
                SetWindowTextW(st, text);
            ShowWindow(st, SW_SHOW);
        }
        int by = y + th + dip(p, 4);
        HWND bt = widget(f, btn_id, ROW_ACTION, btn_label, f->x, by, bw, bh);
        look(bt, btn_look);
        if (bt) {
            SetWindowTextW(bt, btn_label);
            ShowWindow(bt, SW_SHOW);
        }
        f->y += th + dip(p, 4) + bh + dip(p, 10);
    } else {
        int h = MAXI(dip(p, 42), MAXI(lines, bh) + dip(p, 18));
        HWND st = text_at(f, text_id, ROW_TEXT, text, f->x, tw, y, h, lines);
        look(st, tint);
        if (st) {
            if (text)
                SetWindowTextW(st, text);
            ShowWindow(st, SW_SHOW);
        }
        HWND bt = widget(f, btn_id, ROW_ACTION, btn_label, f->x + f->w - bw, y + (h - bh) / 2, bw, bh);
        look(bt, btn_look);
        if (bt) {
            SetWindowTextW(bt, btn_label);
            ShowWindow(bt, SW_SHOW);
        }
        f->y += h;
    }
}
static void line_edit_well(Flow *f, int label_id, const WCHAR *label, int edit_id, int edit_kind)
{
    HWND p = f->page;
    int y = row(f), gap = dip(p, 12);
    int max_field = edit_id == TR_TIMEOUT ? dip(p, 96) : dip(p, 320);
    int field = MINI(f->w * 56 / 100, max_field);
    int width = MAXI(1, f->w - field - gap);
    int lines = measured(f, label, width, style.body);
    int h = MAXI(dip(p, 44), lines + dip(p, 18)), control = dip(p, 30), line = dip(p, 20);
    HWND lbl = widget(f, label_id, ROW_TEXT, label, f->x, y + (h - lines) / 2, width, lines + 1);
    if (lbl) {
        SetWindowTextW(lbl, label);
        ShowWindow(lbl, SW_SHOW);
    }
    int wx = f->x + f->w - field, wy = y + (h - control) / 2;
    if (deck[f->which].wells < DECK_WELLS)
        deck[f->which].well[deck[f->which].wells++] = (DeckWell){{wx, wy, wx + field, wy + control}, edit_id, 0, false};
    HWND ed = widget(f, edit_id, edit_kind, NULL, wx + dip(p, 9), y + (h - line) / 2, MAXI(1, field - dip(p, 18)), line);
    if (ed)
        ShowWindow(ed, SW_SHOW);
    f->y += h;
}
static void line_multi_well(Flow *f, int edit_id, int height_dip)
{
    HWND p = f->page;
    int y = row(f), pad = dip(p, 8), wh = dip(p, height_dip), h = wh + dip(p, 16);
    int wy = y + dip(p, 8);
    if (deck[f->which].wells < DECK_WELLS)
        deck[f->which].well[deck[f->which].wells++] = (DeckWell){{f->x, wy, f->x + f->w, wy + wh}, edit_id, 0, false};
    HWND ed = widget(f, edit_id, ROW_EDIT_MULTI, NULL, f->x + pad, wy + pad, MAXI(1, f->w - 2 * pad),
                     MAXI(1, wh - 2 * pad));
    if (ed)
        ShowWindow(ed, SW_SHOW);
    f->y += h;
}
static void line_kv_text(Flow *f, int label_id, const WCHAR *label, int val_id, const WCHAR *val, int val_tint)
{
    HWND p = f->page;
    int y = row(f), gap = dip(p, 12);
    int val_w = MINI(f->w * 56 / 100, dip(p, 320));
    int width = MAXI(1, f->w - val_w - gap);
    int lines = measured(f, label, width, style.body);
    int vlines = val_id == PREF_TR_URL_RO ? measured(f, L"Ag", val_w, style.body) : measured(f, val, val_w, style.body);
    int h = MAXI(dip(p, 42), MAXI(lines, vlines) + dip(p, 18));
    HWND lbl = widget(f, label_id, ROW_TEXT, label, f->x, y + (h - lines) / 2, width, lines + 1);
    if (lbl)
        ShowWindow(lbl, SW_SHOW);
    HWND vh = widget(f, val_id, ROW_TEXT, val, f->x + f->w - val_w, y + (h - vlines) / 2, val_w, vlines + 1);
    look(vh, val_tint);
    if (vh) {
        if (val)
            SetWindowTextW(vh, val);
        ShowWindow(vh, SW_SHOW);
    }
    f->y += h;
}
static void line_buttons_row(Flow *f, const int *ids, const WCHAR *const *labels, const int *looks, int count,
                             int left_text_id, const WCHAR *left_text)
{
    HWND p = f->page;
    int gap = dip(p, 8), y = row(f);
    int bw[8], bh[8], total_bw = 0, max_bh = 0;
    for (int i = 0; i < count; i++) {
        bw[i] = action_width(f, labels[i]);
        bh[i] = button_height(f, labels[i], bw[i]);
        if (ids[i] == TR_TEST) {
            int idle = action_width(f, T(TR_TEST_LABEL)), busy = action_width(f, T(TR_CANCEL));
            bw[i] = MAXI(idle, busy);
            int idle_h = button_height(f, T(TR_TEST_LABEL), bw[i]), busy_h = button_height(f, T(TR_CANCEL), bw[i]);
            bh[i] = MAXI(idle_h, busy_h);
        }
        total_bw += bw[i] + (i ? gap : 0);
        max_bh = MAXI(max_bh, bh[i]);
    }
    int cur_y = y + dip(p, 9);
    if (left_text_id) {
        bool stacked = f->w < total_bw + gap + dip(p, 110);
        int tw = stacked ? f->w : MAXI(1, f->w - total_bw - gap);
        int lines = measured(f, left_text, tw, style.body);
        if (!stacked) {
            int h = MAXI(dip(p, 44), MAXI(lines, max_bh) + dip(p, 18));
            HWND st = text_at(f, left_text_id, ROW_TEXT, left_text, f->x, tw, y, h, lines);
            look(st, LOOK_MUTED);
            if (st) {
                if (left_text)
                    SetWindowTextW(st, left_text);
                ShowWindow(st, SW_SHOW);
            }
            int x = f->x + f->w - total_bw;
            for (int i = 0; i < count; i++) {
                HWND bt = widget(f, ids[i], ROW_ACTION, labels[i], x, y + (h - bh[i]) / 2, bw[i], bh[i]);
                look(bt, looks ? looks[i] : LOOK_PLAIN);
                if (bt) {
                    SetWindowTextW(bt, labels[i]);
                    ShowWindow(bt, SW_SHOW);
                }
                x += bw[i] + gap;
            }
            f->y += h;
            return;
        }
        int th = lines + dip(p, 16);
        HWND st = text_at(f, left_text_id, ROW_TEXT, left_text, f->x, tw, y, th, lines);
        look(st, LOOK_MUTED);
        if (st) {
            if (left_text)
                SetWindowTextW(st, left_text);
            ShowWindow(st, SW_SHOW);
        }
        cur_y = y + th;
    }
    int x = f->x, row_h = 0;
    for (int i = 0; i < count; i++) {
        if (x > f->x && x + bw[i] > f->x + f->w) {
            cur_y += row_h + gap;
            x = f->x;
            row_h = 0;
        }
        HWND bt = widget(f, ids[i], ROW_ACTION, labels[i], x, cur_y, bw[i], bh[i]);
        look(bt, looks ? looks[i] : LOOK_PLAIN);
        if (bt) {
            SetWindowTextW(bt, labels[i]);
            ShowWindow(bt, SW_SHOW);
        }
        x += bw[i] + gap;
        row_h = MAXI(row_h, bh[i]);
    }
    f->y = cur_y + row_h + dip(p, 9);
}
/* A quiet note under the card before it, on the canvas: status that comes and goes. */
static void footnote(Flow *f, int id, int minimum)
{
    HWND p = f->page;
    int x = f->left + dip(p, 16), w = MAXI(1, f->width - dip(p, 32));
    WCHAR text[512];
    text[0] = 0;
    GetDlgItemTextW(p, id, text, COUNTOF(text));
    if (minimum == 0 && !*text) {
        HWND h = widget(f, id, ROW_TEXT, NULL, x, f->y, w, dip(p, 18));
        look(h, LOOK_MUTED);
        if (h)
            ShowWindow(h, SW_HIDE);
        return;
    }
    f->y -= dip(p, 8);
    int h = MAXI(dip(p, minimum), measured(f, text, w, style.body) + 1);
    HWND fh = widget(f, id, ROW_TEXT, NULL, x, f->y, w, h);
    look(fh, LOOK_MUTED);
    if (fh)
        ShowWindow(fh, SW_SHOW);
    f->y += h + dip(p, 6);
}
/* A heading over a card, on the canvas: small, semibold and quiet. */
static void head_help(Flow *f, const WCHAR *text, int hint)
{
    HWND p = f->page;
    int side = dip(p, 20), x = f->left + dip(p, 4), avail = MAXI(1, f->width - dip(p, 4) - (hint ? side + dip(p, 4) : 0));
    int width = hint ? MAXI(1, MINI(text_width(f, text, style.heading) + 1, avail)) : avail;
    int lines = measured(f, text, width, style.heading);
    f->y += dip(p, 4);
    look(widget(f, P_HEADING + f->serial++, ROW_HEAD, text, x, f->y, width, lines + 1), LOOK_MUTED);
    if (hint)
        widget(f, PREF_HELP + hint, ROW_ACTION, g_tr[hint], x + width + dip(p, 4), f->y + (lines - side) / 2, side, side);
    f->y += MAXI(lines, hint ? side : 0) + dip(p, 7);
}
static void head(Flow *f, const WCHAR *text)
{
    head_help(f, text, 0);
}
/* About: centered lines inside the card, below the icon. */
static void about_line(Flow *f, int id, int kind, const WCHAR *text, int tint)
{
    HFONT font = kind == ROW_HEAD ? style.heading : style.body;
    int lines = measured(f, text, f->w, font);
    look(widget(f, id, kind, text, f->x, f->y, f->w, lines + 1), tint);
    f->y += lines + dip(f->page, 6);
}

static int compose_page(int which, int width, bool create)
{
    HWND p = S.page[which];
    int pad = dip(p, width < dip(p, 400) ? 16 : 28);
    Flow flow = {0}, *f = &flow;
    f->page = p;
    f->which = which;
    f->left = f->x = pad;
    f->width = f->w = MAXI(1, MINI(width - 2 * pad, dip(p, 720)));
    f->y = dip(p, 20);
    f->create = create;
    f->measure_dc = GetDC(p);
    memset(&deck[which], 0, sizeof deck[which]);
    int top_btn = which == PG_HOTKEYS ? PREF_TO_BUILTIN : (which == PG_TOOLBAR || which == PG_AGENT) ? IDC_DEFAULTS : 0;
    const WCHAR *top_label = which == PG_HOTKEYS ? T(P_BUILTIN) : (which == PG_TOOLBAR || which == PG_AGENT) ? T(DEFAULTS) : NULL;
    int jump = top_btn && f->width >= dip(p, 360) ? MINI(action_width(f, top_label), f->width / 2) : 0;
    int title_width = jump ? f->width - jump - dip(p, 12) : f->width;
    const WCHAR *page_title = (which == PG_TRANSLATE && S.tr_modal) ? T(TR_SERVICES_LABEL) : g_tr[kTabLabels[which]];
    int lines = measured(f, page_title, title_width, style.title);
    widget(f, PREF_TITLE, ROW_TITLE, page_title, f->left, f->y, title_width, lines + 2);
    int top_bh = jump ? button_height(f, top_label, jump) : 0;
    if (jump)
        widget(f, top_btn, ROW_ACTION, top_label, f->left + f->width - jump, f->y + (lines - top_bh) / 2, jump, top_bh);
    f->y += MAXI(lines, top_bh) + dip(p, 14);
    if (top_btn && !jump) {
        int a = action_width(f, top_label), bh = button_height(f, top_label, a);
        widget(f, top_btn, ROW_ACTION, top_label, f->left, f->y, a, bh);
        f->y += bh + dip(p, 14);
    }
    switch (which) {
    case PG_GENERAL:
        head(f, T(P_INTERFACE));
        card_open(f);
        line_pair_text(f, IDC_LANG_LABEL, T(G_LANG), IDC_LANG, ROW_COMBO);
        line_pair_text(f, IDC_THEME_LABEL, T(G_THEME), IDC_THEME, ROW_COMBO);
        card_close(f);
        head(f, T(G_STARTUP_GROUP));
        card_open(f);
        line_switch(f, IDC_TRAY, T(G_TRAY), S_G_TRAY_HIDDEN);
        line_switch(f, IDC_AUTOSTART, T(G_AUTOSTART), 0);
        line_switch(f, IDC_OPEN_CAPTURE, T(G_OPEN_CAPTURE), S_G_OPEN_CAPTURE_NOTE);
        card_close(f);
        head(f, T(G_INI_GROUP));
        card_open(f);
        line_location(f, &(PrefLocation){
            .field_id = IDC_INI_PATH, .icon = IC_FILE, .editable = false, .text = S.ini_path,
            .primary_id = IDC_OPEN_INI, .primary_label = T(G_OPEN_INI), .open_id = IDC_OPEN_DIR,
        });
        line_switch(f, IDC_DEBUG_LOG, T(G_DEBUG_LOG), S_G_DEBUG_LOG_NOTE);
        line_link(f, IDC_OPEN_LOG, T(G_OPEN_LOG));
        card_close(f);
        break;
    case PG_CAPTURE:
        head(f, T(C_SAVE_DIR));
        card_open(f);
        line_location(f, &(PrefLocation){
            .field_id = IDC_SAVE_DIR, .icon = IC_FOLDER_CLOSED, .editable = true,
            .primary_id = IDC_SAVE_PICK, .primary_label = T(C_CHANGE), .open_id = PREF_SAVE_OPEN,
        });
        line_switch(f, IDC_ALSO_SAVE, T(C_ALSO_SAVE), 0);
        card_close(f);
        head(f, T(C_FILES_GROUP));
        card_open(f);
        line_pair_text(f, IDC_NAME_LABEL, T(C_NAME), IDC_NAME, ROW_COMBO);
        line_pair(f, IDC_APP_NAME, ROW_CHECK, T(C_APP_NAME), IDC_APP_TITLE, ROW_COMBO, NULL);
        card_close(f);
        head(f, T(TAB_CAPTURE));
        card_open(f);
        line_switch(f, IDC_EXIT_ASK, T(C_EXIT_ASK), 0);
        line_pair_text(f, IDC_DETECT_LABEL, T(C_DETECT), IDC_DETECT, ROW_COMBO);
        card_close(f);
        head(f, T(PRIVACY_CAPTURE));
        card_open(f);
        line_pair_text(f, P_PRIVACY_LABEL, T(PRIVACY_BODY), PREF_PRIVACY_MODE, ROW_COMBO);
        card_close(f);
        head(f, T(C_MODE));
        card_open(f);
        line_radio(f, IDC_DXGI, T(C_DXGI));
        line_radio(f, IDC_GDI, T(C_GDI));
        card_close(f);
        break;
    case PG_TOOLBAR: {
        head_help(f, T(P_TOOL_PREVIEW), S_P_TOOLBAR_HINT);
        card_open(f);
        int py = row(f), ph = dip(p, 96);
        widget(f, PREF_TOOL_PREVIEW, ROW_TOOL_PREVIEW, NULL, f->x, py + dip(p, 8), f->w, ph);
        f->y += ph + dip(p, 16);
        line_switch(f, PREF_TOOL_FOLD, T(P_TOOL_FOLD), 0);
        card_close(f);

        int th = dip(p, 36);
        widget(f, PREF_TOOL_TABS, ROW_TOOL_TABS, NULL, f->left, f->y, f->width, th);
        f->y += th + dip(p, 10);

        card_open(f);
        int list_y = f->y, list_rows = f->rows, list_lines = deck[which].lines, rh = toollist_row_height(p);
        if (S.toolbar_tab == 0) {
            line_tool_list(f, PREF_TOOL_LIST, T_LAST);
            HWND other = widget(f, PREF_ACTION_LIST, ROW_TOOL_LIST, NULL, f->x, list_y, f->w, TB_ACT_COUNT * rh);
            HWND active = GetDlgItem(p, PREF_TOOL_LIST);
            if (active) ShowWindow(active, SW_SHOW);
            if (other) ShowWindow(other, SW_HIDE);
        } else {
            HWND other = widget(f, PREF_TOOL_LIST, ROW_TOOL_LIST, NULL, f->x, list_y, f->w, T_LAST * rh);
            f->y = list_y;
            f->rows = list_rows;
            deck[which].lines = list_lines;
            line_tool_list(f, PREF_ACTION_LIST, TB_ACT_COUNT);
            HWND active = GetDlgItem(p, PREF_ACTION_LIST);
            if (active) ShowWindow(active, SW_SHOW);
            if (other) ShowWindow(other, SW_HIDE);
        }
        card_close(f);
        break;
    }
    case PG_PIN:
        card_open(f);
        line_switch(f, IDC_PIN_TOP, T(G_PIN_TOP), 0);
        line_switch(f, IDC_PIN_FRAME, T(G_PIN_FRAME), 0);
        line_switch(f, IDC_PIN_TEXT, T(G_PIN_TEXT), 0);
        card_close(f);
        head(f, T(P_SHELF_HEAD));
        card_open(f);
        line_switch(f, IDC_SHELF_ENABLED, T(G_SHELF_ENABLED), 0);
        line_switch(f, IDC_SHELF_AUTO, T(G_SHELF_AUTO), 0);
        line_pair_text(f, P_SHELF_MAX_LABEL, T(G_SHELF_MAX), PREF_SHELF_MAX, ROW_COMBO);
        card_close(f);
        break;
    case PG_RECORD: {
        head(f, T(C_REC_DIR));
        card_open(f);
        line_radio(f, PREF_FOLLOW, T(P_FOLLOW));
        line_radio(f, PREF_CUSTOM, T(P_CUSTOM));
        line_location(f, &(PrefLocation){
            .field_id = S.custom ? IDC_REC_DIR : IDC_SAVE_LABEL,
            .alt_id = S.custom ? IDC_SAVE_LABEL : IDC_REC_DIR,
            .icon = IC_FOLDER_CLOSED, .editable = S.custom, .text = S.shared_path,
            .primary_id = IDC_REC_PICK, .primary_label = T(C_CHANGE), .open_id = PREF_REC_OPEN,
        });
        card_close(f);
        card_open(f);
        line_pair_text(f, P_FORMAT_LABEL, T(P_RECORD_FORMAT), PREF_REC_FORMAT, ROW_COMBO);
        line_pair_text(f, P_FPS_LABEL, T(P_FPS), PREF_FPS, ROW_COMBO);
        line_pair_text(f, P_QUALITY_LABEL, T(P_AUDIO), PREF_AUDIO, ROW_COMBO);
        card_close(f);
        card_open(f);
        line_switch(f, PREF_COUNTDOWN, T(REC_COUNTDOWN), 0);
        line_switch(f, PREF_CURSOR, T(REC_CURSOR), 0);
        line_switch(f, PREF_CLICK_FX, T(REC_CLICK_FX), 0);
        card_close(f);
        card_open(f);
        line_link(f, PREF_RECORD_KEYS, T(P_RECORD_KEYS));
        card_close(f);
        break;
    }
    case PG_PICKER:
        head_help(f, T(P_FORMAT), S_P_PICK_HINT);
        card_open(f);
        line_radio(f, PREF_PICK_FMT, L"HEX   #3A4651");
        line_radio(f, PREF_PICK_FMT + 60, L"RGB   58, 70, 81");
        card_close(f);
        card_open(f);
        line_link(f, PREF_PICK_KEYS, T(P_PICK_KEYS));
        card_close(f);
        break;
    case PG_HOTKEYS:
        head_help(f, T(P_GLOBAL), S_H_HINT);
        card_open(f);
        for (int i = 1; i < HK_COUNT; i++)
            line_pair_text(f, P_GLOBAL_LABEL + i, g_tr[global_labels[i]], IDC_HK_FIELD1 + i - 1, ROW_KEY);
        line_switch(f, IDC_HK_FULLSCREEN, T(H_FULLSCREEN), 0);
        card_close(f);
        head_help(f, T(H_APPS), S_P_APPS_HINT);
        card_open(f);
        line_input_apply(f, PREF_APPS_EDIT, PREF_APPS_APPLY);
        card_close(f);
        break;
    case PG_TRANSLATE: {
        static const int tr_all_ids[] = {
            PREF_TR_LBL_NAME, TR_NAME, PREF_TR_LBL_TYPE, PREF_TR_TYPE_VAL, PREF_TR_LBL_URL, TR_URL, PREF_TR_URL_RO,
            PREF_TR_ENDPOINT, PREF_TR_LBL_MODEL, TR_MODEL, PREF_TR_LBL_AUTH, TR_AUTH, PREF_TR_LBL_HEADER, TR_HEADER,
            PREF_TR_LBL_KEY, TR_KEY, PREF_TR_KEY_STATE, TR_CLEAR_KEY, PREF_TR_LBL_TIMEOUT, TR_TIMEOUT,
            PREF_TR_ADV_TOGGLE, PREF_TR_OPT_HINT, TR_OPTIONS, PREF_TR_NOTICE,
            TR_SAVE, TR_DEFAULT, TR_DUPLICATE, TR_DELETE,
            PREF_TR_LBL_SRC, PREF_TR_SRC, PREF_TR_LBL_DST, PREF_TR_DST, PREF_TR_KEYS,
        };
        for (int i = 0; i < COUNTOF(tr_all_ids); i++) {
            HWND c = GetDlgItem(p, tr_all_ids[i]);
            if (c)
                ShowWindow(c, SW_HIDE);
        }

        head(f, T(TR_SERVICES_LABEL));
        card_open(f);
        {
            int ly = row(f), lh = MAXI(1, S.tr_list_count) * dip(p, 50);
            HWND l = widget(f, PREF_TR_LIST, ROW_TR_LIST, NULL, f->x, ly, f->w, lh);
            if (l)
                ShowWindow(l, SW_SHOW);
            f->y += lh;
            const int add_ids[] = {PREF_TR_ADD_CHAT, PREF_TR_ADD_HTTP};
            const WCHAR *add_lbls[] = {T(TR_ADD_CHAT), T(TR_ADD_PROVIDER)};
            line_buttons_row(f, add_ids, add_lbls, NULL, 2, 0, NULL);
        }
        card_close(f);

        head(f, T(TR_CONFIG_HEAD));
        card_open(f);
        if (S.tr_cur.type == TR_GOOGLE || S.tr_cur.id == TR_INDEX_ID) {
            line_kv_text(f, PREF_TR_LBL_TYPE, T(TR_TYPE), PREF_TR_TYPE_VAL, S.tr_cur.name, LOOK_MUTED);
            line_kv_text(f, PREF_TR_LBL_URL, T(TR_URL), PREF_TR_URL_RO, S.tr_cur.url, LOOK_MUTED);
            {
                int y = row(f), nh = measured(f, T(TR_SERVICE_NOTICE), f->w, style.body);
                int h = MAXI(dip(p, 36), nh + dip(p, 16));
                HWND nt = text_at(f, PREF_TR_NOTICE, ROW_TEXT, T(TR_SERVICE_NOTICE), f->x, f->w, y, h, nh);
                look(nt, LOOK_MUTED);
                if (nt) {
                    SetWindowTextW(nt, T(TR_SERVICE_NOTICE));
                    ShowWindow(nt, SW_SHOW);
                }
                f->y += h;
            }
            const int ids[] = {TR_DEFAULT, TR_TEST};
            const WCHAR *lbls[] = {T(TR_DEFAULT), S.tr_testing ? T(TR_CANCEL) : T(TR_TEST_LABEL)};
            const int looks[] = {LOOK_PRIMARY, LOOK_PLAIN};
            line_buttons_row(f, ids, lbls, looks, 2, 0, NULL);
        } else if (S.tr_cur.type == TR_OFFLINE) {
            line_kv_text(f, PREF_TR_LBL_TYPE, T(TR_TYPE), PREF_TR_TYPE_VAL, T(TR_OFFLINE_NAME), LOOK_MUTED);
            {
                int y = row(f), nh = measured(f, T(TR_OFFLINE_NOTICE), f->w, style.body);
                int h = MAXI(dip(p, 36), nh + dip(p, 16));
                HWND nt = text_at(f, PREF_TR_NOTICE, ROW_TEXT, T(TR_OFFLINE_NOTICE), f->x, f->w, y, h, nh);
                look(nt, LOOK_MUTED);
                if (nt) {
                    SetWindowTextW(nt, T(TR_OFFLINE_NOTICE));
                    ShowWindow(nt, SW_SHOW);
                }
                f->y += h;
            }
            const int ids[] = {TR_DEFAULT, TR_TEST};
            const WCHAR *lbls[] = {T(TR_DEFAULT), S.tr_testing ? T(TR_CANCEL) : T(TR_TEST_LABEL)};
            const int looks[] = {LOOK_PRIMARY, LOOK_PLAIN};
            line_buttons_row(f, ids, lbls, looks, 2, 0, NULL);
        } else {
            line_edit_well(f, PREF_TR_LBL_NAME, T(TR_NAME), TR_NAME, ROW_EDIT);
            line_kv_text(f, PREF_TR_LBL_TYPE, T(TR_TYPE), PREF_TR_TYPE_VAL,
                         tr_provider_name(S.tr_cur.type), LOOK_MUTED);
            bool official = S.tr_cur.type >= TR_AZURE;
            if (official)
                line_kv_text(f, PREF_TR_LBL_URL, T(TR_URL), PREF_TR_URL_RO, S.tr_cur.url, LOOK_MUTED);
            else
                line_edit_well(f, PREF_TR_LBL_URL, T(TR_URL), TR_URL, ROW_EDIT);
            if (S.tr_cur.type == TR_CHAT && S.tr_endpoint_preview[0]) {
                int y = row(f);
                int eh = measured(f, L"Ag", f->w, style.body);
                int h = MAXI(dip(p, 32), eh + dip(p, 14));
                HWND ep = text_at(f, PREF_TR_ENDPOINT, ROW_TEXT, S.tr_endpoint_preview, f->x, f->w, y, h, eh);
                look(ep, LOOK_MUTED);
                if (ep) {
                    SetWindowTextW(ep, S.tr_endpoint_preview);
                    ShowWindow(ep, SW_SHOW);
                }
                f->y += h;
            }
            if (S.tr_cur.type == TR_CHAT)
                line_edit_well(f, PREF_TR_LBL_MODEL, T(TR_MODEL), TR_MODEL, ROW_EDIT);
            if (official) {
                const WCHAR *account = S.tr_cur.type == TR_AZURE ? T(TR_REGION) :
                                       S.tr_cur.type == TR_YOUDAO ? T(TR_YOUDAO_APP_ID) : T(TR_BAIDU_APPID);
                line_edit_well(f, PREF_TR_LBL_MODEL, account, TR_MODEL, ROW_EDIT);
            } else {
                line_pair_text(f, PREF_TR_LBL_AUTH, T(TR_AUTH), TR_AUTH, ROW_COMBO);
                HWND lbl = GetDlgItem(p, PREF_TR_LBL_AUTH), cb = GetDlgItem(p, TR_AUTH);
                if (lbl) ShowWindow(lbl, SW_SHOW);
                if (cb) ShowWindow(cb, SW_SHOW);
            }
            if (S.tr_cur.auth == TR_AUTH_HEADER)
                line_edit_well(f, PREF_TR_LBL_HEADER, T(TR_HEADER), TR_HEADER, ROW_EDIT);
            if (official || S.tr_cur.auth != TR_AUTH_NONE) {
                line_edit_well(f, PREF_TR_LBL_KEY, T(TR_KEY), TR_KEY, ROW_EDIT_PASS);
                if (S.tr_cur.secret[0])
                    line_row_action(f, PREF_TR_KEY_STATE, S.tr_clear_key ? T(TR_KEY_WILL_CLEAR) : T(TR_KEY_SAVED_SHORT),
                                    LOOK_MUTED, TR_CLEAR_KEY, S.tr_clear_key ? T(TR_KEEP_KEY_BTN) : T(TR_CLEAR_KEY),
                                    S.tr_clear_key ? LOOK_PLAIN : LOOK_DANGER);
            }
            line_edit_well(f, PREF_TR_LBL_TIMEOUT, T(TR_TIMEOUT), TR_TIMEOUT, ROW_EDIT);
            if (!official) {
                int y = row(f), ah = MAXI(dip(p, 42), measured(f, T(TR_ADV_OPTIONS), MAXI(1, f->w - dip(p, 22)), style.body) + dip(p, 16));
                HWND adv = widget(f, PREF_TR_ADV_TOGGLE, ROW_ACTION, T(TR_ADV_OPTIONS), f->x, y, f->w, ah);
                look(adv, LOOK_DISCLOSE);
                if (adv) {
                    SetPropW(adv, kExpanded, (HANDLE)(INT_PTR)(S.tr_adv_open ? 1 : 0));
                    ShowWindow(adv, SW_SHOW);
                }
                f->y += ah;
            }
            if (!official && S.tr_adv_open) {
                if (S.tr_cur.type == TR_HTTP)
                    line_edit_well(f, PREF_TR_LBL_MODEL, T(TR_MODEL), TR_MODEL, ROW_EDIT);
                {
                    int y = row(f), oh = measured(f, T(TR_OPTIONS_HINT), f->w, style.body);
                    int h = MAXI(dip(p, 32), oh + dip(p, 14));
                    HWND ht = text_at(f, PREF_TR_OPT_HINT, ROW_TEXT, T(TR_OPTIONS_HINT), f->x, f->w, y, h, oh);
                    look(ht, LOOK_MUTED);
                    if (ht) {
                        SetWindowTextW(ht, T(TR_OPTIONS_HINT));
                        ShowWindow(ht, SW_SHOW);
                    }
                    f->y += h;
                }
                line_multi_well(f, TR_OPTIONS, 136);
            }
            int ids[5] = {TR_SAVE, TR_DEFAULT, TR_TEST, TR_DUPLICATE, TR_DELETE};
            const WCHAR *lbls[5] = {T(TR_SAVE), T(TR_DEFAULT), S.tr_testing ? T(TR_CANCEL) : T(TR_TEST_LABEL),
                                    T(TR_DUPLICATE), T(TR_DELETE)};
            int looks[5] = {LOOK_PRIMARY, LOOK_PLAIN, LOOK_PLAIN, LOOK_PLAIN, LOOK_DANGER};
            int n = (!S.tr_is_draft && S.tr_cur.id > 0 && S.tr_cur.id <= TR_SERVICES) ? 5 : 4;
            line_buttons_row(f, ids, lbls, looks, n, 0, NULL);
        }
        card_close(f);
        footnote(f, PREF_TR_STATUS, 48);

        if (!S.tr_modal) {
            head(f, T(TR_LANG_HEAD));
            card_open(f);
            line_pair_text(f, PREF_TR_LBL_SRC, T(TR_SRC_LANG), PREF_TR_SRC, ROW_COMBO);
            line_pair_text(f, PREF_TR_LBL_DST, T(TR_DST_LANG), PREF_TR_DST, ROW_COMBO);
            line_link(f, PREF_TR_KEYS, T(TR_KEYS_LINK));
            {
                const int lang_ids[] = {PREF_TR_LBL_SRC, PREF_TR_SRC, PREF_TR_LBL_DST, PREF_TR_DST, PREF_TR_KEYS};
                for (int i = 0; i < COUNTOF(lang_ids); i++) {
                    HWND c = GetDlgItem(p, lang_ids[i]);
                    if (c)
                        ShowWindow(c, SW_SHOW);
                }
            }
            card_close(f);
        }
        break;
    }
    case PG_AGENT: {
        static const int ag_icons[6] = {
            IC_AG_AGENTS, IC_AG_CLAUDE, IC_AG_CURSOR, IC_AG_AGY, IC_AG_CODEX, IC_AG_GROK,
        };
        const WCHAR *ag_labels[6] = {
            T(AG_SKILL_UNIVERSAL),
            L"Claude Code (.claude)",
            L"Cursor (.cursor)",
            L"Antigravity (agy \x00B7 .gemini/config)",
            L"Codex (.codex)",
            L"Grok (.grok)",
        };
        head(f, T(AG_PERM_HEAD));
        card_open(f);
        line_switch(f, IDC_CLI_CAPTURE, T(C_CLI_CAPTURE), S_C_CLI_CAPTURE_NOTE);
        card_close(f);
        head(f, T(AG_CLI_HEAD));
        card_open(f);
        line_row_action(f, PREF_AGENT_PATH_STATE, S.agent_path_state, LOOK_PLAIN, PREF_AGENT_PATH_BTN,
                        S.agent_in_path ? T(AG_PATH_REMOVE) : T(AG_PATH_ADD),
                        S.agent_in_path ? LOOK_PLAIN : LOOK_PRIMARY);
        line_row_action(f, PREF_AGENT_PATH, S.agent_cli_path, LOOK_MUTED, PREF_AGENT_COPY_TEST, T(AG_COPY_TEST),
                        LOOK_PLAIN);
        card_close(f);
        head_help(f, T(AG_SKILL_HEAD), S_AG_SKILL_HINT);
        card_open(f);
        for (int i = 0; i < 6; i++)
            line_chip_icon(f, PREF_AG_SKILL_BASE + i, ag_icons[i], ag_labels[i]);
        {
            const int ids[] = {PREF_AGENT_COPY_NPX, PREF_AGENT_INSTALL_ALL};
            const WCHAR *lbls[] = {T(AG_COPY_NPX), T(AG_INSTALL_ALL)};
            line_buttons_row(f, ids, lbls, NULL, 2, PREF_AGENT_SKILL_SUMMARY, S.agent_skill_summary);
        }
        card_close(f);
        footnote(f, PREF_AGENT_STATUS, 0);
        break;
    }
    case PG_OCR:
        card_open(f);
        line_text_help(f, IDC_O_STATE, S.ocr_state, 44, S_O_HINT);
        if (!S.portable)
            line_buttons(f, IDC_O_INSTALL, (S.ocr_busy && !S.small_download) ? T(O_CANCEL_BTN) : T(O_INSTALL_BTN),
                         IDC_O_REMOVE, T(O_REMOVE_BTN));
        line_buttons(f, IDC_O_MODEL, S.small_download && S.ocr_busy ? T(O_CANCEL_BTN) :
                     !ocr_small_installed() ? T(O_SMALL_INSTALL) : S.cfg.ocr_small ? T(O_TINY_USE) : T(O_SMALL_USE),
                     IDC_O_SMALL_REMOVE, T(O_SMALL_REMOVE));
        if (S.ocr_busy)
            line_progress(f, IDC_O_BAR);
        else
            widget(f, IDC_O_BAR, ROW_PROGRESS, NULL, f->x, f->y, f->w, dip(p, 6));
        card_close(f);
        footnote(f, IDC_O_STATUS, 40);
        break;
    case PG_ABOUT: {
        card_open(f);
        f->center = true;
        int icon = dip(p, 64);
        f->y += dip(p, 18);
        deck[which].icon = (RECT){f->left + (f->width - icon) / 2, f->y, f->left + (f->width + icon) / 2, f->y + icon};
        f->y += icon + dip(p, 12);
        about_line(f, IDC_VERSION, ROW_HEAD, NULL, LOOK_PLAIN);
        about_line(f, IDC_TAGLINE, ROW_TEXT, T(TAGLINE), LOOK_PLAIN);
        about_line(f, IDC_LICENSE, ROW_TEXT, T(A_LICENSE), LOOK_MUTED);
        int a = action_width(f, T(P_GITHUB)), bh = button_height(f, T(P_GITHUB), a);
        f->y += dip(p, 8);
        widget(f, IDC_PROJECT, ROW_ACTION, T(P_GITHUB), f->left + (f->width - a) / 2, f->y, a, bh);
        f->y += bh + dip(p, 18);
        f->center = false;
        card_close(f);

        head(f, T(TAB_UPDATE));
        WCHAR version[128];
        wsprintfW(version, T(U_VERSION), CAPGO_VERSION);
        card_open(f);
        line_text_help(f, IDC_U_VERSION, version, 40, S.portable ? S_P_UPDATE_PORTABLE : S_U_HINT);
        if (!S.portable) {
            line_buttons(f, IDC_U_CHECK, T(U_CHECK_BTN), IDC_U_INSTALL, T(U_INSTALL_BTN));
            line_switch(f, IDC_U_AUTO, T(U_AUTO), 0);
        }
        card_close(f);
        if (!S.portable)
            footnote(f, IDC_U_STATUS, 0);
        break;
    }
    }
    if (which != PG_ABOUT && which != PG_OCR && which != PG_TRANSLATE && which != PG_TOOLBAR && which != PG_AGENT) {
        f->y += dip(p, 6);
        int a = action_width(f, T(DEFAULTS)), bh = button_height(f, T(DEFAULTS), a);
        widget(f, IDC_DEFAULTS, ROW_ACTION, T(DEFAULTS), f->left, f->y, a, bh);
        f->y += bh;
    }
    if (f->measure_dc)
        ReleaseDC(p, f->measure_dc);
    return f->y + pad;
}

/* Inside a card or on the canvas: what a control paints around itself. */
static COLORREF ground(HWND h)
{
    HWND parent = GetParent(h);
    for (int i = 0; parent && i < PG_COUNT; i++)
        if (S.page[i] == parent) {
            RECT r;
            GetWindowRect(h, &r);
            MapWindowPoints(NULL, parent, (POINT *)&r, 2);
            POINT c = {(r.left + r.right) / 2, (r.top + r.bottom) / 2};
            for (int k = 0; k < deck[i].cards; k++)
                if (PtInRect(&deck[i].card[k], c))
                    return style.card;
            return style.paper;
        }
    return style.rail;
}
/* The canvas, the cards with their hairlines and the wells of the text fields, composed
 * off screen for the part to be erased. */
static void paint_deck(HWND page, HDC dc)
{
    int which = -1;
    for (int i = 0; i < PG_COUNT; i++)
        if (S.page[i] == page)
            which = i;
    RECT clip;
    int kind = GetClipBox(dc, &clip);
    if (kind == ERROR || kind == NULLREGION || IsRectEmpty(&clip))
        return;
    int w = clip.right - clip.left, h = clip.bottom - clip.top;
    BITMAPINFO bi = {.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}};
    DWORD *bits = NULL;
    HDC mem = which >= 0 ? CreateCompatibleDC(dc) : NULL;
    HBITMAP bmp = mem ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0) : NULL;
    if (!bmp) {
        if (mem)
            DeleteDC(mem);
        FillRect(dc, &clip, style.paper_brush);
        return;
    }
    HGDIOBJ old = SelectObject(mem, bmp);
    SetViewportOrgEx(mem, -clip.left, -clip.top, NULL);
    DWORD fill = dib_color(style.paper);
    for (size_t i = 0; i < (size_t)w * h; i++)
        bits[i] = fill;
    Pix saved = style.pix;
    style.pix = (Pix){bits, w, h, clip.left, clip.top};
    float radius = (float)dip(page, 11), well = (float)dip(page, 7);
    RECT r;
    for (int k = 0; k < deck[which].cards; k++) {
        RECT c = deck[which].card[k];
        if (!IntersectRect(&r, &c, &clip))
            continue;
        px_round((float)c.left, (float)c.top, (float)c.right, (float)c.bottom, radius,
                 style.high ? style.ink : style.line);
        px_round(c.left + 1.f, c.top + 1.f, c.right - 1.f, c.bottom - 1.f, radius - 1.f, style.card);
    }
    for (int k = 0; k < deck[which].lines; k++) {
        RECT l = deck[which].line[k];
        if (IntersectRect(&r, &l, &clip))
            px_round((float)l.left, (float)l.top, (float)l.right, (float)l.bottom, 0.f, style.hairline);
    }
    for (int k = 0; k < deck[which].wells; k++) {
        const DeckWell *dw = &deck[which].well[k];
        RECT l = dw->r;
        HWND eh = GetDlgItem(page, dw->id);
        if (!IntersectRect(&r, &l, &clip) || !eh || !IsWindowVisible(eh))
            continue;
        bool focused = !dw->readonly && GetFocus() == eh;
        bool err = !dw->readonly && style.well_error == eh;
        bool hot = !dw->readonly && style.well_hover == eh;
        COLORREF fill_c = style.high ? style.paper : style.well;
        COLORREF border_c = style.high ? style.ink
                          : err        ? style.danger
                          : focused    ? (style.dark ? style.sel_accent : style.accent)
                          : hot        ? tone(style.line, style.ink, style.dark ? 55 : 40)
                                       : (style.dark ? style.line : tone(style.line, style.ink, 18));
        px_round((float)l.left, (float)l.top, (float)l.right, (float)l.bottom, well, border_c);
        float bw = (focused || err) && !style.high ? MAXI(1.5f, dip(page, 15) / 10.f) : 1.f;
        px_round(l.left + bw, l.top + bw, l.right - bw, l.bottom - bw, MAXI(0.f, well - bw), fill_c);
        if (dw->icon > 0) {
            int side = dip(page, 15);
            int ix = l.left + dip(page, 10);
            RECT glyph = {ix, l.top, ix + side, l.bottom};
            COLORREF ic_c = style.high ? style.ink
                          : err        ? style.danger
                          : focused    ? style.sel_accent
                                       : style.muted;
            pref_icon(glyph, dw->icon - 1, ic_c);
        }
    }
    RECT icon = deck[which].icon;
    if (!IsRectEmpty(&icon) && IntersectRect(&r, &icon, &clip)) {
        int side = icon.right - icon.left;
        HICON app = (HICON)LoadImageW(S.inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, side, side, LR_DEFAULTCOLOR);
        if (app) {
            GdiFlush();
            DrawIconEx(mem, icon.left, icon.top, app, side, side, 0, NULL, DI_NORMAL);
            DestroyIcon(app);
        }
    }
    GdiFlush();
    BitBlt(dc, clip.left, clip.top, w, h, mem, clip.left, clip.top, SRCCOPY);
    style.pix = saved;
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}
