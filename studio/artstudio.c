/**
 * @file artstudio.c
 * @brief Art Studio inside eVenture Studio (artstudio.h), as art_studio.py.
 */
#include "artstudio.h"

#include "app.h"
#include "i18n.h"
#include "picture.h"
#include "platform.h"
#include "tracer.h"
#include "vecart.h"

#include <SDL.h>
#include <SDL_opengl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static float VIEW_W = 560.0f, VIEW_H = 420.0f; /**< Each view: CropView.SIZE, smaller when the window is. */
#define GRIP 10.0f
#define MIN_SIDE 16.0

/** The canvases (art_studio.py CANVASES). */
static const struct { const char *name; int w, h; } canvases[2] = {
    { "Event · 240×160", 240, 160 }, { "Book 4:3 · 272×204", 272, 204 },
};

static struct {
    int      open, opened_now;
    char     node[96];
    unsigned char *data;
    size_t   size;
    int      png, event;
    uint8_t *gray;           /**< The picture's grey levels, once decoded. */
    int      pw, ph;
    double   bx, by, bw, bh; /**< The crop box, picture pixels. */
    double   aspect;         /**< Canvas height / width. */
    int      canvas;         /**< Index into canvases. */
    float    gamma, blur;
    int      budget;
    int      theme;
    char     drag[8];        /**< "move", a corner ("tl"...) or a side ("left"...), "" = none. */
    double   start_x, start_y, box0[4];
    /* the result */
    char    *cmd;
    double   match;
    int      rw, rh;
    uint8_t *idx;
    uint32_t vtex;
    char     traced[256];    /**< The settings the result is for. */
    int      shown_theme;    /**< The theme the preview is in (-1: none yet). */
    int      pending_crop;   /**< Settings restored before the picture was decoded: their crop goes in then. */
    double   saved_crop[4];
    char     status[256];
} as;

int artstudio_is_open(void) { return as.open; }

/* ------------------------------------------------------------------ */
/* the box (CropView)                                                   */
/* ------------------------------------------------------------------ */

/** @brief CropView._fit(): no larger than the picture, inside it; ratio > 0 gives it that shape. */
static void fit(double *x, double *y, double *w, double *h, double ratio) {
    double pw = as.pw, ph = as.ph;
    if (ratio <= 0) {
        *w = fmax(MIN_SIDE, fmin(*w, pw));
        *h = fmax(MIN_SIDE, fmin(*h, ph));
    } else {
        *w = fmax(MIN_SIDE, fmin(fmin(*w, pw), ph / ratio));
        *h = *w * ratio;
    }
    *x = fmin(fmax(*x, 0.0), pw - *w);
    *y = fmin(fmax(*y, 0.0), ph - *h);
}

/** @brief CropView.set_aspect(): the canvas' proportions, same centre and width where they still fit. */
static void set_aspect(double aspect) {
    as.aspect = aspect;
    if (!as.gray) return;
    double cx = as.bx + as.bw / 2, cy = as.by + as.bh / 2, x = 0, y = 0, w = as.bw, h = as.bw * aspect;
    fit(&x, &y, &w, &h, aspect);
    x = cx - w / 2;
    y = cy - h / 2;
    fit(&x, &y, &w, &h, -1);
    as.bx = x; as.by = y; as.bw = w; as.bh = h;
}

/** @brief CropView.set_picture(): the largest box of the canvas' shape, centred. */
static void largest_box(void) {
    double x = 0, y = 0, w = as.pw, h = as.ph;
    fit(&x, &y, &w, &h, as.aspect);
    x = as.pw / 2.0 - w / 2;
    y = as.ph / 2.0 - h / 2;
    fit(&x, &y, &w, &h, -1);
    as.bx = x; as.by = y; as.bw = w; as.bh = h;
}

/* ------------------------------------------------------------------ */
/* opening                                                              */
/* ------------------------------------------------------------------ */

/** @brief The node's last drawing made here: its "studio" settings, or NULL. */
static const Jv *studio_settings(const Jv *node) {
    const Jv *art = jv_get(node, "art"), *found = NULL;
    if (art && art->type == JV_OBJECT) return jv_get(art, "studio");
    for (int i = 0; art && art->type == JV_ARRAY && i < art->count; i++)
        if (jv_get(art->items[i], "studio")) found = jv_get(art->items[i], "studio");
    return found;
}

/** @brief A number of a settings object, or a fallback. */
static double num(const Jv *o, const char *key, double fallback) {
    const Jv *v = jv_get(o, key);
    return v && v->type == JV_NUMBER ? atof(v->str) : fallback;
}

void artstudio_open(const char *node, const unsigned char *data, size_t size, int png, int event) {
    free(as.data);
    free(as.gray);
    free(as.cmd);
    free(as.idx);
    if (as.vtex) glDeleteTextures(1, &as.vtex);
    memset(&as, 0, sizeof(as));
    as.data = malloc(size);
    if (!as.data) return;
    memcpy(as.data, data, size);
    as.size = size;
    as.png = png;
    as.event = event;
    snprintf(as.node, sizeof(as.node), "%s", node);
    as.gamma = 1.0f;
    as.blur = 0.7f;
    as.budget = 14000;
    as.canvas = event ? 0 : 1; /* from the creator: a page, 4:3; an event: 240 x 160 */
    as.theme = theme_index();
    const Jv *st = studio_settings(jv_get(bf_nodes(&app.file), node));
    if (st) { /* the drawing's own settings, crop last (once the picture is decoded) */
        const Jv *cv = jv_get(st, "canvas");
        if (cv && cv->type == JV_ARRAY && cv->count == 2)
            for (int i = 0; i < 2; i++)
                if (canvases[i].w == atoi(cv->items[0]->str) && canvases[i].h == atoi(cv->items[1]->str)) as.canvas = i;
        as.gamma = (float)num(st, "gamma", as.gamma);
        as.blur = (float)num(st, "blur", as.blur);
        as.budget = (int)num(st, "budget", as.budget);
        const Jv *crop = jv_get(st, "crop");
        if (crop && crop->type == JV_ARRAY && crop->count == 4) {
            for (int i = 0; i < 4; i++) as.saved_crop[i] = atof(crop->items[i]->str);
            as.pending_crop = 1;
        }
    }
    as.aspect = (double)canvases[as.canvas].h / canvases[as.canvas].w;
    as.open = as.opened_now = 1;
}

/** @brief Once the browser / SDL_image has the picture: its grey levels and the box. */
static int ready(void) {
    if (as.gray) return 1;
    const Picture *p = picture_decode(as.data, as.size);
    if (!p) return 0;
    as.gray = trace_gray(p->rgba, p->w, p->h, as.png);
    as.pw = p->w;
    as.ph = p->h;
    largest_box();
    if (as.pending_crop) { /* CropView.set_crop(): the saved box, distorted or not */
        double x = as.saved_crop[0] * as.pw, y = as.saved_crop[1] * as.ph;
        double w = (as.saved_crop[2] - as.saved_crop[0]) * as.pw, h = (as.saved_crop[3] - as.saved_crop[1]) * as.ph;
        fit(&x, &y, &w, &h, -1);
        as.bx = x; as.by = y; as.bw = w; as.bh = h;
    }
    return as.gray != NULL;
}

/* ------------------------------------------------------------------ */
/* tracing and the preview                                              */
/* ------------------------------------------------------------------ */

/** @brief The settings as the tracer takes them. */
static TraceSettings settings(void) {
    TraceSettings t = { { as.bx / as.pw, as.by / as.ph, (as.bx + as.bw) / as.pw, (as.by + as.bh) / as.ph },
                        canvases[as.canvas].w, canvases[as.canvas].h, as.gamma, as.blur, as.budget };
    return t;
}

/** @brief renderer.c mix(): 0xRRGGBB a towards b by t/256 (C integer division). */
static uint32_t mix(uint32_t a, uint32_t b, int t) {
    uint32_t r = 0;
    for (int sh = 0; sh < 24; sh += 8) {
        int ca = (int)(a >> sh & 255), cb = (int)(b >> sh & 255);
        r |= (uint32_t)(ca + (cb - ca) * t / 256) << sh;
    }
    return r;
}

/** @brief renderer.c lum(): perceived lightness 0..255. */
static int lum(uint32_t c) { return (int)(((c >> 16 & 255) * 3 + (c >> 8 & 255) * 6 + (c & 255)) / 10); }

/** @brief The drawing in a theme's colours, as renderer.c blit_art() at 2x (a tonal picture inverted on dark themes). */
static void preview_texture(void) {
    uint32_t bg = 0x2E3440, fg = 0xD8DEE9, accent = 0x7B88A1;
    mw_theme(as.theme, &bg, &fg, &accent, NULL);
    uint32_t colors[4] = { bg, fg, accent, mix(bg, fg, 128) };
    if (lum(bg) < lum(fg)) { /* dark: ink is the page, paper a soft light */
        colors[0] = mix(bg, fg, paper_of_theme(as.theme));
        colors[1] = bg;
    }
    int w = as.rw * 2, h = as.rh * 2;
    uint32_t *px = malloc(sizeof(uint32_t) * (size_t)w * (size_t)h);
    if (!px) return;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint32_t c = colors[as.idx[(y / 2) * as.rw + x / 2] & 3];
            px[y * w + x] = 0xFF000000u | (c & 255) << 16 | (c & 0xFF00) | (c >> 16 & 255);
        }
    if (!as.vtex) glGenTextures(1, &as.vtex);
    glBindTexture(GL_TEXTURE_2D, as.vtex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    free(px);
}

/** @brief Trace again when the settings changed; the preview follows the theme. */
static void retrace(void) {
    TraceSettings t = settings();
    char key[256];
    snprintf(key, sizeof(key), "%.5f %.5f %.5f %.5f %d %d %.2f %.2f %d", t.crop[0], t.crop[1], t.crop[2], t.crop[3], t.w, t.h,
             t.gamma, t.blur, t.budget);
    if (strcmp(key, as.traced)) {
        snprintf(as.traced, sizeof(as.traced), "%s", key);
        as.shown_theme = -1;
        free(as.cmd);
        as.cmd = trace_picture(as.gray, as.pw, as.ph, &t, &as.match);
        as.rw = t.w;
        as.rh = t.h;
        free(as.idx);
        as.idx = malloc((size_t)t.w * (size_t)t.h);
        if (!as.cmd || !as.idx || !vecart_draw(as.cmd, t.w, t.h, as.idx)) {
            free(as.idx);
            as.idx = NULL;
        }
    }
    if (as.idx && as.shown_theme != as.theme) {
        preview_texture();
        as.shown_theme = as.theme;
    }
}

/* ------------------------------------------------------------------ */
/* results                                                              */
/* ------------------------------------------------------------------ */

/** @brief Round to some decimals as Python's round() writes them into JSON. */
static Jv *decimal(double v, int places) {
    double k = pow(10, places);
    return jv_number(nearbyint(v * k) / k, 0);
}

/** @brief The drawing as a node's "art" (event_art.book_art()) with its "studio" settings. */
static Jv *art_json(void) {
    TraceSettings t = settings();
    Jv *art = jv_new(JV_OBJECT), *st = jv_new(JV_OBJECT), *crop = jv_new(JV_ARRAY), *cv = jv_new(JV_ARRAY);
    jv_set(art, "w", jv_number(as.rw, 1));
    jv_set(art, "h", jv_number(as.rh, 1));
    jv_set(art, "invert", jv_new(JV_TRUE));
    jv_set_str(art, "cmd", as.cmd);
    for (int i = 0; i < 4; i++) jv_push(crop, decimal(t.crop[i], 4));
    jv_push(cv, jv_number(t.w, 1));
    jv_push(cv, jv_number(t.h, 1));
    jv_set(st, "crop", crop);
    jv_set(st, "canvas", cv);
    jv_set(st, "gamma", decimal(as.gamma, 2));
    jv_set(st, "blur", decimal(as.blur, 2));
    jv_set(st, "budget", jv_number(as.budget, 1));
    jv_set(art, "studio", st);
    return art;
}

/** @brief Put the drawing into the node: replacing its drawing, or (add) one more of an event's. */
static void use_in_node(int add) {
    flush_edit();
    Jv *node = jv_get(bf_nodes(&app.file), as.node);
    if (!node) return;
    Jv *art = art_json();
    const Jv *old = jv_get(node, "art");
    if (add && old && jv_truthy(old)) { /* an event shows one of its pictures at random */
        Jv *list = old->type == JV_ARRAY ? jv_copy(old) : jv_new(JV_ARRAY);
        if (old->type != JV_ARRAY) jv_push(list, jv_copy(old));
        jv_push(list, art);
        jv_set(node, "art", list);
    } else {
        jv_set(node, "art", art);
    }
    as.open = 0;
    book_changed(as.node);
    status_msg(6, trf("New drawing in § {name} (Ctrl+S saves the book)", "name", as.node, NULL));
}

/** @brief event_art.header_block(): one src/event_art.h entry, literals of 100 bytes (ISO C caps them). */
static char *header_block(const char *outcome, const char *cmd, const char *source) {
    size_t n = strlen(cmd), cap = n + n / 100 * 12 + 256, k = 0;
    char *out = malloc(cap), up[16];
    if (!out) return NULL;
    for (int i = 0; outcome[i] && i < 15; i++) up[i] = (char)(outcome[i] >= 'a' && outcome[i] <= 'z' ? outcome[i] - 32 : outcome[i]), up[i + 1] = '\0';
    k += (size_t)snprintf(out + k, cap - k, "/* %s: %s */\n{ EVENT_%s, (const char *const[]){\n", outcome, source, up);
    for (size_t i = 0; i < n; i += 100)
        k += (size_t)snprintf(out + k, cap - k, "    \"%.*s\",\n", (int)(n - i < 100 ? n - i : 100), cmd + i);
    snprintf(out + k, cap - k, "    NULL } },\n");
    return out;
}

/** @brief The death / victory export: where to write the .h (the .json goes beside it). */
static void export_saved(const char *path, void *user) {
    const char *outcome = user;
    if (!path) return;
    char base[1100], h[1200], js[1200];
    snprintf(base, sizeof(base), "%s", path);
    char *dot = strrchr(base, '.');
    if (dot && (!strcmp(dot, ".h") || !strcmp(dot, ".json"))) *dot = '\0';
    snprintf(h, sizeof(h), "%s.h", base);
    snprintf(js, sizeof(js), "%s.json", base);
    char *block = header_block(outcome, as.cmd, path_base(base));
    Jv *art = jv_new(JV_OBJECT);
    jv_set(art, "w", jv_number(as.rw, 1));
    jv_set(art, "h", jv_number(as.rh, 1));
    jv_set(art, "invert", jv_new(JV_TRUE));
    jv_set_str(art, "cmd", as.cmd);
    char *text = jv_dump(art, 0);
    jv_free(art);
    size_t tn = text ? strlen(text) : 0;
    char *line = text ? realloc(text, tn + 2) : NULL;
    if (line) { line[tn] = '\n'; line[tn + 1] = '\0'; }
    int ok = block && line && !plat_write(h, block, strlen(block)) && !plat_write(js, line, tn + 1);
    if (ok) { plat_saved(h); plat_saved(js); }
    snprintf(as.status, sizeof(as.status), "%s", ok ? trf("Saved {h} (paste it into src/event_art.h) and {json} (code for the book)",
                                                         "h", path_base(h), "json", path_base(js), NULL) : tr("Couldn't save"));
    free(block);
    free(line ? line : text);
}

/* ------------------------------------------------------------------ */
/* the window                                                           */
/* ------------------------------------------------------------------ */

/** @brief The picture with the crop box (CropView): drag inside = move, corner = size, Shift + side = distort, double click = canvas ratio. */
static void crop_view(void) {
    ImVec2_c o = igGetCursorScreenPos();
    ImDrawList *dl = igGetWindowDrawList();
    ImDrawList_AddRectFilled(dl, o, v2(o.x + VIEW_W, o.y + VIEW_H), rgb(0x1E2128), 0, 0);
    igInvisibleButton("crop", v2(VIEW_W, VIEW_H), ImGuiButtonFlags_MouseButtonLeft);
    const Picture *p = picture_decode(as.data, as.size);
    if (!p) return;
    double s = fmin(VIEW_W / p->w, VIEW_H / p->h), ox = o.x + (VIEW_W - p->w * s) / 2, oy = o.y + (VIEW_H - p->h * s) / 2;
    ImTextureRef_c ref = { NULL, (ImTextureID)picture_texture(p) };
    ImDrawList_AddImage(dl, ref, v2((float)ox, (float)oy), v2((float)(ox + p->w * s), (float)(oy + p->h * s)), v2(0, 0), v2(1, 1), 0xFFFFFFFF);
    float x0 = (float)(ox + as.bx * s), y0 = (float)(oy + as.by * s), x1 = (float)(ox + (as.bx + as.bw) * s), y1 = (float)(oy + (as.by + as.bh) * s);
    ImU32 dim = 0x8C000000; /* outside the box: dimmed */
    float px0 = (float)ox, py0 = (float)oy, px1 = (float)(ox + p->w * s), py1 = (float)(oy + p->h * s);
    ImDrawList_AddRectFilled(dl, v2(px0, py0), v2(px1, y0), dim, 0, 0);
    ImDrawList_AddRectFilled(dl, v2(px0, y1), v2(px1, py1), dim, 0, 0);
    ImDrawList_AddRectFilled(dl, v2(px0, y0), v2(x0, y1), dim, 0, 0);
    ImDrawList_AddRectFilled(dl, v2(x1, y0), v2(px1, y1), dim, 0, 0);
    ImDrawList_AddRect(dl, v2(x0, y0), v2(x1, y1), rgb(COL_ACCENT), 0, 2, 0);
    float cx[4] = { x0, x1, x0, x1 }, cy[4] = { y0, y0, y1, y1 };
    static const char *const corners[4] = { "tl", "tr", "bl", "br" };
    for (int i = 0; i < 4; i++) ImDrawList_AddRectFilled(dl, v2(cx[i] - 4, cy[i] - 4), v2(cx[i] + 4, cy[i] + 4), rgb(COL_ACCENT), 0, 0);
    ImGuiIO *io = igGetIO_Nil();
    ImVec2_c m = igGetMousePos();
    const char *mode = NULL; /* what a press would do */
    for (int i = 0; i < 4; i++)
        if (fabsf(m.x - cx[i]) <= GRIP && fabsf(m.y - cy[i]) <= GRIP) mode = corners[i];
    if (!mode && io->KeyShift) {
        if (m.y > y0 && m.y < y1 && fabsf(m.x - x0) <= GRIP) mode = "left";
        else if (m.y > y0 && m.y < y1 && fabsf(m.x - x1) <= GRIP) mode = "right";
        else if (m.x > x0 && m.x < x1 && fabsf(m.y - y0) <= GRIP) mode = "top";
        else if (m.x > x0 && m.x < x1 && fabsf(m.y - y1) <= GRIP) mode = "bottom";
    }
    if (!mode && m.x >= x0 && m.x <= x1 && m.y >= y0 && m.y <= y1) mode = "move";
    if (igIsItemHovered(0) && mode) {
        igSetMouseCursor(!strcmp(mode, "move") ? ImGuiMouseCursor_ResizeAll : (!strcmp(mode, "tl") || !strcmp(mode, "br"))
                         ? ImGuiMouseCursor_ResizeNWSE : (!strcmp(mode, "tr") || !strcmp(mode, "bl")) ? ImGuiMouseCursor_ResizeNESW
                         : (!strcmp(mode, "left") || !strcmp(mode, "right")) ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
    }
    double qx = (m.x - ox) / s, qy = (m.y - oy) / s;
    if (igIsItemHovered(0) && igIsMouseDoubleClicked_Nil(0) && mode) { set_aspect(as.aspect); return; }
    if (igIsItemActivated() && mode) {
        snprintf(as.drag, sizeof(as.drag), "%s", mode);
        as.start_x = qx;
        as.start_y = qy;
        as.box0[0] = as.bx; as.box0[1] = as.by; as.box0[2] = as.bw; as.box0[3] = as.bh;
    }
    if (!igIsItemActive()) { as.drag[0] = '\0'; return; }
    if (!as.drag[0]) return;
    double bx = as.box0[0], by = as.box0[1], bw = as.box0[2], bh = as.box0[3], pw = as.pw, ph = as.ph;
    double l = bx, t = by, r = bx + bw, b = by + bh;
    const char *d = as.drag;
    if (!strcmp(d, "move")) { l += qx - as.start_x; t += qy - as.start_y; r = l + bw; b = t + bh; }
    else if (!strcmp(d, "left")) l = fmin(fmax(qx, 0.0), r - MIN_SIDE); /* one side only: the shape changes */
    else if (!strcmp(d, "right")) r = fmax(fmin(qx, pw), l + MIN_SIDE);
    else if (!strcmp(d, "top")) t = fmin(fmax(qy, 0.0), b - MIN_SIDE);
    else if (!strcmp(d, "bottom")) b = fmax(fmin(qy, ph), t + MIN_SIDE);
    else { /* a corner: the opposite one stays put, the box keeps its proportions */
        double ratio = bh / bw, ax = strchr(d, 'l') ? r : l, ay = strchr(d, 't') ? b : t;
        double w = fmax(fmax(fabs(qx - ax), fabs(qy - ay) / ratio), MIN_SIDE);
        w = fmin(fmin(w, strchr(d, 'l') ? ax : pw - ax), (strchr(d, 't') ? ay : ph - ay) / ratio);
        double h = w * ratio;
        l = strchr(d, 'l') ? ax - w : ax;
        t = strchr(d, 't') ? ay - h : ay;
        r = l + w;
        b = t + h;
    }
    double x = l, y = t, w = r - l, h = b - t;
    fit(&x, &y, &w, &h, -1);
    as.bx = x; as.by = y; as.bw = w; as.bh = h;
}

void artstudio_draw(void) {
    if (!as.open) return;
    if (as.opened_now) { igOpenPopup_Str("artstudio", 0); as.opened_now = 0; }
    ImGuiIO *io = igGetIO_Nil();
    VIEW_W = fminf(560.0f, fmaxf(240.0f, fminf((io->DisplaySize.x - 60) / 2, (io->DisplaySize.y - 300) * 4 / 3)));
    VIEW_H = VIEW_W * 0.75f;
    igSetNextWindowPos(v2(io->DisplaySize.x / 2, io->DisplaySize.y / 2), ImGuiCond_Always, v2(0.5f, 0.5f));
    if (!igBeginPopupModal("artstudio", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) return;
    igText("%s", trf("Art Studio · vector drawing · node {node}", "node", as.node, NULL));
    igSeparator();
    if (!ready()) {
        igTextDisabled("%s", tr("Loading…"));
        if (igButton(tr("Cancel"), v2(100, 0))) { as.open = 0; igCloseCurrentPopup(); }
        igEndPopup();
        return;
    }
    crop_view();
    igSameLine(0, 8);
    ImVec2_c o = igGetCursorScreenPos();
    uint32_t bg = 0x2E3440;
    mw_theme(as.theme, &bg, NULL, NULL, NULL);
    ImDrawList_AddRectFilled(igGetWindowDrawList(), o, v2(o.x + VIEW_W, o.y + VIEW_H), rgb(bg), 0, 0);
    if (!as.drag[0]) retrace(); /* the drawing follows when a drag ends, and at once for the sliders */
    if (as.vtex) {
        float k = fminf(VIEW_W / (as.rw * 2), VIEW_H / (as.rh * 2)), w = as.rw * 2 * k, h = as.rh * 2 * k;
        if (k >= 1) { w = (float)as.rw * 2; h = (float)as.rh * 2; } /* at 2x, as on the console, when it fits */
        ImTextureRef_c ref = { NULL, (ImTextureID)as.vtex };
        ImDrawList_AddImage(igGetWindowDrawList(), ref, v2(o.x + (VIEW_W - w) / 2, o.y + (VIEW_H - h) / 2),
                            v2(o.x + (VIEW_W + w) / 2, o.y + (VIEW_H + h) / 2), v2(0, 0), v2(1, 1), 0xFFFFFFFF);
    }
    igDummy(v2(VIEW_W, VIEW_H));
    igTextDisabled("%s", tr("Crop: drag inside to move it · corner = size · Shift + side = distort (squash / stretch) · double click = canvas ratio"));

    igAlignTextToFramePadding();
    igTextUnformatted(tr("Theme:"), NULL);
    igSameLine(0, -1);
    igSetNextItemWidth(200);
    if (igBeginCombo("##theme", mw_theme(as.theme, NULL, NULL, NULL, NULL), 0)) {
        for (int i = 0; i < mw_theme_count(); i++)
            if (igSelectable_Bool(mw_theme(i, NULL, NULL, NULL, NULL), i == as.theme, 0, v2(0, 0))) as.theme = i;
        igEndCombo();
    }
    igSameLine(0, 24);
    igTextUnformatted(tr("Canvas:"), NULL);
    igSameLine(0, -1);
    igSetNextItemWidth(220);
    if (igBeginCombo("##canvas", tr(canvases[as.canvas].name), 0)) {
        for (int i = 0; i < 2; i++)
            if (igSelectable_Bool(tr(canvases[i].name), i == as.canvas, 0, v2(0, 0)) && i != as.canvas) {
                as.canvas = i;
                set_aspect((double)canvases[i].h / canvases[i].w);
            }
        igEndCombo();
    }
    igSetNextItemWidth(VIEW_W);
    igSliderFloat(tr("Gamma (>1 darkens the greys)"), &as.gamma, 0.30f, 3.00f, "%.2f", 0);
    igSetNextItemWidth(VIEW_W);
    igSliderFloat(tr("Blur"), &as.blur, 0.0f, 2.00f, "%.2f", 0);
    igSetNextItemWidth(VIEW_W);
    igSliderInt(tr("Bytes"), &as.budget, 2000, 20000, "%d", 0);
    as.gamma = roundf(as.gamma * 100) / 100; /* the sliders' steps (0.01, 1 byte) */
    as.blur = roundf(as.blur * 100) / 100;

    if (as.cmd) {
        double k = as.bh / as.bw / as.aspect;
        char w[16], h[16], n[16], match[16], stretch[64] = "", kk[16];
        snprintf(w, sizeof(w), "%d", as.rw);
        snprintf(h, sizeof(h), "%d", as.rh);
        snprintf(n, sizeof(n), "%d", (int)strlen(as.cmd));
        snprintf(match, sizeof(match), "%.1f%%", as.match * 100);
        if (fabs(k - 1) >= 0.01) {
            snprintf(kk, sizeof(kk), "%.2f", k > 1 ? k : 1 / k);
            snprintf(stretch, sizeof(stretch), "%s", k > 1 ? trf(" · squashed ×{k}", "k", kk, NULL) : trf(" · stretched ×{k}", "k", kk, NULL));
        }
        igText("%s", trf("{w}×{h} (2x on screen) · {n} bytes · {match} of the exact trace{stretch}", "w", w, "h", h, "n", n,
                         "match", match, "stretch", stretch, NULL));
    }
    if (as.status[0]) igTextColored((ImVec4_c){ 0.53f, 0.83f, 0.60f, 1 }, "%s", as.status);
    igSeparator();
    const Jv *node = jv_get(bf_nodes(&app.file), as.node);
    int has = node && jv_truthy(jv_get(node, "art"));
    int event = node && !strcmp(jv_str(node, "type", ""), "event");
    igBeginDisabled(!as.cmd);
    if (event && has) { /* an event shows one of its drawings at random */
        if (igButton(trf("Add to node {node}", "node", as.node, NULL), v2(0, 0))) { use_in_node(1); igCloseCurrentPopup(); }
        if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            igSetTooltip("%s", trf("§ {name} already has a drawing, and the console shows one at random.", "name", as.node, NULL));
        igSameLine(0, -1);
        if (igButton(trf("Replace in node {node}", "node", as.node, NULL), v2(0, 0))) { use_in_node(0); igCloseCurrentPopup(); }
    } else {
        if (igButton(trf("Use in node {node}", "node", as.node, NULL), v2(0, 0))) { use_in_node(0); igCloseCurrentPopup(); }
    }
    igSameLine(0, 24);
    int event_canvas = canvases[as.canvas].w == 240;
    igBeginDisabled(!event_canvas);
    static const char *const outcomes[2] = { "victory", "death" };
    for (int i = 0; i < 2; i++) {
        if (i) igSameLine(0, -1);
        if (igButton(i ? tr("Save death (.h + .json)") : tr("Save victory (.h + .json)"), v2(0, 0)) && as.cmd) {
            char name[200];
            snprintf(name, sizeof(name), "%s-%s.h", outcomes[i], as.node);
            plat_save_dialog(tr("Built-in event picture for NekoReader"), name, "C header", "*.h", export_saved, (void *)outcomes[i]);
        }
        if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            igSetTooltip("%s", event_canvas ? tr("For NekoReader's own death / victory screens: paste the .h block into src/event_art.h")
                                            : tr("Event drawings are 240×160: pick that canvas."));
    }
    igEndDisabled();
    igEndDisabled();
    igSameLine(0, 24);
    if (igButton(tr("Cancel"), v2(100, 0)) || igIsKeyPressed_Bool(ImGuiKey_Escape, 0)) {
        as.open = 0;
        igCloseCurrentPopup();
        status_msg(4, tr("Art Studio closed without a new drawing"));
    }
    igEndPopup();
}
