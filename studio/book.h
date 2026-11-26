/**
 * @file book.h
 * @brief A gamebook on disk for the creator (cyoa_creator.py BookFile): the JSON being
 *        edited, its pictures, the copy the reader core reads, and saving back. A ZIP .cyoa
 *        and its .json sidecar (the converter's) are kept in step: saving writes the edited
 *        book into every one of them that exists.
 */
#ifndef STUDIO_BOOK_H
#define STUDIO_BOOK_H

#include "jdoc.h"

#include <stddef.h>

#define STUDIO_GENERATOR "eventure-studio 1.0" /**< "generator" of the books Studio saves. */
#define FORMAT_VERSION 1                       /**< cyoa_format.py FORMAT_VERSION. */

/** A picture added since the last save ("images/12.png" and its bytes). */
typedef struct {
    char          *rel;
    unsigned char *data;
    size_t         size;
} Pending;

typedef struct {
    char     path[1024];
    int      is_zip;
    Jv      *book;     /**< The book being edited. */
    Jv      *saved;    /**< As it was opened or last saved (unsaved edits, Revert Node). */
    int      backed_up[2]; /**< A .bak made this session, per target. */
    int      pictures_ready; /**< A ZIP's pictures are unpacked in the temp folder. */
    Pending *pending;
    int      pending_n;
} BookFile;

int bf_open(BookFile *bf, const char *path, char *err, size_t err_size);
void bf_close(BookFile *bf);
Jv *bf_nodes(BookFile *bf);
const char *bf_start(BookFile *bf);
int bf_dirty(const BookFile *bf);
int bf_write_temp(BookFile *bf, const char *tmp_dir, char *out, size_t out_size);
int bf_save(BookFile *bf, char *msg, size_t msg_size);
unsigned char *bf_image_bytes(BookFile *bf, const char *rel, size_t *size);
const char *bf_add_picture(BookFile *bf, const char *node, const unsigned char *data, size_t size, const char *ext);

/** @brief cyoa_format.stamp(): format_version, generator and requires first, the rest in order. */
void book_stamp(Jv *book, const char *generator);

/** @brief A file name without folders. */
const char *path_base(const char *path);

#endif /* STUDIO_BOOK_H */
