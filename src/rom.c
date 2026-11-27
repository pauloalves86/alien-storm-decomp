#include "alien_storm.h"

#include "miniz.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* Self-contained SHA-256 implementation (FIPS 180-4) */
static const uint32_t s_sha256_k[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static inline uint32_t rotr32(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32u - n));
}

typedef struct {
    uint32_t state[8];
    uint64_t bitcount;
    uint8_t  buf[64];
    size_t   buflen;
} sha256_ctx_t;

static void sha256_transform(sha256_ctx_t *ctx, const uint8_t block[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = ((uint32_t)block[i * 4] << 24) |
               ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) |
               (uint32_t)block[i * 4 + 3];
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];

    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t temp1 = h + S1 + ch + s_sha256_k[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t temp2 = S0 + maj;

        h = g; g = f; f = e; e = d + temp1;
        d = c; c = b; b = a; a = temp1 + temp2;
    }

    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

void as_sha256_hex(const uint8_t *data, size_t len, char out_hex[65]) {
    sha256_ctx_t ctx;
    ctx.state[0] = 0x6a09e667u; ctx.state[1] = 0xbb67ae85u;
    ctx.state[2] = 0x3c6ef372u; ctx.state[3] = 0xa54ff53au;
    ctx.state[4] = 0x510e527fu; ctx.state[5] = 0x9b05688cu;
    ctx.state[6] = 0x1f83d9abu; ctx.state[7] = 0x5be0cd19u;
    ctx.bitcount = 0;
    ctx.buflen = 0;

    size_t offset = 0;
    while (offset < len) {
        size_t take = 64 - ctx.buflen;
        if (take > len - offset) {
            take = len - offset;
        }
        memcpy(ctx.buf + ctx.buflen, data + offset, take);
        ctx.buflen += take;
        offset += take;
        if (ctx.buflen == 64) {
            sha256_transform(&ctx, ctx.buf);
            ctx.bitcount += 512;
            ctx.buflen = 0;
        }
    }

    ctx.bitcount += (uint64_t)ctx.buflen * 8u;
    ctx.buf[ctx.buflen++] = 0x80u;
    if (ctx.buflen > 56) {
        memset(ctx.buf + ctx.buflen, 0, 64 - ctx.buflen);
        sha256_transform(&ctx, ctx.buf);
        ctx.buflen = 0;
    }
    memset(ctx.buf + ctx.buflen, 0, 56 - ctx.buflen);
    for (int i = 0; i < 8; ++i) {
        ctx.buf[56 + i] = (uint8_t)(ctx.bitcount >> (56 - i * 8));
    }
    sha256_transform(&ctx, ctx.buf);

    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 8; ++i) {
        for (int b = 0; b < 4; ++b) {
            uint8_t byte = (uint8_t)(ctx.state[i] >> (24 - b * 8));
            out_hex[i * 8 + b * 2] = hex[byte >> 4];
            out_hex[i * 8 + b * 2 + 1] = hex[byte & 0xFu];
        }
    }
    out_hex[64] = '\0';
}

uint16_t as_rom_compute_checksum(const uint8_t *rom, size_t size) {
    uint16_t sum = 0;
    for (size_t off = 0x200u; off + 1 < size; off += 2u) {
        uint16_t w = (uint16_t)(((uint16_t)rom[off] << 8) | rom[off + 1]);
        sum = (uint16_t)(sum + w);
    }
    return sum;
}

static bool has_rom_extension(const char *name) {
    const char *dot = strrchr(name, '.');
    if (!dot) return false;
    char ext[8] = {0};
    for (size_t i = 0; i < sizeof(ext) - 1 && dot[1 + i]; ++i) {
        ext[i] = (char)tolower((unsigned char)dot[1 + i]);
    }
    return strcmp(ext, "md") == 0 || strcmp(ext, "bin") == 0 || strcmp(ext, "gen") == 0;
}

/* Reads the ROM from a .zip: the ROM-named entry of the right size, or else
 * the only entry of the right size. */
static bool read_rom_from_zip(const char *path, uint8_t *out, size_t *out_len) {
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    if (!mz_zip_reader_init_file(&zip, path, 0)) {
        return false;
    }
    int pick = -1, sized = 0, sized_index = -1;
    mz_uint count = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st) || st.m_is_directory) continue;
        if (st.m_uncomp_size != AS_EXPECTED_ROM_SIZE) continue;
        ++sized;
        sized_index = (int)i;
        if (pick < 0 && has_rom_extension(st.m_filename)) pick = (int)i;
    }
    if (pick < 0 && sized == 1) pick = sized_index;

    bool ok = pick >= 0 &&
              mz_zip_reader_extract_to_mem(&zip, (mz_uint)pick, out, AS_EXPECTED_ROM_SIZE, 0);
    mz_zip_reader_end(&zip);
    if (ok) *out_len = AS_EXPECTED_ROM_SIZE;
    return ok;
}

/* Reads a raw ROM, or a zipped one (detected by its "PK" signature). */
static bool read_rom_file(const char *path, uint8_t *out, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return false;
    }
    uint8_t sig[4] = {0};
    size_t got = fread(sig, 1, sizeof(sig), fp);
    if (got == 4 && sig[0] == 'P' && sig[1] == 'K' && sig[2] == 3 && sig[3] == 4) {
        fclose(fp);
        return read_rom_from_zip(path, out, out_len);
    }
    rewind(fp);
    *out_len = fread(out, 1, AS_EXPECTED_ROM_SIZE, fp);
    fclose(fp);
    return true;
}

bool as_rom_load(md_system_t *sys, const char *path) {
    if (!sys || !path) {
        return false;
    }
    memset(sys->rom, 0, sizeof(sys->rom));
    size_t nread = 0;
    if (!read_rom_file(path, sys->rom, &nread) || nread != AS_EXPECTED_ROM_SIZE) {
        return false;
    }

    md_rom_info_t *info = &sys->rom_info;
    memset(info, 0, sizeof(*info));
    snprintf(info->path, sizeof(info->path), "%s", path);
    info->size = nread;
    as_sha256_hex(sys->rom, nread, info->sha256_hex);
    info->sha256_matches = (strcmp(info->sha256_hex, AS_EXPECTED_SHA256) == 0);
    info->header_checksum = (uint16_t)(((uint16_t)sys->rom[0x18E] << 8) | sys->rom[0x18F]);
    info->computed_checksum = as_rom_compute_checksum(sys->rom, nread);
    info->checksum_matches = (info->header_checksum == info->computed_checksum);

    memcpy(info->console_name, &sys->rom[0x100], 16);
    info->console_name[16] = '\0';
    memcpy(info->copyright, &sys->rom[0x110], 16);
    info->copyright[16] = '\0';
    memcpy(info->serial, &sys->rom[0x180], 14);
    info->serial[14] = '\0';
    return true;
}
