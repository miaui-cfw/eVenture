/**
 * @file jdoc.h
 * @brief An editable JSON document for the creator: a book is read, edited in place and
 *        written back exactly as Python's json.dumps(book, ensure_ascii=False, indent=2)
 *        writes it (the converter's and the Python creator's format), keys in their order.
 *
 * Objects keep their members in order: setting a key that exists keeps its place, a new key
 * goes last (Python dict semantics). Numbers keep their spelling as Python would write them
 * (ints as written, floats in repr() form).
 */
#ifndef STUDIO_JDOC_H
#define STUDIO_JDOC_H

#include <stddef.h>

typedef enum { JV_NULL, JV_FALSE, JV_TRUE, JV_NUMBER, JV_STRING, JV_ARRAY, JV_OBJECT } JvType;

/** A value. Arrays and objects own their items (an object's keys are parallel to them). */
typedef struct Jv {
    JvType      type;
    char       *str;    /**< JV_STRING: UTF-8; JV_NUMBER: its text. */
    struct Jv **items;  /**< JV_ARRAY / JV_OBJECT: the values. */
    char      **keys;   /**< JV_OBJECT: the member names. */
    int         count, cap;
} Jv;

/* reading and writing */
Jv *jv_parse(const char *text, char *err, size_t err_size);
char *jv_dump(const Jv *v, int indent);   /**< malloc'd text: indent 2 as json.dumps(indent=2), 0 = compact (", ", ": "). */
void jv_free(Jv *v);
Jv *jv_copy(const Jv *v);
int jv_equal(const Jv *a, const Jv *b);

/* making values */
Jv *jv_new(JvType type);
Jv *jv_string(const char *s);
Jv *jv_number(double d, int integer);

/* objects */
Jv *jv_get(const Jv *obj, const char *key);
const char *jv_str(const Jv *obj, const char *key, const char *fallback);
void jv_set(Jv *obj, const char *key, Jv *value);       /**< Takes value; an existing key keeps its place. */
void jv_set_str(Jv *obj, const char *key, const char *s);
void jv_del(Jv *obj, const char *key);
void jv_insert_first(Jv *obj, const char *key, Jv *value); /**< Takes value; any old one of that key goes. */

/* arrays */
void jv_push(Jv *arr, Jv *value);                      /**< Takes value. */
void jv_remove(Jv *arr, int i);
void jv_clear(Jv *arr);

/** @brief Python truthiness: false for null, false, 0, "", [] and {}. */
int jv_truthy(const Jv *v);

#endif /* STUDIO_JDOC_H */
