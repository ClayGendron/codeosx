/*
 * registry.c - Tool registry for CodeOSX
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "registry.h"
#include "../util.h"
#include "../term.h"
#include "files.h"
#include "shell.h"
#include "ask_user.h"
#include "../strpack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const tool_t *const TOOLS[] = {
    &TOOL_READ_FILE, &TOOL_WRITE_FILE, &TOOL_EDIT_FILE, &TOOL_BASH, &TOOL_ASK_USER
};
#define NTOOLS ((int)(sizeof(TOOLS) / sizeof(TOOLS[0])))

const tool_t *registry_find(const char *name)
{
    int i;

    if (name == NULL) {
        return NULL;
    }
    for (i = 0; i < NTOOLS; i++) {
        if (strcmp(TOOLS[i]->name, name) == 0) {
            return TOOLS[i];
        }
    }
    return NULL;
}

cJSON *registry_tools_json(void)
{
    cJSON *arr;
    cJSON *obj;
    cJSON *schema;
    int i;

    arr = cJSON_CreateArray();
    if (arr == NULL) {
        return NULL;
    }
    for (i = 0; i < NTOOLS; i++) {
        schema = cJSON_Parse(str_get(TOOLS[i]->schema));
        if (schema == NULL) {
            /* A broken built-in schema is a programming error; fail loudly. */
            fprintf(stderr, "internal error: bad schema for tool %s\n",
                    TOOLS[i]->name);
            cJSON_Delete(arr);
            return NULL;
        }
        obj = cJSON_CreateObject();
        cJSON_AddStringToObject(obj, "name", TOOLS[i]->name);
        cJSON_AddStringToObject(obj, "description", str_get(TOOLS[i]->description));
        cJSON_AddItemToObject(obj, "input_schema", schema);
        cJSON_AddItemToArray(arr, obj);
    }
    return arr;
}

void registry_execute(const char *name, const cJSON *input, const config_t *config,
                      tool_result_t *out)
{
    const tool_t *t;
    char msg[160];
    double t0 = util_now_ms();

    tool_result_init(out);
    t = registry_find(name);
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
    if (out->secs <= 0) out->secs = (util_now_ms() - t0) / 1000.0;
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
    memset(out, 0, sizeof(*out));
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
    tool_ok(out, util_strdup(message), message);
    out->is_error = 1;
}

void tool_result_free(tool_result_t *out)
{
    free(out->text);
    free(out->old_text);
    free(out->new_text);
    out->text = NULL;
    out->old_text = NULL;
    out->new_text = NULL;
}

/* ------------------------------------------------------------------ */
/* UTF-8 sanitizer                                                     */
/* ------------------------------------------------------------------ */

void tool_utf8_sanitize(char *s, size_t len)
{
    size_t i;
    int n;

    for (i = 0; s != NULL && i < len; i += (size_t)n) {
        /* 0xFFFD: a byte that is not UTF-8, unless it is there as such (EF BF BD) */
        if (s[i] == '\0' || (term_utf8_next(s + i, len - i, &n) == 0xFFFD
                             && !(n == 3 && s[i] == '\xef'))) {
            s[i] = '?';
            n = 1;
        }
    }
}
