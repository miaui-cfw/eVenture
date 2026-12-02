/**
 * @file picture_sdl.c
 * @brief mw_picture_decode() for the desktop builds of eVenture Studio: picture bytes to RGBA
 *        with SDL2_image (the decoder NekoReader uses on the console), at once.
 */
#include "reader.h"

#include <SDL.h>
#include <SDL_image.h>
#include <stdlib.h>
#include <string.h>

/**
 * @brief Decode a picture file in memory (sdl_shim.c IMG_Load_RW).
 * @return RGBA w x h (malloc, the caller frees), or NULL when it isn't a picture.
 */
uint8_t *mw_picture_decode(const uint8_t *data, size_t len, int *w, int *h) {
    SDL_Surface *s = IMG_Load_RW(SDL_RWFromConstMem(data, (int)len), 1);
    if (!s) return NULL;
    SDL_Surface *c = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_ABGR8888, 0); /* R, G, B, A in memory */
    SDL_FreeSurface(s);
    if (!c) return NULL;
    uint8_t *out = malloc((size_t)c->w * (size_t)c->h * 4);
    if (out)
        for (int y = 0; y < c->h; y++) memcpy(out + (size_t)y * c->w * 4, (uint8_t *)c->pixels + y * c->pitch, (size_t)c->w * 4);
    *w = c->w;
    *h = c->h;
    SDL_FreeSurface(c);
    return out;
}
