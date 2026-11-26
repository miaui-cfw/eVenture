/**
 * @file jdoc.c
 * @brief The creator's editable JSON (jdoc.h): a parser, Python's json.dumps() output, and
 *        the edits the creator makes.
 */
#include "jdoc.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* values                                                               */
/* ------------------------------------------------------------------ */

/** @brief strdup() (not in C11). */
static char *dup(const char *s) {
    size_t n = strlen(s) + 1;
    char *d = malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

Jv *jv_new(JvType type) {
    Jv *v = calloc(1, sizeof(Jv));
    if (v) v->type = type;
    return v;
}

Jv *jv_string(const char *s) {
    Jv *v = jv_new(JV_STRING);
    if (v) v->str = dup(s ? s : "");
    return v;
}

/**
 * @brief Python's repr() of a float: the shortest digits that read back the same, in fixed
 *        notation for exponents -4..15 (with ".0" when whole), else as 1.5e+16.
 * @param d   The number.
 * @param out At least 32 bytes.
 */
static void float_repr(double d, char *out) {
    if (d == 0) { strcpy(out, signbit(d) ? "-0.0" : "0.0"); return; }
    char sci[40];
    for (int p = 0; p < 17; p++) {
        snprintf(sci, sizeof(sci), "%.*e", p, d);
        if (strtod(sci, NULL) == d) break;
    }
    /* sci = [-]D[.DDD]e[+-]XX */
    char digits[24] = "";
    int nd = 0, neg = sci[0] == '-';
    const char *p = sci + neg;
    for (; *p && *p != 'e'; p++)
        if (*p != '.') digits[nd++] = *p;
    digits[nd] = '\0';
    int exp = atoi(p + 1);
    char *o = out;
    if (neg) *o++ = '-';
    if (exp >= -4 && exp < 16) {
        if (exp < 0) {
            o += sprintf(o, "0.");
            for (int i = -1; i > exp; i--) *o++ = '0';
            o += sprintf(o, "%s", digits);
        } else {
            for (int i = 0; i <= exp; i++) *o++ = i < nd ? digits[i] : '0';
            *o++ = '.';
            if (nd > exp + 1) o += sprintf(o, "%s", digits + exp + 1);
            else *o++ = '0';
            *o = '\0';
        }
    } else {
        *o++ = digits[0];
        if (nd > 1) { *o++ = '.'; o += sprintf(o, "%s", digits + 1); }
        sprintf(o, "e%c%02d", exp < 0 ? '-' : '+', exp < 0 ? -exp : exp);
    }
}

Jv *jv_number(double d, int integer) {
    Jv *v = jv_new(JV_NUMBER);
    if (!v) return NULL;
    char buf[40];
    if (integer) snprintf(buf, sizeof(buf), "%.0f", d);
    else float_repr(d, buf);
    v->str = dup(buf);
    return v;
}

void jv_free(Jv *v) {
    if (!v) return;
    for (int i = 0; i < v->count; i++) {
        jv_free(v->items[i]);
        if (v->keys) free(v->keys[i]);
    }
    free(v->items);
    free(v->keys);
    free(v->str);
    free(v);
}

/** @brief Room for one more item (and key). @return 0 when out of memory. */
static int grow(Jv *v) {
    if (v->count < v->cap) return 1;
    int cap = v->cap ? v->cap * 2 : 8;
    Jv **items = realloc(v->items, (size_t)cap * sizeof(Jv *));
    if (!items) return 0;
    v->items = items;
    if (v->type == JV_OBJECT) {
        char **keys = realloc(v->keys, (size_t)cap * sizeof(char *));
        if (!keys) return 0;
        v->keys = keys;
    }
    v->cap = cap;
    return 1;
}

Jv *jv_copy(const Jv *v) {
    if (!v) return NULL;
    Jv *c = jv_new(v->type);
    if (!c) return NULL;
    if (v->str) c->str = dup(v->str);
    for (int i = 0; i < v->count; i++) {
        if (!grow(c)) break;
        c->items[c->count] = jv_copy(v->items[i]);
        if (v->type == JV_OBJECT) c->keys[c->count] = dup(v->keys[i]);
        c->count++;
    }
    return c;
}

int jv_equal(const Jv *a, const Jv *b) {
    if (!a || !b) return a == b;
    if (a->type != b->type || a->count != b->count) return 0;
    if (a->str || b->str) {
        if (!a->str || !b->str || strcmp(a->str, b->str)) return 0;
    }
    for (int i = 0; i < a->count; i++) {
        if (a->type == JV_OBJECT && strcmp(a->keys[i], b->keys[i])) return 0;
        if (!jv_equal(a->items[i], b->items[i])) return 0;
    }
    return 1;
}

int jv_truthy(const Jv *v) {
    if (!v) return 0;
    switch (v->type) {
    case JV_NULL: case JV_FALSE: return 0;
    case JV_TRUE: return 1;
    case JV_NUMBER: return strtod(v->str, NULL) != 0;
    case JV_STRING: return v->str[0] != '\0';
    default: return v->count > 0;
    }
}

/* ------------------------------------------------------------------ */
/* objects and arrays                                                   */
/* ------------------------------------------------------------------ */

/** @brief Index of a key in an object, or -1. */
static int key_index(const Jv *obj, const char *key) {
    if (!obj || obj->type != JV_OBJECT) return -1;
    for (int i = obj->count - 1; i >= 0; i--) /* the last one wins, as json.loads */
        if (!strcmp(obj->keys[i], key)) return i;
    return -1;
}

Jv *jv_get(const Jv *obj, const char *key) {
    int i = key_index(obj, key);
    return i < 0 ? NULL : obj->items[i];
}

const char *jv_str(const Jv *obj, const char *key, const char *fallback) {
    const Jv *v = jv_get(obj, key);
    return v && v->type == JV_STRING ? v->str : fallback;
}

void jv_set(Jv *obj, const char *key, Jv *value) {
    if (!obj || obj->type != JV_OBJECT || !value) { jv_free(value); return; }
    int i = key_index(obj, key);
    if (i >= 0) {
        jv_free(obj->items[i]);
        obj->items[i] = value;
        return;
    }
    if (!grow(obj)) { jv_free(value); return; }
    obj->keys[obj->count] = dup(key);
    obj->items[obj->count++] = value;
}

void jv_set_str(Jv *obj, const char *key, const char *s) { jv_set(obj, key, jv_string(s)); }

void jv_del(Jv *obj, const char *key) {
    int i = key_index(obj, key);
    if (i < 0) return;
    jv_free(obj->items[i]);
    free(obj->keys[i]);
    memmove(obj->items + i, obj->items + i + 1, (size_t)(obj->count - i - 1) * sizeof(Jv *));
    memmove(obj->keys + i, obj->keys + i + 1, (size_t)(obj->count - i - 1) * sizeof(char *));
    obj->count--;
}

void jv_insert_first(Jv *obj, const char *key, Jv *value) {
    if (!obj || obj->type != JV_OBJECT || !value) { jv_free(value); return; }
    jv_del(obj, key);
    if (!grow(obj)) { jv_free(value); return; }
    memmove(obj->items + 1, obj->items, (size_t)obj->count * sizeof(Jv *));
    memmove(obj->keys + 1, obj->keys, (size_t)obj->count * sizeof(char *));
    obj->items[0] = value;
    obj->keys[0] = dup(key);
    obj->count++;
}

void jv_push(Jv *arr, Jv *value) {
    if (!arr || arr->type != JV_ARRAY || !value || !grow(arr)) { jv_free(value); return; }
    arr->items[arr->count++] = value;
}

void jv_remove(Jv *arr, int i) {
    if (!arr || i < 0 || i >= arr->count) return;
    jv_free(arr->items[i]);
    if (arr->keys) free(arr->keys[i]);
    memmove(arr->items + i, arr->items + i + 1, (size_t)(arr->count - i - 1) * sizeof(Jv *));
    if (arr->keys) memmove(arr->keys + i, arr->keys + i + 1, (size_t)(arr->count - i - 1) * sizeof(char *));
    arr->count--;
}

void jv_clear(Jv *arr) {
    while (arr && arr->count) jv_remove(arr, arr->count - 1);
}

/* ------------------------------------------------------------------ */
/* parsing                                                              */
/* ------------------------------------------------------------------ */

typedef struct {
    const char *p;
    const char *err;
} Parser;

/** @brief Skip white space. */
static void ws(Parser *ps) {
    while (*ps->p == ' ' || *ps->p == '\t' || *ps->p == '\n' || *ps->p == '\r') ps->p++;
}

/** @brief Append a code point as UTF-8. */
static void put_utf8(char **o, unsigned cp) {
    char *q = *o;
    if (cp < 0x80) *q++ = (char)cp;
    else if (cp < 0x800) { *q++ = (char)(0xC0 | cp >> 6); *q++ = (char)(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { *q++ = (char)(0xE0 | cp >> 12); *q++ = (char)(0x80 | (cp >> 6 & 63)); *q++ = (char)(0x80 | (cp & 63)); }
    else { *q++ = (char)(0xF0 | cp >> 18); *q++ = (char)(0x80 | (cp >> 12 & 63)); *q++ = (char)(0x80 | (cp >> 6 & 63)); *q++ = (char)(0x80 | (cp & 63)); }
    *o = q;
}

/** @brief Four hex digits. @return The value, or -1. */
static int hex4(const char *p) {
    int v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i];
        v = v * 16 + (c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1000);
    }
    return v < 0 ? -1 : v;
}

/** @brief A string at ps->p (on its opening quote). @return malloc'd UTF-8, or NULL. */
static char *parse_string(Parser *ps) {
    const char *p = ps->p + 1, *start = p;
    size_t n = 0;
    while (*p && *p != '"') { /* the decoded text is never longer than the escaped one */
        if (*p == '\\' && p[1]) p++;
        p++;
        n++;
    }
    if (*p != '"') { ps->err = "unterminated string"; return NULL; }
    char *out = malloc((size_t)(p - start) + 1), *o = out;
    if (!out) { ps->err = "out of memory"; return NULL; }
    for (p = start; *p != '"'; p++) {
        if (*p != '\\') { *o++ = *p; continue; }
        p++;
        switch (*p) {
        case 'n': *o++ = '\n'; break;
        case 't': *o++ = '\t'; break;
        case 'r': *o++ = '\r'; break;
        case 'b': *o++ = '\b'; break;
        case 'f': *o++ = '\f'; break;
        case 'u': {
            int cp = hex4(p + 1);
            if (cp < 0) { free(out); ps->err = "bad \\u escape"; return NULL; }
            p += 4;
            if (cp >= 0xD800 && cp < 0xDC00 && p[1] == '\\' && p[2] == 'u') { /* a surrogate pair */
                int lo = hex4(p + 3);
                if (lo >= 0xDC00 && lo < 0xE000) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    p += 6;
                }
            }
            put_utf8(&o, (unsigned)cp);
            break;
        }
        default: *o++ = *p; break; /* \" \\ \/ */
        }
    }
    *o = '\0';
    (void)n;
    ps->p = p + 1;
    return out;
}

static Jv *parse_value(Parser *ps, int depth);

/** @brief An array or object at ps->p (on its bracket). */
static Jv *parse_container(Parser *ps, int depth) {
    int obj = *ps->p == '{';
    char close = obj ? '}' : ']';
    Jv *v = jv_new(obj ? JV_OBJECT : JV_ARRAY);
    if (!v) { ps->err = "out of memory"; return NULL; }
    ps->p++;
    ws(ps);
    if (*ps->p == close) { ps->p++; return v; }
    for (;;) {
        char *key = NULL;
        ws(ps);
        if (obj) {
            if (*ps->p != '"') { ps->err = "expected a key"; jv_free(v); return NULL; }
            if (!(key = parse_string(ps))) { jv_free(v); return NULL; }
            ws(ps);
            if (*ps->p != ':') { ps->err = "expected ':'"; free(key); jv_free(v); return NULL; }
            ps->p++;
        }
        Jv *item = parse_value(ps, depth + 1);
        if (!item) { free(key); jv_free(v); return NULL; }
        if (obj) {
            jv_set(v, key, item); /* a repeated key: the last value, at the first place (as a dict) */
            free(key);
        } else {
            jv_push(v, item);
        }
        ws(ps);
        if (*ps->p == ',') { ps->p++; continue; }
        if (*ps->p == close) { ps->p++; return v; }
        ps->err = obj ? "expected ',' or '}'" : "expected ',' or ']'";
        jv_free(v);
        return NULL;
    }
}

/** @brief Any value at ps->p. */
static Jv *parse_value(Parser *ps, int depth) {
    if (depth > 200) { ps->err = "nested too deep"; return NULL; }
    ws(ps);
    const char *p = ps->p;
    if (*p == '{' || *p == '[') return parse_container(ps, depth);
    if (*p == '"') {
        char *s = parse_string(ps);
        if (!s) return NULL;
        Jv *v = jv_new(JV_STRING);
        if (v) v->str = s; else free(s);
        return v;
    }
    if (!strncmp(p, "true", 4)) { ps->p += 4; return jv_new(JV_TRUE); }
    if (!strncmp(p, "false", 5)) { ps->p += 5; return jv_new(JV_FALSE); }
    if (!strncmp(p, "null", 4)) { ps->p += 4; return jv_new(JV_NULL); }
    if (*p == '-' || (*p >= '0' && *p <= '9')) {
        char *end;
        double d = strtod(p, &end);
        if (end == p) { ps->err = "bad number"; return NULL; }
        int integer = 1;
        for (const char *q = p; q < end; q++) integer &= *q != '.' && *q != 'e' && *q != 'E';
        Jv *v;
        if (integer) { /* Python ints keep every digit */
            v = jv_new(JV_NUMBER);
            if (v && (v->str = malloc((size_t)(end - p) + 1))) {
                memcpy(v->str, p, (size_t)(end - p));
                v->str[end - p] = '\0';
            }
        } else {
            v = jv_number(d, 0);
        }
        ps->p = end;
        return v;
    }
    ps->err = "unexpected character";
    return NULL;
}

Jv *jv_parse(const char *text, char *err, size_t err_size) {
    Parser ps = { text, NULL };
    if (!strncmp(ps.p, "\xEF\xBB\xBF", 3)) ps.p += 3; /* a BOM */
    Jv *v = parse_value(&ps, 0);
    if (v) {
        ws(&ps);
        if (*ps.p) { ps.err = "extra data after the value"; jv_free(v); v = NULL; }
    }
    if (!v && err) {
        int line = 1;
        for (const char *q = text; q < ps.p; q++) line += *q == '\n';
        snprintf(err, err_size, "%s (line %d)", ps.err ? ps.err : "invalid JSON", line);
    }
    return v;
}

/* ------------------------------------------------------------------ */
/* writing (json.dumps(ensure_ascii=False, indent=...))                 */
/* ------------------------------------------------------------------ */

typedef struct {
    char  *s;
    size_t n, cap;
} Buf;

/** @brief Append bytes. */
static void put(Buf *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap * 2 : 4096;
        while (cap < b->n + n + 1) cap *= 2;
        char *s2 = realloc(b->s, cap);
        if (!s2) return;
        b->s = s2;
        b->cap = cap;
    }
    memcpy(b->s + b->n, s, n);
    b->n += n;
    b->s[b->n] = '\0';
}

/** @brief Append a C string. */
static void puts_(Buf *b, const char *s) { put(b, s, strlen(s)); }

/** @brief A JSON string as json.dumps(ensure_ascii=False) escapes it. */
static void put_string(Buf *b, const char *s) {
    put(b, "\"", 1);
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        char esc[8];
        switch (*p) {
        case '"': puts_(b, "\\\""); break;
        case '\\': puts_(b, "\\\\"); break;
        case '\n': puts_(b, "\\n"); break;
        case '\r': puts_(b, "\\r"); break;
        case '\t': puts_(b, "\\t"); break;
        case '\b': puts_(b, "\\b"); break;
        case '\f': puts_(b, "\\f"); break;
        default:
            if (*p < 0x20) { snprintf(esc, sizeof(esc), "\\u%04x", *p); puts_(b, esc); }
            else put(b, (const char *)p, 1);
        }
    }
    put(b, "\"", 1);
}

/** @brief A newline and the indentation of a level (indent > 0). */
static void newline(Buf *b, int indent, int level) {
    put(b, "\n", 1);
    for (int i = 0; i < indent * level; i++) put(b, " ", 1);
}

/** @brief One value. */
static void dump(Buf *b, const Jv *v, int indent, int level) {
    switch (v->type) {
    case JV_NULL: puts_(b, "null"); return;
    case JV_TRUE: puts_(b, "true"); return;
    case JV_FALSE: puts_(b, "false"); return;
    case JV_NUMBER: puts_(b, v->str); return;
    case JV_STRING: put_string(b, v->str); return;
    default: break;
    }
    int obj = v->type == JV_OBJECT;
    if (!v->count) { puts_(b, obj ? "{}" : "[]"); return; }
    put(b, obj ? "{" : "[", 1);
    for (int i = 0; i < v->count; i++) {
        if (i) puts_(b, indent ? "," : ", ");
        if (indent) newline(b, indent, level + 1);
        if (obj) { put_string(b, v->keys[i]); puts_(b, ": "); }
        dump(b, v->items[i], indent, level + 1);
    }
    if (indent) newline(b, indent, level);
    put(b, obj ? "}" : "]", 1);
}

char *jv_dump(const Jv *v, int indent) {
    Buf b = { NULL, 0, 0 };
    put(&b, "", 0);
    if (v) dump(&b, v, indent, 0);
    return b.s;
}
