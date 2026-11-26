/**
 * @file book_save.c
 * @brief Opens a book with studio/book.c and saves it (bf_save: the metadata stamped, a .bak,
 *        a ZIP rewritten with its other files): run by hand on a copy, then compared with what
 *        cyoa_format.stamp() + json.dumps(indent=2) give.
 * Usage: book_save COPY.cyoa
 */
#include "book.h"

#include <stdio.h>

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    BookFile bf;
    char err[256], msg[512];
    if (!bf_open(&bf, argv[1], err, sizeof(err))) { fprintf(stderr, "%s\n", err); return 1; }
    if (!bf_save(&bf, msg, sizeof(msg))) { fprintf(stderr, "%s\n", msg); return 1; }
    printf("saved: %s\n", msg);
    bf_close(&bf);
    return 0;
}
