/**
 * @file map.c
 * @brief The decision map (cyoa_creator.py TreeView): columns by distance from the start
 *        (unreachable nodes last, then the plates placed with <img:N>, linked by a dotted line
 *        to the page that shows them; special pages and events in a column of their own on
 *        the left); current node, trail and outgoing choices highlighted; nodes whose picture
 *        isn't a vector drawing yet in bold on yellow. Click a node to open it, drag to move
 *        the view, Ctrl + wheel to zoom, right click for the node menu.
 */
#include "app.h"

#include "i18n.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NW 46.0f  /**< Box size and grid, TreeView.W, H, DX, DY. */
#define NH 22.0f
#define DX 92.0f
#define DY 28.0f
#define COL_NONE (-1e9f)

void map_free(void) {
    free(app.map.nodes);
    free(app.map.edges);
    free(app.map.plate_links);
    free(app.map.reachable);
    app.map.nodes = NULL;
    app.map.edges = NULL;
    app.map.plate_links = NULL;
    app.map.reachable = NULL;
    app.map.count = app.map.edge_count = app.map.plate_link_count = 0;
}

/** @brief Index of a node on the map, or -1. */
static int map_index(const char *name) {
    for (int i = 0; i < app.map.count; i++)
        if (!strcmp(app.map.nodes[i].name, name)) return i;
    return -1;
}

/** @brief A choice's target as text. */
static const char *target_of(const Jv *choice) {
    const Jv *t = jv_get(choice, "target");
    return t && (t->type == JV_STRING || t->type == JV_NUMBER) ? t->str : "";
}

/** @brief Is a name all digits? */
static int numeric(const char *s) {
    if (!*s) return 0;
    for (; *s; s++)
        if (*s < '0' || *s > '9') return 0;
    return 1;
}

/** @brief TreeView's row order: numbers first by value, then names. */
static int name_cmp(const void *a, const void *b) {
    const char *x = *(const char *const *)a, *y = *(const char *const *)b;
    int nx = numeric(x), ny = numeric(y);
    if (nx != ny) return nx ? -1 : 1;
    if (nx) {
        double dx = atof(x), dy = atof(y);
        return dx < dy ? -1 : dx > dy;
    }
    return strcmp(x, y);
}

/** @brief The node names placed with <img:N> in a text. @return How many. */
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

void map_rebuild(void) {
    map_free();
    app.map.rebuild_at = 0;
    if (!app.open) return;
    Jv *nodes = bf_nodes(&app.file);
    int n = nodes->count;
    if (!n) return;
    int *depth = malloc((size_t)n * sizeof(int)), *queue = malloc((size_t)n * sizeof(int)), *col = malloc((size_t)n * sizeof(int));
    uint8_t *placed = calloc((size_t)n, 1);
    app.map.nodes = calloc((size_t)n, sizeof(MapNode));
    app.map.reachable = calloc((size_t)n, 1);
    if (!depth || !queue || !col || !placed || !app.map.nodes || !app.map.reachable) {
        free(depth); free(queue); free(col); free(placed);
        map_free();
        return;
    }
    for (int i = 0; i < n; i++) depth[i] = -1;
    const char *start = bf_start(&app.file);
    int qh = 0, qt = 0, s = -1;
    for (int i = 0; i < n; i++)
        if (!strcmp(nodes->keys[i], start)) s = i;
    if (s >= 0) { depth[s] = 0; queue[qt++] = s; }
    while (qh < qt) { /* breadth first from the start */
        int cur = queue[qh++];
        const Jv *ch = jv_get(nodes->items[cur], "choices");
        for (int k = 0; ch && ch->type == JV_ARRAY && k < ch->count; k++) {
            const char *t = target_of(ch->items[k]);
            for (int j = 0; j < n; j++)
                if (depth[j] < 0 && !strcmp(nodes->keys[j], t)) { depth[j] = depth[cur] + 1; queue[qt++] = j; break; }
        }
    }
    char tags[32][96];
    for (int i = 0; i < n; i++) { /* plates shown inside a page that is reached: not lost */
        if (depth[i] < 0) continue;
        int k = img_tags(jv_str(nodes->items[i], "text", ""), tags, 32);
        for (int t = 0; t < k; t++)
            for (int j = 0; j < n; j++)
                if (depth[j] < 0 && !strcmp(nodes->keys[j], tags[t])) placed[j] = 1;
    }
    int last = 0; /* max(depth) + 1: the unreachable column */
    for (int i = 0; i < n; i++)
        if (depth[i] + 1 > last) last = depth[i] + 1;
    if (!last) last = 1;
    int has_last = 0, has_special = 0, has_plates = 0;
    for (int i = 0; i < n; i++) {
        app.map.reachable[i] = depth[i] >= 0 || placed[i];
        has_plates |= placed[i];
        if (placed[i]) continue;
        const char *kind = jv_str(nodes->items[i], "type", "");
        int special = (!strcmp(kind, "special") || !strcmp(kind, "event")) && depth[i] < 0;
        col[i] = special ? -1 : depth[i] >= 0 ? depth[i] : last;
        has_last |= col[i] == last;
        has_special |= special;
    }
    int plates_col = has_last ? last + 1 : last;
    for (int i = 0; i < n; i++)
        if (placed[i]) col[i] = plates_col;
    app.map.head_x[0] = has_special ? -DX : COL_NONE;
    app.map.head_x[1] = has_last ? last * DX : COL_NONE;
    app.map.head_x[2] = has_plates ? plates_col * DX : COL_NONE;
    const char **names = malloc((size_t)n * sizeof(char *));
    app.map.count = 0;
    for (int c = -1; names && c <= plates_col; c++) { /* each column, rows sorted: numbers by value, then names */
        int k = 0;
        for (int i = 0; i < n; i++)
            if (col[i] == c) names[k++] = nodes->keys[i];
        qsort(names, (size_t)k, sizeof(char *), name_cmp);
        for (int r = 0; r < k; r++) {
            MapNode *m = &app.map.nodes[app.map.count++];
            snprintf(m->name, sizeof(m->name), "%s", names[r]);
            m->x = c * DX;
            m->y = r * DY;
        }
    }
    free(names);
    /* the reachable flags follow the book's order: put them in map order */
    uint8_t *reach = calloc((size_t)app.map.count, 1);
    for (int m = 0; reach && m < app.map.count; m++)
        for (int i = 0; i < n; i++)
            if (!strcmp(nodes->keys[i], app.map.nodes[m].name)) reach[m] = app.map.reachable[i];
    free(app.map.reachable);
    app.map.reachable = reach;
    int cap = 64;
    app.map.edges = malloc((size_t)cap * sizeof(MapEdge));
    for (int i = 0; i < n && app.map.edges; i++) {
        int a = map_index(nodes->keys[i]);
        const Jv *ch = jv_get(nodes->items[i], "choices");
        for (int k = 0; a >= 0 && ch && ch->type == JV_ARRAY && k < ch->count; k++) {
            int b = map_index(target_of(ch->items[k]));
            if (b < 0) continue;
            if (app.map.edge_count == cap) {
                MapEdge *e = realloc(app.map.edges, (size_t)(cap *= 2) * sizeof(MapEdge));
                if (!e) break;
                app.map.edges = e;
            }
            app.map.edges[app.map.edge_count++] = (MapEdge){ a, b, app.map.nodes[b].x <= app.map.nodes[a].x };
        }
    }
    cap = 16;
    app.map.plate_links = malloc((size_t)cap * 2 * sizeof(int));
    for (int i = 0; i < n && app.map.plate_links; i++) { /* a dotted line from each page that shows a plate */
        int host = map_index(nodes->keys[i]);
        int k = img_tags(jv_str(nodes->items[i], "text", ""), tags, 32);
        for (int t = 0; host >= 0 && t < k; t++) {
            int p = -1;
            for (int j = 0; j < n; j++)
                if (placed[j] && !strcmp(nodes->keys[j], tags[t])) p = map_index(nodes->keys[j]);
            if (p < 0) continue;
            if (app.map.plate_link_count == cap) {
                int *l = realloc(app.map.plate_links, (size_t)(cap *= 2) * 2 * sizeof(int));
                if (!l) break;
                app.map.plate_links = l;
            }
            app.map.plate_links[app.map.plate_link_count * 2] = host;
            app.map.plate_links[app.map.plate_link_count * 2 + 1] = p;
            app.map.plate_link_count++;
        }
    }
    free(depth); free(queue); free(col); free(placed);
    app.map.center = 1;
}

/* ------------------------------------------------------------------ */
/* drawing                                                              */
/* ------------------------------------------------------------------ */

/** @brief The outcome of a node's event (book_event_outcome()): "death", "victory" or the name. */
static const char *outcome_of(const Jv *node) {
    const char *ev = jv_str(node, "event", "");
    if (!*ev) return "";
    const Jv *evn = jv_get(bf_nodes(&app.file), ev);
    if (evn && !strcmp(jv_str(evn, "type", ""), "event")) return jv_str(evn, "outcome", ev);
    return ev;
}

/** @brief Is a node on the trail? */
static int on_trail(const char *name) {
    for (int i = 0; i < app.history_n; i++)
        if (!strcmp(app.history[i], name)) return 1;
    return 0;
}

/** @brief Was the step a -> b taken on the trail (or from its end to the node shown)? */
static int trail_edge(const char *a, const char *b) {
    for (int i = 0; i < app.history_n; i++) {
        const char *next = i + 1 < app.history_n ? app.history[i + 1] : app.shown;
        if (!strcmp(app.history[i], a) && !strcmp(next, b)) return 1;
    }
    return 0;
}

/** @brief A dashed or dotted line from a to b (ImGui draws only solid ones). */
static void dashed(ImDrawList *dl, ImVec2_c a, ImVec2_c b, ImU32 col, float w, float on, float off) {
    float dx = b.x - a.x, dy = b.y - a.y, len = sqrtf(dx * dx + dy * dy);
    for (float t = 0; t < len; t += on + off) {
        float t1 = t + on < len ? t + on : len;
        ImDrawList_AddLine(dl, v2(a.x + dx * t / len, a.y + dy * t / len), v2(a.x + dx * t1 / len, a.y + dy * t1 / len), col, w, 0);
    }
}

/** @brief A cubic curve, solid or dotted. */
static void curve(ImDrawList *dl, ImVec2_c p0, ImVec2_c p1, ImVec2_c p2, ImVec2_c p3, ImU32 col, float w, int dotted) {
    if (!dotted) { ImDrawList_AddBezierCubic(dl, p0, p1, p2, p3, col, w, 0, 0); return; }
    ImVec2_c prev = p0;
    for (int i = 1; i <= 24; i++) {
        float t = i / 24.0f, u = 1 - t;
        ImVec2_c p = v2(u * u * u * p0.x + 3 * u * u * t * p1.x + 3 * u * t * t * p2.x + t * t * t * p3.x,
                        u * u * u * p0.y + 3 * u * u * t * p1.y + 3 * u * t * t * p2.y + t * t * t * p3.y);
        dashed(dl, prev, p, col, w, 2, 3);
        prev = p;
    }
}

/** @brief The legend over the map and its "+ New Node" button. */
static void legend(void) {
    static const struct { uint32_t col; const char *what; } items[] = {
        { COL_ACCENT, "current" }, { COL_TRAIL, "trail" }, { 0xC05058, "death" }, { 0x4E9A63, "victory" },
        { 0x7A70A8, "plate" }, { 0x5FB3B3, "special" }, { 0xB09050, "event" }, { 0xD07080, "unreachable" },
    };
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        if (i) igSameLine(0, 10);
        igPushStyleColor_U32(ImGuiCol_Text, rgb(items[i].col));
        igTextUnformatted(i == 7 ? "- -" : "■", NULL);
        igPopStyleColor(1);
        igSameLine(0, 4);
        igTextUnformatted(tr(items[i].what), NULL);
    }
    if (igIsItemHovered(0)) igSetTooltip("%s", tr("click = open · right click = create / delete · Ctrl+wheel = zoom"));
    const char *label = tr("+ New Node");
    igSameLine(0, -1);
    float room = igGetContentRegionAvail().x - igCalcTextSize(label, NULL, 0, -1).x - 12;
    if (room > 0) igSetCursorPosX(igGetCursorPosX() + room);
    if (igSmallButton(label)) ask_new_node(NULL);
    if (igIsItemHovered(0))
        igSetTooltip("%s", tr("Creates an empty node and opens it in the editor (Ctrl+Shift+N); right click on the map for more"));
}

/** @brief The node menu (TreeView.contextMenuEvent() -> MainWindow._tree_menu()). */
static void node_menu(void) {
    if (!igBeginPopup("mapmenu", 0)) return;
    const char *name = app.map.menu_node;
    if (!*name) {
        if (igMenuItem_Bool(tr("New Node Here…"), NULL, 0, 1)) ask_new_node(NULL);
        igSeparator();
        if (igMenuItem_Bool(tr("New Plate from File…"), NULL, 0, 1)) ask_picture_file("");
        if (igMenuItem_Bool(tr("New Plate from the Clipboard"), NULL, 0, 1)) paste_picture("");
    } else {
        if (igMenuItem_Bool(tr("Add Picture from File…"), NULL, 0, 1)) ask_picture_file(name);
        if (igMenuItem_Bool(tr("Paste Picture"), NULL, 0, 1)) paste_picture(name);
        igSeparator();
        if (igMenuItem_Bool(trf("Create Linked Node from § {name}…", "name", name, NULL), NULL, 0, 1)) ask_new_node(name);
        if (igMenuItem_Bool(trf("Duplicate § {name}…", "name", name, NULL), NULL, 0, 1)) ask_duplicate(name);
        igSeparator();
        int start = !strcmp(name, bf_start(&app.file));
        if (igMenuItem_Bool(start ? trf("Delete § {name} (it is the start)", "name", name, NULL)
                                  : trf("Delete § {name}", "name", name, NULL), NULL, 0, !start))
            ask_delete(name);
    }
    igEndPopup();
}

void map_draw(void) {
    if (app.map.rebuild_at && now_s() >= app.map.rebuild_at) map_rebuild();
    legend();
    ImVec2_c size = igGetContentRegionAvail();
    if (size.y < 40) size.y = 40;
    igBeginChild_Str("map", size, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList *dl = igGetWindowDrawList();
    ImVec2_c o = igGetCursorScreenPos();
    ImDrawList_AddRectFilled(dl, o, v2(o.x + size.x, o.y + size.y), rgb(0x1E2128), 0, 0);
    igInvisibleButton("canvas", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    int hovered = igIsItemHovered(0);
    Map *m = &app.map;
    if (m->zoom <= 0) m->zoom = 1;
    float z = m->zoom;
    int cur = map_index(app.shown);
    ImGuiIO *io = igGetIO_Nil();
    if (hovered && io->MouseWheel != 0) {
        if (io->KeyCtrl) {
            float f = io->MouseWheel > 0 ? 1.15f : 1 / 1.15f;
            ImVec2_c mp = igGetMousePos();
            float wx = (mp.x - o.x + m->scroll_x) / z, wy = (mp.y - o.y + m->scroll_y) / z;
            m->zoom = z * f < 0.25f ? 0.25f : z * f > 4 ? 4 : z * f;
            z = m->zoom;
            m->scroll_x = wx * z - (mp.x - o.x);
            m->scroll_y = wy * z - (mp.y - o.y);
        } else if (io->KeyShift) {
            m->scroll_x -= io->MouseWheel * 60;
        } else {
            m->scroll_y -= io->MouseWheel * 60;
            m->scroll_x -= io->MouseWheelH * 60;
        }
    }
    if (igIsItemActive() && igIsMouseDragging(ImGuiMouseButton_Left, 2)) {
        m->scroll_x -= io->MouseDelta.x;
        m->scroll_y -= io->MouseDelta.y;
    }
    /* the scene: every box and column title, 30 px around it (itemsBoundingRect().adjusted(-30...)) */
    float x0 = 0, y0 = -20, x1 = NW, y1 = NH;
    for (int i = 0; i < m->count; i++) {
        if (m->nodes[i].x < x0) x0 = m->nodes[i].x;
        if (m->nodes[i].x + NW > x1) x1 = m->nodes[i].x + NW;
        if (m->nodes[i].y + NH + 30 > y1) y1 = m->nodes[i].y + NH + 30; /* the bows of loops */
    }
    for (int h = 0; h < 3; h++)
        if (m->head_x[h] > COL_NONE / 2 && m->head_x[h] < x0) x0 = m->head_x[h];
    float sx0 = (x0 - 30) * z, sy0 = (y0 - 30) * z, sx1 = (x1 + 30) * z - size.x, sy1 = (y1 + 30) * z - size.y;
    if (m->center && cur >= 0) { /* ensureVisible(current, 80, 60): only as far as needed */
        float nx = m->nodes[cur].x * z, ny = m->nodes[cur].y * z;
        if (nx - 80 < m->scroll_x) m->scroll_x = nx - 80;
        if (nx + NW * z + 80 > m->scroll_x + size.x) m->scroll_x = nx + NW * z + 80 - size.x;
        if (ny - 60 < m->scroll_y) m->scroll_y = ny - 60;
        if (ny + NH * z + 60 > m->scroll_y + size.y) m->scroll_y = ny + NH * z + 60 - size.y;
    }
    m->center = 0;
    if (m->scroll_x > sx1) m->scroll_x = sx1;
    if (m->scroll_x < sx0) m->scroll_x = sx0;
    if (m->scroll_y > sy1) m->scroll_y = sy1;
    if (m->scroll_y < sy0) m->scroll_y = sy0;
#define SX(px) (o.x - m->scroll_x + (px) * z)
#define SY(py) (o.y - m->scroll_y + (py) * z)
    ImDrawList_PushClipRect(dl, o, v2(o.x + size.x, o.y + size.y), 1);
    float fs = igGetFontSize() * 0.85f * z;
    static const char *const heads[3] = { "special / events", "unreachable", "plates" };
    static const uint32_t head_col[3] = { 0x5FB3B3, 0xB0606A, 0x9A8AD0 };
    for (int h = 0; h < 3; h++)
        if (m->head_x[h] > COL_NONE / 2)
            ImDrawList_AddText_FontPtr(dl, NULL, fs, v2(SX(m->head_x[h]), SY(-20)), rgb(head_col[h]), tr(heads[h]), NULL, 0, NULL);
    for (int i = 0; i < m->plate_link_count; i++) {
        const MapNode *a = &m->nodes[m->plate_links[i * 2]], *b = &m->nodes[m->plate_links[i * 2 + 1]];
        float mid = (a->x + NW + b->x) / 2;
        curve(dl, v2(SX(a->x + NW), SY(a->y + NH / 2)), v2(SX(mid), SY(a->y + NH / 2)), v2(SX(mid), SY(b->y + NH / 2)),
              v2(SX(b->x), SY(b->y + NH / 2)), rgb(0x7A6AB0), 1, 1);
    }
    for (int pass = 0; pass < 2; pass++) /* the highlighted ones on top */
        for (int i = 0; i < m->edge_count; i++) {
            const MapEdge *e = &m->edges[i];
            const MapNode *a = &m->nodes[e->src], *b = &m->nodes[e->dst];
            uint32_t col = 0x4B5366;
            float w = 1;
            int hi = e->src == cur || trail_edge(a->name, b->name);
            if (e->src == cur) { col = COL_ACCENT; w = 2; }
            else if (hi) { col = COL_TRAIL; w = 2; }
            if (hi != pass) continue;
            ImVec2_c p0 = v2(SX(a->x + NW), SY(a->y + NH / 2)), p3 = v2(SX(b->x), SY(b->y + NH / 2));
            if (e->back) { /* loops back: bow below the boxes */
                float bow = (a->y > b->y ? a->y : b->y) + NH + 30;
                curve(dl, p0, v2(SX(a->x + NW + 40), SY(bow)), v2(SX(b->x - 40), SY(bow)), p3, rgb(col), w * z, !hi);
            } else {
                float mid = (a->x + NW + b->x) / 2;
                curve(dl, p0, v2(SX(mid), SY(a->y + NH / 2)), v2(SX(mid), SY(b->y + NH / 2)), p3, rgb(col), w * z, 0);
            }
        }
    int under = -1;
    ImVec2_c mp = igGetMousePos();
    for (int i = 0; i < m->count; i++) {
        const MapNode *mn = &m->nodes[i];
        const Jv *node = jv_get(bf_nodes(&app.file), mn->name);
        const char *outcome = outcome_of(node), *kind = jv_str(node, "type", "");
        uint32_t fill = 0x2F3542, fg = 0xE6E6E6, border = 0x4A5263;
        float bw = 1;
        int dash = 0;
        const char *text = jv_str(node, "text", "");
        while (*text == ' ' || *text == '\n' || *text == '\t' || *text == '\r') text++;
        if (!strcmp(outcome, "death")) fill = 0x5A2A2E;
        else if (!strcmp(outcome, "victory")) fill = 0x2B4D35;
        else if (jv_truthy(jv_get(node, "image")) && !*text) fill = 0x3A3550;
        int special = !strcmp(kind, "special") || !strcmp(kind, "event");
        if (!strcmp(kind, "special")) fill = 0x24474A;
        else if (!strcmp(kind, "event")) fill = 0x4A3F22;
        if (!m->reachable[i] && !special) { border = 0xD07080; dash = 1; }
        int pending = node_to_vector(node);
        if (pending) { fill = COL_TO_VECTOR; fg = 0x000000; }
        if (on_trail(mn->name)) { border = COL_TRAIL; bw = 2; }
        if (i == cur) { fill = COL_ACCENT; fg = 0x000000; border = 0xFFFFFF; bw = 2; }
        ImVec2_c a = v2(SX(mn->x), SY(mn->y)), b = v2(SX(mn->x + NW), SY(mn->y + NH));
        ImDrawList_AddRectFilled(dl, a, b, rgb(fill), 0, 0);
        if (dash) {
            dashed(dl, a, v2(b.x, a.y), rgb(border), bw, 4, 3);
            dashed(dl, v2(b.x, a.y), b, rgb(border), bw, 4, 3);
            dashed(dl, b, v2(a.x, b.y), rgb(border), bw, 4, 3);
            dashed(dl, v2(a.x, b.y), a, rgb(border), bw, 4, 3);
        } else {
            ImDrawList_AddRect(dl, a, b, rgb(border), 0, bw, 0);
        }
        char label[100]; /* elided to the box: "glosario" -> "glos…" */
        snprintf(label, sizeof(label), "%s", mn->name);
        ImFont *font = igGetFont();
        while (strlen(label) > 1 && ImFont_CalcTextSizeA(font, fs, 1e9f, 0, label, NULL, NULL).x > (NW - 4) * z) {
            size_t n = strlen(label);
            if (n > 3 && !strcmp(label + n - 3, "…")) n -= 3;
            while (n > 1 && ((unsigned char)label[n - 1] & 0xC0) == 0x80) n--;
            label[n - 1] = '\0';
            strcat(label, "…");
        }
        ImVec2_c ts = ImFont_CalcTextSizeA(font, fs, 1e9f, 0, label, NULL, NULL);
        ImVec2_c tp = v2((a.x + b.x - ts.x) / 2, (a.y + b.y - ts.y) / 2);
        ImDrawList_AddText_FontPtr(dl, NULL, fs, tp, rgb(fg), label, NULL, 0, NULL);
        if (pending) ImDrawList_AddText_FontPtr(dl, NULL, fs, v2(tp.x + 1, tp.y), rgb(fg), label, NULL, 0, NULL); /* bold */
        if (hovered && mp.x >= a.x && mp.x < b.x && mp.y >= a.y && mp.y < b.y) under = i;
    }
    ImDrawList_PopClipRect(dl);
#undef SX
#undef SY
    if (under >= 0 && hovered) { /* the tooltip: its heading, lists and the start of its text */
        const Jv *node = jv_get(bf_nodes(&app.file), m->nodes[under].name);
        igBeginTooltip();
        if (!strcmp(jv_str(node, "type", ""), "special")) igText("◆ %s", jv_str(node, "title", m->nodes[under].name));
        else igText("§ %s", m->nodes[under].name);
        static const char *const keys[2] = { "unlocked_by", "replaces" }, *const what[2] = { "unlocked by", "replaces" };
        for (int k = 0; k < 2; k++) {
            char list[1024];
            item_names(jv_get(node, keys[k]), list, sizeof(list));
            if (*list) igText("%s: %s", tr(what[k]), list);
        }
        if (node_to_vector(node)) igTextUnformatted(tr("picture not converted to vector yet"), NULL);
        char text[200];
        const char *t = jv_str(node, "text", "");
        size_t n = 0;
        for (; *t && n < 160; t++) text[n++] = *t == '\n' ? ' ' : *t;
        while (n && ((unsigned char)text[n - 1] & 0xC0) == 0x80 && n < 160) n--; /* not in the middle of a letter */
        text[n] = '\0';
        igPushTextWrapPos(igGetFontSize() * 25);
        igTextUnformatted(n ? text : tr("(no text)"), NULL);
        igPopTextWrapPos();
        igEndTooltip();
    }
    if (hovered && igIsMouseReleased_Nil(ImGuiMouseButton_Left) && under >= 0 &&
        fabsf(igGetMouseDragDelta(ImGuiMouseButton_Left, 0).x) + fabsf(igGetMouseDragDelta(ImGuiMouseButton_Left, 0).y) < 3) {
        char name[96];
        snprintf(name, sizeof(name), "%s", m->nodes[under].name);
        goto_node(name, 1);
    }
    if (hovered && igIsMouseClicked_Bool(ImGuiMouseButton_Right, 0)) {
        snprintf(m->menu_node, sizeof(m->menu_node), "%s", under >= 0 ? m->nodes[under].name : "");
        igOpenPopup_Str("mapmenu", 0);
    }
    node_menu();
    igEndChild();
}
