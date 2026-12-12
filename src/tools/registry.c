/*
 * registry.c - Tool registry for CodeOSX
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "registry.h"
#include "../util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void registry_init(tool_registry_t *reg)
{
    memset(reg, 0, sizeof(*reg));
}

int registry_register(tool_registry_t *reg, const char *name,
                      const char *description, const char *schema,
                      int flags, tool_handler_fn handler)
{
    tool_t *t;

    if (reg->count >= (int)(sizeof(reg->tools) / sizeof(reg->tools[0]))) {
        return -1;
    }
    t = &reg->tools[reg->count++];
    t->name = name;
    t->description = description;
    t->schema = schema;
    t->flags = flags;
    t->handler = handler;
    return 0;
}

const tool_t *registry_find(const tool_registry_t *reg, const char *name)
{
    int i;

    if (name == NULL) {
        return NULL;
    }
    for (i = 0; i < reg->count; i++) {
        if (strcmp(reg->tools[i].name, name) == 0) {
            return &reg->tools[i];
        }
    }
    return NULL;
}

cJSON *registry_tools_json(const tool_registry_t *reg)
{
    cJSON *arr;
    cJSON *obj;
    cJSON *schema;
    int i;

    arr = cJSON_CreateArray();
    if (arr == NULL) {
        return NULL;
    }
    for (i = 0; i < reg->count; i++) {
        schema = cJSON_Parse(reg->tools[i].schema);
        if (schema == NULL) {
            /* A broken built-in schema is a programming error; fail loudly. */
            fprintf(stderr, "internal error: bad schema for tool %s\n",
                    reg->tools[i].name);
            cJSON_Delete(arr);
            return NULL;
        }
        obj = cJSON_CreateObject();
        cJSON_AddStringToObject(obj, "name", reg->tools[i].name);
        cJSON_AddStringToObject(obj, "description", reg->tools[i].description);
        cJSON_AddItemToObject(obj, "input_schema", schema);
        cJSON_AddItemToArray(arr, obj);
    }
    return arr;
}

void registry_execute(const tool_registry_t *reg, const char *name,
                      const cJSON *input, const config_t *config,
                      tool_result_t *out)
{
    const tool_t *t;
    char msg[160];

    tool_result_init(out);
    t = registry_find(reg, name);
    if (t == NULL) {
        snprintf(msg, sizeof(msg), "Unknown tool: %.100s", name ? name : "(null)");
        tool_error(out, msg);
        return;
    }
    if (!cJSON_IsObject(input)) {
        tool_error(out, "Tool input must be a JSON object");
        return;
    }
    t->handler(input, config, out);
    if (out->text == NULL) {
        tool_error(out, "Tool produced no result");
    }
    tool_utf8_sanitize(out->text, strlen(out->text));
}

/* ------------------------------------------------------------------ */
/* Result helpers                                                      */
/* ------------------------------------------------------------------ */

void tool_result_init(tool_result_t *out)
{
    out->text = NULL;
    out->is_error = 0;
    out->summary[0] = '\0';
}

void tool_ok(tool_result_t *out, char *text_owned, const char *summary)
{
    free(out->text);
    out->text = text_owned ? text_owned : util_strdup("");
    out->is_error = 0;
    util_strncpy_safe(out->summary, summary ? summary : "", sizeof(out->summary));
}

void tool_error(tool_result_t *out, const char *message)
{
    free(out->text);
    out->text = util_strdup(message);
    out->is_error = 1;
    util_strncpy_safe(out->summary, message, sizeof(out->summary));
}

void tool_result_free(tool_result_t *out)
{
    free(out->text);
    out->text = NULL;
}

/* ------------------------------------------------------------------ */
/* Input accessors                                                     */
/* ------------------------------------------------------------------ */

const char *tool_arg_str(const cJSON *input, const char *name)
{
    const cJSON *v;

    v = cJSON_GetObjectItemCaseSensitive(input, name);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

long tool_arg_long(const cJSON *input, const char *name, long def)
{
    const cJSON *v;

    v = cJSON_GetObjectItemCaseSensitive(input, name);
    if (!cJSON_IsNumber(v)) {
        return def;
    }
    if (v->valuedouble > 2147483647.0) {
        return 2147483647L;
    }
    if (v->valuedouble < -2147483647.0) {
        return -2147483647L;
    }
    return (long)v->valuedouble;
}

int tool_arg_bool(const cJSON *input, const char *name, int def)
{
    const cJSON *v;

    v = cJSON_GetObjectItemCaseSensitive(input, name);
    if (cJSON_IsBool(v)) {
        return cJSON_IsTrue(v) ? 1 : 0;
    }
    return def;
}

/* ------------------------------------------------------------------ */
/* UTF-8 sanitizer                                                     */
/* ------------------------------------------------------------------ */

void tool_utf8_sanitize(char *s, size_t len)
{
    unsigned char *p;
    size_t i;
    size_t need;
    size_t k;
    unsigned long cp;
    unsigned char c;

    if (s == NULL) {
        return;
    }
    p = (unsigned char *)s;
    i = 0;
    while (i < len) {
        c = p[i];
        /*
         * Fast path: skip whole words of printable-ish ASCII (no byte with the
         * high bit set and no NUL). Only tried at aligned positions, so
         * mostly non-ASCII text pays almost nothing for it; memcpy keeps it
         * aliasing-safe and compiles to a single load.
         */
        if (c != 0 && c < 0x80 && len - i >= sizeof(unsigned long) * 2 &&
            ((unsigned long)(p + i) & (sizeof(unsigned long) - 1)) == 0) {
            unsigned long w;
            const unsigned long ones = (unsigned long)-1 / 0xFF;
            const unsigned long highs = ones * 0x80;
            while (len - i >= sizeof(unsigned long)) {
                memcpy(&w, p + i, sizeof(w));
                if (((w | (w - ones)) & highs) != 0) {
                    break;
                }
                i += sizeof(unsigned long);
            }
            if (i >= len) {
                break;
            }
            c = p[i];
        }
        if (c < 0x80) {
            if (c == 0) {
                p[i] = '?';
            }
            i++;
            continue;
        }
        if (c >= 0xC2 && c <= 0xDF) {
            need = 1;
            cp = c & 0x1F;
        } else if (c >= 0xE0 && c <= 0xEF) {
            need = 2;
            cp = c & 0x0F;
        } else if (c >= 0xF0 && c <= 0xF4) {
            need = 3;
            cp = c & 0x07;
        } else {
            p[i++] = '?';
            continue;
        }
        for (k = 1; k <= need; k++) {
            if (i + k >= len || (p[i + k] & 0xC0) != 0x80) {
                break;
            }
            cp = (cp << 6) | (p[i + k] & 0x3F);
        }
        if (k <= need
            || (need == 2 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)))
            || (need == 3 && (cp < 0x10000 || cp > 0x10FFFF))) {
            p[i++] = '?';
            continue;
        }
        i += need + 1;
    }
}
