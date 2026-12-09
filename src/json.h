/* Bounded JSON tree and RFC 6901 string extraction; offsets refer to UTF-16 input. */
#pragma once
#include "common.h"
enum { JSON_OBJECT = 1, JSON_ARRAY, JSON_STRING, JSON_VALUE };
typedef struct { int type, start, end, next, count; } JsonToken;
typedef struct { const WCHAR *text; JsonToken *v; int n, cap, pos; } Json;
bool json_parse(Json *j, const WCHAR *text);
void json_free(Json *j);
bool json_string(const Json *j, int token, Str *out);
int json_pointer(const Json *j, const WCHAR *path);
/* Expand variables in string values only. Unknown variables are an error. */
bool json_template(const Json *j, const WCHAR *text, const WCHAR *source, const WCHAR *target,
                   const WCHAR *model, Str *out);
