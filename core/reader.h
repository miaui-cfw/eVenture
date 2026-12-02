/**
 * @file reader.h
 * @brief The eVenture reader core: NekoReader's gamebook reader (main.c's places, choices,
 *        items, special pages, events, the glide of the choices and the save) over NekoReader's
 *        own loader and renderer, drawing a 640 x 480 screen. One copy of it serves the web
 *        reader page (WebAssembly, app.js calls these by name) and eVenture Studio.
 *
 * Fonts and themes are built into the program (resources.c, made by CMake from NekoReader's
 * fonts/ and themes/ folders). Pictures are decoded by mw_picture_decode() (picture_web.c or
 * picture_sdl.c).
 */
#ifndef EVENTURE_READER_H
#define EVENTURE_READER_H

#include <stddef.h>
#include <stdint.h>

#define MW_SCREEN_W 640
#define MW_SCREEN_H 480
#define MW_ROW_BACK (-2) /**< mw_contents() row: back to the adventure. */
#define MW_ITEMS_MAX 256 /**< book_loader.h CYOA_ITEMS_MAX. */

/** Buttons (the console's labels: A = confirm, B = back). */
enum { MW_UP, MW_DOWN, MW_LEFT, MW_RIGHT, MW_A, MW_B, MW_X, MW_Y, MW_START };

/** What the creator's status line shows about the adventure. */
typedef struct {
    int  page, pages;        /**< Page shown (1-based) and the node's pages. */
    int  reference;          /**< Reading a special page: 1 (ref_node is where the story is). */
    int  decisions, best;    /**< This run's decisions, the best score. */
    int  found, total;       /**< Victories found / in the book. */
    int  event;              /**< The event screen shows (event_name). */
    int  choices, choice;    /**< Choices of the node when one is on screen (else 0), the selected one. */
    int  choice_target;      /**< Its target chapter (-1 = an ending's restart). */
    unsigned moves;          /**< Choices followed to a node so far (the creator's trail grows by one each). */
    unsigned restarts;       /**< Runs restarted so far (the creator's trail starts again). */
    char node[96];           /**< Node shown. */
    char ref_node[96];       /**< ... the story's node while on a special page. */
    char event_name[96];
    char unlocked[512];      /**< Special pages unlocked, by ", ". */
    char items[MW_ITEMS_MAX];
} MwStatus;

/* setup */
int mw_init(void);
/** @brief A built-in file ("fonts/AtkinsonHyperlegibleNext-Regular.ttf", "themes/Nord.json"), or NULL. */
const unsigned char *mw_resource(const char *name, size_t *size);
int mw_font_count(void);
const char *mw_font_file(int i);   /**< A built-in font file name ("CrimsonPro-Bold.ttf"), openable by mw_fonts(). */
int mw_theme_count(void);
/** @brief A built-in theme as main.c themes_load() reads it, sorted by name. @param paper Its Pictures Paper level (0..2). */
const char *mw_theme(int i, uint32_t *bg, uint32_t *fg, uint32_t *accent, int *paper);
int mw_fonts(const char *regular, const char *italic, const char *bold, const char *bold_italic, int size_px);
void mw_geometry(int spacing, int art_paper);
void mw_theme_set(uint32_t bg, uint32_t fg, uint32_t accent);
void mw_language(const char *lang);

/* books */
const char *mw_open(const char *path);
const char *mw_reload(const char *path);
void mw_close(void);
const char *mw_title(void);
const char *mw_save(void);
int mw_restore(const char *text);

/* input */
int mw_button(int b, uint32_t now);
int mw_click(int x, int y, uint32_t now);
void mw_scroll(int lines, uint32_t now);
int mw_contents(int *rows, int max);
const char *mw_special_title(int chapter);
const char *mw_node_name(int chapter);
void mw_open_reference(int chapter);
int mw_reference(void);
void mw_restart(void);
void mw_pictures_changed(void);

/* the creator's debug tools (not on the console) */
int mw_jump(const char *node);
int mw_jump_back(const char *node, const char *items);
const char *mw_items(void);
void mw_status(MwStatus *s);

/* sounds (main.c plays them with sound.c: the caller does, the core only says which) */
enum { MW_SOUND_NONE, MW_SOUND_MOVE, MW_SOUND_DEATH, MW_SOUND_WIN, MW_SOUND_NOTES };
/**
 * @brief The sound the last press asked for (once: it is cleared): another choice selected, an
 *        event's own notes, else its outcome's built-in sound.
 * @param notes Out for MW_SOUND_NOTES: up to max {hz, end_hz, ms}; *count of them.
 * @return MW_SOUND_*.
 */
int mw_take_sound(uint16_t notes[][3], int max, int *count);

/* drawing */
int mw_draw(uint32_t now);
uint32_t *mw_pixels(void);

/** @brief Decoded RGBA for picture bytes (picture_web.c / picture_sdl.c). @return malloc'd w x h, or NULL. */
uint8_t *mw_picture_decode(const uint8_t *data, size_t len, int *w, int *h);

#endif /* EVENTURE_READER_H */
