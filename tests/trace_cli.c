/**
 * @file trace_cli.c
 * @brief studio/tracer.c on a picture file, for tests/trace_cmp.sh: prints the command string
 *        and how much of the exact trace it keeps. A .pgm (binary P5) is taken as the grey levels
 *        themselves, so the tracer is compared with OpenCV on the same input.
 * Usage: trace_cli PICTURE W H X0 Y0 X1 Y1 GAMMA BLUR BUDGET
 */
#include "tracer.h"

#include <SDL.h>
#include <SDL_image.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** @brief A binary PGM's grey levels. @return malloc'd w x h, or NULL. */
static uint8_t *read_pgm(const char *path, int *w, int *h) {
    FILE *f = fopen(path, "rb");
    int max = 0;
    if (!f || fscanf(f, "P5 %d %d %d", w, h, &max) != 3 || max != 255) { if (f) fclose(f); return NULL; }
    fgetc(f);
    uint8_t *g = malloc((size_t)*w * (size_t)*h);
    if (g && fread(g, 1, (size_t)*w * (size_t)*h, f) != (size_t)*w * (size_t)*h) { free(g); g = NULL; }
    fclose(f);
    return g;
}

int main(int argc, char **argv) {
    if (argc < 11) return 2;
    TraceSettings t = { { atof(argv[4]), atof(argv[5]), atof(argv[6]), atof(argv[7]) }, atoi(argv[2]), atoi(argv[3]),
                        atof(argv[8]), atof(argv[9]), atoi(argv[10]) };
    double match = 0;
    const char *dot = strrchr(argv[1], '.');
    if (dot && !strcmp(dot, ".pgm")) {
        int w = 0, h = 0;
        uint8_t *gray = read_pgm(argv[1], &w, &h);
        char *cmd = gray ? trace_picture(gray, w, h, &t, &match) : NULL;
        printf("%s\n%.4f\n", cmd ? cmd : "", match);
        free(cmd);
        free(gray);
        return cmd ? 0 : 1;
    }
    SDL_Surface *s = IMG_Load(argv[1]), *c = s ? SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_ABGR8888, 0) : NULL;
    if (!c) return 1;
    uint8_t *rgba = malloc((size_t)c->w * (size_t)c->h * 4);
    for (int y = 0; y < c->h; y++) memcpy(rgba + (size_t)y * c->w * 4, (uint8_t *)c->pixels + y * c->pitch, (size_t)c->w * 4);
    uint8_t *gray = trace_gray(rgba, c->w, c->h, dot && !strcmp(dot, ".png"));
    char *cmd = trace_picture(gray, c->w, c->h, &t, &match);
    printf("%s\n%.4f\n", cmd ? cmd : "", match);
    return 0;
}
