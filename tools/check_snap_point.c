/* Exercise the actual search and wheel-selection code with deterministic UIA
 * providers. No desktop input, clipboard or running application is changed. */
#include "../src/snap.c"

uint8_t O[OV_BYTES]; /* real overlay layout, without opening a capture window */

typedef struct {
    IUIAutomationElement iface;
    int refs, parent;
    RECT bounds;
    BOOL offscreen, control;
    CONTROLTYPEID type;
    bool bad_bounds;
} Element;

static Element elements[12];
static IUIAutomation2 automation;
static IUIAutomationTreeWalker walker;
static IUIAutomationElementArray children;
static Session session;
static Request request;
static Provider provider;
static Search query;
static int walker_refs, array_refs, point_calls, root_calls, parent_calls, child_calls;
static int order, point_order, root_order, checks, failures;
static bool fail_point, fail_walker, fail_parent, expire_point, cancel_parent;

static void check(bool ok, const char *message)
{
    ++checks;
    if (!ok) {
        char text[256];
        DWORD n;
        int len = wsprintfA(text, "FAIL: %s\r\n", message);
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), text, len, &n, NULL);
        ++failures;
    }
}

static IUIAutomationElement *retain(int i)
{
    ++elements[i].refs;
    return &elements[i].iface;
}

static ULONG STDMETHODCALLTYPE release_element(IUIAutomationElement *self)
{
    return --((Element *)self)->refs;
}

static HRESULT STDMETHODCALLTYPE bounds_of(IUIAutomationElement *self, RECT *out)
{
    Element *e = (Element *)self;
    *out = e->bounds;
    return e->bad_bounds ? E_FAIL : S_OK;
}

static HRESULT STDMETHODCALLTYPE offscreen_of(IUIAutomationElement *self, BOOL *out)
{
    *out = ((Element *)self)->offscreen;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE control_of(IUIAutomationElement *self, BOOL *out)
{
    *out = ((Element *)self)->control;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE type_of(IUIAutomationElement *self, CONTROLTYPEID *out)
{
    *out = ((Element *)self)->type;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE children_of(IUIAutomationElement *self, enum TreeScope scope,
    IUIAutomationCondition *condition, IUIAutomationCacheRequest *cache, IUIAutomationElementArray **out)
{
    (void)scope; (void)condition; (void)cache;
    ++child_calls;
    *out = NULL;
    if (self == &elements[11].iface) {
        ++array_refs;
        *out = &children;
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE element_at(IUIAutomation2 *self, POINT point,
    IUIAutomationCacheRequest *cache, IUIAutomationElement **out)
{
    (void)self; (void)cache;
    ++point_calls;
    point_order = ++order;
    check(point.x == request.point.x && point.y == request.point.y, "point query uses physical screen coordinates");
    *out = fail_point ? NULL : retain(0);
    if (expire_point)
        query.start = GetTickCount() - SNAP_BUDGET;
    return fail_point ? E_NOTIMPL : S_OK;
}

static HRESULT STDMETHODCALLTYPE root_at(IUIAutomation2 *self, UIA_HWND hwnd, IUIAutomationElement **out)
{
    (void)self; (void)hwnd;
    ++root_calls;
    root_order = ++order;
    *out = retain(11);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE walker_of(IUIAutomation2 *self, IUIAutomationTreeWalker **out)
{
    (void)self;
    *out = NULL;
    if (fail_walker)
        return E_NOTIMPL;
    ++walker_refs;
    *out = &walker;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE parent_of(IUIAutomationTreeWalker *self, IUIAutomationElement *element,
    IUIAutomationCacheRequest *cache, IUIAutomationElement **out)
{
    (void)self; (void)cache;
    ++parent_calls;
    int parent = ((Element *)element)->parent;
    *out = parent < 0 || fail_parent ? NULL : retain(parent);
    if (cancel_parent)
        session.active = false;
    return fail_parent ? E_FAIL : S_OK;
}

static ULONG STDMETHODCALLTYPE release_walker(IUIAutomationTreeWalker *self)
{
    (void)self;
    return --walker_refs;
}

static ULONG STDMETHODCALLTYPE release_array(IUIAutomationElementArray *self)
{
    (void)self;
    return --array_refs;
}

static HRESULT STDMETHODCALLTYPE array_length(IUIAutomationElementArray *self, int *out)
{
    (void)self;
    *out = 1;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE array_element(IUIAutomationElementArray *self, int index, IUIAutomationElement **out)
{
    (void)self; (void)index;
    *out = retain(10);
    return S_OK;
}

static IUIAutomationElementVtbl element_vtable = {
    .Release = release_element, .get_CachedBoundingRectangle = bounds_of,
    .get_CachedIsOffscreen = offscreen_of, .get_CachedIsControlElement = control_of,
    .get_CachedControlType = type_of, .FindAllBuildCache = children_of
};
static IUIAutomation2Vtbl automation_vtable = {
    .ElementFromPointBuildCache = element_at, .ElementFromHandle = root_at, .get_ControlViewWalker = walker_of
};
static IUIAutomationTreeWalkerVtbl walker_vtable = {
    .Release = release_walker, .GetParentElementBuildCache = parent_of
};
static IUIAutomationElementArrayVtbl array_vtable = {
    .Release = release_array, .get_Length = array_length, .GetElement = array_element
};

static void reset(void)
{
    memset(elements, 0, sizeof elements);
    memset(&session, 0, sizeof session);
    session.active = true;
    session.version = 1;
    request = (Request){NULL, {-1920, 100, -900, 1000}, {-1700, 300}, 0, 1};
    automation.lpVtbl = &automation_vtable;
    walker.lpVtbl = &walker_vtable;
    children.lpVtbl = &array_vtable;
    provider = (Provider){&automation, NULL, NULL, NULL};
    query = (Search){&session, &request, &provider, GetTickCount(), 0, 0};
    walker_refs = array_refs = 1;
    point_calls = root_calls = parent_calls = child_calls = 0;
    order = point_order = root_order = 0;
    fail_point = fail_walker = fail_parent = expire_point = cancel_parent = false;
    for (int i = 0; i < COUNTOF(elements); ++i) {
        elements[i].iface.lpVtbl = &element_vtable;
        elements[i].refs = 1;
        elements[i].parent = -1;
        elements[i].control = TRUE;
        elements[i].type = UIA_PaneControlTypeId;
        elements[i].bounds = (RECT){-1710 - i * 10, 290 - i * 10, -1690 + i * 10, 310 + i * 10};
    }
    elements[0].parent = 1;
    elements[1].parent = 2;
    elements[2].bounds = (RECT){-3000, 0, 0, 2000}; /* clipped to the requested window */
    elements[10].bounds = (RECT){-1200, 500, -1000, 700}; /* a neighbour outside the hovered chain */
}

static void references_balanced(void)
{
    bool ok = walker_refs == 1 && array_refs == 1;
    for (int i = 0; i < COUNTOF(elements); ++i)
        ok &= elements[i].refs == 1;
    check(ok, "all returned COM references are released");
}

static void overlay_coordinates(void)
{
    reset();
    memset(O, 0, sizeof O);
    Shot *shot = (Shot *)(O + OV_SHOT);
    shot->vx = -1920;
    shot->vw = 3840;
    shot->vh = 1080;
    shot->ntile = 2;
    shot->tile[0].rc = (RECT){0, 0, 1920, 1080};
    shot->tile[1].rc = (RECT){1920, 0, 3840, 1080};
    shot->tile[0].scale = 2.f;
    shot->tile[1].scale = 1.25f;
    session.request = (Request){0};
    session.ncached = 2;
    session.cached[0] = session.leaf = elements[0].bounds;
    session.cached[1] = session.selected = elements[1].bounds;
    session.manual = session.have_leaf = true;
    snap_session = &session;
    STATE(int, OV_PHASE) = PH_SELECT;
    STATE(POINT, OV_CUR) = (POINT){220, 300};
    snap_update();
    RECT expected = moved(elements[1].bounds, 1920, 0);
    check(STATE(int, OV_LEVEL) == 1 && rect_eq(&STATE(RECT, OV_HL), &expected),
          "real overlay update preserves wheel selection and translates negative monitor coordinates");
    check(STATE(RECT, OV_HL).left == 200,
          "UIA physical pixels are not rescaled by the monitor's DPI");

    STATE(bool, OV_LDOWN) = true;
    STATE(POINT, OV_CUR) = (POINT){2100, 300};
    snap_update();
    check(rect_eq(&STATE(RECT, OV_HL), &expected), "dragging keeps its selection while UIA results arrive");
    STATE(bool, OV_LDOWN) = false;
    snap_update();
    check(rect_eq(&STATE(RECT, OV_HL), &shot->tile[1].rc) && STATE(int, OV_NCHAIN) == 1,
          "moving to another monitor falls back to that monitor without stale cached controls");
    snap_session = NULL;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR command, int show)
{
    (void)inst; (void)prev; (void)command; (void)show;
    reset();
    search_elements(&query);
    check(query.n == 4 && rect_eq(&session.found[0], &elements[0].bounds),
          "point query finds the leaf independently of root-tree depth");
    check(point_order < root_order && root_calls == 1 && child_calls == 1,
          "point query runs first and the existing root walk still caches neighbours");
    check(rect_eq(&session.found[2], &request.bounds), "ancestors are clipped to the requested window");
    RECT candidates[SNAP_INPUTS], chain[MAX_CHAIN];
    int n = 0;
    for (int i = 0; i < query.n; ++i)
        add_rect(candidates, &n, &session.found[i], &request.bounds, request.point);
    RECT monitor = {-1920, 0, 0, 1080};
    int count = merge_rects(chain, candidates, n, request.bounds, request.bounds, monitor, request.point);
    check(count == 4 && rect_eq(&chain[0], &elements[0].bounds) && rect_eq(&chain[1], &elements[1].bounds),
          "wheel chain orders leaf, ancestors, window and negative-origin monitor");
    check(rect_eq(&chain[count - 1], &monitor), "monitor remains the last wheel choice");
    session.manual = session.have_leaf = true;
    session.leaf = chain[0];
    session.selected = chain[1];
    check(session_level(&session, chain, count, 3) == 1,
          "new UIA results preserve the user's wheel-selected ancestor");
    references_balanced();

    reset(); fail_point = true;
    search_elements(&query);
    check(root_calls == 1 && query.n == 1 && rect_eq(&session.found[0], &elements[10].bounds),
          "unsupported point query falls back to the existing root search");
    references_balanced();

    reset(); fail_walker = true;
    search_elements(&query);
    check(query.n == 2 && parent_calls == 0 && root_calls == 1,
          "missing control walker retains the exact element and root fallback");
    references_balanced();

    reset(); fail_parent = true;
    search_elements(&query);
    check(query.n == 2 && parent_calls == 1, "failed parent query retains the leaf and root fallback");
    references_balanced();

    reset(); expire_point = true;
    search_elements(&query);
    check(point_calls == 1 && root_calls == 0 && parent_calls == 0,
          "expired point-query budget starts no further provider calls");
    references_balanced();

    reset(); cancel_parent = true;
    search_elements(&query);
    check(query.n == 1 && parent_calls == 1 && root_calls == 0,
          "session cancellation stops ancestor walking and root fallback");
    references_balanced();

    reset(); session.version++;
    search_elements(&query);
    check(point_calls == 0 && root_calls == 0, "stale requests never enter the provider");
    references_balanced();

    reset();
    for (int i = 0; i < 10; ++i) elements[i].parent = i + 1;
    search_point(&query);
    check(query.visited == 8 && parent_calls == 7, "ancestor walk is bounded to eight elements");
    references_balanced();

    reset(); elements[0].offscreen = TRUE;
    search_point(&query);
    check(query.n == 2 && rect_eq(&session.found[0], &elements[1].bounds), "offscreen leaf is skipped but its parents remain");
    references_balanced();

    reset(); elements[0].type = UIA_TextControlTypeId;
    search_point(&query);
    check(query.n == 2, "text leaves retain the existing control-type filter");
    references_balanced();

    reset(); elements[0].control = FALSE; elements[1].bad_bounds = true;
    search_point(&query);
    check(query.n == 1 && rect_eq(&session.found[0], &request.bounds),
          "non-controls and failed cached properties do not hide valid ancestors");
    references_balanced();

    reset(); elements[1].bounds = elements[0].bounds;
    search_point(&query);
    check(query.n == 2, "duplicate ancestor rectangles are deduplicated");
    references_balanced();

    overlay_coordinates();

    char summary[128];
    DWORD written;
    int len = wsprintfA(summary, "%d checks, %d failures\r\n", checks, failures);
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), summary, len, &written, NULL);
    return failures ? 1 : 0;
}
