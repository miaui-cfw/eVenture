/**
 * @file play.c
 * @brief Plays a gamebook through the reader core (core/reader.c) with a button script and prints, after every
 *        press, a hash of the screen and the node shown. Built against the real SDL_ttf and
 *        against web/shim, the outputs must match.
 *
 * Usage: play BOOK.cyoa FONT_DIR SCRIPT
 *        SCRIPT letters: U D L R A B X Y S(tart), one press each; animations are let finish.
 *        With PLAY_DUMP=DIR set, every screen is also written there as NNN.ppm.
 */
#include "reader.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** @brief With PLAY_DUMP set, write the screen as DIR/NNN.ppm. */
static void dump(int n) {
    const char *dir = getenv("PLAY_DUMP");
    if (!dir) return;
    char path[600];
    snprintf(path, sizeof(path), "%s/%03d.ppm", dir, n);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n640 480\n255\n");
    const uint32_t *px = mw_pixels();
    for (int i = 0; i < 640 * 480; i++) {
        uint8_t rgb[3] = { (uint8_t)(px[i] >> 16), (uint8_t)(px[i] >> 8), (uint8_t)px[i] };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

/** @brief FNV-1a of the screen. */
static uint32_t screen_hash(void) {
    const uint8_t *p = (const uint8_t *)mw_pixels();
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < 640 * 480 * 4; i++) {
        if (i % 4 == 3) continue; /* the X byte */
        h = (h ^ p[i]) * 16777619u;
    }
    return h;
}

int main(int argc, char **argv) {
    if (argc < 4) return 2;
    char f[4][600];
    static const char *const styles[4] = { "Regular", "Italic", "Bold", "BoldItalic" };
    for (int i = 0; i < 4; i++) snprintf(f[i], sizeof(f[i]), "%s/CrimsonPro-%s.ttf", argv[2], styles[i]);
    if (mw_init() || !mw_fonts(f[0], f[1], f[2], f[3], 24)) return 1;
    mw_theme_set(0x2E3440, 0xD8DEE9, 0x7B88A1);
    mw_language("en");
    const char *err = mw_open(argv[1]);
    if (err) { printf("error: %s\n", err); return 1; }
    uint32_t now = 1000;
    mw_draw(now);
    printf("start %08x\n", screen_hash());
    int shot = 0;
    dump(shot++);
    static const char keys[] = "UDLRABXYS";
    for (const char *c = argv[3]; *c; c++) {
        const char *k = strchr(keys, *c);
        if (!k) continue;
        int contents = mw_button((int)(k - keys), now);
        now += 5000;
        mw_draw(now);
        mw_draw(now); /* a finished glide clears on the first frame */
        printf("%c%s %08x\n", *c, contents ? " contents" : "", screen_hash());
        dump(shot++);
    }
    printf("--- save\n%s", mw_save());
    return 0;
}
