/**
 * @file glyph_cmp.c
 * @brief Prints what renderer.c takes from SDL_ttf for every glyph of a font at a size:
 *        built once against the real SDL_ttf and once against web/shim, the two outputs
 *        must be identical (run_glyph_cmp.sh diffs them).
 *
 * Glyphs are asked for the way renderer.c asks: a code point the face lacks becomes its
 * substitute() first, so the real SDL_ttf's HarfBuzz fallbacks never come into play.
 *
 * Usage: glyph_cmp FONT.ttf SIZE
 */
#include <SDL.h>
#include <SDL_ttf.h>
#include <stdio.h>
#include <stdlib.h>

/** @brief FNV-1a of a coverage block. */
static uint32_t fnv(const uint8_t *p, size_t n, uint32_t h) {
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}

/** @brief renderer.c substitute(): an ASCII stand-in for a code point the face lacks. */
static uint32_t substitute(uint32_t cp) {
    switch (cp) {
    case 0x2018: case 0x2019: case 0x201A: case 0x2032: return '\'';
    case 0x201C: case 0x201D: case 0x201E: case 0x2033: return '"';
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2212: return '-';
    case 0x2014: case 0x2015: return '-';
    case 0x2026: return '.';
    case 0x2022: case 0x00B7: return '*';
    case 0x203A: return '>';
    case 0x2039: return '<';
    default: return '?';
    }
}

/**
 * @brief renderer.c glyph_draw(): the trimmed coverage of one glyph and its offset.
 * @return 0 when there was nothing to draw.
 */
static int glyph(TTF_Font *font, int ascent, uint32_t cp) {
    if (!TTF_GlyphIsProvided32(font, cp)) cp = substitute(cp);
    int minx, maxx, miny, maxy, adv;
    if (TTF_GlyphMetrics32(font, cp, &minx, &maxx, &miny, &maxy, &adv) != 0) return 0;
    printf("U+%04X prov=%d adv=%d min=%d", cp, TTF_GlyphIsProvided32(font, cp) != 0, adv, minx);
    SDL_Surface *s = TTF_RenderGlyph32_Blended(font, cp, (SDL_Color){ 255, 255, 255, 255 });
    if (!s) { printf(" no-surface\n"); return 0; }
    if (s->format->format != SDL_PIXELFORMAT_ARGB8888) {
        SDL_Surface *c = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_ARGB8888, 0);
        SDL_FreeSurface(s);
        s = c;
    }
    int top = s->h, bottom = -1, left = s->w, right = -1;
    for (int y = 0; y < s->h; y++) {
        const uint32_t *row = (const uint32_t *)((const uint8_t *)s->pixels + y * s->pitch);
        for (int x = 0; x < s->w; x++)
            if (row[x] >> 24) {
                if (y < top) top = y;
                if (y > bottom) bottom = y;
                if (x < left) left = x;
                if (x > right) right = x;
            }
    }
    if (bottom < top) { printf(" blank\n"); SDL_FreeSurface(s); return 1; }
    int w = right - left + 1, h = bottom - top + 1;
    uint32_t hash = 2166136261u;
    for (int y = 0; y < h; y++) {
        const uint32_t *row = (const uint32_t *)((const uint8_t *)s->pixels + (y + top) * s->pitch);
        for (int x = 0; x < w; x++) { uint8_t a = (uint8_t)(row[x + left] >> 24); hash = fnv(&a, 1, hash); }
    }
    printf(" ox=%d oy=%d %dx%d %08x\n", (minx < 0 ? minx : 0) + left, top - ascent, w, h, hash);
    SDL_FreeSurface(s);
    return 1;
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    if (TTF_Init() < 0) return 1;
    TTF_Font *f = TTF_OpenFont(argv[1], atoi(argv[2]));
    if (!f) return 1;
    TTF_SetFontHinting(f, TTF_HINTING_LIGHT);
    TTF_SetFontKerning(f, 1);
    int ascent = TTF_FontAscent(f);
    printf("ascent=%d height=%d\n", ascent, TTF_FontHeight(f));
    static const uint32_t ranges[][2] = { { 0x20, 0x17F }, { 0x2010, 0x2044 }, { 0x2190, 0x2193 }, { 0x25A0, 0x25CF } };
    for (size_t r = 0; r < sizeof(ranges) / sizeof(ranges[0]); r++)
        for (uint32_t cp = ranges[r][0]; cp <= ranges[r][1]; cp++) glyph(f, ascent, cp);
    static const char pairs[] = "AVAWAYATLTLVTaToTeVaVoWaYoFaPaf.r.y.\"A";
    for (int i = 0; pairs[i] && pairs[i + 1]; i += 2)
        printf("kern %c%c=%d\n", pairs[i], pairs[i + 1], TTF_GetFontKerningSizeGlyphs32(f, (uint8_t)pairs[i], (uint8_t)pairs[i + 1]));
    TTF_CloseFont(f);
    return 0;
}
