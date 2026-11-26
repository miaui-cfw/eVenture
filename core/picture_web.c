/**
 * @file picture_web.c
 * @brief mw_picture_decode() for the WebAssembly builds: picture bytes to RGBA through the
 *        browser's decoder (Module.webPicture: app.js in the reader page, studio.js in Studio). Decoding is asynchronous, so the first ask
 *        starts it and returns NULL; app.js calls mw_pictures_changed() and redraws when the
 *        pixels are ready, and the next ask copies them.
 */
#include "reader.h"

#include <emscripten.h>
#include <stddef.h>
#include <stdint.h>

/* app.js: Module.webPicture(ptr, len, wptr, hptr) -> malloc'd RGBA pointer, or 0 */
EM_JS(uint8_t *, js_web_picture, (const uint8_t *data, size_t len, int *w, int *h), {
    return Module.webPicture ? Module.webPicture(data, len, w, h) : 0;
});

/**
 * @brief The browser's decoded pixels for picture bytes (sdl_shim.c IMG_Load_RW).
 * @return RGBA w x h (malloc, the caller frees), or NULL while it is being decoded.
 */
uint8_t *mw_picture_decode(const uint8_t *data, size_t len, int *w, int *h) {
    return js_web_picture(data, len, w, h);
}
