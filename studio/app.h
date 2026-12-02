/**
 * @file app.h
 * @brief eVenture Studio's state, shared by its parts: the book (book.c), the console and the
 *        trail (ui.c), the node editor (editor.c) and the decision map (map.c). It mirrors
 *        cyoa_creator.py's MainWindow, NodeEditor and TreeView.
 */
#ifndef STUDIO_APP_H
#define STUDIO_APP_H

#include "book.h"
#include "reader.h"

#include <stdint.h>

#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#include "cimgui.h"

#define HISTORY_MAX 64        /**< The debug trail's length (the console has no way back). */
#define TEXT_SIZES 3
#define MAX_FAMILIES 16
#define CYOA_MAX_CHOICES 8

/* debug UI colours (dark theme: muted tints with light text, bright accents) */
#define COL_ACCENT 0x88D498
#define COL_TRAIL  0xE0B060
#define COL_BAD_BG 0x5A2A2E
#define COL_TO_VECTOR 0xF5D90A

/** A growable text buffer for ImGui's text fields. */
typedef struct {
    char  *s;
    size_t cap;
} TextBuf;

enum { NODE_STORY, NODE_SPECIAL, NODE_EVENT };

/** One choice row of the editor. */
typedef struct {
    TextBuf label, target, needs;
} ChoiceRow;

/** The node editor (NodeEditor). */
typedef struct {
    char      name[96];
    Jv       *node;           /**< A copy of the node as loaded or last applied (keys not edited are kept). */
    TextBuf   text, event, item, title, unlocked_by, replaces, art, caption, points;
    int       kind;           /**< NODE_STORY, NODE_SPECIAL or NODE_EVENT ("type"). */
    int       outcome;        /**< Event nodes: 0 none, 1 death, 2 victory ("outcome"). */
    int       item_for;       /**< Event nodes: the screen of an item's "give" (1) / "take" (2), or 0 ("for"). */
    int       notes[16][3];   /**< Event nodes: their "sound", {hz, end_hz, ms} each. */
    int       note_count;
    unsigned char *pic;       /**< The node's picture file ("image"), read once, or NULL. */
    size_t    pic_size;
    ChoiceRow rows[64];
    int       row_count, row_sel;
    double    edit_at;        /**< When the last edit happened (applied 350 ms later), 0 = none pending. */
    char      warnings[4096];
} Editor;

/** A node on the map (TreeView). */
typedef struct {
    char  name[96];
    float x, y;
} MapNode;

/** A choice drawn on the map. */
typedef struct {
    int src, dst, back;
} MapEdge;

/** The decision map. */
typedef struct {
    MapNode *nodes;
    int      count;
    MapEdge *edges;
    int      edge_count;
    int     *plate_links;     /**< (host, plate) pairs: dotted lines. */
    int      plate_link_count;
    uint8_t *reachable;       /**< Per map node. */
    float    head_x[3];       /**< Column titles: special, unreachable, plates (x, or -1e9). */
    float    zoom, scroll_x, scroll_y;
    int      center;          /**< Scroll the current node into view on the next frame. */
    double   rebuild_at;      /**< Lay out again at this time (after edits), 0 = no. */
    char     menu_node[96];   /**< Right click: the node under the pointer ("" = empty map). */
} Map;

/** The book view's settings (NekoReader's Options menu). */
typedef struct {
    char theme[48];
    char font[64];
    int  size, spacing;
    char lang[4];             /**< The console's language ("Start again"). */
    int  show_map;
} Settings;

/** A font family built in (main.c fonts_load()). */
typedef struct {
    char        name[64];
    const char *files[4];     /**< Regular, italic, bold, bold-italic (NULL = synthesised). */
} Family;

typedef struct {
    BookFile  file;
    int       open;           /**< A book is open. */
    char      temp_json[1200];
    Settings  cfg;
    Family    families[MAX_FAMILIES];
    int       family_count;
    char      history[HISTORY_MAX][96];
    char      history_items[HISTORY_MAX][MW_ITEMS_MAX];
    int       history_n;
    char      shown[96];      /**< The node the editor and the map follow. */
    Editor    ed;
    Map       map;
    uint32_t  texture;        /**< The console's GL texture. */
    int       animating;
    int       contents_open;
    char      status[512];
    double    status_until;
    int       quit;
    float     editor_w;       /**< The right column's width. */
    ImFont   *mono;
} App;

extern App app;

/* ui.c */
double now_s(void);
void status_msg(double seconds, const char *text);
void ui_frame(void);
int  reload_book(int keep_place);
void refresh(int node_changed);
void goto_node(const char *name, int push);
void book_changed(const char *show);
void push_history(void);
void flush_edit(void);
void do_save(void);
void open_book_file(const char *path);
void ask_new_node(const char *link_from);
void ask_duplicate(const char *name);
void ask_delete(const char *name);
void apply_text_settings(int relayout);
int  theme_index(void);
uint32_t paper_for_theme(void);
int  paper_of_theme(int theme);   /**< A theme's Pictures Paper (0..256), as main.c paper_level(). */

/* editor.c */
void editor_load(const char *name);
void editor_draw(void);
void editor_apply(void);
void editor_update_incoming(void);
void textbuf_set(TextBuf *b, const char *s);
const char *textbuf(const TextBuf *b);
int  input_text(const char *label, TextBuf *b, int flags, float w);
int  input_multiline(const char *label, TextBuf *b, float w, float h, int flags);
Jv  *item_json(const char *text);
void item_names(const Jv *v, char *out, size_t size);
int  node_has_picture(const Jv *node);
int  node_to_vector(const Jv *node);
int  valid_node_id(const char *s);
const char *next_node_id(void);
int  incoming_of(const char *name, char *out, size_t size);
int  plate_hosts(const char *name, char *out, size_t size);

/* pictures (ui.c) */
void add_picture(const char *host, const unsigned char *data, size_t size, int jpeg);
void ask_picture_file(const char *host);
void paste_picture(const char *host);
void ask_remove_picture(const char *name);
void edit_drawing(const char *name);
void play_notes(const int notes[][3], int count, int outcome);
void play_console_sound(void);
void addpic_draw(void);

/* map.c */
void map_rebuild(void);
void map_draw(void);
void map_free(void);

/** @brief 0xRRGGBB (+ alpha) as ImGui's packed colour. */
static inline ImU32 rgb(uint32_t c) { return 0xFF000000u | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF); }
/** @brief An ImVec2. */
static inline ImVec2_c v2(float x, float y) { ImVec2_c v = { x, y }; return v; }

#endif /* STUDIO_APP_H */
