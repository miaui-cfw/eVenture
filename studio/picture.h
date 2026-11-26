/**
 * @file picture.h
 * @brief Pictures in eVenture Studio: decoding a node's picture (the reader core's decoder:
 *        SDL2_image on the desktop, the browser on the web, where it takes a few frames),
 *        a GL texture of it for the previews, and a picture added to a book as the creator
 *        keeps it (cyoa_creator.py picture_data(): a JPEG file stays JPEG, anything else
 *        becomes PNG, over 1600 px it is scaled down).
 */
#ifndef STUDIO_PICTURE_H
#define STUDIO_PICTURE_H

#include <stddef.h>
#include <stdint.h>

#define PICTURE_MAX 1600 /**< Longest side kept of an added picture (Art Studio crops it anyway). */

/** A decoded picture. */
typedef struct {
    uint8_t *rgba;
    int      w, h;
    uint32_t texture; /**< GL texture of it (0 until asked for). */
} Picture;

/**
 * @brief Decode picture bytes (cached by content).
 * @return The picture, or NULL when it isn't one or (on the web) isn't decoded yet: ask again later.
 */
const Picture *picture_decode(const unsigned char *data, size_t size);
/** @brief The picture's GL texture (made on first use). */
uint32_t picture_texture(const Picture *p);
/** @brief Forget the decoded pictures and their textures (another book). */
void picture_cache_clear(void);

/**
 * @brief Picture bytes as a book keeps them.
 * @param data, size The file (or the clipboard's picture).
 * @param jpeg       It is a JPEG file (kept as it is when small enough).
 * @param out, out_size Out: malloc'd bytes to store.
 * @param ext        Out: ".jpg" or ".png".
 * @return 1 on success, 0 when it isn't a picture, -1 while it is being decoded (the web: ask again).
 */
int picture_prepare(const unsigned char *data, size_t size, int jpeg, unsigned char **out, size_t *out_size, const char **ext);

/** @brief An RGBA picture as a PNG file (8-bit RGBA, zlib). @return malloc'd bytes, or NULL. */
unsigned char *png_encode(const uint8_t *rgba, int w, int h, size_t *size);

/** @brief Is it a JPEG (by its first bytes)? */
int is_jpeg(const unsigned char *data, size_t size);

#endif /* STUDIO_PICTURE_H */
