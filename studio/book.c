/**
 * @file book.c
 * @brief The creator's book file (book.h), as cyoa_creator.py BookFile.
 */
#include "book.h"

#include "platform.h"
#include "zip.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

const char *path_base(const char *path) {
    const char *a = strrchr(path, '/'), *b = strrchr(path, '\\');
    const char *s = a > b ? a : b;
    return s ? s + 1 : path;
}

/** @brief The folder part of a path ("" when it has none), into out. */
static void path_dir(const char *path, char *out, size_t size) {
    size_t n = (size_t)(path_base(path) - path);
    snprintf(out, size, "%.*s", (int)(n < size ? n : size - 1), path);
}

/** @brief The file name without its extension, into out. */
static void path_stem(const char *path, char *out, size_t size) {
    const char *base = path_base(path), *dot = strrchr(base, '.');
    snprintf(out, size, "%.*s", dot ? (int)(dot - base) : (int)strlen(base), base);
}

/** @brief A relative path that stays inside its folder (no "..", not absolute). */
static int safe_rel(const char *rel) {
    if (!*rel || rel[0] == '/' || rel[0] == '\\' || strchr(rel, ':')) return 0;
    for (const char *p = rel; (p = strstr(p, "..")); p += 2)
        if ((p == rel || p[-1] == '/' || p[-1] == '\\') && (!p[2] || p[2] == '/' || p[2] == '\\')) return 0;
    return 1;
}

/* ------------------------------------------------------------------ */
/* the format's metadata (cyoa_format.py)                               */
/* ------------------------------------------------------------------ */

/** @brief Does a text place a plate (<img:N>)? */
static int has_plate(const char *text) {
    for (const char *p = text; (p = strstr(p, "<img:")); p += 5)
        if (p[5] && p[5] != '>' && p[5] != ' ' && p[5] != '\t' && p[5] != '\n' && p[5] != '\r') return 1;
    return 0;
}

void book_stamp(Jv *book, const char *generator) {
    static const char *const features[] = { "special_pages", "events", "images", "vector_art", "plates", "items" };
    int used[6] = { 0 };
    const Jv *nodes = jv_get(book, "nodes");
    for (int i = 0; nodes && nodes->type == JV_OBJECT && i < nodes->count; i++) {
        const Jv *n = nodes->items[i];
        if (n->type != JV_OBJECT) continue;
        const char *kind = jv_str(n, "type", "");
        used[0] |= !strcmp(kind, "special");
        used[1] |= jv_truthy(jv_get(n, "event")) || !strcmp(kind, "event");
        used[2] |= jv_truthy(jv_get(n, "image"));
        used[3] |= jv_truthy(jv_get(n, "art"));
        const Jv *text = jv_get(n, "text");
        used[4] |= text && text->type == JV_STRING && has_plate(text->str);
        int needs = 0;
        const Jv *ch = jv_get(n, "choices");
        for (int k = 0; ch && ch->type == JV_ARRAY && k < ch->count; k++)
            needs |= ch->items[k]->type == JV_OBJECT && jv_truthy(jv_get(ch->items[k], "needs"));
        used[5] |= jv_truthy(jv_get(n, "item")) || needs;
    }
    Jv *req = jv_new(JV_ARRAY);
    for (int f = 0; f < 6; f++)
        if (used[f]) jv_push(req, jv_string(features[f]));
    jv_insert_first(book, "requires", req);
    jv_insert_first(book, "generator", jv_string(generator));
    jv_insert_first(book, "format_version", jv_number(FORMAT_VERSION, 1));
}

/* ------------------------------------------------------------------ */
/* opening                                                              */
/* ------------------------------------------------------------------ */

int bf_open(BookFile *bf, const char *path, char *err, size_t err_size) {
    memset(bf, 0, sizeof(*bf));
    snprintf(bf->path, sizeof(bf->path), "%s", path);
    char *text = NULL;
    Zip *z = zip_open(path);
    if (z) {
        int i = zip_find(z, "book.json");
        size_t n = 0;
        text = i >= 0 ? zip_read(z, i, &n) : NULL;
        zip_close(z);
        bf->is_zip = 1;
        if (!text) { snprintf(err, err_size, "No book.json in this package"); return 0; }
    } else {
        size_t n = 0;
        text = (char *)plat_read(path, &n);
        if (!text) { snprintf(err, err_size, "Can't read the file"); return 0; }
    }
    char why[160];
    bf->book = jv_parse(text, why, sizeof(why));
    free(text);
    if (!bf->book || bf->book->type != JV_OBJECT) {
        snprintf(err, err_size, "Not a valid gamebook: %s", bf->book ? "not a JSON object" : why);
        jv_free(bf->book);
        bf->book = NULL;
        return 0;
    }
    bf_nodes(bf);
    bf->saved = jv_copy(bf->book);
    return 1;
}

void bf_close(BookFile *bf) {
    jv_free(bf->book);
    jv_free(bf->saved);
    for (int i = 0; i < bf->pending_n; i++) {
        free(bf->pending[i].rel);
        free(bf->pending[i].data);
    }
    free(bf->pending);
    memset(bf, 0, sizeof(*bf));
}

Jv *bf_nodes(BookFile *bf) {
    Jv *nodes = jv_get(bf->book, "nodes");
    if (!nodes || nodes->type != JV_OBJECT) { /* book.setdefault("nodes", {}) */
        jv_set(bf->book, "nodes", jv_new(JV_OBJECT));
        nodes = jv_get(bf->book, "nodes");
    }
    return nodes;
}

const char *bf_start(BookFile *bf) {
    Jv *nodes = bf_nodes(bf);
    const Jv *s = jv_get(bf->book, "start_node");
    char num[64] = "";
    const char *start = s && s->type == JV_STRING ? s->str : s && s->type == JV_NUMBER ? s->str : "";
    snprintf(num, sizeof(num), "%s", start);
    for (int i = 0; i < nodes->count; i++)
        if (!strcmp(nodes->keys[i], num)) return nodes->keys[i];
    return nodes->count ? nodes->keys[0] : "";
}

int bf_dirty(const BookFile *bf) { return bf->book && !jv_equal(bf->book, bf->saved); }

/* ------------------------------------------------------------------ */
/* pictures                                                             */
/* ------------------------------------------------------------------ */

/** @brief The pending picture for a path, or NULL. */
static Pending *pending_find(BookFile *bf, const char *rel) {
    for (int i = 0; i < bf->pending_n; i++)
        if (!strcmp(bf->pending[i].rel, rel)) return &bf->pending[i];
    return NULL;
}

/** @brief Where a plain-JSON book keeps its pictures: <name>_img/ beside it (with the trailing slash). */
static void picture_dir(const BookFile *bf, char *out, size_t size) {
    char dir[1024], stem[512];
    path_dir(bf->path, dir, sizeof(dir));
    path_stem(bf->path, stem, sizeof(stem));
    snprintf(out, size, "%s%s_img/", dir, stem);
}

unsigned char *bf_image_bytes(BookFile *bf, const char *rel, size_t *size) {
    Pending *p = pending_find(bf, rel);
    if (p) {
        unsigned char *c = malloc(p->size);
        if (c) memcpy(c, p->data, p->size);
        *size = p->size;
        return c;
    }
    if (!safe_rel(rel)) return NULL;
    if (bf->is_zip) {
        Zip *z = zip_open(bf->path);
        int i = z ? zip_find(z, rel) : -1;
        unsigned char *d = i >= 0 ? (unsigned char *)zip_read(z, i, size) : NULL;
        if (z) zip_close(z);
        return d;
    }
    char pics[1100], path[1300], dir[1024];
    picture_dir(bf, pics, sizeof(pics));
    snprintf(path, sizeof(path), "%s%s", pics, path_base(rel));
    unsigned char *d = plat_read(path, size);
    if (!d) {
        path_dir(bf->path, dir, sizeof(dir));
        snprintf(path, sizeof(path), "%s%s", dir, rel);
        d = plat_read(path, size);
    }
    return d;
}

/** @brief A node name as a file name: anything but letters, digits, _ and - becomes _. */
static void safe_name(const char *node, char *out, size_t size) {
    size_t i = 0;
    for (; node[i] && i + 1 < size; i++) {
        unsigned char c = (unsigned char)node[i];
        out[i] = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-' || c >= 0x80
                 ? (char)c : '_';
    }
    out[i] = '\0';
}

const char *bf_add_picture(BookFile *bf, const char *node, const unsigned char *data, size_t size, const char *ext) {
    static char rel[600];
    char base[256], pics[1100], path[1300];
    safe_name(node, base, sizeof(base));
    picture_dir(bf, pics, sizeof(pics));
    Jv *nodes = bf_nodes(bf);
    for (int k = 1;; k++) { /* a free name: no picture on disk or in the book is ever replaced */
        if (k == 1) snprintf(rel, sizeof(rel), "images/%s%s", base, ext);
        else snprintf(rel, sizeof(rel), "images/%s-%d%s", base, k, ext);
        int taken = pending_find(bf, rel) != NULL;
        for (int i = 0; !taken && i < nodes->count; i++) taken = !strcmp(jv_str(nodes->items[i], "image", ""), rel);
        if (!taken && bf->is_zip) {
            Zip *z = zip_open(bf->path);
            taken = z && zip_find(z, rel) >= 0;
            if (z) zip_close(z);
        } else if (!taken) {
            snprintf(path, sizeof(path), "%s%s", pics, path_base(rel));
            taken = plat_exists(path);
        }
        if (!taken) break;
    }
    Pending *grown = realloc(bf->pending, (size_t)(bf->pending_n + 1) * sizeof(Pending));
    if (!grown) return NULL;
    bf->pending = grown;
    Pending *p = &bf->pending[bf->pending_n];
    p->rel = malloc(strlen(rel) + 1);
    p->data = malloc(size);
    if (!p->rel || !p->data) { free(p->rel); free(p->data); return NULL; }
    strcpy(p->rel, rel);
    memcpy(p->data, data, size);
    p->size = size;
    bf->pending_n++;
    return rel;
}

/* ------------------------------------------------------------------ */
/* the reader's copy                                                    */
/* ------------------------------------------------------------------ */

int bf_write_temp(BookFile *bf, const char *tmp_dir, char *out, size_t out_size) {
    char stem[512], path[1400];
    path_stem(bf->path, stem, sizeof(stem));
    snprintf(out, out_size, "%s/%s.json", tmp_dir, stem);
    char *text = jv_dump(bf->book, 0);
    int ok = text && !plat_write(out, text, strlen(text));
    free(text);
    if (!ok) return 0;
    if (!bf->pictures_ready && bf->is_zip) { /* a package: its pictures, unpacked once beside the JSON */
        bf->pictures_ready = 1;
        Zip *z = zip_open(bf->path);
        for (int i = 0; z && i < zip_count(z); i++) {
            const char *name = zip_name(z, i);
            size_t n = strlen(name);
            if (!strcmp(name, "book.json") || !n || name[n - 1] == '/' || !safe_rel(name)) continue;
            size_t len = 0;
            char *data = zip_read(z, i, &len);
            if (!data) continue;
            snprintf(path, sizeof(path), "%s/%s", tmp_dir, name);
            char dir[1400];
            path_dir(path, dir, sizeof(dir));
            plat_mkdirs(dir);
            plat_write(path, data, len);
            free(data);
        }
        if (z) zip_close(z);
    }
    Jv *nodes = bf_nodes(bf);
    for (int i = 0; i < nodes->count; i++) { /* each picture where the loader reads it (relative to the JSON) */
        const char *rel = jv_str(nodes->items[i], "image", "");
        if (!*rel || !safe_rel(rel)) continue;
        snprintf(path, sizeof(path), "%s/%s", tmp_dir, rel);
        char dir[1400];
        path_dir(path, dir, sizeof(dir));
        Pending *p = pending_find(bf, rel);
        if (p) {
            plat_mkdirs(dir);
            plat_write(path, p->data, p->size);
        } else if (!plat_exists(path) && !bf->is_zip) { /* plain JSON: from <name>_img/ (or as written) */
            size_t n = 0;
            unsigned char *d = bf_image_bytes(bf, rel, &n);
            if (d) {
                plat_mkdirs(dir);
                plat_write(path, d, n);
                free(d);
            }
        }
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* saving                                                               */
/* ------------------------------------------------------------------ */

/** A ZIP being written. */
typedef struct {
    FILE    *f;
    unsigned char *central;
    size_t   central_n, central_cap;
    int      entries;
    int      failed;
} ZipOut;

/** @brief Little-endian 16 / 32 bit values into a buffer. */
static void le16(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
static void le32(unsigned char *p, unsigned long v) { le16(p, (unsigned)(v & 0xFFFF)); le16(p + 2, (unsigned)(v >> 16)); }

/** @brief Add one file, deflated (zipfile.ZIP_DEFLATED). */
static void zip_add(ZipOut *zo, const char *name, const unsigned char *data, size_t size) {
    if (zo->failed) return;
    uLong crc = crc32(0L, data, (uInt)size);
    uLongf cap = compressBound((uLong)size) + 64;
    unsigned char *def = malloc(cap);
    z_stream s;
    memset(&s, 0, sizeof(s));
    size_t comp = 0;
    if (def && deflateInit2(&s, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK) {
        s.next_in = (Bytef *)data;
        s.avail_in = (uInt)size;
        s.next_out = def;
        s.avail_out = (uInt)cap;
        if (deflate(&s, Z_FINISH) == Z_STREAM_END) comp = s.total_out;
        deflateEnd(&s);
    }
    if (!comp && size) { free(def); zo->failed = 1; return; }
    size_t nl = strlen(name);
    long offset = ftell(zo->f);
    unsigned char h[30];
    le32(h, 0x04034b50); le16(h + 4, 20); le16(h + 6, 0x0800); le16(h + 8, 8); le16(h + 10, 0); le16(h + 12, 0x21);
    le32(h + 14, crc); le32(h + 18, (unsigned long)comp); le32(h + 22, (unsigned long)size); le16(h + 26, (unsigned)nl); le16(h + 28, 0);
    if (fwrite(h, 1, 30, zo->f) != 30 || fwrite(name, 1, nl, zo->f) != nl || fwrite(def, 1, comp, zo->f) != comp) zo->failed = 1;
    free(def);
    if (zo->central_n + 46 + nl > zo->central_cap) {
        size_t cap2 = (zo->central_cap + 46 + nl) * 2;
        unsigned char *c = realloc(zo->central, cap2);
        if (!c) { zo->failed = 1; return; }
        zo->central = c;
        zo->central_cap = cap2;
    }
    unsigned char *c = zo->central + zo->central_n;
    memset(c, 0, 46);
    le32(c, 0x02014b50); le16(c + 4, 20); le16(c + 6, 20); le16(c + 8, 0x0800); le16(c + 10, 8); le16(c + 14, 0x21);
    le32(c + 16, crc); le32(c + 20, (unsigned long)comp); le32(c + 24, (unsigned long)size); le16(c + 28, (unsigned)nl);
    le32(c + 42, (unsigned long)offset);
    memcpy(c + 46, name, nl);
    zo->central_n += 46 + nl;
    zo->entries++;
}

/** @brief Write the central directory and close. @return 0 on success. */
static int zip_finish(ZipOut *zo) {
    long at = ftell(zo->f);
    unsigned char e[22];
    memset(e, 0, sizeof(e));
    le32(e, 0x06054b50); le16(e + 8, (unsigned)zo->entries); le16(e + 10, (unsigned)zo->entries);
    le32(e + 12, (unsigned long)zo->central_n); le32(e + 16, (unsigned long)at);
    if (fwrite(zo->central, 1, zo->central_n, zo->f) != zo->central_n || fwrite(e, 1, 22, zo->f) != 22) zo->failed = 1;
    free(zo->central);
    if (fclose(zo->f)) zo->failed = 1;
    return zo->failed ? -1 : 0;
}

/** @brief Is this picture used by a node now? */
static int picture_used(BookFile *bf, const char *rel) {
    Jv *nodes = bf_nodes(bf);
    for (int i = 0; i < nodes->count; i++)
        if (!strcmp(jv_str(nodes->items[i], "image", ""), rel)) return 1;
    return 0;
}

/**
 * @brief Write one target: a ZIP gets the new book.json, its other files and the added
 *        pictures; a plain file gets the text.
 * @return 0 on success.
 */
static int write_target(BookFile *bf, const char *target, const char *text) {
    char tmp[1100];
    snprintf(tmp, sizeof(tmp), "%s.tmp", target);
    Zip *z = zip_open(target);
    if (!z) return plat_write(target, text, strlen(text));
    ZipOut zo = { fopen(tmp, "wb"), NULL, 0, 0, 0, 0 };
    if (!zo.f) { zip_close(z); return -1; }
    zip_add(&zo, "book.json", (const unsigned char *)text, strlen(text));
    for (int i = 0; i < zip_count(z); i++) {
        const char *name = zip_name(z, i);
        if (!strcmp(name, "book.json") || (pending_find(bf, name) && picture_used(bf, name))) continue;
        size_t n = 0;
        char *data = zip_read(z, i, &n);
        if (!data && zip_size(z, i)) { zo.failed = 1; break; }
        zip_add(&zo, name, (const unsigned char *)(data ? data : ""), n);
        free(data);
    }
    zip_close(z);
    for (int i = 0; i < bf->pending_n; i++)
        if (picture_used(bf, bf->pending[i].rel)) zip_add(&zo, bf->pending[i].rel, bf->pending[i].data, bf->pending[i].size);
    if (zip_finish(&zo)) { remove(tmp); return -1; } /* the book on disk is untouched */
    if (rename(tmp, target)) {
        remove(target); /* Windows: rename() doesn't replace; the new file is complete by now */
        if (rename(tmp, target)) return -1;
    }
    return 0;
}

int bf_save(BookFile *bf, char *msg, size_t msg_size) {
    book_stamp(bf->book, STUDIO_GENERATOR);
    char *text = jv_dump(bf->book, 2);
    if (!text) { snprintf(msg, msg_size, "Out of memory"); return 0; }
    char targets[2][1100];
    int nt = 1;
    snprintf(targets[0], sizeof(targets[0]), "%s", bf->path);
    { /* the .cyoa / .json sibling */
        const char *dot = strrchr(path_base(bf->path), '.');
        int cyoa = dot && (!strcmp(dot, ".cyoa") || !strcmp(dot, ".CYOA"));
        snprintf(targets[1], sizeof(targets[1]), "%.*s%s", dot ? (int)(dot - bf->path) : (int)strlen(bf->path), bf->path,
                 cyoa ? ".json" : ".cyoa");
        if (plat_exists(targets[1])) nt = 2;
    }
    int plain_targets = 0;
    for (int t = 0; t < nt; t++) {
        Zip *z = zip_open(targets[t]);
        plain_targets += !z;
        if (z) zip_close(z);
    }
    if (plain_targets) { /* the pictures added, into <name>_img/ */
        char pics[1100], path[1300];
        picture_dir(bf, pics, sizeof(pics));
        for (int i = 0; i < bf->pending_n; i++) {
            if (!picture_used(bf, bf->pending[i].rel)) continue;
            plat_mkdirs(pics);
            snprintf(path, sizeof(path), "%s%s", pics, path_base(bf->pending[i].rel));
            if (plat_write(path, bf->pending[i].data, bf->pending[i].size)) {
                snprintf(msg, msg_size, "Couldn't write %s", path);
                free(text);
                return 0;
            }
        }
    }
    size_t n = 0;
    msg[0] = '\0';
    for (int t = 0; t < nt; t++) {
        if (!bf->backed_up[t]) { /* a .bak of each file, once per session */
            char bak[1200];
            snprintf(bak, sizeof(bak), "%s.bak", targets[t]);
            if (plat_copy(targets[t], bak) == 0) bf->backed_up[t] = 1;
        }
        if (write_target(bf, targets[t], text)) {
            snprintf(msg, msg_size, "Couldn't write %s", targets[t]);
            free(text);
            return 0;
        }
        n += (size_t)snprintf(msg + n, n < msg_size ? msg_size - n : 0, "%s%s", t ? ", " : "", path_base(targets[t]));
    }
    free(text);
    for (int i = 0; i < bf->pending_n; i++) {
        free(bf->pending[i].rel);
        free(bf->pending[i].data);
    }
    bf->pending_n = 0;
    jv_free(bf->saved);
    bf->saved = jv_copy(bf->book);
    return 1;
}
