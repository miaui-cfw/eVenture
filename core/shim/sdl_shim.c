/**
 * @file sdl_shim.c
 * @brief SDL2 / SDL_ttf / SDL_image stand-ins for NekoReader's renderer (renderer.c, comic.c) in
 *        the reader core: surfaces, FreeType glyphs placed the way SDL_ttf 2.24 places them,
 *        fonts from memory, and pictures decoded by the program (mw_picture_decode()).
 *
 * Text must match the console pixel for pixel, so every TTF_* call returns what SDL_ttf
 * returns for the same face (tests/glyph_cmp.c checks it glyph by glyph against the real
 * library). Only what renderer.c reads is reproduced: metrics, ascent / height, kerning and
 * the coverage of one glyph drawn at the pen.
 */
#include "SDL.h"
#include "SDL_image.h"
#include "SDL_ttf.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* surfaces                                                             */
/* ------------------------------------------------------------------ */

/** @brief A surface and its format in one block (freed together). */
typedef struct {
    SDL_Surface     s;
    SDL_PixelFormat f;
} ShimSurface;

/**
 * @brief Fill a pixel format: byte offsets of R, G, B (A) in memory, little-endian words.
 * @param f      Format to fill.
 * @param format SDL_PIXELFORMAT_ARGB8888, ABGR8888 or RGB24.
 * @return 0, or -1 for a format the shim doesn't make.
 */
static int format_init(SDL_PixelFormat *f, uint32_t format) {
    memset(f, 0, sizeof(*f));
    f->format = format;
    if (format == SDL_PIXELFORMAT_ARGB8888) {
        f->BytesPerPixel = 4; f->Bshift = 0; f->Gshift = 8; f->Rshift = 16; f->Ashift = 24;
    } else if (format == SDL_PIXELFORMAT_ABGR8888) {
        f->BytesPerPixel = 4; f->Rshift = 0; f->Gshift = 8; f->Bshift = 16; f->Ashift = 24;
    } else if (format == SDL_PIXELFORMAT_RGB24) {
        f->BytesPerPixel = 3; f->Rshift = 0; f->Gshift = 8; f->Bshift = 16;
    } else {
        return -1;
    }
    f->BitsPerPixel = (uint8_t)(f->BytesPerPixel * 8);
    return 0;
}

SDL_Surface *SDL_CreateSurfaceShim(int w, int h, uint32_t format) {
    if (w <= 0 || h <= 0) return NULL;
    ShimSurface *ss = calloc(1, sizeof(ShimSurface));
    if (!ss || format_init(&ss->f, format) < 0) { free(ss); return NULL; }
    ss->s.format = &ss->f;
    ss->s.w = w;
    ss->s.h = h;
    ss->s.pitch = w * ss->f.BytesPerPixel;
    ss->s.pixels = calloc((size_t)h, (size_t)ss->s.pitch);
    if (!ss->s.pixels) { free(ss); return NULL; }
    return &ss->s;
}

SDL_Surface *SDL_ConvertSurfaceFormat(SDL_Surface *s, uint32_t format, uint32_t flags) {
    (void)flags;
    SDL_Surface *d = SDL_CreateSurfaceShim(s->w, s->h, format);
    if (!d) return NULL;
    const SDL_PixelFormat *a = s->format, *b = d->format;
    for (int y = 0; y < s->h; y++) {
        const uint8_t *src = (const uint8_t *)s->pixels + y * s->pitch;
        uint8_t *dst = (uint8_t *)d->pixels + y * d->pitch;
        for (int x = 0; x < s->w; x++, src += a->BytesPerPixel, dst += b->BytesPerPixel) {
            dst[b->Rshift / 8] = src[a->Rshift / 8];
            dst[b->Gshift / 8] = src[a->Gshift / 8];
            dst[b->Bshift / 8] = src[a->Bshift / 8];
            if (b->BytesPerPixel == 4) dst[b->Ashift / 8] = a->BytesPerPixel == 4 ? src[a->Ashift / 8] : 255;
        }
    }
    return d;
}

void SDL_FreeSurface(SDL_Surface *s) {
    if (!s) return;
    free(s->pixels);
    free(s); /* the ShimSurface block starts with the surface */
}

SDL_RWops *SDL_RWFromConstMem(const void *mem, int size) {
    SDL_RWops *rw = malloc(sizeof(SDL_RWops));
    if (!rw) return NULL;
    rw->data = mem;
    rw->len = size > 0 ? (size_t)size : 0;
    return rw;
}

void SDL_Log(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

/* ------------------------------------------------------------------ */
/* pictures                                                             */
/* ------------------------------------------------------------------ */

uint8_t *mw_picture_decode(const uint8_t *data, size_t len, int *w, int *h); /* reader.h: picture_*.c */

SDL_Surface *IMG_Load_RW(SDL_RWops *src, int freesrc) {
    if (!src) return NULL;
    int w = 0, h = 0;
    uint8_t *rgba = mw_picture_decode(src->data, src->len, &w, &h);
    if (freesrc) free(src);
    if (!rgba) return NULL;
    SDL_Surface *s = SDL_CreateSurfaceShim(w, h, SDL_PIXELFORMAT_ABGR8888);
    if (s) memcpy(s->pixels, rgba, (size_t)w * (size_t)h * 4);
    free(rgba);
    return s;
}

const char *IMG_GetError(void) { return "picture not decoded yet"; }

/* ------------------------------------------------------------------ */
/* fonts (SDL_ttf 2.24 on FreeType)                                     */
/* ------------------------------------------------------------------ */

#define FT_FLOOR(x) ((int)((x) & -64) / 64)
#define FT_CEIL(x)  ((int)(((x) + 63) & -64) / 64)

static FT_Library ft_lib;

/** A font file built into the program. */
typedef struct MemFont {
    char                *name;
    const unsigned char *data;
    size_t               size;
    struct MemFont      *next;
} MemFont;
static MemFont *mem_fonts;

int TTF_RegisterMemoryFont(const char *name, const unsigned char *data, size_t size) {
    for (MemFont *m = mem_fonts; m; m = m->next)
        if (!strcmp(m->name, name)) { m->data = data; m->size = size; return 0; }
    MemFont *m = malloc(sizeof(MemFont));
    if (!m || !(m->name = malloc(strlen(name) + 1))) { free(m); return -1; }
    strcpy(m->name, name);
    m->data = data;
    m->size = size;
    m->next = mem_fonts;
    mem_fonts = m;
    return 0;
}

struct TTF_Font {
    FT_Face face;
    int     ascent, descent, height;
    int     load_flags; /**< FT_LOAD_TARGET_* of the hinting set. */
    int     kerning;
};

int TTF_Init(void) {
    if (ft_lib) return 0;
    return FT_Init_FreeType(&ft_lib) ? -1 : 0;
}

TTF_Font *TTF_OpenFont(const char *file, int ptsize) {
    if (!ft_lib && TTF_Init() < 0) return NULL;
    TTF_Font *f = calloc(1, sizeof(TTF_Font));
    if (!f) return NULL;
    const MemFont *m = mem_fonts;
    while (m && strcmp(m->name, file)) m = m->next;
    if (m ? FT_New_Memory_Face(ft_lib, m->data, (FT_Long)m->size, 0, &f->face) : FT_New_Face(ft_lib, file, 0, &f->face)) {
        free(f);
        return NULL;
    }
    if (!FT_IS_SCALABLE(f->face) || FT_Set_Char_Size(f->face, 0, ptsize * 64, 0, 0)) {
        FT_Done_Face(f->face);
        free(f);
        return NULL;
    }
    FT_Fixed scale = f->face->size->metrics.y_scale;
    f->ascent = FT_CEIL(FT_MulFix(f->face->ascender, scale));
    f->descent = FT_CEIL(FT_MulFix(f->face->descender, scale));
    f->height = FT_CEIL(FT_MulFix(f->face->ascender - f->face->descender, scale));
    f->load_flags = FT_LOAD_TARGET_NORMAL;
    f->kerning = 1;
    return f;
}

void TTF_CloseFont(TTF_Font *f) {
    if (!f) return;
    FT_Done_Face(f->face);
    free(f);
}

void TTF_SetFontStyle(TTF_Font *f, int style) { (void)f; (void)style; }

void TTF_SetFontHinting(TTF_Font *f, int hinting) {
    f->load_flags = hinting == TTF_HINTING_LIGHT ? FT_LOAD_TARGET_LIGHT : FT_LOAD_TARGET_NORMAL;
}

void TTF_SetFontKerning(TTF_Font *f, int on) { f->kerning = on; }

int TTF_FontAscent(const TTF_Font *f) { return f->ascent; }

int TTF_FontHeight(const TTF_Font *f) { return f->height; }

int TTF_GlyphIsProvided32(TTF_Font *f, uint32_t ch) { return (int)FT_Get_Char_Index(f->face, ch); }

/**
 * @brief Load and render one glyph into the face's slot.
 * @return The slot, or NULL.
 */
static FT_GlyphSlot glyph_load(TTF_Font *f, uint32_t ch) {
    FT_UInt idx = FT_Get_Char_Index(f->face, ch);
    if (FT_Load_Glyph(f->face, idx, FT_LOAD_DEFAULT | f->load_flags)) return NULL;
    if (FT_Render_Glyph(f->face->glyph, FT_RENDER_MODE_NORMAL)) return NULL;
    return f->face->glyph;
}

int TTF_GlyphMetrics32(TTF_Font *f, uint32_t ch, int *minx, int *maxx, int *miny, int *maxy, int *advance) {
    FT_GlyphSlot g = glyph_load(f, ch);
    if (!g) return -1;
    if (minx) *minx = g->bitmap_left;
    if (maxx) *maxx = g->bitmap_left + (int)g->bitmap.width;
    if (miny) *miny = g->bitmap_top - (int)g->bitmap.rows;
    if (maxy) *maxy = g->bitmap_top;
    if (advance) *advance = FT_CEIL(g->metrics.horiAdvance);
    return 0;
}

/**
 * @brief Unicode default-ignorable code points: SDL_ttf shapes text with HarfBuzz, which
 *        draws nothing for them even when the face has a glyph (a soft hyphen, U+00AD).
 */
static int ignorable(uint32_t ch) {
    return ch == 0xAD || ch == 0x34F || ch == 0x61C || (ch >= 0x115F && ch <= 0x1160) ||
           (ch >= 0x17B4 && ch <= 0x17B5) || (ch >= 0x180B && ch <= 0x180F) || (ch >= 0x200B && ch <= 0x200F) ||
           (ch >= 0x202A && ch <= 0x202E) || (ch >= 0x2060 && ch <= 0x206F) || ch == 0x3164 ||
           (ch >= 0xFE00 && ch <= 0xFE0F) || ch == 0xFEFF || ch == 0xFFA0 || (ch >= 0xFFF0 && ch <= 0xFFF8) ||
           (ch >= 0x1BCA0 && ch <= 0x1BCA3) || (ch >= 0x1D173 && ch <= 0x1D17A) || (ch >= 0xE0000 && ch <= 0xE0FFF);
}

SDL_Surface *TTF_RenderGlyph32_Blended(TTF_Font *f, uint32_t ch, SDL_Color fg) {
    if (ignorable(ch)) return NULL;
    FT_GlyphSlot g = glyph_load(f, ch);
    if (!g) return NULL;
    /* SDL_ttf's surface: the pen (or the glyph's left edge, left of it) at x 0, the baseline at
       the ascent, grown downwards / upwards for glyphs outside ascent..height */
    int left = g->bitmap_left < 0 ? g->bitmap_left : 0;
    int over = g->bitmap_top > f->ascent ? g->bitmap_top - f->ascent : 0;
    int base = f->ascent + over;
    int right = g->bitmap_left + (int)g->bitmap.width;
    int adv = FT_CEIL(g->metrics.horiAdvance);
    int w = (right > adv ? right : adv) - left;
    int bottom = base - g->bitmap_top + (int)g->bitmap.rows;
    int h = bottom > f->height + over ? bottom : f->height + over;
    SDL_Surface *s = SDL_CreateSurfaceShim(w > 0 ? w : 1, h, SDL_PIXELFORMAT_ARGB8888);
    if (!s) return NULL;
    uint32_t rgb = (uint32_t)fg.r << 16 | (uint32_t)fg.g << 8 | fg.b;
    for (unsigned y = 0; y < g->bitmap.rows; y++) {
        int sy = base - g->bitmap_top + (int)y;
        if (sy < 0 || sy >= s->h) continue;
        const uint8_t *src = g->bitmap.buffer + (int)y * g->bitmap.pitch;
        uint32_t *dst = (uint32_t *)((uint8_t *)s->pixels + sy * s->pitch);
        for (unsigned x = 0; x < g->bitmap.width; x++) {
            int sx = g->bitmap_left - left + (int)x;
            if (sx >= 0 && sx < s->w && src[x]) dst[sx] = (uint32_t)src[x] << 24 | rgb;
        }
    }
    return s;
}

int TTF_GetFontKerningSizeGlyphs32(TTF_Font *f, uint32_t prev, uint32_t ch) {
    if (!f->kerning || !FT_HAS_KERNING(f->face)) return 0;
    FT_Vector d;
    if (FT_Get_Kerning(f->face, FT_Get_Char_Index(f->face, prev), FT_Get_Char_Index(f->face, ch),
                       FT_KERNING_DEFAULT, &d))
        return 0;
    return (int)(d.x >> 6);
}
