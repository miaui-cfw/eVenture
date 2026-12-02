/**
 * @file addpic.c
 * @brief Pictures added to a book (cyoa_creator.py _add_picture / PlaceDialog / _remove_picture /
 *        _edit_art): from a file, the clipboard or a drop; where it goes (the node's own page, or
 *        a plate: a node of its own placed with <img:N>, on a full page or inside the text);
 *        then Art Studio. Also the sounds of the console (NekoReader's sound.c).
 */
#include "app.h"

#include "artstudio.h"
#include "i18n.h"
#include "picture.h"
#include "platform.h"
#include "sound.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PICTURE_PATTERNS "*.png *.jpg *.jpeg *.webp *.bmp *.gif"

enum { PLACE_PAGE, PLACE_PLATE, PLACE_FLOW };

static struct {
    /* a picture on its way in */
    int      waiting;      /**< Being decoded (the web takes a few frames). */
    double   since;
    char     host[96];
    unsigned char *raw;
    size_t   raw_size;
    int      jpeg;
    /* prepared, asking where it goes */
    unsigned char *data;
    size_t   size;
    const char *ext;
    int      ask;          /**< Open the "where" popup on the next frame. */
    int      mode;
    char     plate[96];
    /* removing */
    char     remove[96];
    int      ask_remove;
} pic;

/* ------------------------------------------------------------------ */
/* sounds                                                               */
/* ------------------------------------------------------------------ */

void play_notes(const int notes[][3], int count, int outcome) {
    if (count) {
        SndNote n[SND_MAX_NOTES];
        for (int i = 0; i < count && i < SND_MAX_NOTES; i++) n[i] = (SndNote){ (uint16_t)notes[i][0], (uint16_t)notes[i][1], (uint16_t)notes[i][2] };
        SND_playNotes(n, count < SND_MAX_NOTES ? count : SND_MAX_NOTES);
    } else if (outcome == 1) {
        SND_playSFX(SFX_DEATH);
    } else if (outcome == 2) {
        SND_playSFX(SFX_WIN);
    }
}

/** @brief The sound the console would play after a press (reader core's request). */
void play_console_sound(void) {
    uint16_t notes[16][3];
    int count = 0, s = mw_take_sound(notes, 16, &count);
    if (s == MW_SOUND_MOVE) SND_playSFX(SFX_MOVE);
    else if (s == MW_SOUND_DEATH) SND_playSFX(SFX_DEATH);
    else if (s == MW_SOUND_WIN) SND_playSFX(SFX_WIN);
    else if (s == MW_SOUND_NOTES) {
        SndNote n[SND_MAX_NOTES];
        for (int i = 0; i < count && i < SND_MAX_NOTES; i++) n[i] = (SndNote){ notes[i][0], notes[i][1], notes[i][2] };
        SND_playNotes(n, count);
    }
}

/* ------------------------------------------------------------------ */
/* names                                                                */
/* ------------------------------------------------------------------ */

/** @brief free_plate_name(): "79a", "79b"... for a plate shown in host; without a host, the next number. */
static void free_plate_name(const char *host, char *out, size_t size) {
    Jv *nodes = bf_nodes(&app.file);
    if (*host)
        for (char c = 'a'; c <= 'z'; c++) {
            snprintf(out, size, "%s%c", host, c);
            if (!jv_get(nodes, out)) return;
        }
    snprintf(out, size, "%s", next_node_id());
}

/* ------------------------------------------------------------------ */
/* adding                                                               */
/* ------------------------------------------------------------------ */

void add_picture(const char *host, const unsigned char *data, size_t size, int jpeg) {
    if (!app.open || !data || !size) return;
    flush_edit(); /* a node just made an event is one by now */
    free(pic.raw);
    pic.raw = malloc(size);
    if (!pic.raw) return;
    memcpy(pic.raw, data, size);
    pic.raw_size = size;
    pic.jpeg = jpeg;
    char h[96]; /* host may be pic.host itself */
    snprintf(h, sizeof(h), "%s", host ? host : "");
    memcpy(pic.host, h, sizeof(h));
    pic.waiting = 1;
    pic.since = now_s();
}

/** @brief A picture file chosen: read it and add it. */
static void file_chosen(const char *path, void *user) {
    if (!path) return;
    size_t n = 0;
    unsigned char *d = plat_read(path, &n);
    if (!d) { status_msg(5, tr("That isn't a picture this tool can read.")); return; }
    (void)user;
    add_picture(pic.host, d, n, is_jpeg(d, n));
    free(d);
}

void ask_picture_file(const char *host) {
    if (!app.open) return;
    snprintf(pic.host, sizeof(pic.host), "%s", host ? host : "");
    plat_open_dialog(tr("Add a Picture"), "", tr("Pictures"), PICTURE_PATTERNS, file_chosen, NULL);
}

void paste_picture(const char *host) {
    if (!app.open) return;
    snprintf(pic.host, sizeof(pic.host), "%s", host ? host : "");
    size_t n = 0;
    unsigned char *d = plat_clipboard_picture(&n);
    if (d == PLAT_LATER) return; /* the web: the browser asks, then studio_picture_path() */
    if (!d) { status_msg(5, tr("There is no picture in the clipboard.")); return; }
    add_picture(host, d, n, is_jpeg(d, n));
    free(d);
}

/** @brief A picture file the web page wrote (picked, pasted or dropped). */
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
EMSCRIPTEN_KEEPALIVE
#endif
void studio_picture_path(const char *path) {
    size_t n = 0;
    unsigned char *d = plat_read(path, &n);
    if (d) add_picture(pic.host[0] ? pic.host : app.shown, d, n, is_jpeg(d, n));
    free(d);
}

/** @brief Every frame: the picture decoded, prepared; then ask where it goes. */
static void step(void) {
    if (!pic.waiting) return;
    unsigned char *out = NULL;
    size_t n = 0;
    const char *ext = ".png";
    int r = picture_prepare(pic.raw, pic.raw_size, pic.jpeg, &out, &n, &ext);
    if (r < 0 && now_s() - pic.since < 8) return; /* still decoding */
    pic.waiting = 0;
    if (r <= 0) { status_msg(5, tr("That isn't a picture this tool can read.")); return; }
    free(pic.data);
    pic.data = out;
    pic.size = n;
    pic.ext = ext;
    const Jv *host = jv_get(bf_nodes(&app.file), pic.host);
    int event = host && !strcmp(jv_str(host, "type", ""), "event");
    pic.mode = *pic.host ? PLACE_PAGE : PLACE_PLATE;
    free_plate_name(pic.host, pic.plate, sizeof(pic.plate));
    if (event) { /* an event's picture: its own, always */
        flush_edit();
        jv_set_str((Jv *)host, "image", bf_add_picture(&app.file, pic.host, pic.data, pic.size, pic.ext));
        book_changed(pic.host);
        artstudio_open(pic.host, pic.data, pic.size, !strcmp(pic.ext, ".png"), 1);
        return;
    }
    pic.ask = 1;
}

/** @brief PlaceDialog accepted: the picture into the book, then Art Studio on it. */
static void place(void) {
    flush_edit();
    Jv *nodes = bf_nodes(&app.file);
    char target[96];
    if (pic.mode == PLACE_PAGE) {
        snprintf(target, sizeof(target), "%s", pic.host);
        Jv *node = jv_get(nodes, pic.host);
        if (!node) return;
        jv_set_str(node, "image", bf_add_picture(&app.file, pic.host, pic.data, pic.size, pic.ext));
    } else {
        snprintf(target, sizeof(target), "%s", pic.plate);
        Jv *plate = jv_new(JV_OBJECT);
        jv_set_str(plate, "text", "");
        jv_set(plate, "choices", jv_new(JV_ARRAY));
        jv_set_str(plate, "image", bf_add_picture(&app.file, target, pic.data, pic.size, pic.ext));
        jv_set(nodes, target, plate);
        Jv *host = *pic.host ? jv_get(nodes, pic.host) : NULL;
        if (host) { /* <img:N> at the end of the host's text (ImGui has no cursor to put it at) */
            char tag[160];
            snprintf(tag, sizeof(tag), "<img:%s%s>", target, pic.mode == PLACE_FLOW ? " flow" : "");
            const char *t = jv_str(host, "text", "");
            size_t tn = strlen(t);
            while (tn && (t[tn - 1] == ' ' || t[tn - 1] == '\n' || t[tn - 1] == '\t' || t[tn - 1] == '\r')) tn--;
            char *s = malloc(tn + strlen(tag) + 3);
            if (s) {
                if (tn) sprintf(s, "%.*s\n\n%s", (int)tn, t, tag);
                else sprintf(s, "%s", tag);
                jv_set_str(host, "text", s);
                free(s);
            }
        }
    }
    book_changed(*pic.host ? pic.host : target);
    status_msg(6, trf("Picture added to § {name} (Ctrl+S saves the book)", "name", target, NULL));
    artstudio_open(target, pic.data, pic.size, !strcmp(pic.ext, ".png"), 0);
}

/* ------------------------------------------------------------------ */
/* removing, editing                                                    */
/* ------------------------------------------------------------------ */

void ask_remove_picture(const char *name) {
    const Jv *node = jv_get(bf_nodes(&app.file), name);
    if (!node || !node_has_picture(node)) return;
    snprintf(pic.remove, sizeof(pic.remove), "%s", name);
    pic.ask_remove = 1;
}

void edit_drawing(const char *name) {
    const Jv *node = jv_get(bf_nodes(&app.file), name);
    const char *rel = node ? jv_str(node, "image", "") : "";
    size_t n = 0;
    unsigned char *d = *rel ? bf_image_bytes(&app.file, rel, &n) : NULL;
    if (!d) return;
    flush_edit();
    artstudio_open(name, d, n, !is_jpeg(d, n), !strcmp(jv_str(node, "type", ""), "event"));
    free(d);
}

/* ------------------------------------------------------------------ */
/* the popups                                                           */
/* ------------------------------------------------------------------ */

/** @brief The pictures' popups (every frame). */
void addpic_draw(void) {
    step();
    ImGuiIO *io = igGetIO_Nil();
    if (pic.ask) { igOpenPopup_Str("place", 0); pic.ask = 0; }
    if (pic.ask_remove) { igOpenPopup_Str("removepic", 0); pic.ask_remove = 0; }
    igSetNextWindowPos(v2(io->DisplaySize.x / 2, io->DisplaySize.y / 2), ImGuiCond_Always, v2(0.5f, 0.5f));
    if (igBeginPopupModal("place", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        igTextUnformatted(tr("Where Does the Picture Go?"), NULL);
        igSeparator();
        const Picture *p = picture_decode(pic.data, pic.size);
        igBeginGroup();
        if (p) {
            float k = 220.0f / (p->w > p->h ? p->w : p->h);
            ImTextureRef_c ref = { NULL, (ImTextureID)picture_texture(p) };
            igImage(ref, v2(p->w * k, p->h * k), v2(0, 0), v2(1, 1));
        } else {
            igDummy(v2(220, 220));
        }
        igEndGroup();
        igSameLine(0, 16);
        igBeginGroup();
        if (*pic.host) {
            igRadioButton_IntPtr(trf("On this page (§ {node}), with its caption", "node", pic.host, NULL), &pic.mode, PLACE_PAGE);
            igRadioButton_IntPtr(trf("As a plate in § {node}: full page", "node", pic.host, NULL), &pic.mode, PLACE_PLATE);
            igRadioButton_IntPtr(trf("As a plate in § {node}: inside the text (smaller)", "node", pic.host, NULL), &pic.mode, PLACE_FLOW);
        } else {
            igTextUnformatted(tr("A new plate: place it later with \"Insert Plate…\""), NULL);
        }
        igBeginDisabled(pic.mode == PLACE_PAGE);
        igAlignTextToFramePadding();
        igTextUnformatted(tr("Plate node:"), NULL);
        igSameLine(0, -1);
        igSetNextItemWidth(160);
        igInputText("##plate", pic.plate, sizeof(pic.plate), 0, NULL, NULL);
        igEndDisabled();
        const char *why = pic.mode == PLACE_PAGE ? "" : jv_get(bf_nodes(&app.file), pic.plate) ? trf("§ {name} already exists", "name", pic.plate, NULL)
                        : !valid_node_id(pic.plate) ? tr("Only letters, digits, _ and - (no spaces or commas)") : "";
        if (*why) igTextColored((ImVec4_c){ 0.94f, 0.63f, 0.63f, 1 }, "%s", why);
        igBeginDisabled(*why != '\0');
        if (igButton("OK", v2(100, 0))) { igCloseCurrentPopup(); place(); }
        igEndDisabled();
        igSameLine(0, -1);
        if (igButton(tr("Cancel"), v2(100, 0)) || igIsKeyPressed_Bool(ImGuiKey_Escape, 0)) igCloseCurrentPopup();
        igEndGroup();
        igEndPopup();
    }
    igSetNextWindowPos(v2(io->DisplaySize.x / 2, io->DisplaySize.y / 2), ImGuiCond_Always, v2(0.5f, 0.5f));
    if (igBeginPopupModal("removepic", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        igTextUnformatted(trf("Remove the picture, drawing and caption of § {name}?", "name", pic.remove, NULL), NULL);
        if (igButton("OK", v2(100, 0))) {
            igCloseCurrentPopup();
            flush_edit();
            Jv *node = jv_get(bf_nodes(&app.file), pic.remove);
            static const char *const keys[3] = { "image", "art", "caption" };
            for (int i = 0; node && i < 3; i++) jv_del(node, keys[i]);
            book_changed(NULL);
            editor_load(app.shown);
        }
        igSameLine(0, -1);
        if (igButton(tr("Cancel"), v2(100, 0)) || igIsKeyPressed_Bool(ImGuiKey_Escape, 0)) igCloseCurrentPopup();
        igEndPopup();
    }
    artstudio_draw();
}
