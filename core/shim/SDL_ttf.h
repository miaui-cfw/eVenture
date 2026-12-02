/**
 * @file SDL_ttf.h
 * @brief The SDL_ttf 2.24 calls renderer.c makes, on FreeType directly (sdl_shim.c). Glyph
 *        placement, metrics and coverage follow SDL_ttf so pages match the console's.
 *        Synthesised styles are not done: every NekoReader font family ships its four faces.
 */
#ifndef WEB_SHIM_SDL_TTF_H
#define WEB_SHIM_SDL_TTF_H

#include "SDL.h"

#define MWS_SHIM 1 /**< The reader core is built on this shim (fonts can come from memory). */

#define TTF_STYLE_NORMAL 0
#define TTF_STYLE_BOLD   1
#define TTF_STYLE_ITALIC 2
#define TTF_HINTING_NORMAL 0
#define TTF_HINTING_LIGHT  1

typedef struct TTF_Font TTF_Font;

/**
 * @brief Make a font file in memory openable by name with TTF_OpenFont (fonts built into the
 *        program). The data must stay valid; a name registered again is replaced.
 * @return 0, or -1 when out of memory.
 */
int TTF_RegisterMemoryFont(const char *name, const unsigned char *data, size_t size);

int TTF_Init(void);
TTF_Font *TTF_OpenFont(const char *file, int ptsize);
void TTF_CloseFont(TTF_Font *f);
void TTF_SetFontStyle(TTF_Font *f, int style);
void TTF_SetFontHinting(TTF_Font *f, int hinting);
void TTF_SetFontKerning(TTF_Font *f, int on);
int TTF_FontAscent(const TTF_Font *f);
int TTF_FontHeight(const TTF_Font *f);
int TTF_GlyphIsProvided32(TTF_Font *f, uint32_t ch);
int TTF_GlyphMetrics32(TTF_Font *f, uint32_t ch, int *minx, int *maxx, int *miny, int *maxy, int *advance);
SDL_Surface *TTF_RenderGlyph32_Blended(TTF_Font *f, uint32_t ch, SDL_Color fg);
int TTF_GetFontKerningSizeGlyphs32(TTF_Font *f, uint32_t prev, uint32_t ch);

#endif /* WEB_SHIM_SDL_TTF_H */
