/* Pure C11 OLE drag-out (IDataObject + IDropSource + IEnumFORMATETC) for cached PNGs.
 * Loads ole32.dll on demand so the background daemon never pays for OLE. */
#include "shelf/shelf_internal.h"
#include <objidl.h>
#include <oleidl.h>
#include <shlobj.h>

typedef HRESULT(WINAPI *PFN_OleInitialize)(void *);
typedef void(WINAPI *PFN_OleUninitialize)(void);
typedef HRESULT(WINAPI *PFN_DoDragDrop)(LPDATAOBJECT, LPDROPSOURCE, DWORD, LPDWORD);

static struct {
    HMODULE ole32;
    PFN_OleInitialize init;
    PFN_OleUninitialize uninit;
    PFN_DoDragDrop drag;
    UINT cf_png;
    bool initialized;
} O;

static bool iid_eq(REFIID a, REFIID b)
{
    return memcmp(a, b, sizeof(GUID)) == 0;
}

bool shelf_ole_init(void)
{
    if (O.initialized)
        return true;
    O.ole32 = LoadLibraryW(L"ole32.dll");
    if (!O.ole32)
        return false;
    O.init = (PFN_OleInitialize)(void *)GetProcAddress(O.ole32, "OleInitialize");
    O.uninit = (PFN_OleUninitialize)(void *)GetProcAddress(O.ole32, "OleUninitialize");
    O.drag = (PFN_DoDragDrop)(void *)GetProcAddress(O.ole32, "DoDragDrop");
    if (!O.init || !O.drag)
        return false;
    HRESULT hr = O.init(NULL);
    if (FAILED(hr))
        return false;
    O.cf_png = RegisterClipboardFormatW(L"PNG");
    O.initialized = true;
    return true;
}

void shelf_ole_uninit(void)
{
    if (O.initialized && O.uninit)
        O.uninit();
    O.initialized = false;
}

/* ---- IEnumFORMATETC ------------------------------------------------------ */

typedef struct {
    IEnumFORMATETC iface;
    LONG ref;
    ULONG pos;
    ULONG count;
    FORMATETC fmt[2];
} ShelfEnumFmt;

static HRESULT STDMETHODCALLTYPE enum_qi(IEnumFORMATETC *This, REFIID riid, void **out)
{
    if (!out)
        return E_POINTER;
    if (iid_eq(riid, &IID_IUnknown) || iid_eq(riid, &IID_IEnumFORMATETC)) {
        *out = This;
        This->lpVtbl->AddRef(This);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE enum_addref(IEnumFORMATETC *This)
{
    ShelfEnumFmt *e = (ShelfEnumFmt *)This;
    return (ULONG)InterlockedIncrement(&e->ref);
}

static ULONG STDMETHODCALLTYPE enum_release(IEnumFORMATETC *This)
{
    ShelfEnumFmt *e = (ShelfEnumFmt *)This;
    ULONG r = (ULONG)InterlockedDecrement(&e->ref);
    if (!r)
        mem_free(e);
    return r;
}

static HRESULT STDMETHODCALLTYPE enum_next(IEnumFORMATETC *This, ULONG celt, FORMATETC *rgelt, ULONG *fetched)
{
    ShelfEnumFmt *e = (ShelfEnumFmt *)This;
    if (!rgelt || (celt > 1 && !fetched))
        return E_INVALIDARG;
    ULONG n = 0;
    while (n < celt && e->pos < e->count) {
        rgelt[n++] = e->fmt[e->pos++];
    }
    if (fetched)
        *fetched = n;
    return n == celt ? S_OK : S_FALSE;
}

static HRESULT STDMETHODCALLTYPE enum_skip(IEnumFORMATETC *This, ULONG celt)
{
    ShelfEnumFmt *e = (ShelfEnumFmt *)This;
    if (celt > e->count - e->pos) {
        e->pos = e->count;
        return S_FALSE;
    }
    e->pos += celt;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE enum_reset(IEnumFORMATETC *This)
{
    ShelfEnumFmt *e = (ShelfEnumFmt *)This;
    e->pos = 0;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE enum_clone(IEnumFORMATETC *This, IEnumFORMATETC **ppenum)
{
    if (!ppenum)
        return E_POINTER;
    ShelfEnumFmt *src = (ShelfEnumFmt *)This;
    ShelfEnumFmt *dst = mem_alloc(sizeof *dst);
    if (!dst) {
        *ppenum = NULL;
        return E_OUTOFMEMORY;
    }
    *dst = *src;
    dst->ref = 1;
    *ppenum = &dst->iface;
    return S_OK;
}

static IEnumFORMATETCVtbl kEnumVtbl = {
    enum_qi, enum_addref, enum_release, enum_next, enum_skip, enum_reset, enum_clone,
};

static HRESULT enum_create(const FORMATETC *fmt, ULONG count, ULONG pos, IEnumFORMATETC **out)
{
    ShelfEnumFmt *e = mem_alloc(sizeof *e);
    if (!e)
        return E_OUTOFMEMORY;
    e->iface.lpVtbl = &kEnumVtbl;
    e->ref = 1;
    e->pos = pos;
    e->count = count;
    for (ULONG i = 0; i < count; i++)
        e->fmt[i] = fmt[i];
    *out = &e->iface;
    return S_OK;
}

/* ---- IDropSource --------------------------------------------------------- */

typedef struct {
    IDropSource iface;
    LONG ref;
} ShelfDropSrc;

static HRESULT STDMETHODCALLTYPE src_qi(IDropSource *This, REFIID riid, void **out)
{
    if (!out)
        return E_POINTER;
    if (iid_eq(riid, &IID_IUnknown) || iid_eq(riid, &IID_IDropSource)) {
        *out = This;
        This->lpVtbl->AddRef(This);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE src_addref(IDropSource *This)
{
    ShelfDropSrc *s = (ShelfDropSrc *)This;
    return (ULONG)InterlockedIncrement(&s->ref);
}

static ULONG STDMETHODCALLTYPE src_release(IDropSource *This)
{
    ShelfDropSrc *s = (ShelfDropSrc *)This;
    ULONG r = (ULONG)InterlockedDecrement(&s->ref);
    if (!r)
        mem_free(s);
    return r;
}

static HRESULT STDMETHODCALLTYPE src_query_continue(IDropSource *This, BOOL esc, DWORD keys)
{
    (void)This;
    if (esc || (keys & MK_RBUTTON))
        return DRAGDROP_S_CANCEL;
    if (!(keys & MK_LBUTTON))
        return DRAGDROP_S_DROP;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE src_give_feedback(IDropSource *This, DWORD effect)
{
    (void)This;
    (void)effect;
    return DRAGDROP_S_USEDEFAULTCURSORS;
}

static IDropSourceVtbl kDropSrcVtbl = {
    src_qi, src_addref, src_release, src_query_continue, src_give_feedback,
};

/* ---- IDataObject --------------------------------------------------------- */

typedef struct {
    IDataObject iface;
    LONG ref;
    WCHAR path[MAX_PATH];
    FORMATETC fmt[2];
    ULONG count;
} ShelfDataObj;

static int data_match(const ShelfDataObj *d, const FORMATETC *f)
{
    if (!f || f->dwAspect != DVASPECT_CONTENT || f->lindex != -1 || !(f->tymed & TYMED_HGLOBAL))
        return -1;
    for (ULONG i = 0; i < d->count; i++)
        if (f->cfFormat == d->fmt[i].cfFormat)
            return (int)i;
    return -1;
}

static HGLOBAL hdrop_alloc(const WCHAR *path)
{
    size_t nch = wcslen(path);
    size_t bytes = sizeof(DROPFILES) + (nch + 2) * sizeof(WCHAR);
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bytes);
    if (!hg)
        return NULL;
    DROPFILES *df = GlobalLock(hg);
    if (!df) {
        GlobalFree(hg);
        return NULL;
    }
    df->pFiles = sizeof(DROPFILES);
    df->fWide = TRUE;
    memcpy((uint8_t *)df + sizeof(DROPFILES), path, nch * sizeof(WCHAR));
    GlobalUnlock(hg);
    return hg;
}

static HGLOBAL png_file_alloc(const WCHAR *path)
{
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return NULL;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(f, &sz) || sz.QuadPart <= 0 || sz.QuadPart > (64LL << 20)) {
        CloseHandle(f);
        return NULL;
    }
    DWORD want = (DWORD)sz.QuadPart, got = 0;
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, want);
    void *p = hg ? GlobalLock(hg) : NULL;
    bool ok = p && ReadFile(f, p, want, &got, NULL) && got == want;
    if (p)
        GlobalUnlock(hg);
    CloseHandle(f);
    if (!ok) {
        if (hg)
            GlobalFree(hg);
        return NULL;
    }
    return hg;
}

static HRESULT STDMETHODCALLTYPE data_qi(IDataObject *This, REFIID riid, void **out)
{
    if (!out)
        return E_POINTER;
    if (iid_eq(riid, &IID_IUnknown) || iid_eq(riid, &IID_IDataObject)) {
        *out = This;
        This->lpVtbl->AddRef(This);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE data_addref(IDataObject *This)
{
    ShelfDataObj *d = (ShelfDataObj *)This;
    return (ULONG)InterlockedIncrement(&d->ref);
}

static ULONG STDMETHODCALLTYPE data_release(IDataObject *This)
{
    ShelfDataObj *d = (ShelfDataObj *)This;
    ULONG r = (ULONG)InterlockedDecrement(&d->ref);
    if (!r)
        mem_free(d);
    return r;
}

static HRESULT STDMETHODCALLTYPE data_get(IDataObject *This, FORMATETC *in, STGMEDIUM *med)
{
    if (!in || !med)
        return E_INVALIDARG;
    memset(med, 0, sizeof *med);
    ShelfDataObj *d = (ShelfDataObj *)This;
    int idx = data_match(d, in);
    if (idx < 0)
        return DV_E_FORMATETC;
    HGLOBAL hg = (in->cfFormat == CF_HDROP) ? hdrop_alloc(d->path) : png_file_alloc(d->path);
    if (!hg)
        return E_OUTOFMEMORY;
    med->tymed = TYMED_HGLOBAL;
    med->hGlobal = hg;
    med->pUnkForRelease = NULL;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE data_get_here(IDataObject *This, FORMATETC *in, STGMEDIUM *med)
{
    (void)This;
    (void)in;
    (void)med;
    return DATA_E_FORMATETC;
}

static HRESULT STDMETHODCALLTYPE data_query_get(IDataObject *This, FORMATETC *in)
{
    ShelfDataObj *d = (ShelfDataObj *)This;
    return data_match(d, in) >= 0 ? S_OK : DV_E_FORMATETC;
}

static HRESULT STDMETHODCALLTYPE data_canonical(IDataObject *This, FORMATETC *in, FORMATETC *out)
{
    (void)This;
    (void)in;
    if (out)
        out->ptd = NULL;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE data_set(IDataObject *This, FORMATETC *in, STGMEDIUM *med, BOOL release)
{
    (void)This;
    (void)in;
    (void)med;
    (void)release;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE data_enum(IDataObject *This, DWORD dir, IEnumFORMATETC **out)
{
    if (!out)
        return E_POINTER;
    *out = NULL;
    if (dir != DATADIR_GET)
        return E_NOTIMPL;
    ShelfDataObj *d = (ShelfDataObj *)This;
    return enum_create(d->fmt, d->count, 0, out);
}

static HRESULT STDMETHODCALLTYPE data_dadvise(IDataObject *This, FORMATETC *in, DWORD advf,
                                              IAdviseSink *sink, DWORD *conn)
{
    (void)This;
    (void)in;
    (void)advf;
    (void)sink;
    if (conn)
        *conn = 0;
    return OLE_E_ADVISENOTSUPPORTED;
}

static HRESULT STDMETHODCALLTYPE data_dunadvise(IDataObject *This, DWORD conn)
{
    (void)This;
    (void)conn;
    return OLE_E_ADVISENOTSUPPORTED;
}

static HRESULT STDMETHODCALLTYPE data_enum_advise(IDataObject *This, IEnumSTATDATA **out)
{
    (void)This;
    if (out)
        *out = NULL;
    return OLE_E_ADVISENOTSUPPORTED;
}

static IDataObjectVtbl kDataObjVtbl = {
    data_qi, data_addref, data_release, data_get, data_get_here, data_query_get,
    data_canonical, data_set, data_enum, data_dadvise, data_dunadvise, data_enum_advise,
};

bool shelf_ole_drag_file(const WCHAR *png_path)
{
    if (!png_path || !png_path[0] || GetFileAttributesW(png_path) == INVALID_FILE_ATTRIBUTES)
        return false;
    if (!shelf_ole_init())
        return false;

    ShelfDataObj *data = mem_alloc(sizeof *data);
    ShelfDropSrc *src = mem_alloc(sizeof *src);
    if (!data || !src) {
        mem_free(data);
        mem_free(src);
        return false;
    }
    data->iface.lpVtbl = &kDataObjVtbl;
    data->ref = 1;
    lstrcpynW(data->path, png_path, COUNTOF(data->path));
    data->fmt[0] = (FORMATETC){CF_HDROP, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    data->count = 1;
    if (O.cf_png)
        data->fmt[data->count++] = (FORMATETC){(CLIPFORMAT)O.cf_png, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};

    src->iface.lpVtbl = &kDropSrcVtbl;
    src->ref = 1;

    DWORD effect = 0;
    HRESULT hr = O.drag(&data->iface, &src->iface, DROPEFFECT_COPY, &effect);
    data->iface.lpVtbl->Release(&data->iface);
    src->iface.lpVtbl->Release(&src->iface);
    return hr == DRAGDROP_S_DROP;
}
