/*
 * cJSON.h - A small JSON tree with the cJSON API (the subset CodeOSX uses)
 *
 * Replaces cJSON 1.7 (MIT, Dave Gamble and contributors) with a purpose-built
 * reader/writer. Same names and semantics for every call used here, except:
 *   - numbers keep their source text (valuestring) and print as written
 *     (no valuedouble); only JSON grammar numbers parse
 *   - only PrintUnformatted (no formatted printing, hooks, Duplicate, ...)
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */
#ifndef cJSON__h
#define cJSON__h

#include <stddef.h>

#define cJSON_Invalid (0)
#define cJSON_False  (1 << 0)
#define cJSON_True   (1 << 1)
#define cJSON_NULL   (1 << 2)
#define cJSON_Number (1 << 3)
#define cJSON_String (1 << 4)
#define cJSON_Array  (1 << 5)
#define cJSON_Object (1 << 6)

#define CJSON_NESTING_LIMIT 1000

typedef struct cJSON {
    struct cJSON *next;     /* next sibling in an array or object */
    struct cJSON *child;    /* first member of an array or object */
    int type;
    char *valuestring;      /* string value, or a number's text (malloc'd) */
    char *string;           /* member name, in an object (malloc'd) */
} cJSON;

typedef int cJSON_bool;

/* Parse; trailing text after the value is ignored. NULL on error. */
cJSON *cJSON_Parse(const char *value);
cJSON *cJSON_ParseWithLength(const char *value, size_t length);
/* malloc'd compact JSON text, or NULL. */
char *cJSON_PrintUnformatted(const cJSON *item);
/* Frees item, its children and its following siblings. */
void cJSON_Delete(cJSON *item);

int cJSON_GetArraySize(const cJSON *array);
cJSON *cJSON_GetArrayItem(const cJSON *array, int index);
cJSON *cJSON_GetObjectItem(const cJSON *object, const char *name);  /* any case */
cJSON *cJSON_GetObjectItemCaseSensitive(const cJSON *object, const char *name);

cJSON_bool cJSON_IsTrue(const cJSON *item);
cJSON_bool cJSON_IsBool(const cJSON *item);
cJSON_bool cJSON_IsNumber(const cJSON *item);
cJSON_bool cJSON_IsString(const cJSON *item);
cJSON_bool cJSON_IsArray(const cJSON *item);
cJSON_bool cJSON_IsObject(const cJSON *item);

cJSON *cJSON_CreateString(const char *string);
cJSON *cJSON_CreateArray(void);
cJSON *cJSON_CreateObject(void);

cJSON_bool cJSON_AddItemToArray(cJSON *array, cJSON *item);
/* Names the item (a copy of name) and appends it. */
cJSON_bool cJSON_AddItemToObject(cJSON *object, const char *name, cJSON *item);

cJSON *cJSON_DetachItemViaPointer(cJSON *parent, cJSON *item);
cJSON *cJSON_DetachItemFromObject(cJSON *object, const char *name);
cJSON *cJSON_DetachItemFromObjectCaseSensitive(cJSON *object, const char *name);
void cJSON_DeleteItemFromObjectCaseSensitive(cJSON *object, const char *name);
/* Replace (and delete) the old item; 0 if there is none. */
cJSON_bool cJSON_ReplaceItemInArray(cJSON *array, int which, cJSON *newitem);
cJSON_bool cJSON_ReplaceItemInObjectCaseSensitive(cJSON *object, const char *name,
                                                  cJSON *newitem);

/* These return the new item, or NULL. AddNumber writes an integer. */
cJSON *cJSON_AddTrueToObject(cJSON *object, const char *name);
cJSON *cJSON_AddBoolToObject(cJSON *object, const char *name, cJSON_bool boolean);
cJSON *cJSON_AddNumberToObject(cJSON *object, const char *name, double number);
cJSON *cJSON_AddStringToObject(cJSON *object, const char *name, const char *string);
cJSON *cJSON_AddObjectToObject(cJSON *object, const char *name);
cJSON *cJSON_AddArrayToObject(cJSON *object, const char *name);

#define cJSON_ArrayForEach(element, array) \
    for (element = (array) != NULL ? (array)->child : NULL; element != NULL; \
         element = element->next)

#endif /* cJSON__h */
