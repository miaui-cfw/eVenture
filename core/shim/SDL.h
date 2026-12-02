/**
 * @file SDL.h
 * @brief The few SDL2 types and calls NekoReader's renderer.c and comic.c use. The reader core
 *        is built against these instead of SDL2 on every platform, so pages come out the same
 *        everywhere (the implementation is sdl_shim.c). The functions are renamed (mws_*) so a
 *        program that also links the real SDL2 (eVenture Studio) has no clashing symbols.
 */
#ifndef WEB_SHIM_SDL_H
#define WEB_SHIM_SDL_H

#include <stdint.h>
#include <stddef.h>

#define SDL_LIL_ENDIAN 1234
#define SDL_BIG_ENDIAN 4321
#define SDL_BYTEORDER  SDL_LIL_ENDIAN

/** Pixel formats (SDL2's values): the two the renderer and the decoder ask for, plus RGBA from the browser. */
#define SDL_PIXELFORMAT_RGB24    0x17101803u
#define SDL_PIXELFORMAT_ARGB8888 0x16362004u
#define SDL_PIXELFORMAT_ABGR8888 0x16762004u

typedef struct { uint8_t r, g, b, a; } SDL_Color;

/** @brief Only what the callers read: no palettes are ever made. */
typedef struct {
    uint32_t format;
    void    *palette;
    uint8_t  BitsPerPixel, BytesPerPixel;
    uint8_t  Rshift, Gshift, Bshift, Ashift;
} SDL_PixelFormat;

typedef struct {
    SDL_PixelFormat *format;
    int   w, h, pitch;
    void *pixels;
} SDL_Surface;

/** @brief A read-only memory block (SDL_RWFromConstMem). */
typedef struct {
    const uint8_t *data;
    size_t         len;
} SDL_RWops;

typedef int SDL_SpinLock;

#define SDL_MUSTLOCK(s) 0
static inline int SDL_LockSurface(SDL_Surface *s) { (void)s; return 0; }
static inline void SDL_UnlockSurface(SDL_Surface *s) { (void)s; }
/* the web build has one thread: the font lock is a no-op */
static inline void SDL_AtomicLock(SDL_SpinLock *l) { (void)l; }
static inline void SDL_AtomicUnlock(SDL_SpinLock *l) { (void)l; }

#define SDL_CreateSurfaceShim    mws_CreateSurface
#define SDL_ConvertSurfaceFormat mws_ConvertSurfaceFormat
#define SDL_FreeSurface          mws_FreeSurface
#define SDL_RWFromConstMem       mws_RWFromConstMem
#define SDL_Log                  mws_Log

/** @brief A surface of a format (ARGB8888, ABGR8888 or RGB24), pixels zeroed. @return NULL when out of memory. */
SDL_Surface *SDL_CreateSurfaceShim(int w, int h, uint32_t format);
/** @brief Copy a surface into another of those formats. @return NULL on failure. */
SDL_Surface *SDL_ConvertSurfaceFormat(SDL_Surface *s, uint32_t format, uint32_t flags);
/** @brief Free a surface. NULL is fine. */
void SDL_FreeSurface(SDL_Surface *s);
/** @brief Wrap bytes for IMG_Load_RW (freed there). */
SDL_RWops *SDL_RWFromConstMem(const void *mem, int size);
/** @brief printf-style log to stderr (the browser console). */
void SDL_Log(const char *fmt, ...);

#endif /* WEB_SHIM_SDL_H */
