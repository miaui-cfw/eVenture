/**
 * @file jdoc_roundtrip.c
 * @brief Reads a JSON file with studio/jdoc.c and writes it back as json.dumps(indent=2,
 *        ensure_ascii=False) would: run_jdoc_cmp.sh compares the output with Python's.
 * Usage: jdoc_roundtrip FILE.json
 */
#include "jdoc.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)n + 1);
    if (!text || fread(text, 1, (size_t)n, f) != (size_t)n) return 1;
    text[n] = '\0';
    fclose(f);
    char err[128];
    Jv *v = jv_parse(text, err, sizeof(err));
    if (!v) { fprintf(stderr, "%s\n", err); return 1; }
    char *out = jv_dump(v, 2);
    fputs(out, stdout);
    free(out);
    jv_free(v);
    free(text);
    return 0;
}
