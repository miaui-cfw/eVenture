/**
 * @file ui.c
 * @brief eVenture Studio's window (cyoa_creator.py MainWindow): the menus, the console (the
 *        reader core's screen, 1:1, with its keys and contents), the trail and status line,
 *        the decision map under it, the node editor on the right, and the dialogs; plus the
 *        book operations (open, save, new book, new / linked / duplicate / delete node).
 */
#include "app.h"

#include "i18n.h"
#include "picture.h"
#include "platform.h"
#include "sound.h"

#include <SDL.h>
#include <SDL_opengl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

App app;

static const int text_px[TEXT_SIZES] = { 20, 24, 28 };  /* main.c text_px[] */
static const int art_paper[3] = { 102, 128, 256 };      /* main.c art_paper[]: Soft, Medium, Normal */
static const char *const size_names[3] = { "Small", "Medium", "Large" };
static const char *const spacing_names[3] = { "Compact", "Normal", "Relaxed" };
static const char *const paper_names[3] = { "Soft", "Medium ", "Normal" };

/* the console's own labels (book language) */
static const char *const back_adv_label[2] = { "Back to the Adventure", "Volver a la aventura" };
static const char *const continue_label[2] = { "Continue", "Continuar" };
static const char *const carrying_label[2] = { "Carrying: ", "Llevas: " };

double now_s(void) { return (double)SDL_GetTicks64() / 1000.0; }

void status_msg(double seconds, const char *text) {
    snprintf(app.status, sizeof(app.status), "%s", text);
    app.status_until = seconds > 0 ? now_s() + seconds : 1e18;
}

/* ------------------------------------------------------------------ */
/* dialogs (ImGui popups opened by name, answered later)                */
/* ------------------------------------------------------------------ */

typedef enum { AFTER_NONE, AFTER_OPEN, AFTER_NEW_BOOK, AFTER_RELOAD, AFTER_QUIT } After;

static struct {
    char   open[64];       /**< Popup to open on the next frame. */
    After  after;          /**< What the "unsaved changes" question leads to. */
    char   message[2048];  /**< "message" popup text. */
    char   title[128];
    /* node dialog */
    int    node_kind;      /**< 0 new, 1 linked, 2 duplicate. */
    char   node_from[96];
    TextBuf node_id, node_label, node_text;
    /* new book */
    TextBuf nb_title, nb_author, nb_start;
    int    nb_lang;
    /* delete */
    char   del_name[96];
    char   del_refs[4096];
} dlg;

/** @brief Ask for a popup next frame (ImGui opens popups from the frame's own ID stack). */
static void popup(const char *name) { snprintf(dlg.open, sizeof(dlg.open), "%s", name); }

/** @brief A message box. */
static void message(const char *title, const char *text) {
    snprintf(dlg.title, sizeof(dlg.title), "%s", title);
    snprintf(dlg.message, sizeof(dlg.message), "%s", text);
    popup("message");
}

/* ------------------------------------------------------------------ */
/* settings                                                             */
/* ------------------------------------------------------------------ */

/** @brief main.c font_name(): "CrimsonPro-BoldItalic.ttf" -> family "Crimson Pro", style 3. */
static int font_name(const char *file, char *family, size_t size) {
    static const struct { const char *suffix; int style; } sfx[] = {
        { "BoldItalic", 3 }, { "BoldIt", 3 }, { "Bold-Italic", 3 }, { "Bold", 2 }, { "Italic", 1 }, { "It", 1 }, { "Regular", 0 },
    };
    char base[128];
    const char *dot = strrchr(file, '.');
    snprintf(base, sizeof(base), "%.*s", dot ? (int)(dot - file) : (int)strlen(file), file);
    int style = 0;
    char *dash = strchr(base, '-');
    if (dash)
        for (size_t i = 0; i < sizeof(sfx) / sizeof(sfx[0]); i++)
            if (!SDL_strcasecmp(dash + 1, sfx[i].suffix)) { style = sfx[i].style; *dash = '\0'; break; }
    size_t n = 0;
    for (int i = 0; base[i] && n + 2 < size; i++) { /* CamelCase -> words */
        if (i && base[i] >= 'A' && base[i] <= 'Z' && base[i - 1] >= 'a' && base[i - 1] <= 'z') family[n++] = ' ';
        family[n++] = base[i] == '_' ? ' ' : base[i];
    }
    family[n] = '\0';
    return style;
}

/** @brief main.c fonts_load() over the built-in fonts. */
static void load_families(void) {
    app.family_count = 0;
    for (int i = 0; i < mw_font_count(); i++) {
        char fam[64];
        const char *file = mw_font_file(i);
        int style = font_name(file, fam, sizeof(fam)), f = 0;
        while (f < app.family_count && strcmp(app.families[f].name, fam)) f++;
        if (f == app.family_count) {
            if (f == MAX_FAMILIES) continue;
            memset(&app.families[f], 0, sizeof(Family));
            snprintf(app.families[f].name, sizeof(app.families[f].name), "%s", fam);
            app.family_count++;
        }
        app.families[f].files[style] = file;
    }
    for (int f = 0; f < app.family_count; f++) /* a family needs a regular face: whichever it has */
        for (int s = 1; !app.families[f].files[0] && s < 4; s++) app.families[f].files[0] = app.families[f].files[s];
}

int theme_index(void) {
    const char *want[2] = { app.cfg.theme, "Nord" };
    for (int w = 0; w < 2; w++)
        for (int i = 0; i < mw_theme_count(); i++)
            if (!SDL_strcasecmp(mw_theme(i, NULL, NULL, NULL, NULL), want[w])) return i;
    return 0;
}

/** @brief main.c paper_level(): the choice for the theme in use, else the theme's own. */
static int paper_level(void) {
    char key[80];
    int own = 2;
    const char *name = mw_theme(theme_index(), NULL, NULL, NULL, &own);
    snprintf(key, sizeof(key), "paper/%s", name ? name : "");
    return plat_setting_int(key, own);
}

uint32_t paper_for_theme(void) { return (uint32_t)art_paper[paper_level()]; }

int paper_of_theme(int theme) {
    char key[80];
    int own = 2;
    const char *name = mw_theme(theme, NULL, NULL, NULL, &own);
    snprintf(key, sizeof(key), "paper/%s", name ? name : "");
    return art_paper[plat_setting_int(key, own) % 3];
}

/** @brief main.c font_index(): the chosen family, else Crimson Pro, else the first. */
static const Family *family(void) {
    const char *want[2] = { app.cfg.font, "Crimson Pro" };
    for (int w = 0; w < 2; w++)
        for (int f = 0; f < app.family_count; f++)
            if (!SDL_strcasecmp(app.families[f].name, want[w])) return &app.families[f];
    return app.family_count ? &app.families[0] : NULL;
}

/** @brief The theme's colours to the reader. */
static void apply_theme(void) {
    uint32_t bg = 0x2E3440, fg = 0xD8DEE9, accent = 0x7B88A1;
    mw_theme(theme_index(), &bg, &fg, &accent, NULL);
    mw_theme_set(bg, fg, accent);
}

void apply_text_settings(int relayout) {
    const Family *f = family();
    if (f) mw_fonts(f->files[0], f->files[1], f->files[2], f->files[3], text_px[app.cfg.size]);
    mw_geometry(app.cfg.spacing, (int)paper_for_theme());
    apply_theme();
    if (relayout) refresh(0);
}

/** @brief Read the saved settings. */
static void settings_load(void) {
    snprintf(app.cfg.theme, sizeof(app.cfg.theme), "%s", plat_setting("theme", "Nord"));
    snprintf(app.cfg.font, sizeof(app.cfg.font), "%s", plat_setting("font", "Crimson Pro"));
    app.cfg.size = plat_setting_int("size", 1) % TEXT_SIZES;
    app.cfg.spacing = plat_setting_int("spacing", 1) % 3;
    snprintf(app.cfg.lang, sizeof(app.cfg.lang), "%s", !strcmp(plat_setting("lang", "en"), "es") ? "es" : "en");
    app.cfg.show_map = plat_setting_int("tree_visible", 1);
    app.editor_w = (float)plat_setting_int("editor_w", 520);
}

/* ------------------------------------------------------------------ */
/* the book                                                             */
/* ------------------------------------------------------------------ */

/** @brief The window title: the book, with * while there are unsaved edits. */
static void update_title(void) {
    extern SDL_Window *studio_window;
    char t[1400];
    if (!app.open) snprintf(t, sizeof(t), "eVenture Studio");
    else
        snprintf(t, sizeof(t), "eVenture Studio — %s (%s)%s", jv_str(app.file.book, "title", path_base(app.file.path)),
                 path_base(app.file.path), bf_dirty(&app.file) ? " *" : "");
    if (studio_window) SDL_SetWindowTitle(studio_window, t);
}

int reload_book(int keep_place) {
    if (!app.open) return 0;
    mw_language(app.cfg.lang);
    if (!bf_write_temp(&app.file, plat_temp_dir(), app.temp_json, sizeof(app.temp_json))) {
        message(tr("NekoReader Can't Open the Book"), "Can't write the temp folder");
        return 0;
    }
    const char *err = keep_place ? mw_reload(app.temp_json) : mw_open(app.temp_json);
    if (err) {
        message(tr("NekoReader Can't Open the Book"), err);
        return 0;
    }
    update_title();
    return 1;
}

void push_history(void) {
    MwStatus s;
    mw_status(&s);
    if (app.history_n == HISTORY_MAX) {
        memmove(app.history, app.history + 1, sizeof(app.history[0]) * (HISTORY_MAX - 1));
        memmove(app.history_items, app.history_items + 1, sizeof(app.history_items[0]) * (HISTORY_MAX - 1));
        app.history_n--;
    }
    snprintf(app.history[app.history_n], sizeof(app.history[0]), "%s", s.node);
    snprintf(app.history_items[app.history_n], sizeof(app.history_items[0]), "%s", mw_items());
    app.history_n++;
}

void refresh(int node_changed) {
    if (!app.open) return;
    MwStatus s;
    mw_status(&s);
    if (strcmp(s.node, app.shown)) node_changed = 1;
    snprintf(app.shown, sizeof(app.shown), "%s", s.node);
    if (node_changed) {
        editor_load(app.shown);
        app.map.center = 1;
    }
    update_title();
}

void goto_node(const char *name, int push) {
    flush_edit();
    MwStatus s;
    mw_status(&s);
    char want[96];
    snprintf(want, sizeof(want), "%s", name);
    if (app.open && jv_get(bf_nodes(&app.file), want)) {
        if (push && s.node[0] && strcmp(s.node, want)) push_history();
        if (mw_jump(want)) { refresh(1); return; }
    }
    status_msg(4, trf("§ {name} doesn't exist", "name", want, NULL));
}

void flush_edit(void) {
    if (app.ed.edit_at) editor_apply();
}

void book_changed(const char *show) {
    char want[96] = "";
    if (show) snprintf(want, sizeof(want), "%s", show);
    if (reload_book(1)) {
        map_rebuild();
        if (*want) mw_jump(want);
        refresh(1);
    }
    update_title();
}

void open_book_file(const char *path) {
    char err[512];
    if (app.open) bf_close(&app.file);
    app.open = 0;
    mw_close();
    picture_cache_clear();
    if (!bf_open(&app.file, path, err, sizeof(err))) {
        message(tr("Can't Open"), err);
        update_title();
        return;
    }
    app.open = 1;
    app.history_n = 0;
    app.shown[0] = '\0';
    app.map.zoom = 1;
    app.map.scroll_x = app.map.scroll_y = -1e9f; /* the map starts at its top left corner */
    if (reload_book(0)) mw_restart(); /* MainWindow.open_file(): the story's start, a new adventure */
    app.history_n = 0;
    map_rebuild();
    refresh(1);
    plat_set_setting("last_dir", path);
}

void do_save(void) {
    if (!app.open) return;
    flush_edit();
    char msg[1200];
    if (!bf_save(&app.file, msg, sizeof(msg))) {
        message(tr("Couldn't Save"), msg);
        return;
    }
    plat_saved(app.file.path);
    status_msg(6, trf("Saved: {files}", "files", msg, NULL));
    update_title();
}

/** @brief File > Open: the picker (unsaved edits asked about first). */
static void open_picked(const char *path, void *user) {
    (void)user;
    if (path) open_book_file(path);
}

/** @brief The folder of the last book, for the dialogs. */
static const char *start_dir(void) {
    static char dir[1100];
    const char *last = app.open ? app.file.path : plat_setting("last_dir", "");
    snprintf(dir, sizeof(dir), "%.*s", (int)(path_base(last) - last), last);
    return dir;
}

/** @brief Carry out what waited for the "unsaved changes" question. */
static void after_confirm(After what) {
    switch (what) {
    case AFTER_OPEN:
        plat_open_dialog(tr("Open Gamebook"), start_dir(), tr("Gamebooks"), "*.cyoa *.json", open_picked, NULL);
        break;
    case AFTER_NEW_BOOK:
        textbuf_set(&dlg.nb_title, "");
        textbuf_set(&dlg.nb_author, "");
        textbuf_set(&dlg.nb_start, "1");
        dlg.nb_lang = 0;
        popup("newbook");
        break;
    case AFTER_RELOAD: {
        char path[1024], name[96];
        snprintf(path, sizeof(path), "%s", app.file.path);
        snprintf(name, sizeof(name), "%s", app.shown);
        open_book_file(path);
        goto_node(name, 0);
        break;
    }
    case AFTER_QUIT: app.quit = 1; break;
    default: break;
    }
}

/** @brief _confirm_discard(): ask before losing unsaved edits, then go on. */
static void confirm_discard(After then) {
    flush_edit();
    if (!app.open || !bf_dirty(&app.file)) { after_confirm(then); return; }
    dlg.after = then;
    popup("unsaved");
}

/** @brief The window is closing (desktop): ask about unsaved edits. */
void studio_request_quit(void) { confirm_discard(AFTER_QUIT); }

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#define WEB_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define WEB_EXPORT
#endif

/** @brief A book dropped on the window or the page (the web: already in the virtual file system). */
WEB_EXPORT void studio_open_path(const char *path) {
    static char p[1024];
    snprintf(p, sizeof(p), "%s", path);
    dlg.after = AFTER_NONE;
    if (app.open && bf_dirty(&app.file)) { open_book_file(p); return; } /* the web keeps no unsaved edits elsewhere */
    open_book_file(p);
}

/* ------------------------------------------------------------------ */
/* node operations                                                      */
/* ------------------------------------------------------------------ */

void ask_new_node(const char *link_from) {
    if (!app.open) return;
    flush_edit();
    dlg.node_kind = link_from ? 1 : 0;
    snprintf(dlg.node_from, sizeof(dlg.node_from), "%s", link_from ? link_from : "");
    textbuf_set(&dlg.node_id, next_node_id());
    textbuf_set(&dlg.node_label, "");
    textbuf_set(&dlg.node_text, "");
    popup("node");
}

void ask_duplicate(const char *name) {
    if (!app.open) return;
    flush_edit();
    dlg.node_kind = 2;
    snprintf(dlg.node_from, sizeof(dlg.node_from), "%s", name);
    textbuf_set(&dlg.node_id, next_node_id());
    popup("node");
}

/** @brief Remove "<img:NAME ...>" tags (with the spaces around and one line end) from a text. */
static void strip_plate(char *text, const char *name) {
    size_t nl = strlen(name);
    for (char *p = text; (p = strstr(p, "<img:"));) {
        char *q = p + 5;
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
        char *close = strchr(q, '>');
        if (!close || strncmp(q, name, nl) || (q[nl] != '>' && q[nl] != ' ' && q[nl] != '\t' && q[nl] != '\n' && q[nl] != '\r')) {
            p += 5;
            continue;
        }
        char *a = p, *b = close + 1;
        while (a > text && (a[-1] == ' ' || a[-1] == '\t')) a--;
        while (*b == ' ' || *b == '\t') b++;
        if (*b == '\n') b++;
        memmove(a, b, strlen(b) + 1);
        p = a;
    }
}

/** @brief Is a name in a list value ("a" or ["a", "b"])? */
static int in_list(const Jv *v, const char *name) {
    if (!v) return 0;
    if (v->type == JV_STRING) return !strcmp(v->str, name);
    for (int i = 0; v->type == JV_ARRAY && i < v->count; i++)
        if (v->items[i]->type == JV_STRING && !strcmp(v->items[i]->str, name)) return 1;
    return 0;
}

/** @brief The node's tags placed in a text? */
static int text_places(const char *text, const char *name) {
    char copy[1];
    (void)copy;
    size_t nl = strlen(name);
    for (const char *p = text; (p = strstr(p, "<img:")); p += 5) {
        const char *q = p + 5;
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
        if (!strncmp(q, name, nl) && strchr(q, '>') && strcspn(q, " \t\r\n>") == nl) return 1;
    }
    return 0;
}

void ask_delete(const char *name) {
    if (!app.open || !strcmp(name, bf_start(&app.file))) return;
    flush_edit();
    snprintf(dlg.del_name, sizeof(dlg.del_name), "%s", name);
    size_t n = 0;
    dlg.del_refs[0] = '\0';
    Jv *nodes = bf_nodes(&app.file);
    for (int i = 0; i < nodes->count; i++) { /* _node_refs() */
        const char *src = nodes->keys[i];
        const Jv *node = nodes->items[i];
        if (!strcmp(src, name)) continue;
        int k = 0;
        const Jv *ch = jv_get(node, "choices");
        for (int c = 0; ch && ch->type == JV_ARRAY && c < ch->count; c++) {
            const Jv *t = jv_get(ch->items[c], "target");
            k += t && t->str && !strcmp(t->str, name);
        }
        char line[400], num[12];
        snprintf(num, sizeof(num), "%d", k);
#define REF(text) (n += (size_t)snprintf(dlg.del_refs + n, n < sizeof(dlg.del_refs) ? sizeof(dlg.del_refs) - n : 0, "%s\n", text))
        if (k) REF(trf("§ {src}: {k} choice(s) leading here", "src", src, "k", num, NULL));
        static const char *const keys[2] = { "unlocked_by", "replaces" };
        for (int j = 0; j < 2; j++)
            if (in_list(jv_get(node, keys[j]), name)) { snprintf(line, sizeof(line), "§ %s: «%s»", src, keys[j]); REF(line); }
        if (text_places(jv_str(node, "text", ""), name)) REF(trf("§ {src}: plate <img:{name}> in the text", "src", src, "name", name, NULL));
        if (!strcmp(jv_str(node, "event", ""), name)) REF(trf("§ {src}: event \"{name}\"", "src", src, "name", name, NULL));
#undef REF
    }
    popup("delete");
}

/** @brief _delete_node(): the node goes, with every reference to it. */
static void delete_node(const char *name) {
    Jv *nodes = bf_nodes(&app.file);
    jv_del(nodes, name);
    for (int i = 0; i < nodes->count; i++) {
        Jv *node = nodes->items[i];
        Jv *ch = jv_get(node, "choices");
        for (int c = ch && ch->type == JV_ARRAY ? ch->count - 1 : -1; c >= 0; c--) {
            const Jv *t = jv_get(ch->items[c], "target");
            if (t && t->str && !strcmp(t->str, name)) jv_remove(ch, c);
        }
        static const char *const keys[2] = { "unlocked_by", "replaces" };
        for (int j = 0; j < 2; j++) {
            Jv *v = jv_get(node, keys[j]);
            if (!in_list(v, name)) continue;
            Jv *rest = jv_new(JV_ARRAY);
            if (v->type == JV_ARRAY)
                for (int k = 0; k < v->count; k++)
                    if (v->items[k]->type == JV_STRING && strcmp(v->items[k]->str, name)) jv_push(rest, jv_copy(v->items[k]));
            if (rest->count) jv_set(node, keys[j], rest);
            else { jv_free(rest); jv_del(node, keys[j]); }
        }
        Jv *text = jv_get(node, "text");
        if (text && text->type == JV_STRING && text_places(text->str, name)) strip_plate(text->str, name);
        if (!strcmp(jv_str(node, "event", ""), name)) jv_del(node, "event");
    }
    int k = 0; /* the trail can't go back there */
    for (int i = 0; i < app.history_n; i++)
        if (strcmp(app.history[i], name)) {
            memmove(app.history[k], app.history[i], sizeof(app.history[0]));
            memmove(app.history_items[k], app.history_items[i], sizeof(app.history_items[0]));
            k++;
        }
    app.history_n = k;
    int here = !strcmp(app.shown, name);
    book_changed(here ? bf_start(&app.file) : NULL);
    status_msg(6, trf("§ {name} deleted (Ctrl+S saves the book)", "name", name, NULL));
}

/** @brief The node dialog said OK: create, link or duplicate. */
static void node_ok(void) {
    char name[96];
    snprintf(name, sizeof(name), "%s", textbuf(&dlg.node_id));
    Jv *nodes = bf_nodes(&app.file);
    if (dlg.node_kind == 2) {
        jv_set(nodes, name, jv_copy(jv_get(nodes, dlg.node_from)));
        book_changed(name);
        status_msg(6, trf("§ {name} duplicated as § {copy} (Ctrl+S saves the book)", "name", dlg.node_from, "copy", name, NULL));
        return;
    }
    Jv *node = jv_new(JV_OBJECT);
    char text[8192];
    const char *t = textbuf(&dlg.node_text);
    while (*t == ' ' || *t == '\n' || *t == '\t' || *t == '\r') t++;
    snprintf(text, sizeof(text), "%s", t);
    for (size_t n = strlen(text); n && (text[n - 1] == ' ' || text[n - 1] == '\n' || text[n - 1] == '\t' || text[n - 1] == '\r');)
        text[--n] = '\0';
    jv_set_str(node, "text", text);
    jv_set(node, "choices", jv_new(JV_ARRAY));
    jv_set(nodes, name, node);
    if (dlg.node_kind == 1) {
        Jv *from = jv_get(nodes, dlg.node_from);
        char label[512];
        snprintf(label, sizeof(label), "%s", textbuf(&dlg.node_label));
        if (!*label) snprintf(label, sizeof(label), "%s...", continue_label[!strcmp(jv_str(app.file.book, "language", "es"), "es")]);
        Jv *ch = jv_get(from, "choices");
        if (!ch || ch->type != JV_ARRAY) { jv_set(from, "choices", jv_new(JV_ARRAY)); ch = jv_get(from, "choices"); }
        Jv *c = jv_new(JV_OBJECT);
        jv_set_str(c, "label", label);
        jv_set_str(c, "target", name);
        jv_push(ch, c);
    }
    book_changed(name);
    status_msg(6, trf("§ {name} created (Ctrl+S saves the book)", "name", name, NULL));
}

/** @brief File > New Book: write it where the reader chose, then open it. */
static void new_book_saved(const char *path, void *user) {
    Jv *book = user;
    if (!path) { jv_free(book); return; }
    char p[1100];
    size_t n = strlen(path);
    snprintf(p, sizeof(p), "%s%s", path, n > 5 && !SDL_strcasecmp(path + n - 5, ".cyoa") ? "" : ".cyoa");
    char *text = jv_dump(book, 2);
    size_t len = text ? strlen(text) : 0;
    char *with_nl = text ? realloc(text, len + 2) : NULL;
    if (with_nl) { with_nl[len] = '\n'; with_nl[len + 1] = '\0'; }
    int ok = with_nl && !plat_write(p, with_nl, len + 1);
    free(with_nl ? with_nl : text);
    jv_free(book);
    if (!ok) { message(tr("Couldn't Create"), p); return; }
    plat_saved(p);
    open_book_file(p);
}

/* ------------------------------------------------------------------ */
/* the console                                                          */
/* ------------------------------------------------------------------ */

/** @brief A console button, then the views (_button()); the trail follows the core's moves. */
static void press(int b) {
    if (!app.open) return;
    MwStatus before, after;
    mw_status(&before);
    char items[MW_ITEMS_MAX];
    snprintf(items, sizeof(items), "%s", mw_items());
    int contents = mw_button(b, SDL_GetTicks());
    play_console_sound();
    mw_status(&after);
    if (after.restarts != before.restarts) app.history_n = 0;
    else if (after.moves != before.moves) { /* Reader.follow_choice(): the node left, with the items held there */
        if (app.history_n == HISTORY_MAX) {
            memmove(app.history, app.history + 1, sizeof(app.history[0]) * (HISTORY_MAX - 1));
            memmove(app.history_items, app.history_items + 1, sizeof(app.history_items[0]) * (HISTORY_MAX - 1));
            app.history_n--;
        }
        snprintf(app.history[app.history_n], sizeof(app.history[0]), "%s", before.node);
        snprintf(app.history_items[app.history_n], sizeof(app.history_items[0]), "%s", items);
        app.history_n++;
    }
    if (contents) app.contents_open = 1;
    refresh(0);
}

/** @brief Tests (EVENTURE_STUDIO_PRESS): console buttons by letter, U D L R A B X Y S. */
void studio_test_press(const char *keys) {
    static const char letters[] = "UDLRABXYS";
    for (const char *k = keys; *k; k++) {
        const char *at = strchr(letters, *k);
        if (at) press((int)(at - letters));
    }
}

/**
 * @brief Keys while the console has the focus (ConsoleView.KEYS).
 * @param id The console's item ID: it takes the arrows, so ImGui's keyboard navigation doesn't
 *        move the focus away with them (ownership set now holds through the next frame's
 *        navigation, and lapses by itself once the console loses the focus).
 */
static void console_keys(ImGuiID id) {
    static const ImGuiKey arrows[] = { ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_LeftArrow, ImGuiKey_RightArrow };
    for (size_t i = 0; i < sizeof(arrows) / sizeof(arrows[0]); i++) igSetKeyOwner(arrows[i], id, 0);
    static const struct { ImGuiKey key; int button; } keys[] = {
        { ImGuiKey_UpArrow, MW_UP }, { ImGuiKey_DownArrow, MW_DOWN }, { ImGuiKey_LeftArrow, MW_LEFT },
        { ImGuiKey_RightArrow, MW_RIGHT }, { ImGuiKey_X, MW_A }, { ImGuiKey_Z, MW_B }, { ImGuiKey_Enter, MW_START },
        { ImGuiKey_KeypadEnter, MW_START }, { ImGuiKey_S, MW_X }, { ImGuiKey_A, MW_Y },
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
        if (igIsKeyPressed_Bool(keys[i].key, 1)) press(keys[i].button);
}

/** @brief The contents (B / START on the story): the special pages listed now, as a popup over the console. */
static void contents_popup(void) {
    if (app.contents_open) { igOpenPopup_Str("contents", 0); app.contents_open = 0; }
    if (!igBeginPopup("contents", 0)) return;
    int rows[64], n = mw_contents(rows, 64), ref = mw_reference();
    int es = !strcmp(app.cfg.lang, "es");
    for (int i = 0; i < n; i++) {
        char label[200];
        snprintf(label, sizeof(label), "%s##row%d", rows[i] == MW_ROW_BACK ? back_adv_label[es]
                 : *mw_special_title(rows[i]) ? mw_special_title(rows[i]) : mw_node_name(rows[i]), i);
        int current = rows[i] == (ref >= 0 ? ref : MW_ROW_BACK);
        if (igSelectable_Bool(label, current, 0, v2(0, 0))) {
            if (rows[i] == MW_ROW_BACK) { if (ref >= 0) mw_button(MW_B, SDL_GetTicks()); }
            else mw_open_reference(rows[i]);
            refresh(0);
        }
        if (current) igSetItemDefaultFocus();
    }
    if (*mw_items()) { /* main.c: the items held, over the progress box */
        char items[MW_ITEMS_MAX * 2];
        size_t k = 0;
        for (const char *p = mw_items(); *p && k + 3 < sizeof(items); p++) {
            items[k++] = *p;
            if (*p == ',') items[k++] = ' ';
        }
        items[k] = '\0';
        igSeparator();
        igTextDisabled("%s%s", carrying_label[es], items);
    }
    igEndPopup();
}

/** @brief The status line and the trail (TrailBar + _update_info()). */
static void trail_bar(void) {
    MwStatus s;
    mw_status(&s);
    char info[2048], page[32], pages[32];
    snprintf(page, sizeof(page), "%d", s.page);
    snprintf(pages, sizeof(pages), "%d", s.pages);
    int chapter = -1;
    for (int i = 0; i < 4096 && *mw_node_name(i); i++)
        if (!strcmp(mw_node_name(i), s.node)) { chapter = i; break; }
    const char *title = chapter >= 0 ? mw_special_title(chapter) : "";
    size_t n = (size_t)snprintf(info, sizeof(info), "%s%s   ·   %s", *title ? "◆ " : "§ ", *title ? title : s.node,
                                trf("page {page}/{pages}", "page", page, "pages", pages, NULL));
#define ADD(...) (n += (size_t)snprintf(info + n, n < sizeof(info) ? sizeof(info) - n : 0, __VA_ARGS__))
    if (s.reference) ADD("   ·   %s", trf("out of the story (back to § {node})", "node", s.ref_node, NULL));
    if (s.unlocked[0]) ADD("   ·   %s", trf("unlocked: {pages}", "pages", s.unlocked, NULL));
    if (s.items[0]) {
        char items[512];
        size_t k = 0;
        for (const char *p = s.items; *p && k + 3 < sizeof(items); p++) {
            items[k++] = *p;
            if (*p == ',') items[k++] = ' ';
        }
        items[k] = '\0';
        ADD("   ·   %s", trf("items: {items}", "items", items, NULL));
    }
    char d[16], best[16], found[16], total[16];
    snprintf(d, sizeof(d), "%d", s.decisions);
    snprintf(best, sizeof(best), "%d", s.best);
    snprintf(found, sizeof(found), "%d", s.found);
    snprintf(total, sizeof(total), "%d", s.total);
    ADD("\n%s", trf("run: {n} decisions   ·   best {best}   ·   victories {found}/{total}", "n", d, "best", best, "found", found,
                    "total", total, NULL));
    if (s.event) ADD("   ·   %s", trf("event \"{name}\" (A to go on)", "name", s.event_name, NULL));
    if (s.choices && !s.reference) {
        char k[8], nn[8];
        snprintf(k, sizeof(k), "%d", s.choice + 1);
        snprintf(nn, sizeof(nn), "%d", s.choices);
        ADD("   ·   %s", trf("choice {k}/{n} → § {dest}", "k", k, "n", nn, "dest",
                             s.choice_target >= 0 ? mw_node_name(s.choice_target) : tr("start (an ending)"), NULL));
    }
#undef ADD
    igTextUnformatted(info, NULL);
    static char go[64];
    igSetNextItemWidth(80);
    if (igInputTextWithHint("##goto", tr("Go to §"), go, sizeof(go), ImGuiInputTextFlags_EnterReturnsTrue, NULL, NULL)) {
        char *p = go;
        while (*p == ' ' || !strncmp(p, "§", 2)) p += *p == ' ' ? 1 : 2;
        if (*p) goto_node(p, 1);
        go[0] = '\0';
    }
    igSameLine(0, -1);
    if (igButton(tr("Restart"), v2(0, 0)) && app.open) {
        mw_restart();
        app.history_n = 0;
        refresh(1);
    }
    if (igIsItemHovered(0)) igSetTooltip("%s", tr("Back to the start node, trail cleared"));
    igSameLine(0, 12);
    igTextUnformatted(tr("Trail:"), NULL);
    igSameLine(0, -1);
    igBeginChild_Str("trail", v2(0, igGetFrameHeightWithSpacing() + 6), 0, ImGuiWindowFlags_HorizontalScrollbar);
    for (int i = 0; i < app.history_n; i++) {
        char label[120];
        snprintf(label, sizeof(label), "§%s##t%d", app.history[i], i);
        if (igSmallButton(label)) {
            char name[96], items[MW_ITEMS_MAX];
            snprintf(name, sizeof(name), "%s", app.history[i]);
            snprintf(items, sizeof(items), "%s", app.history_items[i]);
            app.history_n = i;
            mw_jump_back(name, items);
            refresh(1);
            break;
        }
        if (igIsItemHovered(0)) igSetTooltip("%s", trf("Back to § {name} (last page, like B)", "name", app.history[i], NULL));
        igSameLine(0, 2);
        igTextUnformatted("›", NULL);
        igSameLine(0, 2);
    }
    igPushStyleColor_U32(ImGuiCol_Button, rgb(COL_ACCENT));
    igPushStyleColor_U32(ImGuiCol_Text, rgb(0));
    char cur[120];
    snprintf(cur, sizeof(cur), "§%s##cur", s.node);
    igSmallButton(cur);
    igPopStyleColor(2);
    if (igIsWindowAppearing() || app.map.center) igSetScrollHereX(1.0f);
    igEndChild();
}

/** @brief The console: the reader core's screen at 1:1, keys while it has the focus. */
static void console_view(void) {
    static uint32_t rgba[MW_SCREEN_W * MW_SCREEN_H];
    int moving = mw_draw(SDL_GetTicks());
    app.animating = moving;
    const uint32_t *px = mw_pixels(); /* 0xXXRRGGBB -> R, G, B, 255 in memory (WebGL has no BGRA) */
    for (int i = 0; i < MW_SCREEN_W * MW_SCREEN_H; i++)
        rgba[i] = 0xFF000000u | (px[i] & 0xFF) << 16 | (px[i] & 0xFF00) | (px[i] >> 16 & 0xFF);
    glBindTexture(GL_TEXTURE_2D, app.texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, MW_SCREEN_W, MW_SCREEN_H, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    ImVec2_c p = igGetCursorScreenPos();
    ImTextureRef_c ref = { NULL, (ImTextureID)app.texture };
    igImageButton("console", ref, v2(MW_SCREEN_W, MW_SCREEN_H), v2(0, 0), v2(1, 1), (ImVec4_c){ 0, 0, 0, 0 }, (ImVec4_c){ 1, 1, 1, 1 });
    int focused = igIsItemFocused();
    if (igIsItemClicked(0)) igSetKeyboardFocusHere(-1);
    if (focused) console_keys(igGetItemID());
    ImDrawList_AddRect(igGetWindowDrawList(), v2(p.x - 1, p.y - 1), v2(p.x + MW_SCREEN_W + 9, p.y + MW_SCREEN_H + 9),
                       rgb(focused ? COL_ACCENT : 0x4A5263), 0, 1, 0);
    igTextDisabled("%s", tr("Click the console:  ↑ ↓ ← →  D-pad  ·  X = A  ·  Z = B  ·  S = X  ·  A = Y  ·  Enter = START"));
    contents_popup();
    MwStatus s; /* the fade after an event may move the story on by itself */
    mw_status(&s);
    if (strcmp(s.node, app.shown)) refresh(1);
}

/* ------------------------------------------------------------------ */
/* menus                                                                */
/* ------------------------------------------------------------------ */

/** @brief A setting changed (main.c option_change()). */
static void set_option(void) {
    plat_set_setting("theme", app.cfg.theme);
    plat_set_setting("font", app.cfg.font);
    plat_set_setting_int("size", app.cfg.size);
    plat_set_setting_int("spacing", app.cfg.spacing);
    plat_set_setting("lang", app.cfg.lang);
    plat_set_setting_int("tree_visible", app.cfg.show_map);
}

/** @brief The menu bar: File, Options, View. */
static void menus(void) {
    if (!igBeginMenuBar()) return;
    if (igBeginMenu(tr("&File") + (tr("&File")[0] == '&'), 1)) {
        if (igMenuItem_Bool(tr("New Book…"), "Ctrl+N", 0, 1)) confirm_discard(AFTER_NEW_BOOK);
        if (igMenuItem_Bool(tr("New Node…"), "Ctrl+Shift+N", 0, app.open)) ask_new_node(NULL);
        if (igMenuItem_Bool(tr("Open…"), "Ctrl+O", 0, 1)) confirm_discard(AFTER_OPEN);
        if (igMenuItem_Bool(tr("Save"), "Ctrl+S", 0, app.open)) do_save();
        if (igMenuItem_Bool(tr("Reload from Disk"), NULL, 0, app.open)) confirm_discard(AFTER_RELOAD);
        igSeparator();
        if (igMenuItem_Bool(tr("Restart Adventure…"), NULL, 0, app.open)) popup("restart");
#ifndef __EMSCRIPTEN__
        igSeparator();
        if (igMenuItem_Bool(tr("Quit"), "Ctrl+Q", 0, 1)) confirm_discard(AFTER_QUIT);
#endif
        igEndMenu();
    }
    if (igBeginMenu(tr("&Options") + (tr("&Options")[0] == '&'), 1)) {
        if (igBeginMenu(tr("Text Size"), 1)) {
            for (int i = 0; i < 3; i++)
                if (igMenuItem_Bool(tr(size_names[i]), NULL, app.cfg.size == i, 1)) { app.cfg.size = i; set_option(); apply_text_settings(1); }
            igEndMenu();
        }
        if (igBeginMenu(tr("Line Spacing"), 1)) {
            for (int i = 0; i < 3; i++)
                if (igMenuItem_Bool(tr(spacing_names[i]), NULL, app.cfg.spacing == i, 1)) { app.cfg.spacing = i; set_option(); apply_text_settings(1); }
            igEndMenu();
        }
        if (igBeginMenu(tr("Theme"), 1)) {
            for (int i = 0; i < mw_theme_count(); i++) {
                const char *name = mw_theme(i, NULL, NULL, NULL, NULL);
                if (igMenuItem_Bool(name, NULL, theme_index() == i, 1)) {
                    snprintf(app.cfg.theme, sizeof(app.cfg.theme), "%s", name);
                    set_option();
                    apply_text_settings(0); /* each theme has its own Pictures Paper */
                }
            }
            igEndMenu();
        }
        if (igBeginMenu(tr("Font"), 1)) {
            for (int f = 0; f < app.family_count; f++)
                if (igMenuItem_Bool(app.families[f].name, NULL, family() == &app.families[f], 1)) {
                    snprintf(app.cfg.font, sizeof(app.cfg.font), "%s", app.families[f].name);
                    set_option();
                    apply_text_settings(1);
                }
            igEndMenu();
        }
        if (igBeginMenu(tr("Pictures Paper (per theme)"), 1)) {
            for (int i = 0; i < 3; i++)
                if (igMenuItem_Bool(tr(paper_names[i]), NULL, paper_level() == i, 1)) {
                    char key[80];
                    snprintf(key, sizeof(key), "paper/%s", mw_theme(theme_index(), NULL, NULL, NULL, NULL));
                    plat_set_setting_int(key, i);
                    apply_text_settings(0);
                }
            igEndMenu();
        }
        if (igBeginMenu(tr("Console Language (\"Start again\")"), 1)) {
            static const char *const codes[2] = { "en", "es" }, *const names[2] = { "English", "Español" };
            for (int i = 0; i < 2; i++)
                if (igMenuItem_Bool(names[i], NULL, !strcmp(app.cfg.lang, codes[i]), 1)) {
                    snprintf(app.cfg.lang, sizeof(app.cfg.lang), "%s", codes[i]);
                    set_option();
                    reload_book(1);
                }
            igEndMenu();
        }
        bool sound = plat_setting_int("sound", 1);
        if (igMenuItem_BoolPtr(tr("Sound"), NULL, &sound, 1)) {
            plat_set_setting_int("sound", sound);
            SND_setEnabled(sound);
        }
        if (igBeginMenu(tr("Interface Language"), 1)) {
            static const char *const codes[2] = { "en", "es" }, *const names[2] = { "English", "Español" };
            for (int i = 0; i < 2; i++)
                if (igMenuItem_Bool(names[i], NULL, !strcmp(i18n_lang(), codes[i]), 1)) {
                    plat_set_ui_language(codes[i]); /* every tool's; Studio switches at once */
                    i18n_init();
                }
            igEndMenu();
        }
        igEndMenu();
    }
    if (igBeginMenu(tr("&View") + (tr("&View")[0] == '&'), 1)) {
        bool show = app.cfg.show_map;
        if (igMenuItem_BoolPtr(tr("Decision Map"), "F2", &show, 1)) { app.cfg.show_map = show; set_option(); }
        if (igMenuItem_Bool(tr("Center the Map on the Current Node"), NULL, 0, app.open)) app.map.center = 1;
        igEndMenu();
    }
    if (app.status[0] && now_s() < app.status_until) {
        igSameLine(igGetWindowWidth() - igCalcTextSize(app.status, NULL, 0, -1).x - 20, -1);
        igTextColored((ImVec4_c){ 0.53f, 0.83f, 0.60f, 1 }, "%s", app.status);
    }
    igEndMenuBar();
}

/** @brief Ctrl+N, Ctrl+Shift+N, Ctrl+O, Ctrl+S, Ctrl+Q, F2. */
static void shortcuts(void) {
    ImGuiIO *io = igGetIO_Nil();
    if (!io->KeyCtrl && igIsKeyPressed_Bool(ImGuiKey_F2, 0)) { app.cfg.show_map = !app.cfg.show_map; set_option(); }
    if (!io->KeyCtrl) return;
    if (igIsKeyPressed_Bool(ImGuiKey_S, 0)) do_save();
    else if (igIsKeyPressed_Bool(ImGuiKey_O, 0)) confirm_discard(AFTER_OPEN);
    else if (igIsKeyPressed_Bool(ImGuiKey_N, 0)) { if (io->KeyShift) ask_new_node(NULL); else confirm_discard(AFTER_NEW_BOOK); }
#ifndef __EMSCRIPTEN__
    else if (igIsKeyPressed_Bool(ImGuiKey_Q, 0)) confirm_discard(AFTER_QUIT);
#endif
}

/* ------------------------------------------------------------------ */
/* the dialogs                                                          */
/* ------------------------------------------------------------------ */

/** @brief OK and Cancel buttons. @return 1 OK, -1 Cancel, 0 neither. */
static int ok_cancel(int ok_enabled) {
    int r = 0;
    igBeginDisabled(!ok_enabled);
    if (igButton("OK", v2(100, 0)) || (ok_enabled && igIsKeyPressed_Bool(ImGuiKey_Enter, 0) && !igGetIO_Nil()->KeyShift)) r = 1;
    igEndDisabled();
    igSameLine(0, -1);
    if (igButton(tr("Cancel"), v2(100, 0)) || igIsKeyPressed_Bool(ImGuiKey_Escape, 0)) r = -1;
    if (r) igCloseCurrentPopup();
    return r;
}

/** @brief A form label on its own column. */
static void label(const char *text) {
    igAlignTextToFramePadding();
    igTextUnformatted(text, NULL);
    igSameLine(150, -1);
}

/** @brief Every popup of the window. */
static void dialogs(void) {
    if (dlg.open[0]) { igOpenPopup_Str(dlg.open, 0); dlg.open[0] = '\0'; }
    ImGuiIO *io = igGetIO_Nil();
    igSetNextWindowPos(v2(io->DisplaySize.x / 2, io->DisplaySize.y / 2), ImGuiCond_Always, v2(0.5f, 0.5f));
    if (igBeginPopupModal("message", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        igTextUnformatted(dlg.title, NULL);
        igSeparator();
        igPushTextWrapPos(480);
        igTextUnformatted(dlg.message, NULL);
        igPopTextWrapPos();
        if (igButton("OK", v2(100, 0)) || igIsKeyPressed_Bool(ImGuiKey_Enter, 0) || igIsKeyPressed_Bool(ImGuiKey_Escape, 0))
            igCloseCurrentPopup();
        igEndPopup();
    }
    igSetNextWindowPos(v2(io->DisplaySize.x / 2, io->DisplaySize.y / 2), ImGuiCond_Always, v2(0.5f, 0.5f));
    if (igBeginPopupModal("unsaved", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        igTextUnformatted(tr("Unsaved Changes"), NULL);
        igSeparator();
        igTextUnformatted(tr("Save the changes first?"), NULL);
        After then = AFTER_NONE;
        if (igButton(tr("Save"), v2(100, 0))) { do_save(); then = dlg.after; igCloseCurrentPopup(); }
        igSameLine(0, -1);
        if (igButton(tr("Discard"), v2(100, 0))) {
            then = dlg.after;
            jv_free(app.file.book); /* the edits are dropped: nothing left to ask about */
            app.file.book = jv_copy(app.file.saved);
            igCloseCurrentPopup();
        }
        igSameLine(0, -1);
        if (igButton(tr("Cancel"), v2(100, 0)) || igIsKeyPressed_Bool(ImGuiKey_Escape, 0)) igCloseCurrentPopup();
        igEndPopup();
        if (then) after_confirm(then);
    }
    igSetNextWindowPos(v2(io->DisplaySize.x / 2, io->DisplaySize.y / 2), ImGuiCond_Always, v2(0.5f, 0.5f));
    if (igBeginPopupModal("restart", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        int es = !strcmp(app.cfg.lang, "es");
        igTextUnformatted(es ? "Reiniciar aventura" : "Restart Adventure", NULL);
        igSeparator();
        igTextUnformatted(es ? "Perderás el progreso de esta aventura.\nTus marcas y finales se conservan."
                             : "You will lose the progress of this adventure.\nYour marks and endings found are kept.", NULL);
        if (ok_cancel(1) == 1) { mw_restart(); app.history_n = 0; refresh(1); }
        igEndPopup();
    }
    igSetNextWindowPos(v2(io->DisplaySize.x / 2, io->DisplaySize.y / 2), ImGuiCond_Always, v2(0.5f, 0.5f));
    if (igBeginPopupModal("node", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        const char *heading = dlg.node_kind == 2 ? trf("Duplicate § {name}", "name", dlg.node_from, NULL)
                            : dlg.node_kind == 1 ? tr("New Linked Node") : tr("New Node");
        igTextUnformatted(heading, NULL);
        igSeparator();
        label(tr("Node:"));
        if (igIsWindowAppearing()) igSetKeyboardFocusHere(0);
        input_text("##id", &dlg.node_id, ImGuiInputTextFlags_AutoSelectAll, 260);
        if (igIsItemHovered(0)) igSetTooltip("%s", tr("A page number (\"127\") or a name (\"126b\", \"intro\"): letters, digits, _ and -"));
        if (dlg.node_kind == 1) {
            label(trf("Choice on § {node}:", "node", dlg.node_from, NULL));
            igSetNextItemWidth(260);
            igInputTextWithHint("##label", tr("empty = \"Continue...\""), dlg.node_label.s, dlg.node_label.cap, 0, NULL, NULL);
        }
        if (dlg.node_kind != 2) {
            label(tr("Text:"));
            input_multiline("##ntext", &dlg.node_text, 360, 110, ImGuiInputTextFlags_WordWrap);
        }
        char id[96];
        snprintf(id, sizeof(id), "%s", textbuf(&dlg.node_id));
        for (char *p = id + strlen(id); p > id && p[-1] == ' ';) *--p = '\0';
        const char *why = !*id ? tr("Type a name") : jv_get(bf_nodes(&app.file), id) ? trf("§ {name} already exists", "name", id, NULL)
                        : !valid_node_id(id) ? tr("Only letters, digits, _ and - (no spaces or commas)") : "";
        if (*why) igTextColored((ImVec4_c){ 0.94f, 0.63f, 0.63f, 1 }, "%s", why);
        if (ok_cancel(!*why) == 1) { textbuf_set(&dlg.node_id, id); node_ok(); }
        igEndPopup();
    }
    igSetNextWindowPos(v2(io->DisplaySize.x / 2, io->DisplaySize.y / 2), ImGuiCond_Always, v2(0.5f, 0.5f));
    if (igBeginPopupModal("delete", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        igTextUnformatted(tr("Delete Node"), NULL);
        igSeparator();
        igTextUnformatted(trf("Delete § {name}?", "name", dlg.del_name, NULL), NULL);
        if (dlg.del_refs[0]) {
            igTextUnformatted(tr("Its references go too:"), NULL);
            igTextUnformatted(dlg.del_refs, NULL);
        }
        if (ok_cancel(1) == 1) delete_node(dlg.del_name);
        igEndPopup();
    }
    igSetNextWindowPos(v2(io->DisplaySize.x / 2, io->DisplaySize.y / 2), ImGuiCond_Always, v2(0.5f, 0.5f));
    if (igBeginPopupModal("newbook", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        igTextUnformatted(tr("New Book"), NULL);
        igSeparator();
        label(tr("Title:"));
        if (igIsWindowAppearing()) igSetKeyboardFocusHere(0);
        igSetNextItemWidth(300);
        if (!dlg.nb_title.s) textbuf_set(&dlg.nb_title, "");
        igInputTextWithHint("##title", tr("The gamebook's title"), dlg.nb_title.s, dlg.nb_title.cap, 0, NULL, NULL);
        label(tr("Author:"));
        input_text("##author", &dlg.nb_author, 0, 300);
        label(tr("Book language:"));
        igSetNextItemWidth(300);
        igCombo_Str("##lang", &dlg.nb_lang, "English\0Español\0", -1);
        label(tr("First node:"));
        input_text("##start", &dlg.nb_start, 0, 300);
        if (igIsItemHovered(0)) igSetTooltip("%s", tr("The node where the story begins (\"1\", \"2\", \"intro\"...)"));
        char title[512], start[96], author[512];
        snprintf(title, sizeof(title), "%s", textbuf(&dlg.nb_title));
        snprintf(start, sizeof(start), "%s", textbuf(&dlg.nb_start));
        snprintf(author, sizeof(author), "%s", textbuf(&dlg.nb_author));
        if (ok_cancel(*title && valid_node_id(start)) == 1) {
            Jv *book = jv_new(JV_OBJECT); /* NewBookDialog.book() */
            jv_set_str(book, "title", title);
            if (*author) jv_set_str(book, "author", author);
            jv_set_str(book, "language", dlg.nb_lang ? "es" : "en");
            jv_set_str(book, "start_node", start);
            Jv *nodes = jv_new(JV_OBJECT), *node = jv_new(JV_OBJECT);
            jv_set_str(node, "text", "");
            jv_set(node, "choices", jv_new(JV_ARRAY));
            jv_set(nodes, start, node);
            jv_set(book, "nodes", nodes);
            book_stamp(book, STUDIO_GENERATOR);
            char suggested[1200];
            snprintf(suggested, sizeof(suggested), "%s%s.cyoa", start_dir(), title);
            plat_save_dialog(tr("Save the New Book"), suggested, tr("Gamebooks"), "*.cyoa", new_book_saved, book);
        }
        igEndPopup();
    }
}

/* ------------------------------------------------------------------ */
/* the frame                                                            */
/* ------------------------------------------------------------------ */

void ui_frame(void) {
    ImGuiIO *io = igGetIO_Nil();
    igSetNextWindowPos(v2(0, 0), 0, v2(0, 0));
    igSetNextWindowSize(io->DisplaySize, 0);
    igBegin("##studio", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoBringToFrontOnFocus |
                              ImGuiWindowFlags_NoSavedSettings);
    menus();
    shortcuts();
    float w = igGetContentRegionAvail().x, h = igGetContentRegionAvail().y;
    float left = w - app.editor_w - 8;
    if (left < MW_SCREEN_W + 24) left = MW_SCREEN_W + 24;
    igBeginChild_Str("left", v2(left, h), 0, 0);
    if (app.open) {
        console_view();
        trail_bar();
        if (app.cfg.show_map) map_draw();
    } else {
        igTextDisabled("%s", tr("Open a book (File > Open…) or make one (File > New Book…)"));
    }
    igEndChild();
    igSameLine(0, 0);
    igButton("##split", v2(8, h)); /* drag to resize the editor */
    if (igIsItemActive()) {
        app.editor_w -= io->MouseDelta.x;
        if (app.editor_w < 320) app.editor_w = 320;
    }
    if (igIsItemDeactivated()) plat_set_setting_int("editor_w", (int)app.editor_w);
    if (igIsItemHovered(0)) igSetMouseCursor(ImGuiMouseCursor_ResizeEW);
    igSameLine(0, 0);
    igBeginChild_Str("right", v2(0, h), 0, 0);
    igTextUnformatted(tr("Current Node"), NULL);
    igSeparator();
    editor_draw();
    igEndChild();
    dialogs();
    addpic_draw();
    igEnd();
}

/** @brief Start the creator's state (after the window and ImGui exist). */
void ui_init(const char *initial) {
    i18n_init();
    mw_init();
    load_families();
    settings_load();
    apply_text_settings(0);
    glGenTextures(1, &app.texture);
    glBindTexture(GL_TEXTURE_2D, app.texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, MW_SCREEN_W, MW_SCREEN_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    if (SND_init()) SND_setEnabled(plat_setting_int("sound", 1)); /* the console's sounds (sound.c) */
    if (initial) open_book_file(initial);
    update_title();
}
