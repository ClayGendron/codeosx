/*
 * cJSON.c - A small JSON reader and writer with the cJSON API (see cJSON.h)
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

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

static cJSON *get(const cJSON *object, const char *name, int any_case)
{
    cJSON *c;

    if (name == NULL) return NULL;
    cJSON_ArrayForEach(c, object) {
        if (c->string != NULL
            && (any_case ? strcasecmp(name, c->string) : strcmp(name, c->string)) == 0) {
            break;
        }
    }
    return c;
}

cJSON *cJSON_GetObjectItem(const cJSON *object, const char *name)
{
    return get(object, name, 1);
}

cJSON *cJSON_GetObjectItemCaseSensitive(const cJSON *object, const char *name)
{
    return get(object, name, 0);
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

    if (item == NULL || name == NULL || (s = strdup(name)) == NULL) return 0;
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
    return cJSON_DetachItemViaPointer(object, get(object, name, 1));
}

cJSON *cJSON_DetachItemFromObjectCaseSensitive(cJSON *object, const char *name)
{
    return cJSON_DetachItemViaPointer(object, get(object, name, 0));
}

void cJSON_DeleteItemFromObjectCaseSensitive(cJSON *object, const char *name)
{
    cJSON_Delete(cJSON_DetachItemFromObjectCaseSensitive(object, name));
}

static int replace(cJSON *parent, cJSON *old, cJSON *newitem)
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

cJSON_bool cJSON_ReplaceItemInArray(cJSON *array, int which, cJSON *newitem)
{
    return replace(array, cJSON_GetArrayItem(array, which), newitem);
}

cJSON_bool cJSON_ReplaceItemInObjectCaseSensitive(cJSON *object, const char *name,
                                                  cJSON *newitem)
{
    return name_it(newitem, name) && replace(object, get(object, name, 0), newitem);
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

cJSON *cJSON_AddArrayToObject(cJSON *object, const char *name)
{
    return add(object, name, mk(cJSON_Array));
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

/* Whitespace is every byte up to the space, as in cJSON. */
static void ws(parser_t *ps)
{
    while (ps->p < ps->end && *ps->p <= ' ') ps->p++;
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

/* A quoted string at ps->p (which is '"'); malloc'd, or NULL. */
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

    if (ps->p >= ps->end || *ps->p != '"') return NULL;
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

    while (ps->p < ps->end && IS_DIGIT(*ps->p)) ps->p++;
    return ps->p > start;
}

/* A number at ps->p (JSON grammar), kept as its text. */
static cJSON *pnum(parser_t *ps)
{
    const unsigned char *start = ps->p;

    if (*ps->p == '-') ps->p++;
    if (ps->p < ps->end && *ps->p == '0') {
        ps->p++;
    } else if (!digits(ps)) {
        return NULL;
    }
    if (ps->p < ps->end && *ps->p == '.') {
        ps->p++;
        if (!digits(ps)) return NULL;
    }
    if (ps->p < ps->end && (*ps->p | 32) == 'e') {
        ps->p++;
        if (ps->p < ps->end && (*ps->p == '+' || *ps->p == '-')) ps->p++;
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
    unsigned char close;
    size_t n;
    int i;

    ws(ps);
    if (ps->p >= ps->end) return NULL;
    for (i = 0; i < 3; i++) {
        n = strlen(LIT[i]);
        if ((size_t)(ps->end - ps->p) >= n && memcmp(ps->p, LIT[i], n) == 0) {
            ps->p += n;
            return mk(1 << i);
        }
    }
    if (*ps->p == '"') {
        name = pstr(ps);
        if (name == NULL || (it = mk(cJSON_String)) == NULL) {
            free(name);
            return NULL;
        }
        it->valuestring = name;
        return it;
    }
    if (*ps->p != '[' && *ps->p != '{') return pnum(ps);

    close = (unsigned char)(*ps->p + 2);        /* ']' or '}' */
    if (ps->depth >= CJSON_NESTING_LIMIT) return NULL;
    it = mk(close == '}' ? cJSON_Object : cJSON_Array);
    if (it == NULL) return NULL;
    ps->depth++;
    ps->p++;
    ws(ps);
    tail = &it->child;
    if (ps->p < ps->end && *ps->p == close) {
        ps->p++;
    } else {
        for (;;) {
            name = NULL;
            if (close == '}') {
                ws(ps);
                name = pstr(ps);
                ws(ps);
                if (name == NULL || ps->p >= ps->end || *ps->p++ != ':') {
                    free(name);
                    goto fail;
                }
            }
            c = pvalue(ps);
            if (c == NULL) {
                free(name);
                goto fail;
            }
            c->string = name;
            *tail = c;
            tail = &c->next;
            ws(ps);
            if (ps->p >= ps->end) goto fail;
            if (*ps->p++ == ',') continue;
            if (ps->p[-1] == close) break;
            goto fail;
        }
    }
    ps->depth--;
    return it;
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

/*
 * Each printer writes at o (o NULL: only counts) and returns the length.
 * Strings escape '"', '\\' and control characters, as cJSON does.
 */
#define PUT(c) do { if (o != NULL) o[n] = (char)(c); n++; } while (0)
#define AT (o != NULL ? o + n : NULL)

static size_t print_str(const char *str, char *o)
{
    static const char ESC[] = "\b\f\n\r\t";
    static const char HEX[] = "0123456789abcdef";
    const unsigned char *s = (const unsigned char *)(str != NULL ? str : "");
    const char *e;
    size_t n = 0;

    PUT('"');
    for (; *s != '\0'; s++) {
        if (*s >= ' ' && *s != '"' && *s != '\\') {
            PUT(*s);
            continue;
        }
        PUT('\\');
        if (*s >= ' ') {
            PUT(*s);
        } else if ((e = (const char *)memchr(ESC, *s, 5)) != NULL) {
            PUT("bfnrt"[e - ESC]);
        } else {
            PUT('u');
            PUT('0');
            PUT('0');
            PUT(HEX[*s >> 4]);
            PUT(HEX[*s & 15]);
        }
    }
    PUT('"');
    return n;
}

static size_t print_value(const cJSON *it, char *o)
{
    const char *lit;
    const cJSON *c;
    size_t n = 0;
    int obj;

    switch (it->type & 0xFF) {
    case cJSON_False: lit = "false"; break;
    case cJSON_True: lit = "true"; break;
    case cJSON_Number: lit = it->valuestring; break;
    case cJSON_String: return print_str(it->valuestring, o);
    case cJSON_Array:
    case cJSON_Object:
        obj = (it->type & cJSON_Object) != 0;
        PUT(obj ? '{' : '[');
        for (c = it->child; c != NULL; c = c->next) {
            if (c != it->child) PUT(',');
            if (obj) {
                n += print_str(c->string, AT);
                PUT(':');
            }
            n += print_value(c, AT);
        }
        PUT(obj ? '}' : ']');
        return n;
    default: lit = "null"; break;
    }
    for (; *lit != '\0'; lit++) PUT(*lit);
    return n;
}

char *cJSON_PrintUnformatted(const cJSON *item)
{
    size_t n;
    char *o;

    if (item == NULL) return NULL;
    n = print_value(item, NULL);
    o = (char *)malloc(n + 1);
    if (o != NULL) {
        print_value(item, o);
        o[n] = '\0';
    }
    return o;
}
