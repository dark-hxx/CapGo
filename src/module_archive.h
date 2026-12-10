#pragma once
#include "common.h"
bool win_md5(const BYTE *data, DWORD bytes, BYTE digest[16]); /* Baidu API request signature */
void module_sha256(const uint8_t *data, size_t size, uint8_t hash[32]);
bool module_verify_file(const WCHAR *path, DWORD expected_size, const uint8_t expected_hash[32]);
bool module_inflate(const uint8_t *input, size_t size, uint8_t *output, size_t capacity);
