/* Optional Bergamot C ABI. Model code runs only inside a disposable child process. */
#include "translate_offline.h"
#include "module_archive.h"
#include "http.h"
#include "lang.h"
#include "resource.h"

typedef struct { const WCHAR *pair, *name, *path; DWORD size; uint8_t sha[32]; } OfflineFile;
typedef struct { const WCHAR *source, *target; int first, count; const char *model, *src_vocab, *dst_vocab, *lex; } OfflinePair;
#include "translate_models.inc"

static bool root_path(WCHAR *out)
{
    ini_path(out, MAX_PATH);
    WCHAR *end = wcsrchr(out, '\\');
    if (!end || end - out + 19 >= MAX_PATH) return false;
    lstrcpyW(end + 1, L"translate-offline"); return true;
}
static bool file_path(const OfflineFile *file, WCHAR *out)
{
    WCHAR root[MAX_PATH];
    if (!root_path(root) || lstrlenW(root) + lstrlenW(file->pair) + lstrlenW(file->name) + 3 >= MAX_PATH * 2) return false;
    if (*file->pair) wsprintfW(out, L"%s\\%s\\%s", root, file->pair, file->name);
    else wsprintfW(out, L"%s\\%s", root, file->name);
    return true;
}
static bool digest(const void *data, DWORD size, const uint8_t *expected)
{
    uint8_t actual[32]; module_sha256(data, size, actual); return !memcmp(actual, expected, 32);
}
static bool installed(const OfflineFile *part)
{
    WCHAR path[MAX_PATH * 2]; if (!file_path(part, path)) return false;
    return module_verify_file(path, part->size, part->sha);
}
static bool write_file(const WCHAR *path, const void *data, DWORD size)
{
    WCHAR temp[MAX_PATH * 2 + 32]; wsprintfW(temp, L"%s.%u.part", path, GetCurrentProcessId());
    HANDLE file = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD wrote = 0;
    bool ok = file != INVALID_HANDLE_VALUE && WriteFile(file, data, size, &wrote, NULL) && wrote == size;
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    if (ok) ok = MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) DeleteFileW(temp);
    return ok;
}
static int directions(const WCHAR *source, const WCHAR *target, const OfflinePair **pairs)
{
    if (arg_eq(source, target) || arg_eq(source, L"auto")) return 0;
    int n = 0;
    for (int step = 0; step < 2; step++) {
        const WCHAR *from = step ? L"en" : source;
        const WCHAR *to = step || arg_eq(source, L"en") || arg_eq(target, L"en") ? target : L"en";
        const OfflinePair *pair = NULL;
        for (int i = 0; i < COUNTOF(model_pairs); i++)
            if (arg_eq(from, model_pairs[i].source) && arg_eq(to, model_pairs[i].target)) pair = &model_pairs[i];
        if (!pair) return 0;
        pairs[n++] = pair;
        if (arg_eq(to, target)) break;
    }
    return n;
}
/* Generated constants below refer to BergamotTranslatorSharp 0.5.1, win-x64 only. */
#include "translate_engine.inc"

static uint32_t rd32(const BYTE *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static unsigned rd16(const BYTE *p) { return p[0] | p[1] << 8; }
static bool unpack_engine(const BYTE *zip, DWORD size, const WCHAR *path)
{
    const char member[] = "runtimes/win-x64/native/bergamot.dll";
    if (size < 22 || rd32(zip + size - 22) != 0x06054b50) return false;
    DWORD at = rd32(zip + size - 6), bytes = rd32(zip + size - 10);
    if ((uint64_t)at + bytes > size - 22) return false;
    DWORD end = at + bytes;
    while (end - at >= 46 && rd32(zip + at) == 0x02014b50) {
        const BYTE *e = zip + at; DWORD name = rd16(e + 28), span = 46 + name + rd16(e + 30) + rd16(e + 32);
        if (span > end - at) return false;
        if (name == sizeof member - 1 && !memcmp(e + 46, member, name)) {
            DWORD local = rd32(e + 42), packed = rd32(e + 20), raw = rd32(e + 24), method = rd16(e + 10);
            if (raw != engine_file.size || local > size - 30 || rd32(zip + local) != 0x04034b50) return false;
            uint64_t data = (uint64_t)local + 30 + rd16(zip + local + 26) + rd16(zip + local + 28);
            if (data + packed > size) return false;
            BYTE *out = mem_alloc(raw); if (!out) return false;
            bool ok = method == 8 ? module_inflate(zip + data, packed, out, raw) : method == 0 && packed == raw;
            if (ok && method == 0) memcpy(out, zip + data, raw);
            ok = ok && digest(out, raw, engine_file.sha) && write_file(path, out, raw);
            mem_free(out); return ok;
        }
        at += span;
    }
    return false;
}
static bool write_notices(const WCHAR *root)
{
    const int ids[] = {IDR_TRANSLATE_LICENSE, IDR_TRANSLATE_NOTICE};
    const WCHAR *names[] = {L"LICENSE-MPL-2.0.txt", L"NOTICE.txt"};
    for (int i = 0; i < 2; i++) {
        HRSRC resource = FindResourceW(NULL, MAKEINTRESOURCEW(ids[i]), RT_RCDATA);
        HGLOBAL loaded = resource ? LoadResource(NULL, resource) : NULL;
        const void *data = loaded ? LockResource(loaded) : NULL;
        WCHAR path[MAX_PATH * 2]; wsprintfW(path, L"%s\\%s", root, names[i]);
        if (!data || !write_file(path, data, SizeofResource(NULL, resource))) return false;
    }
    return true;
}
void tr_offline_remove(void)
{
    WCHAR root[MAX_PATH], path[MAX_PATH * 2]; if (!root_path(root)) return;
    for (int i = 0; i < COUNTOF(model_files); i++)
        if (file_path(&model_files[i], path)) DeleteFileW(path);
    for (int i = 0; i < COUNTOF(model_pairs); i++) {
        wsprintfW(path, L"%s\\%s-%s", root, model_pairs[i].source, model_pairs[i].target); RemoveDirectoryW(path);
    }
    if (file_path(&engine_file, path)) DeleteFileW(path);
    wsprintfW(path, L"%s\\LICENSE-MPL-2.0.txt", root); DeleteFileW(path);
    wsprintfW(path, L"%s\\NOTICE.txt", root); DeleteFileW(path);
    RemoveDirectoryW(root); /* Preserve any files the user added. */
}
static DWORD script_conversion(const WCHAR *source, const WCHAR *target)
{
    if (arg_eq(source, L"zh-CN") && arg_eq(target, L"zh-TW")) return LCMAP_TRADITIONAL_CHINESE;
    if (arg_eq(source, L"zh-TW") && arg_eq(target, L"zh-CN")) return LCMAP_SIMPLIFIED_CHINESE;
    return 0;
}
void tr_offline_install(const WCHAR *source, const WCHAR *target, HANDLE cancel, TrResult *result)
{
    memset(result, 0, sizeof *result); result->code = TR_OFFLINE_LANGUAGE;
    if (script_conversion(source, target)) {
        result->code = WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0 ? TR_CANCEL : TR_OK;
        return;
    }
    const OfflinePair *pairs[2]; int count = directions(source, target, pairs); if (!count) return;
    WCHAR root[MAX_PATH]; if (!root_path(root)) { result->code = TR_CONFIG; return; }
    uint32_t hash = 2166136261u; for (const WCHAR *p = root; *p; p++) hash = (hash ^ *p) * 16777619u;
    WCHAR name[80]; wsprintfW(name, L"Local\\CapGo.offline.%08X", hash);
    HANDLE mutex = CreateMutexW(NULL, FALSE, name); if (!mutex) { result->code = TR_CONFIG; return; }
    HANDLE waits[] = {cancel, mutex}; DWORD wait = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
    if (wait != WAIT_OBJECT_0 + 1 && wait != WAIT_ABANDONED_0 + 1) {
        result->code = wait == WAIT_OBJECT_0 ? TR_CANCEL : TR_CONFIG; CloseHandle(mutex); return;
    }
    result->code = TR_OFFLINE_INSTALL;
    double began = now_ms();
    if ((!CreateDirectoryW(root, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) || !write_notices(root)) goto done;
    if (!installed(&engine_file)) {
        BYTE *data = NULL; DWORD size;
        bool ok = http_binary(L"https://api.nuget.org/v3-flatcontainer/bergamottranslatorsharp/0.5.1/bergamottranslatorsharp.0.5.1.nupkg",
            engine_zip_size, cancel, &data, &size, &result->error);
        WCHAR path[MAX_PATH * 2]; file_path(&engine_file, path);
        ok = ok && size == engine_zip_size && digest(data, size, engine_zip_sha) && unpack_engine(data, size, path);
        mem_free(data); if (!ok) goto done;
    }
    for (int i = 0; i < count; i++) {
        const OfflinePair *pair = pairs[i];
        WCHAR dir[MAX_PATH * 2]; wsprintfW(dir, L"%s\\%s-%s", root, pair->source, pair->target);
        if (!CreateDirectoryW(dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) goto done;
        for (int j = pair->first; j < pair->first + pair->count; j++) {
            if (WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) goto done;
            const OfflineFile *file = &model_files[j]; if (installed(file)) continue;
            Str url = {0}; str_add(&url, L"https://firefox-settings-attachments.cdn.mozilla.net"); str_add(&url, file->path);
            BYTE *data = NULL; DWORD size; WCHAR path[MAX_PATH * 2]; file_path(file, path);
            bool ok = url.p && http_binary(url.p, file->size, cancel, &data, &size, &result->error);
            ok = ok && size == file->size && digest(data, size, file->sha) && write_file(path, data, size);
            mem_free(data); str_free(&url); if (!ok) goto done;
        }
    }
    result->code = TR_OK;
done:
    if (WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) result->code = TR_CANCEL;
    result->ms = now_ms() - began; ReleaseMutex(mutex); CloseHandle(mutex);
}

/* Shared memory is inherited explicitly. Text and output never appear on a command line or disk. */
#define OFFLINE_MAGIC 0x534c5433u
typedef struct {
    DWORD magic, code, count, lengths[256];
    WCHAR source[32], target[32], text[TR_TEXT_LIMIT + 256], output[1024 * 1024];
} OfflineWire;
static void config_path(const OfflinePair *pair, DWORD pid, WCHAR *path)
{
    WCHAR root[MAX_PATH];
    if (root_path(root)) wsprintfW(path, L"%s\\%s-%s\\config.%u.yml", root, pair->source, pair->target, pid);
}
static void offline_batch(const WCHAR **texts, int count, const WCHAR *source, const WCHAR *target, int timeout,
                           HANDLE cancel, TrResult *results)
{
    TrResult *result = results;
    const OfflinePair *pairs[2];
    DWORD conversion = script_conversion(source, target);
    if (WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) { result->code = TR_CANCEL; return; }
    int total = 0;
    if (count < 1 || count > 256) { result->code = TR_LIMIT; return; }
    for (int i = 0; i < count; i++) total += lstrlenW(texts[i]);
    if (total > TR_TEXT_LIMIT) { result->code = TR_LIMIT; return; }
    if (conversion) {
        for (int i = 0; i < count; i++) {
            if (WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) { result->code = TR_CANCEL; return; }
            int need = LCMapStringEx(L"zh-CN", conversion, texts[i], -1, NULL, 0, NULL, NULL, 0);
            WCHAR *dst = need ? mem_alloc((size_t)need * sizeof(WCHAR)) : NULL;
            if (!dst || !LCMapStringEx(L"zh-CN", conversion, texts[i], -1, dst, need, NULL, NULL, 0)) {
                mem_free(dst); result->code = TR_OFFLINE_FAILED; return;
            }
            results[i].text = (Str){.p = dst, .cap = need, .n = need - 1};
        }
        result->code = TR_OK;
        return;
    }
    int pair_count = directions(source, target, pairs);
    if (!pair_count) { result->code = TR_OFFLINE_LANGUAGE; return; }
    WCHAR exe[MAX_PATH]; DWORD n = GetModuleFileNameW(NULL, exe, COUNTOF(exe));
    WCHAR *dot = n && n < COUNTOF(exe) ? wcsrchr(exe, '.') : NULL;
    if (!dot || dot - exe + 4 >= COUNTOF(exe)) { result->code = TR_CONFIG; return; }
    lstrcpyW(dot, L".exe");
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE map = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, sizeof(OfflineWire), NULL);
    OfflineWire *wire = map ? MapViewOfFile(map, FILE_MAP_WRITE | FILE_MAP_READ, 0, 0, sizeof *wire) : NULL;
    result->code = TR_OFFLINE_MISSING;
    if (wire) {
        wire->magic = OFFLINE_MAGIC; wire->code = TR_OFFLINE_MISSING;
        lstrcpynW(wire->source, source, COUNTOF(wire->source)); lstrcpynW(wire->target, target, COUNTOF(wire->target));
        wire->count = count;
        WCHAR *next = wire->text;
        for (int i = 0; i < count; i++) { lstrcpyW(next, texts[i]); next += lstrlenW(next) + 1; }
        Str cmd = {0}; str_add_quoted(&cmd, exe); str_addf(&cmd, L" --translate-offline %I64u", (uint64_t)(UINT_PTR)map);
        STARTUPINFOW si = {sizeof si}; PROCESS_INFORMATION pi;
        if (cmd.p && spawn_inheriting(exe, cmd.p, &si, &map, 1, &pi)) {
            HANDLE waits[] = {cancel, pi.hProcess}; DWORD wait = WaitForMultipleObjects(2, waits, FALSE, timeout * 1000);
            DWORD code = EXIT_FAIL;
            if (wait == WAIT_OBJECT_0 + 1 && GetExitCodeProcess(pi.hProcess, &code) && code == EXIT_OK) {
                result->code = wire->code <= TR_OFFLINE_INSTALL ? wire->code : TR_OFFLINE_FAILED;
                if (result->code == TR_OK) {
                    DWORD used = 0;
                    for (int i = 0; i < count; i++) {
                        DWORD length = wire->lengths[i];
                        if (!length || length >= COUNTOF(wire->output) - used) { result->code = TR_OFFLINE_FAILED; break; }
                        str_addn(&results[i].text, wire->output + used, length); used += length + 1;
                    }
                }
            } else {
                result->code = wait == WAIT_OBJECT_0 ? TR_CANCEL : TR_OFFLINE_FAILED;
                if (wait != WAIT_OBJECT_0 + 1) { TerminateProcess(pi.hProcess, EXIT_CANCELLED); WaitForSingleObject(pi.hProcess, 5000); }
            }
            for (int i = 0; i < pair_count; i++) {
                WCHAR path[MAX_PATH * 2] = {0}; config_path(pairs[i], pi.dwProcessId, path);
                if (*path) DeleteFileW(path);
            }
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        }
        str_free(&cmd); UnmapViewOfFile(wire);
    }
    if (map) CloseHandle(map);
}
void tr_offline_batch(const WCHAR **texts, int count, const WCHAR *source, const WCHAR *target, int timeout,
                      HANDLE cancel, TrResult *results)
{
    offline_batch(texts, count, source, target, timeout, cancel, results);
    for (int i = 0; i < count; i++) {
        results[i].code = results[0].code;
        if (results[i].code != TR_OK) str_free(&results[i].text);
    }
}
void tr_offline_run(const WCHAR *text, const WCHAR *source, const WCHAR *target, int timeout, HANDLE cancel, TrResult *result)
{
    tr_offline_batch(&text, 1, source, target, timeout, cancel, result);
}
static bool config_file(const OfflinePair *pair, WCHAR *path)
{
    config_path(pair, GetCurrentProcessId(), path); if (!*path) return false;
    /* Model file names are fixed ASCII names from the pinned manifest. */
    char yaml[2048]; int n = wsprintfA(yaml,
        "relative-paths: true\nmodels:\n- %s\nvocabs:\n- %s\n- %s\nshortlist:\n- %s\n- false\n"
        "beam-size: 1\nnormalize: 1.0\nword-penalty: 0\nmax-length-break: 128\nmini-batch-words: 512\n"
        "workspace: 128\nmax-length-factor: 2.0\nskip-cost: true\ncpu-threads: 2\nquiet: true\n"
        "quiet-translation: true\ngemm-precision: int8shiftAlphaAll\nalignment: soft\n",
        pair->model, pair->src_vocab, pair->dst_vocab, pair->lex);
    return write_file(path, yaml, n);
}
int tr_offline_helper(const WCHAR *handle)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    UINT_PTR value = 0;
    for (const WCHAR *p = handle; *p; p++) {
        if (*p < '0' || *p > '9' || value > (UINTPTR_MAX - 9) / 10) return EXIT_USAGE;
        value = value * 10 + *p - '0';
    }
    HANDLE map = (HANDLE)value;
    OfflineWire *wire = MapViewOfFile(map, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof *wire);
    if (!wire) return EXIT_FAIL;
    int exit_code = EXIT_USAGE;
    if (wire->magic != OFFLINE_MAGIC || !wire->count || wire->count > 256 || wire->source[31] || wire->target[31]) goto finished;
    unsigned offset = 0;
    for (unsigned i = 0; i < wire->count; i++) {
        while (offset < COUNTOF(wire->text) && wire->text[offset]) offset++;
        if (offset == COUNTOF(wire->text)) goto finished;
        offset++;
    }
    if (offset - wire->count > TR_TEXT_LIMIT) goto finished;
    const OfflinePair *pairs[2]; int count = directions(wire->source, wire->target, pairs);
    wire->code = TR_OFFLINE_MISSING; exit_code = EXIT_OK;
    if (!count || !installed(&engine_file)) goto finished;
    for (int i = 0; i < count; i++) for (int j = pairs[i]->first; j < pairs[i]->first + pairs[i]->count; j++)
        if (!installed(&model_files[j])) goto finished;
    wire->code = TR_OFFLINE_FAILED;
    WCHAR paths[2][MAX_PATH * 2] = {{0}}, dll[MAX_PATH * 2]; char configs[2][MAX_PATH * 6];
    const char *args[2] = {configs[0], configs[1]};
    bool ready = true;
    for (int i = 0; ready && i < count; i++) ready = config_file(pairs[i], paths[i]) &&
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, paths[i], -1, configs[i], sizeof configs[i], NULL, NULL);
    file_path(&engine_file, dll);
    HMODULE lib = ready ? LoadLibraryExW(dll, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32) : NULL;
    void *(*init)(const char **, int) = lib ? (void *)GetProcAddress(lib, "translator_initialize") : NULL;
    char *(*translate)(void *, const char *, bool) = lib ? (void *)GetProcAddress(lib, "translator_translate") : NULL;
    void (*release)(void *) = lib ? (void *)GetProcAddress(lib, "translator_free") : NULL;
    HMODULE ole = LoadLibraryExW(L"ole32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    void (WINAPI *free_text)(void *) = ole ? (void *)GetProcAddress(ole, "CoTaskMemFree") : NULL;
    if (init && translate && release && free_text) {
        void *engine = init(args, count);
        WCHAR *text = wire->text; DWORD used = 0;
        if (engine) wire->code = TR_OK;
        for (unsigned i = 0; engine && i < wire->count && wire->code == TR_OK; i++) {
            wire->code = TR_OFFLINE_FAILED;
            int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1, NULL, 0, NULL, NULL);
            char *input = bytes ? mem_alloc(bytes) : NULL;
            if (!input) break;
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1, input, bytes, NULL, NULL);
            char *output = translate(engine, input, false);
            if (output) {
                int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, output, -1, wire->output + used, COUNTOF(wire->output) - used);
                if (n > 1) { wire->code = TR_OK; wire->lengths[i] = n - 1; used += n; }
                free_text(output);
            }
            mem_free(input); text += lstrlenW(text) + 1;
        }
        if (engine) release(engine);
    }
    if (lib) FreeLibrary(lib);
    if (ole) FreeLibrary(ole);
    for (int i = 0; i < count; i++) if (paths[i][0]) DeleteFileW(paths[i]);
finished:
    UnmapViewOfFile(wire); CloseHandle(map); return exit_code;
}
