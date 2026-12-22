/*
 * cJSON.c - A small JSON reader and writer with the cJSON API (see cJSON.h)
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "cJSON.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Items                                                               */
/* ------------------------------------------------------------------ */

static cJSON *mk(int type)
{
    cJSON *it = (cJSON *)calloc(1, sizeof(cJSON));
    if (it != NULL) it->type = type;
    return it;
}

void cJSON_Delete(cJSON *item)
{
    cJSON *next;

    while (item != NULL) {
        next = item->next;
        cJSON_Delete(item->child);
        free(item->valuestring);
        free(item->string);
        free(item);
        item = next;
    }
}

static int is(const cJSON *item, int type)
{
    return item != NULL && (item->type & type) != 0;
}

cJSON_bool cJSON_IsTrue(const cJSON *item)   { return is(item, cJSON_True); }
cJSON_bool cJSON_IsBool(const cJSON *item)   { return is(item, cJSON_True | cJSON_False); }
cJSON_bool cJSON_IsNumber(const cJSON *item) { return is(item, cJSON_Number); }
cJSON_bool cJSON_IsString(const cJSON *item) { return is(item, cJSON_String); }
cJSON_bool cJSON_IsArray(const cJSON *item)  { return is(item, cJSON_Array); }
cJSON_bool cJSON_IsObject(const cJSON *item) { return is(item, cJSON_Object); }

cJSON *cJSON_CreateArray(void)  { return mk(cJSON_Array); }
cJSON *cJSON_CreateObject(void) { return mk(cJSON_Object); }

/* A new item of type with a copy of s as its valuestring. */
static cJSON *mks(int type, const char *s, size_t n)
{
    cJSON *it = mk(type);

    if (it == NULL) return NULL;
    it->valuestring = (char *)malloc(n + 1);
    if (it->valuestring == NULL) {
        free(it);
        return NULL;
    }
    memcpy(it->valuestring, s, n);
    it->valuestring[n] = '\0';
    return it;
}

cJSON *cJSON_TakeString(char *s)
{
    cJSON *it = s != NULL ? mk(cJSON_String) : NULL;

    if (it == NULL) free(s);
    else it->valuestring = s;
    return it;
}

cJSON *cJSON_CreateString(const char *string)
{
    return mks(cJSON_String, string, strlen(string));
}

/* ------------------------------------------------------------------ */
/* Lookup and editing                                                  */
/* ------------------------------------------------------------------ */

/* The link pointing at item in parent's list (item NULL: the end link). */
static cJSON **slot(cJSON *parent, const cJSON *item)
{
    cJSON **pp;

    if (parent == NULL) return NULL;
    for (pp = &parent->child; *pp != item; pp = &(*pp)->next) {
        if (*pp == NULL) return NULL;
    }
    return pp;
}

int cJSON_GetArraySize(const cJSON *array)
{
    const cJSON *c;
    int n = 0;

    cJSON_ArrayForEach(c, array) n++;
    return n;
}

cJSON *cJSON_GetArrayItem(const cJSON *array, int index)
{
    cJSON *c;

    if (index < 0) return NULL;
    cJSON_ArrayForEach(c, array) {
        if (index-- == 0) break;
    }
    return c;
}

cJSON *cJSON_GetObjectItem(const cJSON *object, const char *name)
{
    cJSON *c;

    cJSON_ArrayForEach(c, object) {
        if (c->string != NULL && strcmp(name, c->string) == 0) break;
    }
    return c;
}

cJSON_bool cJSON_AddItemToArray(cJSON *array, cJSON *item)
{
    cJSON **pp = slot(array, NULL);

    if (pp == NULL || item == NULL || item == array) return 0;
    *pp = item;
    return 1;
}

/* Give item a copy of name. */
static int name_it(cJSON *item, const char *name)
{
    char *s;

    if (item == NULL || name == NULL || (s = util_strdup(name)) == NULL) return 0;
    free(item->string);
    item->string = s;
    return 1;
}

cJSON_bool cJSON_AddItemToObject(cJSON *object, const char *name, cJSON *item)
{
    return name_it(item, name) && cJSON_AddItemToArray(object, item);
}

cJSON *cJSON_DetachItemViaPointer(cJSON *parent, cJSON *item)
{
    cJSON **pp = item != NULL ? slot(parent, item) : NULL;

    if (pp == NULL) return NULL;
    *pp = item->next;
    item->next = NULL;
    return item;
}

cJSON *cJSON_DetachItemFromObject(cJSON *object, const char *name)
{
    return cJSON_DetachItemViaPointer(object, cJSON_GetObjectItem(object, name));
}

cJSON_bool cJSON_ReplaceItemViaPointer(cJSON *parent, cJSON *old, cJSON *newitem)
{
    cJSON **pp = old != NULL ? slot(parent, old) : NULL;

    if (pp == NULL || newitem == NULL) return 0;
    if (newitem != old) {
        newitem->next = old->next;
        *pp = newitem;
        old->next = NULL;
        cJSON_Delete(old);
    }
    return 1;
}

cJSON_bool cJSON_SetItemInObject(cJSON *object, const char *name, cJSON *item)
{
    cJSON *old = cJSON_GetObjectItem(object, name);     /* first: name may be freed */

    return name_it(item, name)
        && (old != NULL ? cJSON_ReplaceItemViaPointer(object, old, item)
                        : cJSON_AddItemToArray(object, item));
}

/* Add a new item under name; NULL (and item freed) on failure. */
static cJSON *add(cJSON *object, const char *name, cJSON *item)
{
    if (cJSON_AddItemToObject(object, name, item)) return item;
    cJSON_Delete(item);
    return NULL;
}

cJSON *cJSON_AddTrueToObject(cJSON *object, const char *name)
{
    return add(object, name, mk(cJSON_True));
}

cJSON *cJSON_AddBoolToObject(cJSON *object, const char *name, cJSON_bool boolean)
{
    return add(object, name, mk(boolean ? cJSON_True : cJSON_False));
}

cJSON *cJSON_AddNumberToObject(cJSON *object, const char *name, double number)
{
    char buf[24];
    cJSON *it;

    snprintf(buf, sizeof(buf), "%ld", (long)number);
    it = mks(cJSON_Number, buf, strlen(buf));
    return add(object, name, it);
}

cJSON *cJSON_AddStringToObject(cJSON *object, const char *name, const char *string)
{
    return add(object, name, cJSON_CreateString(string));
}

cJSON *cJSON_AddObjectToObject(cJSON *object, const char *name)
{
    return add(object, name, mk(cJSON_Object));
}

/* ------------------------------------------------------------------ */
/* Parsing                                                             */
/* ------------------------------------------------------------------ */

typedef struct {
    const unsigned char *p;     /* next byte */
    const unsigned char *end;
    int depth;
} parser_t;

#define IS_DIGIT(c) ((c) >= '0' && (c) <= '9')

/* The byte at ps->p, or -1 at the end. */
static int at(const parser_t *ps)
{
    return ps->p < ps->end ? *ps->p : -1;
}

/* The same after any whitespace: every byte up to the space, as in cJSON. */
static int next(parser_t *ps)
{
    while (ps->p < ps->end && *ps->p <= ' ') ps->p++;
    return at(ps);
}

/* Four hex digits; an invalid digit makes it 0 (as cJSON does). */
static unsigned long hex4(const unsigned char *s)
{
    unsigned long h = 0;
    int i;
    unsigned c;

    for (i = 0; i < 4; i++) {
        c = s[i];
        if (IS_DIGIT(c)) c -= '0';
        else if ((c | 32) >= 'a' && (c | 32) <= 'f') c = (c | 32) - 'a' + 10;
        else return 0;
        h = (h << 4) | c;
    }
    return h;
}

/* The quoted string that starts at ps->p; malloc'd, or NULL. */
static char *pstr(parser_t *ps)
{
    static const char KEYS[] = "bfnrt\"\\/";
    const unsigned char *q = ps->p + 1;
    const unsigned char *s;
    unsigned char *out;
    unsigned char *o;
    const char *e;
    unsigned long cp;
    unsigned long lo;
    int n;
    int k;

    while (q < ps->end && *q != '"') {
        if (*q == '\\' && ++q >= ps->end) return NULL;
        q++;
    }
    if (q >= ps->end) return NULL;
    out = (unsigned char *)malloc((size_t)(q - ps->p));
    if (out == NULL) return NULL;
    o = out;
    for (s = ps->p + 1; s < q; ) {
        if (*s != '\\') {
            *o++ = *s++;
            continue;
        }
        if (s[1] != '\0' && (e = strchr(KEYS, s[1])) != NULL) {
            *o++ = "\b\f\n\r\t\"\\/"[e - KEYS];
        } else if (s[1] == 'u' && q - s >= 6) {
            cp = hex4(s + 2);
            if (cp >= 0xDC00 && cp <= 0xDFFF) goto fail;
            if (cp >= 0xD800 && cp <= 0xDBFF) {
                if (q - s < 12 || s[6] != '\\' || s[7] != 'u') goto fail;
                lo = hex4(s + 8);
                if (lo < 0xDC00 || lo > 0xDFFF) goto fail;
                cp = 0x10000 + (((cp & 0x3FF) << 10) | (lo & 0x3FF));
                s += 6;
            }
            n = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
            for (k = n - 1; k > 0; k--) {
                o[k] = (unsigned char)(0x80 | (cp & 0x3F));
                cp >>= 6;
            }
            o[0] = (unsigned char)(n == 1 ? cp : ((0xF00 >> n) & 0xF0) | cp);
            o += n;
            s += 4;
        } else {
            goto fail;
        }
        s += 2;
    }
    *o = '\0';
    ps->p = q + 1;
    return (char *)out;
fail:
    free(out);
    return NULL;
}

/* Skip digits at ps->p; 0 if there are none. */
static int digits(parser_t *ps)
{
    const unsigned char *start = ps->p;

    while (IS_DIGIT(at(ps))) ps->p++;
    return ps->p > start;
}

/* A number at ps->p (JSON grammar), kept as its text. */
static cJSON *pnum(parser_t *ps)
{
    const unsigned char *start = ps->p;

    if (at(ps) == '-') ps->p++;
    if (at(ps) == '0') {
        ps->p++;
    } else if (!digits(ps)) {
        return NULL;
    }
    if (at(ps) == '.') {
        ps->p++;
        if (!digits(ps)) return NULL;
    }
    if (at(ps) == 'e' || at(ps) == 'E') {
        ps->p++;
        if (at(ps) == '+' || at(ps) == '-') ps->p++;
        if (!digits(ps)) return NULL;
    }
    return mks(cJSON_Number, (const char *)start, (size_t)(ps->p - start));
}

static cJSON *pvalue(parser_t *ps)
{
    static const char *const LIT[] = { "false", "true", "null" };
    cJSON *it = NULL;
    cJSON **tail;
    cJSON *c;
    char *name;
    size_t n;
    int i;
    int k = next(ps);
    int close = k + 2;          /* ']' or '}' */

    for (i = 0; i < 3; i++) {
        n = strlen(LIT[i]);
        if ((size_t)(ps->end - ps->p) >= n && memcmp(ps->p, LIT[i], n) == 0) {
            ps->p += n;
            return mk(1 << i);
        }
    }
    if (k == '"') return cJSON_TakeString(pstr(ps));
    if (k != '[' && k != '{') return pnum(ps);

    if (ps->depth >= CJSON_NESTING_LIMIT) return NULL;
    it = mk(close == '}' ? cJSON_Object : cJSON_Array);
    if (it == NULL) return NULL;
    ps->depth++;
    tail = &it->child;
    do {
        ps->p++;                                /* '[', '{' or ',' */
        k = next(ps);
        if (k == close && it->child == NULL) break;
        name = NULL;
        if (close == '}') {
            if (k != '"' || (name = pstr(ps)) == NULL) goto fail;
            if (next(ps) != ':') goto fail_name;
            ps->p++;
        }
        c = pvalue(ps);
        if (c == NULL) goto fail_name;
        c->string = name;
        *tail = c;
        tail = &c->next;
        k = next(ps);
    } while (k == ',');
    if (k != close) goto fail;
    ps->p++;
    ps->depth--;
    return it;
fail_name:
    free(name);
fail:
    cJSON_Delete(it);
    return NULL;
}

cJSON *cJSON_ParseWithLength(const char *value, size_t length)
{
    parser_t ps;

    if (value == NULL) return NULL;
    ps.p = (const unsigned char *)value;
    ps.end = ps.p + length;
    ps.depth = 0;
    if (length >= 3 && memcmp(value, "\357\273\277", 3) == 0) ps.p += 3;   /* BOM */
    return pvalue(&ps);
}

cJSON *cJSON_Parse(const char *value)
{
    return value != NULL ? cJSON_ParseWithLength(value, strlen(value)) : NULL;
}

/* ------------------------------------------------------------------ */
/* Printing                                                            */
/* ------------------------------------------------------------------ */

/* Strings escape '"', '\\' and control characters, as cJSON does. */
static void print_str(strbuf_t *sb, const char *str)
{
    static const char ESC[] = "\\\"\b\f\n\r\t";
    const char *s = str != NULL ? str : "";
    const char *e;
    size_t n;

    strbuf_appends(sb, "\"");
    for (;;) {
        for (n = 0; (unsigned char)s[n] >= ' ' && s[n] != '"' && s[n] != '\\'; n++) {
        }
        strbuf_append(sb, s, n);
        s += n;
        if (*s == '\0') break;
        e = strchr(ESC, *s);
        strbuf_appendf(sb, e != NULL ? "\\%c" : "\\u%04x",
                       e != NULL ? "\\\"bfnrt"[e - ESC] : *s);
        s++;
    }
    strbuf_appends(sb, "\"");
}

static void print_value(strbuf_t *sb, const cJSON *it)
{
    const cJSON *c;
    int obj = it->type == cJSON_Object;

    if (it->type == cJSON_String) {
        print_str(sb, it->valuestring);
    } else if (obj || it->type == cJSON_Array) {
        strbuf_appends(sb, obj ? "{" : "[");
        for (c = it->child; c != NULL; c = c->next) {
            if (c != it->child) strbuf_appends(sb, ",");
            if (obj) {
                print_str(sb, c->string);
                strbuf_appends(sb, ":");
            }
            print_value(sb, c);
        }
        strbuf_appends(sb, obj ? "}" : "]");
    } else {
        strbuf_appends(sb, it->type == cJSON_Number ? it->valuestring
                       : it->type == cJSON_True ? "true"
                       : it->type == cJSON_False ? "false" : "null");
    }
}

char *cJSON_PrintUnformatted(const cJSON *item)
{
    strbuf_t sb;
    char *p;

    if (item == NULL) return NULL;
    strbuf_init(&sb);
    print_value(&sb, item);
    if (sb.oom) {
        strbuf_free(&sb);
        return NULL;
    }
    p = (char *)realloc(sb.data, sb.len + 1);   /* give back the growth slack */
    return p != NULL ? p : sb.data;
}
