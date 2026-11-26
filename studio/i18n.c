/**
 * @file i18n.c
 * @brief The interface language (i18n.h).
 */
#include "i18n.h"

#include "platform.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/** English -> Spanish. */
static const struct { const char *en, *es; } spanish[] = {
#include "i18n_es.inc"
};

static int use_es;

void i18n_init(void) { use_es = !strcmp(plat_ui_language(), "es"); }

const char *i18n_lang(void) { return use_es ? "es" : "en"; }

const char *tr(const char *en) {
    if (!use_es) return en;
    for (size_t i = 0; i < sizeof(spanish) / sizeof(spanish[0]); i++)
        if (!strcmp(spanish[i].en, en)) return spanish[i].es;
    return en;
}

const char *trf(const char *en, ...) {
    static char ring[8][2048];
    static int next;
    char *out = ring[next++ & 7];
    const char *fmt = tr(en);
    size_t n = 0;
    for (const char *p = fmt; *p && n + 1 < sizeof(ring[0]);) {
        const char *close = *p == '{' ? strchr(p, '}') : NULL;
        if (!close) { out[n++] = *p++; continue; }
        const char *value = NULL;
        va_list ap;
        va_start(ap, en);
        for (const char *key; (key = va_arg(ap, const char *));) { /* name, value, name, value..., NULL */
            const char *v = va_arg(ap, const char *);
            if (strlen(key) == (size_t)(close - p - 1) && !strncmp(key, p + 1, (size_t)(close - p - 1))) value = v;
        }
        va_end(ap);
        if (!value) { out[n++] = *p++; continue; }
        n += (size_t)snprintf(out + n, sizeof(ring[0]) - n, "%s", value);
        if (n >= sizeof(ring[0])) n = sizeof(ring[0]) - 1;
        p = close + 1;
    }
    out[n] = '\0';
    return out;
}
