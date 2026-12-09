#include "json.h"

static void space(Json *j)
{
    while (j->text[j->pos] == ' ' || j->text[j->pos] == '\r' || j->text[j->pos] == '\n' || j->text[j->pos] == '\t') j->pos++;
}
static int hex(WCHAR c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static bool string_end(Json *j)
{
    while (j->text[j->pos]) {
        WCHAR c = j->text[j->pos++];
        if (c == '"') return true;
        if (c < 32) return false;
        if (c == '\\') {
            c = j->text[j->pos++];
            if (c == 'u') {
                for (int k = 0; k < 4; k++) if (hex(j->text[j->pos++]) < 0) return false;
            } else if (!c || !wcschr(L"\"\\/bfnrt", c)) return false;
        }
    }
    return false;
}
static int value(Json *j, int depth)
{
    if (depth > 48 || j->n >= 65536) return -1;
    space(j);
    if (j->n == j->cap) {
        int cap = j->cap ? j->cap * 2 : 128;
        JsonToken *v = mem_grow(j->v, cap * sizeof *v);
        if (!v) return -1;
        j->v = v; j->cap = cap;
    }
    int id = j->n++;
    j->v[id].start = j->pos;
    WCHAR c = j->text[j->pos++];
    if (c == '{' || c == '[') {
        j->v[id].type = c == '{' ? JSON_OBJECT : JSON_ARRAY;
        WCHAR end = c == '{' ? '}' : ']';
        space(j);
        if (j->text[j->pos] != end) for (;;) {
            if (c == '{') {
                space(j);
                if (j->text[j->pos] != '"' || value(j, depth + 1) < 0) return -1;
                space(j);
                if (j->text[j->pos++] != ':') return -1;
            }
            if (value(j, depth + 1) < 0) return -1;
            j->v[id].count++;
            space(j);
            if (j->text[j->pos] == end) break;
            if (j->text[j->pos++] != ',') return -1;
        }
        j->pos++;
    } else if (c == '"') {
        j->v[id].type = JSON_STRING;
        j->v[id].start++;
        if (!string_end(j)) return -1;
    } else {
        j->v[id].type = JSON_VALUE;
        j->pos--;
        const WCHAR *p = j->text + j->pos;
        if (c == 't' && !wcsncmp(p, L"true", 4)) j->pos += 4;
        else if (c == 'f' && !wcsncmp(p, L"false", 5)) j->pos += 5;
        else if (c == 'n' && !wcsncmp(p, L"null", 4)) j->pos += 4;
        else {
            if (*p == '-') p++;
            if (*p == '0') p++;
            else {
                if (*p < '1' || *p > '9') return -1;
                while (*p >= '0' && *p <= '9') p++;
            }
            if (*p == '.') { p++; if (*p < '0' || *p > '9') return -1; while (*p >= '0' && *p <= '9') p++; }
            if (*p == 'e' || *p == 'E') {
                p++; if (*p == '+' || *p == '-') p++;
                if (*p < '0' || *p > '9') return -1;
                while (*p >= '0' && *p <= '9') p++;
            }
            j->pos = (int)(p - j->text);
        }
    }
    j->v[id].end = j->pos - (j->v[id].type == JSON_STRING);
    j->v[id].next = j->n;
    return id;
}
bool json_parse(Json *j, const WCHAR *text)
{
    memset(j, 0, sizeof *j); j->text = text;
    if (!text || value(j, 0) < 0) { json_free(j); return false; }
    space(j);
    if (text[j->pos]) { json_free(j); return false; }
    return true;
}
void json_free(Json *j) { mem_free(j->v); memset(j, 0, sizeof *j); }
bool json_string(const Json *j, int id, Str *out)
{
    if (id < 0 || id >= j->n || j->v[id].type != JSON_STRING) return false;
    const JsonToken *v = &j->v[id];
    for (int i = v->start; i < v->end; i++) {
        WCHAR c = j->text[i];
        if (c == '\\') {
            c = j->text[++i];
            if (c == 'u') { c = 0; for (int k = 0; k < 4; k++) c = (WCHAR)(c * 16 + hex(j->text[++i])); }
            else if (c == 'b') c = '\b'; else if (c == 'f') c = '\f'; else if (c == 'n') c = '\n';
            else if (c == 'r') c = '\r'; else if (c == 't') c = '\t';
        }
        if (!c) return false; /* embedded NUL cannot be represented by Win32 text controls */
        str_addn(out, &c, 1);
    }
    if (!out->p) str_add(out, L"");
    return true;
}
int json_pointer(const Json *j, const WCHAR *path)
{
    int id = 0;
    while (*path) {
        if (*path++ != '/') return -1;
        Str key = {0};
        while (*path && *path != '/') {
            WCHAR c = *path++;
            if (c == '~') { if (*path != '0' && *path != '1') { str_free(&key); return -1; } c = *path++ == '0' ? '~' : '/'; }
            str_addn(&key, &c, 1);
        }
        int found = -1;
        if (j->v[id].type == JSON_OBJECT) {
            for (int k = id + 1; k < j->v[id].next;) {
                Str name = {0};
                bool match = json_string(j, k, &name) && !lstrcmpW(name.p ? name.p : L"", key.p ? key.p : L"");
                str_free(&name);
                int val = k + 1;
                if (match) { found = val; break; }
                k = j->v[val].next;
            }
        } else if (j->v[id].type == JSON_ARRAY && key.n && (key.n == 1 || key.p[0] != '0')) {
            int n = 0;
            for (int k = 0; k < key.n; k++) {
                if (key.p[k] < '0' || key.p[k] > '9' || n > 65536) { n = -1; break; }
                n = n * 10 + key.p[k] - '0';
            }
            if (n >= 0 && n < j->v[id].count) { found = id + 1; while (n--) found = j->v[found].next; }
        }
        str_free(&key);
        if (found < 0) return -1;
        id = found;
    }
    return id;
}
static bool expand(const WCHAR *s, const WCHAR *text, const WCHAR *src, const WCHAR *dst, const WCHAR *model, Str *out)
{
    while (*s) {
        if (s[0] == '$' && s[1] == '{') {
            const WCHAR *v = NULL;
            if (!wcsncmp(s, L"${text}", 7)) v = text, s += 7;
            else if (!wcsncmp(s, L"${source}", 9)) v = src, s += 9;
            else if (!wcsncmp(s, L"${target}", 9)) v = dst, s += 9;
            else if (!wcsncmp(s, L"${model}", 8)) v = model, s += 8;
            if (!v) return false;
            str_add(out, v);
        } else str_addn(out, s++, 1);
    }
    return true;
}
bool json_template(const Json *j, const WCHAR *text, const WCHAR *source, const WCHAR *target, const WCHAR *model, Str *out)
{
    int pos = 0;
    for (int i = 0; i < j->n; i++) {
        const JsonToken *v = &j->v[i];
        if (v->type != JSON_STRING) continue;
        /* Keys are followed by a colon; leave their spelling and escapes intact. */
        int after = v->end + 1;
        while (j->text[after] == ' ' || j->text[after] == '\r' || j->text[after] == '\n' || j->text[after] == '\t') after++;
        if (j->text[after] == ':') continue;
        str_addn(out, j->text + pos, v->start - 1 - pos);
        Str decoded = {0}, replaced = {0};
        bool ok = json_string(j, i, &decoded) && expand(decoded.p ? decoded.p : L"", text, source, target, model, &replaced);
        if (ok) str_add_json(out, replaced.p ? replaced.p : L"");
        str_free(&decoded); str_free(&replaced);
        if (!ok) return false;
        pos = v->end + 1;
    }
    str_add(out, j->text + pos);
    return true;
}
