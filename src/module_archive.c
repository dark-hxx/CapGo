/* Shared bounded module hashing and DEFLATE decoding, extracted from ocr_get.c. */
#include "module_archive.h"
#include <bcrypt.h>
/* ---- SHA-256 ---- */

static const uint32_t kSha[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
    0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
    0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
    0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
    0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

static inline uint32_t ror(uint32_t v, int n) { return v >> n | v << (32 - n); }

static void sha_block(uint32_t h[8], const uint8_t *p)
{
    uint32_t w[64], s[8];
    for (int i = 0; i < 16; i++)
        w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++)
        w[i] = w[i - 16] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] +
               (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(s, h, sizeof s);
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = s[7] + (ror(s[4], 6) ^ ror(s[4], 11) ^ ror(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + kSha[i] + w[i];
        uint32_t t2 = (ror(s[0], 2) ^ ror(s[0], 13) ^ ror(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        memmove(s + 1, s, 7 * sizeof s[0]);
        s[4] += t1;
        s[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++)
        h[i] += s[i];
}

/* Windows 10 provides built-in hash handles. Loading bcrypt here keeps
 * model verification off the capture startup path. */
static bool system_hash(BCRYPT_ALG_HANDLE algorithm, const BYTE *data, DWORD bytes, BYTE *digest, DWORD length)
{
    HMODULE dll = LoadLibraryExW(L"bcrypt.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll) return false;
    __typeof__(&BCryptHash) hash = (void *)GetProcAddress(dll, "BCryptHash");
    bool ok = hash && hash(algorithm, NULL, 0, (BYTE *)data, bytes, digest, length) >= 0;
    FreeLibrary(dll);
    return ok;
}

bool win_md5(const BYTE *data, DWORD bytes, BYTE digest[16])
{
    return system_hash(BCRYPT_MD5_ALG_HANDLE, data, bytes, digest, 16);
}

void module_sha256(const uint8_t *p, size_t n, uint8_t out[32])
{
    if (n <= MAXDWORD && system_hash(BCRYPT_SHA256_ALG_HANDLE, p, (DWORD)n, out, 32)) return;
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    uint8_t tail[128] = {0};
    size_t whole = n & ~(size_t)63, rest = n - whole, pad = rest < 56 ? 64 : 128;
    for (size_t i = 0; i < whole; i += 64)
        sha_block(h, p + i);
    memcpy(tail, p + whole, rest);
    tail[rest] = 0x80;
    for (int i = 0; i < 8; i++)
        tail[pad - 1 - i] = (uint8_t)((uint64_t)n * 8 >> (i * 8));
    for (size_t i = 0; i < pad; i += 64)
        sha_block(h, tail + i);
    for (int i = 0; i < 32; i++)
        out[i] = (uint8_t)(h[i / 4] >> (24 - i % 4 * 8));
}

/* ---- inflate (RFC 1951): the whole input to the whole output ---- */

typedef struct {
    const uint8_t *in;
    size_t inlen, inpos;
    uint64_t bits;
    int nbits;
    uint8_t *out;
    size_t outlen, outpos;
} Inf;

#define FAST 10 /* codes up to this long are read with one look into a table */

typedef struct {
    uint16_t count[16], symbol[288];
    uint16_t fast[1 << FAST]; /* by the next FAST bits: symbol << 4 | the code's length; 0 for a longer code */
} Huff;

static uint32_t take(Inf *s, int n)
{
    while (s->nbits < n && s->inpos < s->inlen) {
        s->bits |= (uint64_t)s->in[s->inpos++] << s->nbits;
        s->nbits += 8;
    }
    uint32_t v = (uint32_t)s->bits & ((1u << n) - 1);
    s->bits >>= n;
    s->nbits -= n; /* below zero past the end: caught by the callers' bounds */
    return v;
}

static void huff_build(Huff *h, const uint8_t *len, int n)
{
    uint16_t offs[16];
    memset(h->count, 0, sizeof h->count);
    for (int i = 0; i < n; i++)
        h->count[len[i]]++;
    h->count[0] = 0;
    offs[1] = 0;
    for (int l = 1; l < 15; l++)
        offs[l + 1] = (uint16_t)(offs[l] + h->count[l]);
    for (int i = 0; i < n; i++)
        if (len[i])
            h->symbol[offs[len[i]]++] = (uint16_t)i;
    /* the table: every short code, written as its bits arrive (last bit first), with all that can follow it */
    uint16_t next[16];
    unsigned code = 0;
    for (int l = 1; l <= 15; l++) {
        code = (code + h->count[l - 1]) << 1;
        next[l] = (uint16_t)code;
    }
    memset(h->fast, 0, sizeof h->fast);
    for (int i = 0; i < n; i++) {
        int l = len[i];
        if (!l)
            continue;
        unsigned c = next[l]++, r = 0;
        if (l > FAST)
            continue;
        for (int b = 0; b < l; b++)
            r |= (c >> b & 1) << (l - 1 - b);
        for (unsigned j = r; j < 1u << FAST; j += 1u << l)
            h->fast[j] = (uint16_t)(i << 4 | l);
    }
}

static int huff_read(Inf *s, const Huff *h)
{
    while (s->nbits < 15 && s->inpos < s->inlen) {
        s->bits |= (uint64_t)s->in[s->inpos++] << s->nbits;
        s->nbits += 8;
    }
    unsigned e = h->fast[s->bits & ((1u << FAST) - 1)];
    if (e) {
        s->bits >>= e & 15;
        s->nbits -= (int)(e & 15);
        return (int)(e >> 4);
    }
    int code = 0, first = 0, index = 0; /* a longer code: bit by bit */
    for (int len = 1; len <= 15; len++) {
        code |= (int)take(s, 1);
        int count = h->count[len];
        if (code - count < first)
            return h->symbol[index + (code - first)];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    return -1;
}

static bool inflate_codes(Inf *s, const Huff *lit, const Huff *dist)
{
    static const uint16_t lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t dbase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const uint8_t dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
        int sym = huff_read(s, lit);
        if (sym < 0 || s->nbits < 0)
            return false;
        if (sym < 256) {
            if (s->outpos >= s->outlen)
                return false;
            s->out[s->outpos++] = (uint8_t)sym;
        } else if (sym == 256) {
            return true;
        } else {
            if ((sym -= 257) >= 29)
                return false;
            size_t len = lbase[sym] + take(s, lext[sym]);
            int d = huff_read(s, dist);
            if (d < 0 || d >= 30)
                return false;
            size_t back = dbase[d] + take(s, dext[d]);
            if (back > s->outpos || len > s->outlen - s->outpos)
                return false;
            uint8_t *to = s->out + s->outpos;
            for (size_t i = 0; i < len; i++) /* may overlap itself: byte by byte */
                to[i] = to[i - back];
            s->outpos += len;
        }
    }
}

bool module_inflate(const uint8_t *in, size_t inlen, uint8_t *out, size_t outlen)
{
    static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    Inf s = {in, inlen, 0, 0, 0, out, outlen, 0};
    Huff *lit = mem_alloc(2 * sizeof(Huff));
    if (!lit) return false;
    Huff *dist = lit + 1;
    bool ok = true;
    for (uint32_t last = 0; ok && !last;) {
        last = take(&s, 1);
        uint32_t type = take(&s, 2);
        uint8_t len[320];
        if (type == 0) { /* stored: from the next whole byte, giving back the bytes read ahead */
            if (s.nbits > 0)
                s.inpos -= (size_t)(s.nbits / 8);
            s.bits = 0, s.nbits = 0;
            if (s.inpos + 4 > s.inlen)
                ok = false;
            else {
                size_t n = s.in[s.inpos] | (size_t)s.in[s.inpos + 1] << 8;
                s.inpos += 4;
                ok = n <= s.inlen - s.inpos && n <= s.outlen - s.outpos;
                if (ok) {
                    memcpy(s.out + s.outpos, s.in + s.inpos, n);
                    s.inpos += n, s.outpos += n;
                }
            }
        } else if (type == 1) { /* the fixed codes */
            int i = 0;
            for (; i < 144; i++) len[i] = 8;
            for (; i < 256; i++) len[i] = 9;
            for (; i < 280; i++) len[i] = 7;
            for (; i < 288; i++) len[i] = 8;
            huff_build(lit, len, 288);
            memset(len, 5, 30);
            huff_build(dist, len, 30);
            ok = inflate_codes(&s, lit, dist);
        } else if (type == 2) { /* codes sent with the block */
            int nlen = (int)take(&s, 5) + 257, ndist = (int)take(&s, 5) + 1, ncode = (int)take(&s, 4) + 4, i = 0;
            memset(len, 0, sizeof len);
            for (; i < ncode; i++)
                len[order[i]] = (uint8_t)take(&s, 3);
            huff_build(lit, len, 19);
            for (i = 0; ok && i < nlen + ndist;) {
                int sym = huff_read(&s, lit), rep = 1, v = sym;
                if (sym < 0 || s.nbits < 0)
                    ok = false;
                else if (sym == 16) {
                    ok = i > 0;
                    v = ok ? len[i - 1] : 0;
                    rep = 3 + (int)take(&s, 2);
                } else if (sym == 17) {
                    v = 0, rep = 3 + (int)take(&s, 3);
                } else if (sym == 18) {
                    v = 0, rep = 11 + (int)take(&s, 7);
                }
                if (i + rep > nlen + ndist)
                    ok = false;
                for (; ok && rep > 0; rep--)
                    len[i++] = (uint8_t)v;
            }
            if (ok) {
                uint8_t dl[32];
                memcpy(dl, len + nlen, (size_t)ndist);
                huff_build(lit, len, nlen);
                huff_build(dist, dl, ndist);
                ok = inflate_codes(&s, lit, dist);
            }
        } else {
            ok = false;
        }
    }
    mem_free(lit);
    return ok && s.outpos == outlen;
}

bool module_verify_file(const WCHAR *path, DWORD expected_size, const uint8_t expected_hash[32])
{
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size; bool ok = GetFileSizeEx(file, &size) && size.QuadPart == expected_size;
    HANDLE map = ok ? CreateFileMappingW(file, NULL, PAGE_READONLY, 0, 0, NULL) : NULL;
    void *data = map ? MapViewOfFile(map, FILE_MAP_READ, 0, 0, expected_size) : NULL;
    uint8_t actual[32];
    if (data) module_sha256(data, expected_size, actual);
    ok = data && !memcmp(actual, expected_hash, sizeof actual);
    if (data) UnmapViewOfFile(data);
    if (map) CloseHandle(map);
    CloseHandle(file); return ok;
}
