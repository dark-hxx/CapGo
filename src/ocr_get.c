/* Getting the text recognition module: the files of the "ocr" folder next to the program.
 *
 *   onnxruntime.dll                                  ONNX Runtime 1.26.0
 *   vcruntime140.dll, vcruntime140_1.dll,            the Visual C++ runtime that DLL needs: the
 *   msvcp140_1.dll, msvcp140.dll                     computer may have none, or too old a one
 *   PP-OCRv6_det_tiny.onnx, PP-OCRv6_rec_tiny.onnx   the PP-OCRv6 models of PaddleOCR, as
 *                                                    RapidOCR converted them
 *   NOTICE.txt and the licenses                      whose work these are
 *
 * They travel as one zip (pack.bat makes it). Settings downloads it from the upstream
 * release, where it is published once under a fixed tag; the portable program
 * with OCR has it after itself in its own file. Either way the same code takes it apart:
 * each of the seven that are not text is checked against the SHA-256 written below before
 * it gets its name, so what is installed is exactly what this version of the program was
 * tested with, and nothing but those seven and the four texts named below is written.
 *
 * Runs in the preferences window's process, on a worker thread, or in the helper that
 * reads text (the carried zip, the first time; the runtime files a module lacks). */
#include "ocr.h"
#include "line2para.h"
#include "http.h"
#include "module_archive.h"
#include "update.h"

/* The published zip. Its size is known here: for the progress, and nothing else is taken.
 * A changed module is published under a new tag, with both sizes and the hashes below. */
/* Keep the unchanged OCR module on its original release, independently of app updates. */
#define MODULE_TAG L"/MrTangLuyao/sniplite/releases/download/ocr-2/"
#define MODULE_PATH MODULE_TAG L"sniplite_ocr.zip"
#define MODULE_BYTES 11985367u
/* Beside it, the runtime files by themselves: for a module from before they came with it. */
#define RUNTIME_PATH MODULE_TAG L"sniplite_ocr_runtime.zip"
#define RUNTIME_BYTES 334232u
#define RUNTIME_PARTS 4 /* the last of kParts */

typedef struct {
    const WCHAR *name;
    uint32_t size;
    uint8_t sha[32];
} Part;

static const Part kParts[] = {
    {L"PP-OCRv6_det_tiny.onnx", 1829618,
     {0xf4, 0x2c, 0x0f, 0xbd, 0x29, 0x4d, 0x95, 0xea, 0xc1, 0xa5, 0x50, 0xe1, 0x31, 0xb2, 0x77, 0xda,
      0xc9, 0x74, 0x62, 0xc8, 0x02, 0x5f, 0xa4, 0xb6, 0xc3, 0xce, 0xc1, 0xb7, 0x89, 0x4b, 0xd3, 0xd5}},
    {L"PP-OCRv6_rec_tiny.onnx", 4489813,
     {0xe1, 0x6e, 0x24, 0x2d, 0xe5, 0x93, 0x7a, 0xd9, 0x26, 0x09, 0x22, 0x3f, 0x19, 0xbc, 0x2a, 0xff,
      0x37, 0x27, 0xee, 0x40, 0xb0, 0x95, 0xf9, 0x96, 0x90, 0x7c, 0x24, 0x74, 0x9b, 0xad, 0x25, 0x1b}},
    {L"onnxruntime.dll", 16783672,
     {0xef, 0xa1, 0x4d, 0xc0, 0xf3, 0xe8, 0xd6, 0xe4, 0xfc, 0x7c, 0xe0, 0xb9, 0xb5, 0xaa, 0x70, 0xd6,
      0xe2, 0x7d, 0xee, 0xc9, 0x08, 0xaf, 0x05, 0xc1, 0xfa, 0x9a, 0x37, 0x27, 0x0f, 0x57, 0x46, 0x0b}},
    {L"vcruntime140.dll", 178616,
     {0xd1, 0xf4, 0x22, 0x5d, 0xf2, 0xcd, 0x87, 0x7d, 0xbf, 0x13, 0x0d, 0x56, 0x68, 0xa0, 0x21, 0xdc,
      0xe3, 0xf9, 0x41, 0x18, 0x45, 0x5f, 0xf5, 0xec, 0x95, 0x20, 0x61, 0xc3, 0x0a, 0xfc, 0x9c, 0xe7}},
    {L"vcruntime140_1.dll", 50112,
     {0xa7, 0x14, 0x6c, 0x08, 0xf8, 0x9f, 0xe5, 0xb0, 0x45, 0x41, 0xab, 0x50, 0x7c, 0xdb, 0x59, 0xff,
      0x7b, 0x44, 0x53, 0x4d, 0x4b, 0xa3, 0xc6, 0x68, 0xa4, 0x26, 0xc6, 0x45, 0x0a, 0x03, 0x43, 0x4e}},
    {L"msvcp140_1.dll", 35768,
     {0x20, 0x6c, 0x93, 0x1b, 0xf9, 0x0f, 0xda, 0xd8, 0x81, 0x6d, 0xe3, 0xb5, 0xe2, 0xef, 0x80, 0xb2,
      0xbc, 0xaa, 0x94, 0x06, 0xc8, 0x9e, 0xcc, 0x05, 0xfe, 0x6f, 0xdd, 0xff, 0xe2, 0x51, 0xe9, 0x82}},
    {L"msvcp140.dll", 643512,
     {0x7c, 0x26, 0x61, 0x4e, 0x1d, 0x73, 0x38, 0x92, 0xc2, 0xde, 0xac, 0x7e, 0x24, 0x5c, 0xe1, 0x15,
      0x50, 0x4b, 0x1d, 0x80, 0x59, 0x2d, 0xd0, 0xa0, 0x1b, 0x08, 0xe3, 0xe5, 0xa5, 0x5f, 0x89, 0xca}},
};

static const WCHAR *const kNotes[] = {L"NOTICE.txt", L"LICENSE-onnxruntime.txt", L"LICENSE-PaddleOCR.txt",
                                      L"ThirdPartyNotices-onnxruntime.txt"};

/* ---- the zip ---- */

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }

static bool part_path(const WCHAR *name, const WCHAR *suffix, WCHAR *path, int cap)
{
    WCHAR dir[MAX_PATH * 2];
    ocr_dir(dir, COUNTOF(dir));
    if (lstrlenW(dir) + lstrlenW(name) + lstrlenW(suffix) + 2 > cap)
        return false;
    wsprintfW(path, L"%s\\%s%s", dir, name, suffix);
    return true;
}

/* one file into the module's folder: written under another name, then given its own */
static bool file_write(const WCHAR *name, const uint8_t *data, uint32_t n, const WCHAR *suffix)
{
    WCHAR path[MAX_PATH * 2], tmp[MAX_PATH * 2];
    if (!part_path(name, L"", path, COUNTOF(path)) || !part_path(name, suffix, tmp, COUNTOF(tmp)))
        return false;
    HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD wrote = 0;
    bool ok = h != INVALID_HANDLE_VALUE && WriteFile(h, data, n, &wrote, NULL) && wrote == n;
    if (h != INVALID_HANDLE_VALUE)
        CloseHandle(h);
    if (!ok || !MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp);
        return false;
    }
    return true;
}

/* The zip, whole in memory, taken apart into the module's folder: OCR_GET_OK, _CHECK or
 * _WRITE. A zip is read from its end, where its directory is (no comment after it: pack.bat
 * writes none). Only plain files right in "ocr/" are looked at: the module's own, each
 * with the size and the SHA-256 it must have, and its four texts (the notice, the licenses).
 * Nothing else is written, so nothing can land outside the folder or be loaded from it. */
static int zip_unpack(const uint8_t *zip, size_t n)
{
    WCHAR dir[MAX_PATH * 2];
    if (n < 22 || rd32(zip + n - 22) != 0x06054b50)
        return OCR_GET_CHECK;
    const uint8_t *end = zip + n - 22;
    uint32_t count = rd16(end + 10), dir_bytes = rd32(end + 12), dir_at = rd32(end + 16);
    if ((uint64_t)dir_at + dir_bytes > n - 22)
        return OCR_GET_CHECK;
    ocr_dir(dir, COUNTOF(dir));
    if (!CreateDirectoryW(dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
        return OCR_GET_WRITE;
    const uint8_t *e = zip + dir_at, *dir_end = e + dir_bytes;
    for (uint32_t i = 0; i < count; i++) {
        if (dir_end - e < 46 || rd32(e) != 0x02014b50)
            return OCR_GET_CHECK;
        uint32_t method = rd16(e + 10), csize = rd32(e + 20), usize = rd32(e + 24), nlen = rd16(e + 28), at = rd32(e + 42);
        const char *name = (const char *)e + 46;
        if ((size_t)(dir_end - e) < 46 + (size_t)nlen + rd16(e + 30) + rd16(e + 32))
            return OCR_GET_CHECK;
        e += 46 + nlen + rd16(e + 30) + rd16(e + 32);
        WCHAR file[64];
        bool plain = nlen > 4 && nlen < 4 + COUNTOF(file) && !memcmp(name, "ocr/", 4) && name[4] != '.';
        for (uint32_t c = 4; plain && c < nlen; c++) {
            char ch = name[c];
            plain = ch > 32 && ch < 127 && ch != '/' && ch != '\\' && ch != ':';
            file[c - 4] = (WCHAR)ch;
        }
        if (!plain)
            continue; /* the folder's own entry, or something not expected here */
        file[nlen - 4] = 0;
        const Part *part = NULL;
        bool note = false;
        for (int k = 0; k < COUNTOF(kParts); k++)
            if (!lstrcmpiW(file, kParts[k].name))
                part = &kParts[k];
        for (int k = 0; k < COUNTOF(kNotes); k++)
            note |= !lstrcmpiW(file, kNotes[k]);
        if (!part && !note)
            continue;
        if ((part && usize != part->size) || (uint64_t)at + 30 > dir_at || rd32(zip + at) != 0x04034b50)
            return OCR_GET_CHECK;
        const uint8_t *data = zip + at + 30 + rd16(zip + at + 26) + rd16(zip + at + 28);
        if (data > zip + dir_at || (size_t)(zip + dir_at - data) < csize)
            return OCR_GET_CHECK;
        uint8_t *mem = method == 8 ? mem_alloc(usize ? usize : 1) : NULL, sha[32];
        const uint8_t *out = mem ? mem : data;
        int result = method == 8 ? (mem && module_inflate(data, csize, mem, usize) ? OCR_GET_OK : OCR_GET_CHECK)
                                 : method == 0 && csize == usize ? OCR_GET_OK : OCR_GET_CHECK;
        if (result == OCR_GET_OK && part) {
            module_sha256(out, usize, sha);
            if (memcmp(sha, part->sha, 32))
                result = OCR_GET_CHECK;
        }
        if (result == OCR_GET_OK && !file_write(file, out, usize, L".part"))
            result = OCR_GET_WRITE;
        mem_free(mem);
        if (result != OCR_GET_OK)
            return result;
    }
    return ocr_installed() ? OCR_GET_OK : OCR_GET_CHECK;
}

/* ---- downloaded ---- */

typedef struct {
    uint8_t *buf;
    uint32_t have, total;
    volatile LONG *cancel;
    void (*progress)(int, void *);
    void *ctx;
    int shown;
} Fetch;

static bool fetch_sink(const void *data, DWORD n, void *ctx)
{
    Fetch *f = ctx;
    if (*f->cancel || n > f->total - f->have)
        return false; /* given up, or not the file that was published */
    memcpy(f->buf + f->have, data, n);
    f->have += n;
    int pct = (int)((uint64_t)f->have * 100 / f->total);
    if (pct != f->shown && f->progress)
        f->progress(f->shown = pct, f->ctx);
    return true;
}

/* one of the published zips, which has that many bytes, into the module's folder */
static int get(const WCHAR *path, uint32_t bytes, volatile LONG *cancel, void (*progress)(int percent, void *ctx), void *ctx)
{
    Fetch f = {mem_alloc(bytes), 0, bytes, cancel, progress, ctx, -1};
    DWORD status;
    if (!f.buf)
        return OCR_GET_WRITE;
    bool whole = http_fetch(UPDATE_HOST, path, NULL, &status, fetch_sink, &f) && f.have == bytes;
    int result = *cancel ? OCR_GET_CANCEL : !whole ? OCR_GET_NET : zip_unpack(f.buf, f.have);
    mem_free(f.buf);
    return result;
}

int ocr_get(volatile LONG *cancel, void (*progress)(int percent, void *ctx), void *ctx)
{
    return get(MODULE_PATH, MODULE_BYTES, cancel, progress, ctx);
}

/* ---- carried by the program itself ----
 *
 * CapGo_<version>_portable_with_OCR_x64.exe is CapGo.exe with the zip put after it
 * (pack.bat: copy /b), so the module travels in the one file. The zip's last record says how
 * long its directory is and where that begins, counted from the zip's own start: so where the
 * zip begins in the program's file is known from the file's end. The first time text is to be
 * read, the folder is written beside the program. A CapGo.exe without the zip is not slowed
 * by any of this: the last 22 bytes of the file are looked at once. */

typedef struct {
    HANDLE f;
    uint64_t at; /* where the zip begins in the file */
    uint32_t bytes;
} Pack;

static bool read_at(HANDLE f, uint64_t at, void *buf, uint32_t n)
{
    LARGE_INTEGER li;
    DWORD got;
    li.QuadPart = (LONGLONG)at;
    return SetFilePointerEx(f, li, NULL, FILE_BEGIN) && ReadFile(f, buf, n, &got, NULL) && got == n;
}

static bool pack_open(Pack *k)
{
    WCHAR exe[MAX_PATH * 2];
    LARGE_INTEGER size;
    uint8_t end[22];
    k->f = GetModuleFileNameW(NULL, exe, COUNTOF(exe))
               ? CreateFileW(exe, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL)
               : INVALID_HANDLE_VALUE;
    if (k->f == INVALID_HANDLE_VALUE)
        return false;
    if (GetFileSizeEx(k->f, &size) && size.QuadPart > 22 && read_at(k->f, (uint64_t)size.QuadPart - 22, end, 22) &&
        rd32(end) == 0x06054b50) {
        uint64_t zip = (uint64_t)rd32(end + 16) + rd32(end + 12) + 22; /* all of it: up to its directory, that, the last record */
        k->at = (uint64_t)size.QuadPart - zip;
        k->bytes = (uint32_t)zip;
        if (zip < (uint64_t)size.QuadPart && zip < 0x40000000)
            return true;
    }
    CloseHandle(k->f);
    return false;
}

static bool paragraph_digest(const BYTE *data)
{
    static const char hex[] = "0123456789abcdef";
    BYTE digest[32];
    module_sha256(data, PARA_MODEL_SIZE, digest);
    for (int i = 0; i < 32; i++)
        if (hex[digest[i] >> 4] != PARA_MODEL_SHA256[2*i] || hex[digest[i] & 15] != PARA_MODEL_SHA256[2*i+1])
            return false;
    return true;
}

BYTE *ocr_paragraph_weights(bool download, HANDLE cancel)
{
    BYTE *data = mem_alloc(PARA_MODEL_SIZE);
    if (!data) return NULL;
    WCHAR path[MAX_PATH * 2];
    if (!part_path(PARA_MODEL_NAME, L"", path, COUNTOF(path))) { mem_free(data); return NULL; }
    HANDLE local = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (local != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER size;
        bool ok = GetFileSizeEx(local, &size) && size.QuadPart == PARA_MODEL_SIZE && read_at(local, 0, data, PARA_MODEL_SIZE);
        CloseHandle(local);
        if (ok && paragraph_digest(data)) return data;
    }
    /* The offline portable carries the fixed-size weights immediately before
     * the original OCR zip. Older portables end in the same unmodified zip. */
    Pack pack;
    if (pack_open(&pack)) {
        bool ok = pack.at >= PARA_MODEL_SIZE && read_at(pack.f, pack.at - PARA_MODEL_SIZE, data, PARA_MODEL_SIZE);
        CloseHandle(pack.f);
        if (ok && paragraph_digest(data)) return data;
    }
    mem_free(data);
    if (!download) return NULL;
    DWORD size, error;
    if (!http_binary(PARA_MODEL_BASE PARA_MODEL_NAME, PARA_MODEL_SIZE, cancel, &data, &size, &error)) return NULL;
    if (size != PARA_MODEL_SIZE || !paragraph_digest(data)) { mem_free(data); return NULL; }
    WCHAR suffix[48];
    wsprintfW(suffix, L".%lu.%lu.part", GetCurrentProcessId(), GetCurrentThreadId());
    /* A read-only portable can still use the verified bytes for this session. */
    file_write(PARA_MODEL_NAME, data, size, suffix);
    return data;
}

bool ocr_packed(void)
{
    static int known; /* 1 no, 2 yes: the program's file does not change while it runs */
    if (!known) {
        Pack k;
        known = pack_open(&k) ? 2 : 1;
        if (known == 2)
            CloseHandle(k.f);
    }
    return known == 2;
}

bool ocr_unpack(void)
{
    Pack k;
    if (!pack_open(&k))
        return false;
    uint8_t *zip = mem_alloc(k.bytes);
    bool ok = zip && read_at(k.f, k.at, zip, k.bytes) && zip_unpack(zip, k.bytes) == OCR_GET_OK;
    mem_free(zip);
    CloseHandle(k.f);
    return ok;
}

/* ---- completed ----
 *
 * A module from before the runtime files came with it loads only where the computer has that
 * runtime, and one new enough. Where it does not load, the files are added: out of the
 * program's own file when that carries the module, else an installed copy downloads the small
 * zip. A portable program that does not carry the module fetches nothing, here as in Settings.
 * Both zips have msvcp140.dll as the last of the four: old files mixed with new ones load only
 * when that one is new (measured), so a set cut short stays one that does not load, and is
 * completed the next time. */

/* all four, each of the size it must have: another version, put there by hand, does not count */
static bool runtime_there(void)
{
    WCHAR path[MAX_PATH * 2];
    WIN32_FILE_ATTRIBUTE_DATA fa;
    for (int i = COUNTOF(kParts) - RUNTIME_PARTS; i < COUNTOF(kParts); i++)
        if (!part_path(kParts[i].name, L"", path, COUNTOF(path)) || !GetFileAttributesExW(path, GetFileExInfoStandard, &fa) ||
            fa.nFileSizeHigh || fa.nFileSizeLow != kParts[i].size)
            return false;
    return true;
}

bool ocr_mend(void)
{
    static volatile LONG never;
    if (!ocr_installed() || runtime_there())
        return false; /* no module to complete, or something else keeps it from loading */
    if (ocr_packed())
        return ocr_unpack();
    return update_installed_copy() && get(RUNTIME_PATH, RUNTIME_BYTES, &never, NULL, NULL) == OCR_GET_OK;
}

/* Small shares Tiny's runtime. Model bytes are the RapidOCR v3.9.2 ONNX export. */
static const Part small_models[] = {
    {L"small\\PP-OCRv6_det_small.onnx", 9929594,
     {0x09,0x0f,0x04,0xab,0xcd,0x9d,0x9a,0x74,0x98,0xbc,0x4e,0xbf,0x67,0x7e,0x4c,0xb9,
      0xbd,0xce,0x1f,0xe4,0x19,0x7d,0xdb,0x7e,0x52,0x9f,0x1e,0xf4,0x4e,0x1f,0xf9,0x4f}},
    {L"small\\PP-OCRv6_rec_small.onnx", 21234383,
     {0x6f,0x32,0x72,0x46,0xb5,0x03,0x88,0xf3,0xc1,0x76,0xae,0x30,0x4b,0xd9,0x57,0x67,
      0xea,0x6d,0xc0,0xc9,0xae,0x92,0x15,0x3e,0xf8,0xcb,0xe2,0x10,0xb3,0xc1,0x48,0x84}}
};

bool ocr_small_verified(void)
{
    WCHAR path[MAX_PATH * 2];
    for (int i = 0; i < COUNTOF(small_models); i++) {
        const Part *part = small_models+i;
        if (!part_path(part->name, L"", path, COUNTOF(path)) ||
            !module_verify_file(path, part->size, part->sha)) return false;
    }
    return true;
}

int ocr_small_get(volatile LONG *cancel, void (*progress)(int, void *), void *ctx)
{
    if (!ocr_installed()) {
        int base = ocr_packed() ? (ocr_unpack() ? OCR_GET_OK : OCR_GET_CHECK) : ocr_get(cancel, progress, ctx);
        if (base != OCR_GET_OK) return base;
    }
    WCHAR dir[MAX_PATH * 2], temp[32];
    if (!part_path(L"small", L"", dir, COUNTOF(dir)) ||
        (!CreateDirectoryW(dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)) return OCR_GET_WRITE;
    wsprintfW(temp, L".%u.part", GetCurrentProcessId());
    static const char notice[] =
        "PP-OCRv6 Small detection and recognition: PaddlePaddle Authors (Apache-2.0).\r\n"
        "ONNX conversion: RapidOCR Authors. See ../LICENSE-PaddleOCR.txt.\r\n"
        "https://www.modelscope.cn/models/RapidAI/RapidOCR/files?Revision=v3.9.2\r\n";
    if (!file_write(L"small\\NOTICE.txt", (const BYTE *)notice, sizeof notice - 1, temp)) return OCR_GET_WRITE;
    if (ocr_small_verified()) return *cancel ? OCR_GET_CANCEL : OCR_GET_OK;
    BYTE *data[COUNTOF(small_models)] = {0};
    int result = OCR_GET_OK;
    for (int i = 0; i < COUNTOF(small_models); i++) {
        if (*cancel) break;
        const Part *model = small_models+i;
        WCHAR path[160];
        wsprintfW(path, L"/models/RapidAI/RapidOCR/resolve/v3.9.2/onnx/PP-OCRv6/%s/%s",
                  i ? L"rec" : L"det", model->name + 6);
        Fetch f = {mem_alloc(model->size), 0, model->size, cancel, progress, ctx, -1};
        data[i] = f.buf;
        if (!f.buf) { result = OCR_GET_WRITE; break; }
        DWORD status = 0; BYTE hash[32];
        result = OCR_GET_NET;
        if (http_fetch(L"www.modelscope.cn", path, NULL, &status, fetch_sink, &f) && status == 200 && f.have == f.total) {
            module_sha256(f.buf, f.have, hash);
            result = memcmp(hash, model->sha, sizeof hash) ? OCR_GET_CHECK : OCR_GET_OK;
        }
        if (result != OCR_GET_OK) break;
    }
    if (*cancel) result = OCR_GET_CANCEL;
    for (int i = 0; i < COUNTOF(small_models); i++) {
        if (result == OCR_GET_OK && !file_write(small_models[i].name,data[i],small_models[i].size,temp))
            result = OCR_GET_WRITE;
        mem_free(data[i]);
    }
    return result;
}
bool ocr_small_remove(void)
{
    WCHAR path[MAX_PATH * 2];
    for (int i = 0; i < COUNTOF(small_models); i++) {
        if (!part_path(small_models[i].name, L"", path, COUNTOF(path))) return false;
        if (!DeleteFileW(path) && GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND) return false;
    }
    if (part_path(L"small\\NOTICE.txt", L"", path, COUNTOF(path))) DeleteFileW(path);
    if (part_path(L"small", L"", path, COUNTOF(path))) RemoveDirectoryW(path);
    return true;
}

/* ---- removed ---- */

bool ocr_remove(void)
{
    WCHAR dir[MAX_PATH * 2], path[MAX_PATH * 2];
    ocr_dir(dir, COUNTOF(dir));
    for (int i = COUNTOF(kParts) - 1; i >= 0; i--) { /* the DLLs first: a helper still there holds them, and then nothing goes */
        if (part_path(kParts[i].name, L"", path, COUNTOF(path)) && !DeleteFileW(path) && GetLastError() != ERROR_FILE_NOT_FOUND &&
            GetLastError() != ERROR_PATH_NOT_FOUND) /* neither the file nor the folder there: nothing to remove */
            return false;
        if (part_path(kParts[i].name, L".part", path, COUNTOF(path)))
            DeleteFileW(path);
    }
    if (!ocr_small_remove()) return false;
    if (part_path(PARA_MODEL_NAME, L"", path, COUNTOF(path)))
        DeleteFileW(path);
    for (int i = 0; i < COUNTOF(kNotes); i++)
        if (part_path(kNotes[i], L"", path, COUNTOF(path)))
            DeleteFileW(path);
    RemoveDirectoryW(dir); /* stays when something else is in it */
    return true;
}

int ocr_size_mb(void)
{
    uint64_t sum = 0;
    for (int i = 0; i < COUNTOF(kParts); i++)
        sum += kParts[i].size;
    if (ocr_small_installed()) for (int i = 0; i < COUNTOF(small_models); i++) sum += small_models[i].size;
    return (int)((sum + 512 * 1024) >> 20);
}
