/**
 * @file picture.c
 * @brief Pictures in eVenture Studio (picture.h).
 */
#include "picture.h"

#include "reader.h"

#include <SDL.h>
#include <SDL_opengl.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define CACHE 8

/** A decoded picture with the key of its bytes. */
typedef struct {
    uint32_t key;
    size_t   size;
    Picture  pic;
    unsigned used;
} Entry;

static Entry cache[CACHE];
static unsigned tick;

/** @brief FNV-1a of the bytes (with their size, the cache's key). */
static uint32_t fnv(const unsigned char *d, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) h = (h ^ d[i]) * 16777619u;
    return h;
}

const Picture *picture_decode(const unsigned char *data, size_t size) {
    if (!data || !size) return NULL;
    uint32_t key = fnv(data, size);
    Entry *old = &cache[0];
    for (int i = 0; i < CACHE; i++) {
        if (cache[i].pic.rgba && cache[i].key == key && cache[i].size == size) {
            cache[i].used = ++tick;
            return &cache[i].pic;
        }
        if (!cache[i].pic.rgba || cache[i].used < old->used) old = &cache[i];
    }
    int w = 0, h = 0;
    uint8_t *rgba = mw_picture_decode(data, size, &w, &h);
    if (!rgba) return NULL;
    free(old->pic.rgba);
    if (old->pic.texture) glDeleteTextures(1, &old->pic.texture);
    old->key = key;
    old->size = size;
    old->pic = (Picture){ rgba, w, h, 0 };
    old->used = ++tick;
    return &old->pic;
}

uint32_t picture_texture(const Picture *p) {
    Picture *q = (Picture *)p;
    if (!q->texture) {
        glGenTextures(1, &q->texture);
        glBindTexture(GL_TEXTURE_2D, q->texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, q->w, q->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, q->rgba);
    }
    return q->texture;
}

void picture_cache_clear(void) {
    for (int i = 0; i < CACHE; i++) {
        free(cache[i].pic.rgba);
        if (cache[i].pic.texture) glDeleteTextures(1, &cache[i].pic.texture);
    }
    memset(cache, 0, sizeof(cache));
}

int is_jpeg(const unsigned char *d, size_t n) { return n > 3 && d[0] == 0xFF && d[1] == 0xD8 && d[2] == 0xFF; }

/** @brief Big-endian 32 bits. */
static void be32(unsigned char *p, uint32_t v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }

/** @brief Append a PNG chunk (length, type, data, CRC). */
static size_t chunk(unsigned char *out, const char *type, const unsigned char *data, size_t n) {
    be32(out, (uint32_t)n);
    memcpy(out + 4, type, 4);
    if (n) memcpy(out + 8, data, n);
    uLong crc = crc32(0L, out + 4, (uInt)(n + 4));
    be32(out + 8 + n, (uint32_t)crc);
    return n + 12;
}

unsigned char *png_encode(const uint8_t *rgba, int w, int h, size_t *size) {
    size_t row = (size_t)w * 4 + 1, raw_n = row * (size_t)h;
    unsigned char *raw = malloc(raw_n);
    uLongf zn = compressBound((uLong)raw_n);
    unsigned char *z = malloc(zn), *out = NULL;
    if (!raw || !z) goto done;
    for (int y = 0; y < h; y++) { /* filter "Up" per row: smaller files than none */
        unsigned char *r = raw + (size_t)y * row;
        const uint8_t *cur = rgba + (size_t)y * w * 4, *up = y ? cur - (size_t)w * 4 : NULL;
        r[0] = up ? 2 : 0;
        for (size_t i = 0; i < (size_t)w * 4; i++) r[1 + i] = (unsigned char)(cur[i] - (up ? up[i] : 0));
    }
    if (compress2(z, &zn, raw, (uLong)raw_n, 6) != Z_OK) goto done;
    out = malloc(8 + 25 + 12 + zn + 12);
    if (!out) goto done;
    static const unsigned char sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    memcpy(out, sig, 8);
    unsigned char ihdr[13];
    be32(ihdr, (uint32_t)w);
    be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0; /* 8-bit RGBA, no interlace */
    size_t n = 8;
    n += chunk(out + n, "IHDR", ihdr, 13);
    n += chunk(out + n, "IDAT", z, zn);
    n += chunk(out + n, "IEND", NULL, 0);
    *size = n;
done:
    free(raw);
    free(z);
    return out;
}

/** @brief Scale RGBA down by area averaging so its longest side is max. @return malloc'd, *w / *h updated. */
static uint8_t *shrink(const uint8_t *src, int *w, int *h, int max) {
    double k = (double)max / (*w > *h ? *w : *h);
    int dw = (int)(*w * k + 0.5), dh = (int)(*h * k + 0.5);
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    uint8_t *dst = malloc((size_t)dw * (size_t)dh * 4);
    if (!dst) return NULL;
    for (int y = 0; y < dh; y++) {
        int y0 = y * *h / dh, y1 = (y + 1) * *h / dh;
        if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < dw; x++) {
            int x0 = x * *w / dw, x1 = (x + 1) * *w / dw;
            if (x1 <= x0) x1 = x0 + 1;
            unsigned sum[4] = { 0, 0, 0, 0 }, n = 0;
            for (int sy = y0; sy < y1; sy++)
                for (int sx = x0; sx < x1; sx++, n++)
                    for (int c = 0; c < 4; c++) sum[c] += src[((size_t)sy * *w + sx) * 4 + c];
            for (int c = 0; c < 4; c++) dst[((size_t)y * dw + x) * 4 + c] = (uint8_t)((sum[c] + n / 2) / n);
        }
    }
    *w = dw;
    *h = dh;
    return dst;
}

int picture_prepare(const unsigned char *data, size_t size, int jpeg, unsigned char **out, size_t *out_size, const char **ext) {
    int w = 0, h = 0;
    uint8_t *rgba = mw_picture_decode(data, size, &w, &h);
    if (!rgba) {
#ifdef __EMSCRIPTEN__
        return -1; /* the browser is decoding it: the next ask has it, or says it's not a picture */
#else
        return 0;
#endif
    }
    int ok = 0;
    if (jpeg && (w > h ? w : h) <= PICTURE_MAX) { /* a JPEG stays as it is */
        *out = malloc(size);
        if (*out) { memcpy(*out, data, size); *out_size = size; *ext = ".jpg"; ok = 1; }
    } else {
        uint8_t *px = rgba;
        if ((w > h ? w : h) > PICTURE_MAX) px = shrink(rgba, &w, &h, PICTURE_MAX);
        if (px) {
            *out = png_encode(px, w, h, out_size); /* JPEG re-encoding needs a codec Studio doesn't have: PNG */
            *ext = ".png";
            ok = *out != NULL;
            if (px != rgba) free(px);
        }
    }
    free(rgba);
    return ok;
}
