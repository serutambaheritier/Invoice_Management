#include "security.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ROTR32(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static const uint32_t K256[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

typedef struct {
    uint8_t data[64];
    uint32_t datalen;
    uint64_t bitlen;
    uint32_t state[8];
} SHA256Ctx;

static void sha256_transform(SHA256Ctx *ctx, const uint8_t block[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24) |
               ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) |
               ((uint32_t)block[i * 4 + 3]);
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROTR32(w[i - 15], 7) ^ ROTR32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROTR32(w[i - 2], 17) ^ ROTR32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];

    for (int i = 0; i < 64; i++) {
        uint32_t S1 = ROTR32(e, 6) ^ ROTR32(e, 11) ^ ROTR32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t temp1 = h + S1 + ch + K256[i] + w[i];
        uint32_t S0 = ROTR32(a, 2) ^ ROTR32(a, 13) ^ ROTR32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t temp2 = S0 + maj;

        h = g; g = f; f = e; e = d + temp1;
        d = c; c = b; b = a; a = temp1 + temp2;
    }

    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void sha256_init(SHA256Ctx *ctx) {
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
}

static void sha256_update(SHA256Ctx *ctx, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        ctx->data[ctx->datalen++] = data[i];
        if (ctx->datalen == 64) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void sha256_final(SHA256Ctx *ctx, uint8_t digest[32]) {
    uint32_t i = ctx->datalen;
    if (ctx->datalen < 56) {
        ctx->data[i++] = 0x80;
        while (i < 56) ctx->data[i++] = 0x00;
    } else {
        ctx->data[i++] = 0x80;
        while (i < 64) ctx->data[i++] = 0x00;
        sha256_transform(ctx, ctx->data);
        memset(ctx->data, 0, 56);
    }

    ctx->bitlen += (uint64_t)ctx->datalen * 8ULL;
    for (int j = 0; j < 8; j++) {
        ctx->data[63 - j] = (uint8_t)((ctx->bitlen >> (j * 8)) & 0xFFu);
    }
    sha256_transform(ctx, ctx->data);

    for (int j = 0; j < 8; j++) {
        digest[j * 4]     = (uint8_t)((ctx->state[j] >> 24) & 0xFFu);
        digest[j * 4 + 1] = (uint8_t)((ctx->state[j] >> 16) & 0xFFu);
        digest[j * 4 + 2] = (uint8_t)((ctx->state[j] >> 8) & 0xFFu);
        digest[j * 4 + 3] = (uint8_t)(ctx->state[j] & 0xFFu);
    }
}

void sha256_hash(const uint8_t *data, size_t len, uint8_t out_digest[32]) {
    SHA256Ctx ctx;
    sha256_init(&ctx);
    sha256_update(&ctx, data, len);
    sha256_final(&ctx, out_digest);
}

static void generate_salt(uint8_t salt[16]) {
    static uint64_t counter = 0;
    counter++;
    struct {
        time_t t;
        clock_t c;
        uint64_t cnt;
        uintptr_t stack_addr;
        uintptr_t fn_addr;
    } entropy;
    entropy.t = time(NULL);
    entropy.c = clock();
    entropy.cnt = counter;
    entropy.stack_addr = (uintptr_t)&entropy;
    entropy.fn_addr = (uintptr_t)&generate_salt;

    uint8_t digest[32];
    sha256_hash((const uint8_t *)&entropy, sizeof(entropy), digest);
    memcpy(salt, digest, 16);
}

static void stretch_hash(const uint8_t salt[16], const char *password, uint8_t out[32]) {
    size_t plen = password ? strlen(password) : 0;
    SHA256Ctx ctx;

    sha256_init(&ctx);
    sha256_update(&ctx, salt, 16);
    sha256_update(&ctx, (const uint8_t *)password, plen);
    sha256_final(&ctx, out);

    /* 10,000 rounds of salted key stretching */
    for (int round = 1; round < 10000; round++) {
        sha256_init(&ctx);
        sha256_update(&ctx, out, 32);
        sha256_update(&ctx, salt, 16);
        sha256_update(&ctx, (const uint8_t *)password, plen);
        sha256_final(&ctx, out);
    }
}

static void bytes_to_hex(const uint8_t *in, size_t len, char *out) {
    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < len; i++) {
        out[i * 2]     = hex[(in[i] >> 4) & 0x0Fu];
        out[i * 2 + 1] = hex[in[i] & 0x0Fu];
    }
    out[len * 2] = '\0';
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool hex_to_bytes(const char *hex_str, uint8_t *out, size_t byte_len) {
    for (size_t i = 0; i < byte_len; i++) {
        int hi = hex_val(hex_str[i * 2]);
        int lo = hex_val(hex_str[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

void sec_hash_password(const char *password, char *out_stored, size_t out_sz) {
    if (!out_stored || out_sz < 98) return;
    uint8_t salt[16];
    uint8_t digest[32];
    generate_salt(salt);
    stretch_hash(salt, password ? password : "", digest);

    char salt_hex[33];
    char digest_hex[65];
    bytes_to_hex(salt, 16, salt_hex);
    bytes_to_hex(digest, 32, digest_hex);
    snprintf(out_stored, out_sz, "%s:%s", salt_hex, digest_hex);
}

bool sec_verify_password(const char *password, const char *stored_hash) {
    if (!password || !stored_hash) return false;
    if (strlen(stored_hash) != 32 + 1 + 64 || stored_hash[32] != ':') return false;

    uint8_t salt[16];
    uint8_t expected[32];
    if (!hex_to_bytes(stored_hash, salt, 16)) return false;
    if (!hex_to_bytes(stored_hash + 33, expected, 32)) return false;

    uint8_t actual[32];
    stretch_hash(salt, password, actual);

    uint8_t diff = 0;
    for (int i = 0; i < 32; i++) {
        diff |= (uint8_t)(actual[i] ^ expected[i]);
    }
    return diff == 0;
}

