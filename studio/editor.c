/**
 * @file editor.c
 * @brief The node editor (cyoa_creator.py NodeEditor): everything about the node shown,
 *        editable live; an edit applies 350 ms after the last key, Save writes the book.
 */
#include "app.h"
#include "book_loader.h"
#include "i18n.h"
#include "picture.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define APPLY_DELAY 0.35
#define MAX_NAMES 256 /**< Names in an items / pages list (more than any book has). */

/* ------------------------------------------------------------------ */
/* text buffers for ImGui                                               */
/* ------------------------------------------------------------------ */

void textbuf_set(TextBuf *b, const char *s) {
    size_t n = strlen(s ? s : "") + 1;
    if (n > b->cap) {
        size_t cap = n < 64 ? 64 : n * 2;
        char *p = realloc(b->s, cap);
        if (!p) return;
        b->s = p;
        b->cap = cap;
    }
    memcpy(b->s, s ? s : "", n);
}

const char *textbuf(const TextBuf *b) { return b->s ? b->s : ""; }

/** @brief ImGui asks for more room in a buffer (ImGuiInputTextFlags_CallbackResize). */
static int resize_cb(ImGuiInputTextCallbackData *d) {
    if (d->EventFlag != ImGuiInputTextFlags_CallbackResize) return 0;
    TextBuf *b = d->UserData;
    size_t cap = (size_t)d->BufTextLen + 64;
    char *p = realloc(b->s, cap * 2);
    if (!p) return 0;
    b->s = p;
    b->cap = cap * 2;
    d->Buf = p;
    return 0;
}

int input_text(const char *label, TextBuf *b, int flags, float w) {
    if (!b->s) textbuf_set(b, "");
    if (w) igSetNextItemWidth(w);
    return igInputText(label, b->s, b->cap, flags | ImGuiInputTextFlags_CallbackResize, resize_cb, b);
}

int input_multiline(const char *label, TextBuf *b, float w, float h, int flags) {
    if (!b->s) textbuf_set(b, "");
    return igInputTextMultiline(label, b->s, b->cap, v2(w, h), flags | ImGuiInputTextFlags_CallbackResize, resize_cb, b);
}

/* ------------------------------------------------------------------ */
/* book helpers (cyoa_creator.py)                                       */
/* ------------------------------------------------------------------ */

/** @brief item_list(): names from "a, b" text, trimmed, blanks left out. @return How many (into names). */
static int split_names(const char *text, char names[][96], int max) {
    int n = 0;
    while (text && *text && n < max) {
        while (*text == ' ' || *text == '\t') text++;
        const char *e = strchr(text, ',');
        size_t len = e ? (size_t)(e - text) : strlen(text);
        while (len && (text[len - 1] == ' ' || text[len - 1] == '\t')) len--;
        if (len) snprintf(names[n++], 96, "%.*s", (int)(len < 95 ? len : 95), text);
        if (!e) break;
        text = e + 1;
    }
    return n;
}

Jv *item_json(const char *text) {
    static char names[MAX_NAMES][96];
    int n = split_names(text, names, MAX_NAMES);
    if (!n) return NULL;
    if (n == 1) return jv_string(names[0]);
    Jv *a = jv_new(JV_ARRAY);
    for (int i = 0; i < n; i++) jv_push(a, jv_string(names[i]));
    return a;
}

void item_names(const Jv *v, char *out, size_t size) {
    size_t n = 0;
    out[0] = '\0';
    if (!v) return;
    if (v->type == JV_STRING) { snprintf(out, size, "%s", v->str); return; }
    for (int i = 0; v->type == JV_ARRAY && i < v->count; i++)
        if (v->items[i]->type == JV_STRING)
            n += (size_t)snprintf(out + n, n < size ? size - n : 0, "%s%s", n ? ", " : "", v->items[i]->str);
}

int node_has_picture(const Jv *node) { return jv_truthy(jv_get(node, "art")) || jv_truthy(jv_get(node, "image")); }

int node_to_vector(const Jv *node) { return jv_truthy(jv_get(node, "image")) && !jv_truthy(jv_get(node, "art")); }

int valid_node_id(const char *s) {
    if (!*s) return 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++)
        if (!(isalnum(*p) || *p == '_' || *p == '-' || *p >= 0x80)) return 0; /* [\w-]: Unicode letters too */
    return 1;
}

/** @brief Is a name all digits? */
static int is_number(const char *s) {
    if (!*s) return 0;
    for (; *s; s++)
        if (*s < '0' || *s > '9') return 0;
    return 1;
}

const char *next_node_id(void) {
    static char out[24];
    long best = 0;
    int any = 0;
    Jv *nodes = bf_nodes(&app.file);
    for (int i = 0; i < nodes->count; i++)
        if (is_number(nodes->keys[i])) {
            long v = atol(nodes->keys[i]);
            if (!any || v > best) best = v;
            any = 1;
        }
    snprintf(out, sizeof(out), "%ld", any ? best + 1 : 1L);
    return out;
}

/** @brief A choice's target as text (a number written as one is a name too). */
static const char *target_of(const Jv *choice) {
    const Jv *t = jv_get(choice, "target");
    return t && (t->type == JV_STRING || t->type == JV_NUMBER) ? t->str : "";
}

int incoming_of(const char *name, char *out, size_t size) {
    Jv *nodes = bf_nodes(&app.file);
    size_t n = 0;
    int count = 0;
    out[0] = '\0';
    for (int i = 0; i < nodes->count; i++) {
        const Jv *ch = jv_get(nodes->items[i], "choices");
        for (int k = 0; ch && ch->type == JV_ARRAY && k < ch->count; k++)
            if (!strcmp(target_of(ch->items[k]), name)) {
                n += (size_t)snprintf(out + n, n < size ? size - n : 0, "%s%s", count ? "\n" : "", nodes->keys[i]);
                count++;
                break;
            }
    }
    return count;
}

/** @brief Do two "item" values (a name or a list) name an item in common? */
static int shares_item(const Jv *a, const Jv *b) {
    static char la[4096], lb[4096], na[MAX_NAMES][96], nb[MAX_NAMES][96];
    item_names(a, la, sizeof(la));
    item_names(b, lb, sizeof(lb));
    int ka = split_names(la, na, MAX_NAMES), kb = split_names(lb, nb, MAX_NAMES);
    for (int i = 0; i < ka; i++)
        for (int k = 0; k < kb; k++)
            if (!strcmp(na[i], nb[k])) return 1;
    return 0;
}

/**
 * @brief The pages whose "event" is this event (an item's own screen, "for": the pages
 *        giving / taking its item), one per line into out.
 * @param name The event node's name.
 * @param out  Out: the page names separated by '\n'.
 * @param size Size of out.
 * @return How many.
 */
static int shown_after(const char *name, char *out, size_t size) {
    Jv *nodes = bf_nodes(&app.file);
    const Jv *self = jv_get(nodes, name);
    const char *verb = self ? jv_str(self, "for", "") : ""; /* an item's own screen: the pages giving / taking it */
    size_t n = 0;
    int count = 0;
    out[0] = '\0';
    for (int i = 0; i < nodes->count; i++)
        if (*verb ? !strcmp(jv_str(nodes->items[i], "event", ""), verb) && shares_item(jv_get(nodes->items[i], "item"), jv_get(self, "item"))
                  : !strcmp(jv_str(nodes->items[i], "event", ""), name)) {
            n += (size_t)snprintf(out + n, n < size ? size - n : 0, "%s%s", count ? "\n" : "", nodes->keys[i]);
            count++;
        }
    return count;
}

/** @brief The node names placed with <img:N> in a text, one per line into out. @return How many. */
static int img_tags(const char *text, char names[][96], int max) {
    int n = 0;
    for (const char *p = text; n < max && (p = strstr(p, "<img:")); p += 5) {
        const char *q = p + 5;
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
        size_t len = strcspn(q, " \t\r\n>");
        if (len && strchr(q + len, '>')) snprintf(names[n++], 96, "%.*s", (int)(len < 95 ? len : 95), q);
    }
    return n;
}

int plate_hosts(const char *name, char *out, size_t size) {
    Jv *nodes = bf_nodes(&app.file);
    size_t n = 0;
    int count = 0;
    out[0] = '\0';
    char tags[32][96];
    for (int i = 0; i < nodes->count; i++) {
        int k = img_tags(jv_str(nodes->items[i], "text", ""), tags, 32);
        for (int t = 0; t < k; t++)
            if (!strcmp(tags[t], name)) {
                n += (size_t)snprintf(out + n, n < size ? size - n : 0, "%s%s", count ? ", " : "", nodes->keys[i]);
                count++;
                break;
            }
    }
    return count;
}

/* ------------------------------------------------------------------ */
/* loading a node                                                       */
/* ------------------------------------------------------------------ */

static void check(void);

/** @brief The editor's fields from the node (NodeEditor.set_node()). */
void editor_load(const char *name) {
    Editor *e = &app.ed;
    Jv *node = jv_get(bf_nodes(&app.file), name);
    snprintf(e->name, sizeof(e->name), "%s", name);
    jv_free(e->node);
    e->node = node ? jv_copy(node) : jv_new(JV_OBJECT);
    e->edit_at = 0;
    const char *type = jv_str(e->node, "type", "");
    int special = !strcmp(type, "special");
    e->kind = special ? NODE_SPECIAL : !strcmp(type, "event") ? NODE_EVENT : NODE_STORY;
    static char buf[8192];
    textbuf_set(&e->text, jv_str(e->node, "text", ""));
    textbuf_set(&e->title, e->kind != NODE_STORY ? jv_str(e->node, "title", "") : "");
    const char *outcome = jv_str(e->node, "outcome", ""); /* an event node's own settings */
    e->outcome = !strcmp(outcome, "death") ? 1 : !strcmp(outcome, "victory") ? 2 : 0;
    const char *item_for = jv_str(e->node, "for", "");
    e->item_for = !strcmp(item_for, "give") ? 1 : !strcmp(item_for, "take") ? 2 : 0;
    const Jv *pts = jv_get(e->node, "points");
    textbuf_set(&e->points, pts && pts->type == JV_NUMBER ? pts->str : "");
    e->note_count = 0;
    const Jv *snd = jv_get(e->node, "sound");
    for (int i = 0; snd && snd->type == JV_ARRAY && i < snd->count && e->note_count < 16; i++) {
        const Jv *n = snd->items[i];
        if (n->type != JV_ARRAY || n->count < 3) continue;
        for (int k = 0; k < 3; k++) e->notes[e->note_count][k] = n->items[k]->type == JV_NUMBER ? atoi(n->items[k]->str) : 0;
        e->note_count++;
    }
    free(e->pic); /* the picture, read once for the preview and Art Studio */
    e->pic = NULL;
    e->pic_size = 0;
    const char *image = jv_str(e->node, "image", "");
    if (*image) e->pic = bf_image_bytes(&app.file, image, &e->pic_size);
    item_names(special ? jv_get(e->node, "unlocked_by") : NULL, buf, sizeof(buf));
    textbuf_set(&e->unlocked_by, buf);
    item_names(special ? jv_get(e->node, "replaces") : NULL, buf, sizeof(buf));
    textbuf_set(&e->replaces, buf);
    textbuf_set(&e->event, jv_str(e->node, "event", ""));
    item_names(jv_get(e->node, "item"), buf, sizeof(buf));
    textbuf_set(&e->item, buf);
    e->row_count = 0;
    const Jv *ch = jv_get(e->node, "choices");
    for (int k = 0; ch && ch->type == JV_ARRAY && k < ch->count && e->row_count < 64; k++) {
        ChoiceRow *r = &e->rows[e->row_count++];
        const Jv *lab = jv_get(ch->items[k], "label");
        textbuf_set(&r->label, lab && (lab->type == JV_STRING || lab->type == JV_NUMBER) ? lab->str : "");
        textbuf_set(&r->target, target_of(ch->items[k]));
        item_names(jv_get(ch->items[k], "needs"), buf, sizeof(buf));
        textbuf_set(&r->needs, buf);
    }
    e->row_sel = -1;
    const Jv *art = jv_get(e->node, "art");
    const Jv *first = art && art->type == JV_ARRAY ? (art->count ? art->items[0] : NULL) : art;
    textbuf_set(&e->art, first && first->type == JV_OBJECT ? jv_str(first, "cmd", "") : "");
    textbuf_set(&e->caption, jv_str(e->node, "caption", ""));
    check();
}

/* ------------------------------------------------------------------ */
/* checks (NodeEditor._check())                                         */
/* ------------------------------------------------------------------ */

/** @brief Does a node exist? */
static int node_exists(const char *name) { return jv_get(bf_nodes(&app.file), name) != NULL; }

/** @brief Is it an event node ("type": "event")? */
static int event_node(const char *name) {
    const Jv *n = jv_get(bf_nodes(&app.file), name);
    return n && !strcmp(jv_str(n, "type", ""), "event");
}

/** @brief Count the UTF-8 characters of a text (len() of a Python str). */
static size_t utf8_len(const char *s) {
    size_t n = 0;
    for (; *s; s++) n += ((unsigned char)*s & 0xC0) != 0x80;
    return n;
}

/** @brief Is the event a built-in item event, "give" or "take" (NekoReader book_event_item_kind())? */
static int item_event(const char *event) { return !strcmp(event, "give") || !strcmp(event, "take"); }

/** @brief Is an item given by some page (event "give") or by the one being edited? */
static int item_given(const char *item) {
    static char names[MAX_NAMES][96];
    int n = !strcmp(textbuf(&app.ed.event), "give") ? split_names(textbuf(&app.ed.item), names, MAX_NAMES) : 0;
    for (int i = 0; i < n; i++)
        if (!strcmp(names[i], item)) return 1;
    Jv *nodes = bf_nodes(&app.file);
    static char list[8192];
    for (int i = 0; i < nodes->count; i++) {
        if (strcmp(jv_str(nodes->items[i], "event", ""), "give")) continue;
        item_names(jv_get(nodes->items[i], "item"), list, sizeof(list));
        n = split_names(list, names, MAX_NAMES);
        for (int k = 0; k < n; k++)
            if (!strcmp(names[k], item)) return 1;
    }
    return 0;
}

/** @brief The notes under the editor: what the console will do differently. */
static void check(void) {
    Editor *e = &app.ed;
    char *w = e->warnings, bad[1024] = "", missing[1024] = "";
    size_t n = 0, nb = 0, nm = 0, size = sizeof(e->warnings);
    w[0] = '\0';
#define NOTE(...) (n += (size_t)snprintf(w + n, n < size ? size - n : 0, "%s", n ? "\n" : ""), \
                   n += (size_t)snprintf(w + n, n < size ? size - n : 0, __VA_ARGS__))
    int no_text = 0;
    for (int r = 0; r < e->row_count; r++) {
        const char *t = textbuf(&e->rows[r].target);
        if (*t && !node_exists(t)) nb += (size_t)snprintf(bad + nb, sizeof(bad) - nb, "%s%s", nb ? ", " : "", t);
        no_text |= *t && !*textbuf(&e->rows[r].label);
        static char names[MAX_NAMES][96];
        int k = split_names(textbuf(&e->rows[r].needs), names, MAX_NAMES);
        for (int i = 0; i < k; i++) {
            const char *item = names[i][0] == '!' ? names[i] + 1 : names[i];
            char quoted[100];
            snprintf(quoted, sizeof(quoted), ", %s,", item);
            char hay[1030];
            snprintf(hay, sizeof(hay), ", %s,", missing);
            if (!item_given(item) && !strstr(hay, quoted))
                nm += (size_t)snprintf(missing + nm, sizeof(missing) - nm, "%s%s", nm ? ", " : "", item);
        }
    }
    if (nb) NOTE("%s", trf("Targets that don't exist (the console skips them): {names}", "names", bad, NULL));
    if (e->row_count > CYOA_MAX_CHOICES) {
        char k[8];
        snprintf(k, sizeof(k), "%d", CYOA_MAX_CHOICES);
        NOTE("%s", trf("More than {n} choices: the console only shows the first {n}", "n", k, NULL));
    }
    if (no_text) NOTE("%s", tr("Some choices have no text"));
    if (nm) NOTE("%s", trf("No page gives {items} (Event \"give\"): those choices never open", "items", missing, NULL));
    const char *event = textbuf(&e->event);
    while (*event == ' ') event++;
    if (*event && strcmp(event, "death") && strcmp(event, "victory") && !event_node(event))
        NOTE("%s", trf("The event \"{event}\" doesn't exist: neither death / victory nor a node with \"type\": \"event\"",
                       "event", event, NULL));
    if (e->kind == NODE_SPECIAL) {
        static char names[2 * MAX_NAMES][96];
        char unknown[1024] = "";
        size_t nu = 0;
        int k = split_names(textbuf(&e->unlocked_by), names, MAX_NAMES);
        k += split_names(textbuf(&e->replaces), names + k, MAX_NAMES);
        for (int i = 0; i < k; i++)
            if (!node_exists(names[i])) nu += (size_t)snprintf(unknown + nu, sizeof(unknown) - nu, "%s%s", nu ? ", " : "", names[i]);
        if (nu) NOTE("%s", trf("Unknown nodes in unlocked by / replaces: {names}", "names", unknown, NULL));
    }
    char tags[32][96];
    int nt = img_tags(textbuf(&e->text), tags, 32);
    for (int i = 0; i < nt; i++) {
        const Jv *target = jv_get(bf_nodes(&app.file), tags[i]);
        if (!target) NOTE("%s", trf("<img:{name}>: that node doesn't exist (the console skips it)", "name", tags[i], NULL));
        else if (!node_has_picture(target))
            NOTE("%s", trf("<img:{name}>: that node has no picture or drawing (the console skips it)", "name", tags[i], NULL));
    }
    char caption[1024];
    snprintf(caption, sizeof(caption), "%s", textbuf(&e->caption));
    size_t cl = utf8_len(caption);
    if (cl > 55) {
        char k[16];
        snprintf(k, sizeof(k), "%lu", (unsigned long)cl);
        NOTE("%s", trf("The caption has {n} letters: it may take two lines and, on a full page, the second one moves to "
                       "the next page (better ≤ 55)", "n", k, NULL));
    }
    const Jv *node = jv_get(bf_nodes(&app.file), e->name);
    const char *t = textbuf(&e->text);
    while (*t == ' ' || *t == '\n' || *t == '\t' || *t == '\r') t++;
    if (node && node_has_picture(node) && !*t) {
        char hosts[1024];
        if (plate_hosts(e->name, hosts, sizeof(hosts))) {
            NOTE("%s", trf("Plate placed in § {hosts}", "hosts", hosts, NULL));
        } else {
            char facing[64] = "";
            if (is_number(e->name)) {
                char num[24];
                snprintf(num, sizeof(num), "%ld", atol(e->name) - 1);
                snprintf(facing, sizeof(facing), "%s", trf(" (§ {node}?)", "node", num, NULL));
            }
            NOTE("%s", trf("Plate not placed: nothing leads here. Put it with \"Insert Plate…\" in the page it faces{facing}",
                           "facing", facing, NULL));
        }
    }
#undef NOTE
}

/* ------------------------------------------------------------------ */
/* applying (NodeEditor._apply())                                       */
/* ------------------------------------------------------------------ */

/** @brief A malloc'd copy of a buffer without the spaces at both ends (any length: drawings are long). */
static char *trim_dup(const TextBuf *b) {
    const char *s = textbuf(b);
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\n' || s[n - 1] == '\r')) n--;
    char *out = malloc(n + 1);
    if (out) {
        memcpy(out, s, n);
        out[n] = '\0';
    }
    return out;
}

void editor_apply(void) {
    Editor *e = &app.ed;
    e->edit_at = 0;
    if (!app.open || !jv_get(bf_nodes(&app.file), e->name)) return;
    Jv *node = jv_copy(e->node);
    jv_set_str(node, "text", textbuf(&e->text));
    char *t = trim_dup(&e->caption);
    if (t && *t) jv_set_str(node, "caption", t);
    else jv_del(node, "caption");
    free(t);
    Jv *choices = jv_new(JV_ARRAY);
    for (int r = 0; r < e->row_count; r++) {
        char *lab = trim_dup(&e->rows[r].label), *tgt = trim_dup(&e->rows[r].target), *needs = trim_dup(&e->rows[r].needs);
        if (lab && tgt && needs && (*lab || *tgt)) {
            Jv *c = jv_new(JV_OBJECT);
            jv_set_str(c, "label", lab);
            jv_set_str(c, "target", tgt);
            Jv *list = item_json(needs);
            if (list) jv_set(c, "needs", list);
            jv_push(choices, c);
        }
        free(lab);
        free(tgt);
        free(needs);
    }
    jv_set(node, "choices", choices);
    jv_del(node, "item");
    jv_del(node, "ending");
    t = trim_dup(&e->event);
    if (t && *t) jv_set_str(node, "event", t);
    else jv_del(node, "event");
    jv_del(node, "for");
    int own_screen = e->kind == NODE_EVENT && e->item_for; /* an event node: the screen of an item's give / take */
    Jv *item = (t && item_event(t) && e->kind == NODE_STORY) || own_screen ? item_json(textbuf(&e->item)) : NULL; /* what */
    if (own_screen) jv_set_str(node, "for", e->item_for == 1 ? "give" : "take");
    if (item) jv_set(node, "item", item);
    free(t);
    static const char *const special_keys[] = { "type", "title", "unlocked_by", "replaces" };
    for (int i = 0; i < 4; i++) jv_del(node, special_keys[i]);
    if (e->kind == NODE_EVENT) { /* Studio's own: an event node's title, outcome, points and sound */
        static const char *const keys[3] = { "outcome", "points", "sound" };
        for (int i = 0; i < 3; i++) jv_del(node, keys[i]);
        jv_set_str(node, "type", "event");
        char *title = trim_dup(&e->title);
        if (title && *title) jv_set_str(node, "title", title);
        free(title);
        if (e->outcome) jv_set_str(node, "outcome", e->outcome == 1 ? "death" : "victory");
        char *pts = trim_dup(&e->points);
        if (pts && *pts) jv_set(node, "points", jv_number(atof(pts), 1));
        free(pts);
        if (e->note_count) {
            Jv *sound = jv_new(JV_ARRAY);
            for (int i = 0; i < e->note_count; i++) {
                Jv *n = jv_new(JV_ARRAY);
                for (int k = 0; k < 3; k++) jv_push(n, jv_number(e->notes[i][k], 1));
                jv_push(sound, n);
            }
            jv_set(node, "sound", sound);
        }
    }
    if (e->kind == NODE_SPECIAL) {
        jv_set_str(node, "type", "special");
        t = trim_dup(&e->title);
        jv_set_str(node, "title", t && *t ? t : e->name);
        free(t);
        static char names[MAX_NAMES][96];
        TextBuf *lists[2] = { &e->unlocked_by, &e->replaces };
        for (int l = 0; l < 2; l++) {
            int k = split_names(textbuf(lists[l]), names, MAX_NAMES);
            if (!k) continue;
            Jv *a = jv_new(JV_ARRAY);
            for (int i = 0; i < k; i++) jv_push(a, jv_string(names[i]));
            jv_set(node, special_keys[2 + l], a);
        }
    }
    char *cmd = trim_dup(&e->art);
    const Jv *arts = jv_get(node, "art");
    Jv *rest = jv_new(JV_ARRAY); /* a list: an event shows one at random; the field is the first one */
    for (int i = 1; arts && arts->type == JV_ARRAY && i < arts->count; i++) jv_push(rest, jv_copy(arts->items[i]));
    const Jv *first = arts && arts->type == JV_ARRAY ? (arts->count ? arts->items[0] : NULL) : arts;
    if (cmd && *cmd) { /* a vector picture: its other keys (canvas, invert) kept; default canvas 272 x 204 (vecart.h),
                          an event's 240 x 160 */
        Jv *art = first && first->type == JV_OBJECT ? jv_copy(first) : jv_new(JV_OBJECT);
        int event = e->kind == NODE_EVENT;
        if (!jv_get(art, "w")) jv_set(art, "w", jv_number(event ? 240 : 272, 1));
        if (!jv_get(art, "h")) jv_set(art, "h", jv_number(event ? 160 : 204, 1));
        jv_set_str(art, "cmd", cmd);
        if (rest->count) {
            Jv *list = jv_new(JV_ARRAY);
            jv_push(list, art);
            for (int i = 0; i < rest->count; i++) jv_push(list, jv_copy(rest->items[i]));
            jv_set(node, "art", list);
        } else {
            jv_set(node, "art", art);
        }
    } else if (rest->count) {
        jv_set(node, "art", rest->count > 1 ? jv_copy(rest) : jv_copy(rest->items[0]));
    } else {
        jv_del(node, "art");
    }
    free(cmd);
    jv_free(rest);
    jv_free(e->node);
    e->node = jv_copy(node);
    Jv *nodes = bf_nodes(&app.file);
    jv_set(nodes, e->name, node); /* MainWindow._edited() */
    reload_book(1);
    app.map.rebuild_at = now_s() + 0.6;
}

/** @brief Something was edited: check now, apply after a pause. */
static void changed(void) {
    check();
    app.ed.edit_at = now_s();
}

/* ------------------------------------------------------------------ */
/* drawing                                                              */
/* ------------------------------------------------------------------ */

/**
 * @brief "Own Screen…" on a page with give / take: open the event node that is the screen of
 *        its first item for that verb ("for" + "item"), or make one (named "<verb>_<item>").
 */
static void own_screen(void) {
    Editor *e = &app.ed;
    static char names[MAX_NAMES][96];
    const char *verb = textbuf(&e->event);
    if (!split_names(textbuf(&e->item), names, MAX_NAMES)) {
        status_msg(4, tr("Type the item first"));
        return;
    }
    flush_edit();
    Jv *nodes = bf_nodes(&app.file);
    Jv *one = jv_string(names[0]);
    for (int i = 0; i < nodes->count; i++)
        if (!strcmp(jv_str(nodes->items[i], "type", ""), "event") && !strcmp(jv_str(nodes->items[i], "for", ""), verb) &&
            shares_item(jv_get(nodes->items[i], "item"), one)) {
            jv_free(one);
            goto_node(nodes->keys[i], 1);
            return;
        }
    char name[96], base[96];
    size_t k = (size_t)snprintf(base, sizeof(base), "%s_", verb);
    for (const unsigned char *p = (const unsigned char *)names[0]; *p && k + 1 < sizeof(base); p++) /* a node name: [\w-] */
        base[k++] = isalnum(*p) || *p == '-' || *p >= 0x80 ? (char)*p : '_';
    base[k] = '\0';
    snprintf(name, sizeof(name), "%s", base);
    for (int n = 2; jv_get(nodes, name); n++) snprintf(name, sizeof(name), "%.80s_%d", base, n);
    Jv *node = jv_new(JV_OBJECT);
    jv_set_str(node, "text", "");
    jv_set(node, "choices", jv_new(JV_ARRAY));
    jv_set_str(node, "type", "event");
    jv_set_str(node, "for", verb);
    jv_set(node, "item", one);
    jv_set(nodes, name, node);
    book_changed(name);
    status_msg(6, trf("§ {name} made: its picture, title and sound show for this item (Ctrl+S saves the book)", "name", name, NULL));
}

/** @brief A built-in event's name (death, victory, give, take): their own nodes only restyle them. */
static int is_fixed_event(const char *name) { return !strcmp(name, "death") || !strcmp(name, "victory") || item_event(name); }

/** @brief The event field: free text, with the built-in events (named in the interface's language) and the book's event nodes to pick. */
static void event_field(void) {
    Editor *e = &app.ed;
    float w = 170;
    if (input_text("##event", &e->event, 0, w)) changed();
    if (igIsItemHovered(0)) igSetTooltip("%s", tr("Shown when leaving the node (an ending: after \"Continue\"). Empty = none"));
    igSameLine(0, 0);
    if (igArrowButton("##events", ImGuiDir_Down)) igOpenPopup_Str("events", 0);
    if (igBeginPopup("events", 0)) {
        static const char *const fixed[5] = { "", "death", "victory", "give", "take" }; /* the book's names: English */
        static const char *const shown[5] = { "-", "death", "victory", "give item", "take item" };
        for (int i = 0; i < 5; i++)
            if (igSelectable_Bool(i ? tr(shown[i]) : shown[i], 0, 0, v2(0, 0))) { textbuf_set(&e->event, fixed[i]); changed(); }
        Jv *nodes = bf_nodes(&app.file);
        for (int i = 0; i < nodes->count; i++)
            if (!strcmp(jv_str(nodes->items[i], "type", ""), "event") && !is_fixed_event(nodes->keys[i]) &&
                !*jv_str(nodes->items[i], "for", "") && /* an item's own screen is found by the reader, not named */
                igSelectable_Bool(nodes->keys[i], 0, 0, v2(0, 0))) {
                textbuf_set(&e->event, nodes->keys[i]);
                changed();
            }
        igEndPopup();
    }
}

/** @brief The choices table: text, target (red when it doesn't exist), needs; a row selected by its number. */
static void choices_table(float h) {
    Editor *e = &app.ed;
    igTextUnformatted(tr("Choices (text · target · items it needs):"), NULL);
    int flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable;
    if (igBeginTable("choices", 4, flags, v2(0, h), 0)) {
        igTableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 22, 0);
        igTableSetupColumn(tr("Choice text"), ImGuiTableColumnFlags_WidthStretch, 0, 0);
        igTableSetupColumn(tr("Target"), ImGuiTableColumnFlags_WidthFixed, 70, 0);
        igTableSetupColumn(tr("Needs"), ImGuiTableColumnFlags_WidthFixed, 110, 0);
        igTableSetupScrollFreeze(0, 1);
        igTableHeadersRow();
        for (int r = 0; r < e->row_count; r++) {
            ChoiceRow *row = &e->rows[r];
            igPushID_Int(r);
            igTableNextRow(0, 0);
            igTableSetColumnIndex(0);
            char num[8];
            snprintf(num, sizeof(num), "%d", r + 1);
            if (igSelectable_Bool(num, e->row_sel == r, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap, v2(0, 0)))
                e->row_sel = r;
            igTableSetColumnIndex(1);
            if (input_text("##label", &row->label, 0, -1)) changed();
            if (igIsItemActive()) e->row_sel = r;
            igTableSetColumnIndex(2);
            const char *t = textbuf(&row->target);
            if (*t && !node_exists(t)) igTableSetBgColor(ImGuiTableBgTarget_CellBg, rgb(COL_BAD_BG), -1);
            if (input_text("##target", &row->target, 0, -1)) changed();
            if (igIsItemActive()) e->row_sel = r;
            igTableSetColumnIndex(3);
            if (input_text("##needs", &row->needs, 0, -1)) changed();
            if (igIsItemActive()) e->row_sel = r;
            if (igIsItemHovered(0))
                igSetTooltip("%s", tr("Items, separated by commas; \"!key\" = not having it. Unmet, the choice is dimmed and can't be taken"));
            igPopID();
        }
        igEndTable();
    }
    if (igButton("+", v2(0, 0)) && e->row_count < 64) {
        ChoiceRow *row = &e->rows[e->row_count];
        textbuf_set(&row->label, "");
        textbuf_set(&row->target, "");
        textbuf_set(&row->needs, "");
        e->row_sel = e->row_count++;
        changed();
    }
    if (igIsItemHovered(0)) igSetTooltip("%s", tr("Add a choice"));
    igSameLine(0, -1);
    int sel = e->row_sel >= 0 && e->row_sel < e->row_count;
    igBeginDisabled(!sel);
    if (igButton("-", v2(0, 0)) && sel) {
        ChoiceRow gone = e->rows[e->row_sel];
        memmove(e->rows + e->row_sel, e->rows + e->row_sel + 1, (size_t)(e->row_count - e->row_sel - 1) * sizeof(ChoiceRow));
        e->rows[--e->row_count] = gone; /* its buffers are reused */
        if (e->row_sel >= e->row_count) e->row_sel = e->row_count - 1;
        changed();
    }
    if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", tr("Remove the choice"));
    for (int d = -1; d <= 1; d += 2) {
        igSameLine(0, -1);
        if (igArrowButton(d < 0 ? "##up" : "##down", d < 0 ? ImGuiDir_Up : ImGuiDir_Down) && sel &&
            e->row_sel + d >= 0 && e->row_sel + d < e->row_count) {
            ChoiceRow t = e->rows[e->row_sel];
            e->rows[e->row_sel] = e->rows[e->row_sel + d];
            e->rows[e->row_sel + d] = t;
            e->row_sel += d;
            changed();
        }
        if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", tr(d < 0 ? "Move up" : "Move down"));
    }
    igSameLine(0, -1);
    if (igButton(tr("Go to Target"), v2(0, 0)) && sel && *textbuf(&e->rows[e->row_sel].target)) {
        char t[96];
        snprintf(t, sizeof(t), "%s", textbuf(&e->rows[e->row_sel].target));
        goto_node(t, 1);
    }
    if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", tr("Open the selected choice's target"));
    igEndDisabled();
}

/** @brief The "Insert Plate…" popup: a node with a picture, placed at the end of the text as <img:N> (or flow). */
static void plate_popup(void) {
    Editor *e = &app.ed;
    static int flow;
    if (!igBeginPopup("plates", 0)) return;
    igTextUnformatted(trf("Insert a plate in § {here}", "here", e->name, NULL), NULL);
    igRadioButton_IntPtr(tr("Full page (the large drawing, its caption below)"), &flow, 0);
    igRadioButton_IntPtr(tr("In the text (smaller; the text goes on below)"), &flow, 1);
    igSeparator();
    Jv *nodes = bf_nodes(&app.file);
    for (int i = 0; i < nodes->count; i++) {
        if (!strcmp(nodes->keys[i], e->name) || !node_has_picture(nodes->items[i])) continue;
        char hosts[512], label[700];
        const char *kind = jv_truthy(jv_get(nodes->items[i], "art")) ? tr("drawing") : tr("picture");
        const char *where = plate_hosts(nodes->keys[i], hosts, sizeof(hosts)) ? trf("in § {hosts}", "hosts", hosts, NULL)
                          : tr("in the story");
        snprintf(label, sizeof(label), "§ %s · %s · %s##p%d", nodes->keys[i], kind, where, i);
        if (igSelectable_Bool(label, 0, 0, v2(0, 0))) {
            char tag[160];
            snprintf(tag, sizeof(tag), "<img:%s%s>", nodes->keys[i], flow ? " flow" : "");
            const char *t = textbuf(&e->text);
            size_t n = strlen(t);
            char *s = malloc(n + strlen(tag) + 4);
            if (s) { /* at the end, on a line of its own (ImGui has no cursor to put it at) */
                sprintf(s, "%s%s%s", t, n && t[n - 1] != '\n' ? "\n" : "", tag);
                textbuf_set(&e->text, s);
                free(s);
            }
            check();
            editor_apply();
        }
    }
    igEndPopup();
}

void editor_update_incoming(void) { check(); }

void editor_draw(void) {
    Editor *e = &app.ed;
    if (!app.open || !e->name[0]) {
        igTextDisabled("%s", tr("Open a book (File > Open…) or make one (File > New Book…)"));
        return;
    }
    if (e->edit_at && now_s() - e->edit_at >= APPLY_DELAY) editor_apply();
    const Jv *node = jv_get(bf_nodes(&app.file), e->name);
    if (e->kind == NODE_SPECIAL) igText("◆ %s  (%s)", jv_str(e->node, "title", e->name), e->name);
    else if (e->kind == NODE_EVENT) igText("%s", trf("Event \"{name}\"", "name", e->name, NULL));
    else igText("§ %s", e->name);
    char incoming[4096];
    int event = e->kind == NODE_EVENT;
    int n = event ? shown_after(e->name, incoming, sizeof(incoming)) : incoming_of(e->name, incoming, sizeof(incoming));
    if (!n) {
        igTextDisabled("%s", event ? tr("No page shows it") : tr("No node leads here"));
    } else {
        igTextUnformatted(event ? trf("Shown after: {links}", "links", "", NULL) : trf("Comes from: {links}", "links", "", NULL), NULL);
        for (char *p = incoming, *q; p && *p; p = q) {
            q = strchr(p, '\n');
            if (q) *q++ = '\0';
            igSameLine(0, -1);
            igPushStyleColor_U32(ImGuiCol_Text, rgb(COL_ACCENT));
            igTextUnformatted(p, NULL);
            igPopStyleColor(1);
            if (igIsItemClicked(0)) { goto_node(p, 1); return; }
            if (igIsItemHovered(0)) igSetMouseCursor(ImGuiMouseCursor_Hand);
        }
    }

    /* what the node is: a page of the story, a special page, or an event (NekoReader book_loader.h) */
    static const char *const kinds[3] = { "Story page", "Special page", "Event" };
    for (int k = 0; k < 3; k++) {
        if (k) igSameLine(0, 12);
        if (igRadioButton_Bool(tr(kinds[k]), e->kind == k) && e->kind != k) { e->kind = k; changed(); }
    }
    if (igIsItemHovered(0))
        igSetTooltip("%s", tr("An event replaces a built-in one (a node named death or victory) or adds a new one: what the reader sees when a page with that \"Event\" is left"));

    igTextUnformatted(e->kind == NODE_EVENT ? tr("Text (a short line under the title):") : tr("Text:"), NULL);
    if (e->kind != NODE_EVENT) {
        igSameLine(igGetContentRegionAvail().x - igCalcTextSize(tr("Insert Plate…"), NULL, 0, -1).x - 8, -1);
        if (igSmallButton(tr("Insert Plate…"))) igOpenPopup_Str("plates", 0);
        if (igIsItemHovered(0)) igSetTooltip("%s", tr("Puts another node's picture (a plate) at this point of the text: <img:N>"));
        plate_popup();
    }
    float avail = igGetContentRegionAvail().y;
    float text_h = e->kind == NODE_EVENT ? igGetTextLineHeight() * 3 : avail * 0.30f > 120 ? avail * 0.30f : 120;
    if (input_multiline("##text", &e->text, -1, text_h, ImGuiInputTextFlags_WordWrap)) changed();

    if (e->kind == NODE_SPECIAL) {
        igAlignTextToFramePadding();
        igTextUnformatted(tr("Title:"), NULL);
        igSameLine(0, -1);
        igSetNextItemWidth(-1);
        if (igInputTextWithHint("##title", tr("Title in the contents"), e->title.s ? e->title.s : (textbuf_set(&e->title, ""), e->title.s),
                                e->title.cap, ImGuiInputTextFlags_CallbackResize, resize_cb, &e->title)) changed();
        igAlignTextToFramePadding();
        igTextUnformatted(tr("Unlocked by:"), NULL);
        igSameLine(0, -1);
        if (input_text("##unlocked", &e->unlocked_by, 0, igGetContentRegionAvail().x * 0.5f)) changed();
        if (igIsItemHovered(0)) igSetTooltip("%s", tr("nodes, separated by commas (empty = always)"));
        igSameLine(0, -1);
        igTextUnformatted(tr("Replaces:"), NULL);
        igSameLine(0, -1);
        if (input_text("##replaces", &e->replaces, 0, -1)) changed();
        if (igIsItemHovered(0)) igSetTooltip("%s", tr("special pages"));
    }

    if (e->kind == NODE_EVENT) {
        igAlignTextToFramePadding();
        igTextUnformatted(tr("Title:"), NULL);
        igSameLine(0, -1);
        igSetNextItemWidth(220);
        if (igInputTextWithHint("##etitle", tr("empty = \"Victory!\" / \"You Have Died\" / \"You got: …\""),
                                e->title.s ? e->title.s : (textbuf_set(&e->title, ""), e->title.s), e->title.cap,
                                ImGuiInputTextFlags_CallbackResize, resize_cb, &e->title)) changed();
        igSameLine(0, 16);
        igTextUnformatted(tr("Outcome:"), NULL);
        igSameLine(0, -1);
        igSetNextItemWidth(120);
        const char *outcomes[3] = { tr("none"), tr("death"), tr("victory") };
        if (igBeginCombo("##outcome", outcomes[e->outcome], 0)) {
            for (int k = 0; k < 3; k++)
                if (igSelectable_Bool(outcomes[k], e->outcome == k, 0, v2(0, 0))) { e->outcome = k; changed(); }
            igEndCombo();
        }
        if (igIsItemHovered(0)) igSetTooltip("%s", tr("A death or a victory counts as an ending of that kind (the victories found, the score)"));
        igAlignTextToFramePadding();
        igTextUnformatted(tr("Points:"), NULL);
        igSameLine(0, -1);
        if (input_text("##points", &e->points, ImGuiInputTextFlags_CharsDecimal, 70)) changed();
        if (igIsItemHovered(0)) igSetTooltip("%s", tr("Added to the run's score (empty: 100 for a victory, 0 otherwise)"));
        igSameLine(0, 16);
        igTextUnformatted(tr("For:"), NULL);
        igSameLine(0, -1);
        igSetNextItemWidth(130);
        const char *fors[3] = { "-", tr("give item"), tr("take item") };
        if (igBeginCombo("##for", fors[e->item_for], 0)) {
            for (int k = 0; k < 3; k++)
                if (igSelectable_Bool(fors[k], e->item_for == k, 0, v2(0, 0))) { e->item_for = k; changed(); }
            igEndCombo();
        }
        if (igIsItemHovered(0)) igSetTooltip("%s", tr("The screen of one item: shown instead of the give / take one when a page gives or takes it"));
        if (e->item_for) {
            igSameLine(0, 16);
            igTextUnformatted(tr("Item:"), NULL);
            igSameLine(0, -1);
            if (input_text("##eitem", &e->item, 0, -1)) changed();
        }

        igTextUnformatted(tr("Sound (notes: start Hz · end Hz, 0 = steady · ms):"), NULL);
        int flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit;
        if (e->note_count && igBeginTable("notes", 4, flags, v2(0, 0), 0)) {
            for (int i = 0; i < e->note_count; i++) {
                igPushID_Int(i);
                igTableNextRow(0, 0);
                for (int k = 0; k < 3; k++) {
                    igTableSetColumnIndex(k);
                    igSetNextItemWidth(80);
                    char id[8];
                    snprintf(id, sizeof(id), "##n%d", k);
                    if (igInputInt(id, &e->notes[i][k], 0, 0, 0)) {
                        int max = k == 2 ? 5000 : 20000;
                        e->notes[i][k] = e->notes[i][k] < 0 ? 0 : e->notes[i][k] > max ? max : e->notes[i][k];
                        changed();
                    }
                }
                igTableSetColumnIndex(3);
                if (igSmallButton("x")) {
                    memmove(e->notes[i], e->notes[i + 1], sizeof(e->notes[0]) * (size_t)(e->note_count - i - 1));
                    e->note_count--;
                    changed();
                }
                igPopID();
            }
            igEndTable();
        }
        if (igButton(tr("+ Note"), v2(0, 0)) && e->note_count < 16) {
            int *n = e->notes[e->note_count++];
            n[0] = e->note_count > 1 ? n[-3] : 440; /* the last note again, as a start */
            n[1] = 0;
            n[2] = 150;
            changed();
        }
        igSameLine(0, -1);
        if (igButton(tr("Play"), v2(0, 0))) {
            int chime[3][3], n = 0; /* no notes: "give" / "take" play book_event_sound()'s chime */
            if (!e->note_count && (item_event(e->name) || e->item_for)) {
                uint16_t c[3][3];
                n = book_item_sound(e->item_for ? e->item_for == 1 : !strcmp(e->name, "give"), c, 3);
                for (int i = 0; i < n; i++)
                    for (int k = 0; k < 3; k++) chime[i][k] = c[i][k];
            }
            if (n) play_notes((const int (*)[3])chime, n, 0);
            else play_notes((const int (*)[3])e->notes, e->note_count, e->outcome);
        }
        if (igIsItemHovered(0)) igSetTooltip("%s", tr("No notes: the built-in sound of its outcome plays (give / take: the item chime)"));

        const Jv *art = node ? jv_get(node, "art") : NULL;
        int count = !art ? 0 : art->type == JV_ARRAY ? art->count : jv_truthy(art);
        char nn[12];
        snprintf(nn, sizeof(nn), "%d", count);
        igText("%s", trf("Drawings: {n} (the console shows one at random)", "n", nn, NULL));
        for (int i = 0; i < count; i++) {
            igSameLine(0, 8);
            igPushID_Int(i + 100);
            char label[16];
            snprintf(label, sizeof(label), "x %d", i + 1);
            if (igSmallButton(label)) { /* remove that drawing */
                flush_edit();
                Jv *nd = jv_get(bf_nodes(&app.file), e->name);
                Jv *a = jv_get(nd, "art");
                if (a && a->type == JV_ARRAY) {
                    jv_remove(a, i);
                    if (a->count == 1) jv_set(nd, "art", jv_copy(a->items[0]));
                    else if (!a->count) jv_del(nd, "art");
                } else {
                    jv_del(nd, "art");
                }
                igPopID();
                book_changed(e->name);
                return;
            }
            if (igIsItemHovered(0)) igSetTooltip("%s", tr("Remove this drawing"));
            igPopID();
        }
    } else {
        igAlignTextToFramePadding();
        igTextUnformatted(tr("Event:"), NULL);
        igSameLine(0, -1);
        event_field();
        if (item_event(textbuf(&e->event))) { /* "give" / "take": the item(s) */
            igSameLine(0, 16);
            igTextUnformatted(tr("Item:"), NULL);
            igSameLine(0, -1);
            igSetNextItemWidth(igGetContentRegionAvail().x - 130);
            if (input_text("##item", &e->item, 0, 0)) changed();
            if (igIsItemHovered(0)) igSetTooltip("%s", tr("What leaving this page gives or takes (several: separated by commas)"));
            igSameLine(0, -1);
            if (igButton(tr("Own Screen…"), v2(-1, 0))) { own_screen(); return; }
            if (igIsItemHovered(0)) igSetTooltip("%s", tr("A picture, title and sound of its own for this item (opens it, or makes it)"));
        }
        choices_table(igGetContentRegionAvail().y * 0.28f > 110 ? igGetContentRegionAvail().y * 0.28f : 110);
    }

    igTextUnformatted(tr("Vector drawing (art.cmd, see NekoReader/src/vecart.h):"), NULL);
    if (app.mono) igPushFont(app.mono, 0);
    if (input_multiline("##art", &e->art, -1, igGetTextLineHeight() * 3, ImGuiInputTextFlags_WordWrap)) changed();
    if (app.mono) igPopFont();

    /* the picture: where the drawing comes from (a scan, a photo); added, pasted or dropped */
    igAlignTextToFramePadding();
    igTextUnformatted(tr("Picture:"), NULL);
    igSameLine(0, -1);
    if (igButton(tr("From File…"), v2(0, 0))) ask_picture_file(e->name);
    if (igIsItemHovered(0)) igSetTooltip("%s", tr("Adds a picture from a file (or drop it on the window)"));
    igSameLine(0, -1);
    if (igButton(tr("Paste"), v2(0, 0))) paste_picture(e->name);
    if (igIsItemHovered(0)) igSetTooltip("%s", tr("Adds the picture in the clipboard"));
    igSameLine(0, -1);
    igBeginDisabled(!node || !node_has_picture(node));
    if (igButton(tr("Remove"), v2(0, 0))) ask_remove_picture(e->name);
    if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", tr("Removes this node's picture, its drawing and its caption"));
    igEndDisabled();
    igSameLine(0, -1);
    igBeginDisabled(!e->pic);
    if (igButton(tr("Edit Drawing in Art Studio…"), v2(0, 0))) edit_drawing(e->name);
    if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        igSetTooltip("%s", tr("Opens this picture in Art Studio; back here, the vector drawing goes into this node"));
    igEndDisabled();
    if (e->kind != NODE_EVENT) {
        igBeginDisabled(!node || !node_has_picture(node));
        igAlignTextToFramePadding();
        igTextUnformatted(tr("Caption:"), NULL);
        igSameLine(0, -1);
        igSetNextItemWidth(-1);
        if (igInputTextWithHint("##caption", tr("Italic text under the drawing (empty = no caption)"),
                                e->caption.s ? e->caption.s : (textbuf_set(&e->caption, ""), e->caption.s), e->caption.cap,
                                ImGuiInputTextFlags_CallbackResize, resize_cb, &e->caption)) changed();
        igEndDisabled();
    }
    const char *image = node ? jv_str(node, "image", "") : "";
    if (e->pic) {
        const Picture *p = picture_decode(e->pic, e->pic_size);
        if (p) { /* the picture, small (360 px wide at most) */
            float w = p->w < 360 ? (float)p->w : 360, h = w * p->h / p->w;
            ImTextureRef_c ref = { NULL, (ImTextureID)picture_texture(p) };
            igImage(ref, v2(w, h), v2(0, 0), v2(1, 1));
        }
        igTextDisabled("%s", image);
    }

    if (e->warnings[0]) {
        igPushStyleColor_U32(ImGuiCol_Text, rgb(0xF0A0A0));
        igTextWrapped("%s", e->warnings);
        igPopStyleColor(1);
    }
    igSeparator();
    if (igButton(tr("Revert Node"), v2(0, 0))) {
        const Jv *saved = jv_get(jv_get(app.file.saved, "nodes"), e->name);
        if (saved) {
            jv_set(bf_nodes(&app.file), e->name, jv_copy(saved));
            reload_book(1);
            map_rebuild();
            editor_load(e->name);
            check();
        }
    }
    if (igIsItemHovered(0)) igSetTooltip("%s", tr("Back to the saved version of this node"));
    igSameLine(igGetContentRegionAvail().x + igGetCursorPosX() - igCalcTextSize(tr("Save (Ctrl+S)"), NULL, 0, -1).x - 16, -1);
    if (igButton(tr("Save (Ctrl+S)"), v2(0, 0))) do_save();
}
