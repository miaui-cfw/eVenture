/**
 * @file SDL_image.h
 * @brief IMG_Load_RW for the reader core: sdl_shim.c asks mw_picture_decode() for the RGBA
 *        pixels of picture bytes (the browser decodes them on the web, SDL2_image on the desktop).
 */
#ifndef WEB_SHIM_SDL_IMAGE_H
#define WEB_SHIM_SDL_IMAGE_H

#include "SDL.h"

#define IMG_Load_RW  mws_IMG_Load_RW
#define IMG_GetError mws_IMG_GetError

/** @brief Decode a picture. @param freesrc Free the RWops. @return NULL when not (yet) decoded. */
SDL_Surface *IMG_Load_RW(SDL_RWops *src, int freesrc);
/** @brief Why the last IMG_Load_RW failed. */
const char *IMG_GetError(void);

#endif /* WEB_SHIM_SDL_IMAGE_H */
