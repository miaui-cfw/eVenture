/**
 * @file dlfcn.h
 * @brief Windows stand-in for the POSIX <dlfcn.h> that NekoReader's comic.c includes.
 *
 * comic.c loads the console's libwebp.so at run time. On Windows there is no such library:
 * dlopen() always fails, so comic.c's WebP path returns 0 and SDL2_image decodes the page.
 */
#ifndef EVENTURE_WIN32_DLFCN_H
#define EVENTURE_WIN32_DLFCN_H

#include <stddef.h>

#define RTLD_NOW 2

/**
 * @brief Never opens anything.
 * @param file Library name (ignored).
 * @param mode Open mode (ignored).
 * @return NULL, always.
 */
static inline void *dlopen(const char *file, int mode) { (void)file; (void)mode; return NULL; }

/**
 * @brief Never finds a symbol (no library is ever open).
 * @param lib Library handle (ignored).
 * @param name Symbol name (ignored).
 * @return NULL, always.
 */
static inline void *dlsym(void *lib, const char *name) { (void)lib; (void)name; return NULL; }

#endif
