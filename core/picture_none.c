/**
 * @file picture_none.c
 * @brief mw_picture_decode() for the native tests: no decoder (pictures are left out of the
 *        page, as a book without them).
 */
#include "reader.h"

/** @brief Nothing is ever decoded. @return NULL. */
uint8_t *mw_picture_decode(const uint8_t *data, size_t len, int *w, int *h) {
    (void)data; (void)len; (void)w; (void)h;
    return NULL;
}
