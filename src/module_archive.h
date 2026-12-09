#pragma once
#include "common.h"
void module_sha256(const uint8_t *data, size_t size, uint8_t hash[32]);
bool module_inflate(const uint8_t *input, size_t size, uint8_t *output, size_t capacity);
