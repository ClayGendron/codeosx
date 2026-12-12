/*
 * registry.h - Tool registry for CodeOSX
 *
 * A tool is a name, a description, a JSON schema, a handler, and flags.
 * Handlers receive parsed JSON input and produce plain text for the model
 * plus a one-line summary for the terminal.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef REGISTRY_H
#define REGISTRY_H

#include <stddef.h>
#include "../cJSON.h"
#include "../config.h"

/* Tool flags */
#define TOOL_READ_ONLY   1  /* never needs approval */
#define TOOL_INTERACTIVE 2  /* talks to the terminal itself (no spinner) */

typedef struct {
    char *text;             /* malloc'd result text for the model (UTF-8 clean) */
    int is_error;
    char summary[160];      /* one-line summary for the terminal */
} tool_result_t;

typedef void (*tool_handler_fn)(const cJSON *input, const config_t *config,
                                tool_result_t *out);

typedef struct {
    const char *name;
    const char *description;
    const char *schema;     /* JSON Schema text */
    int flags;
    tool_handler_fn handler;
} tool_t;

typedef struct {
    tool_t tools[16];
    int count;
} tool_registry_t;

void registry_init(tool_registry_t *reg);
int registry_register(tool_registry_t *reg, const char *name,
                      const char *description, const char *schema,
                      int flags, tool_handler_fn handler);
const tool_t *registry_find(const tool_registry_t *reg, const char *name);

/* Build the API "tools" array (new cJSON; caller deletes). */
cJSON *registry_tools_json(const tool_registry_t *reg);

/*
 * Run a tool. Unknown tools and handler failures produce an error result.
 * out->text is always set (possibly to an error message) and UTF-8 clean.
 */
void registry_execute(const tool_registry_t *reg, const char *name,
                      const cJSON *input, const config_t *config,
                      tool_result_t *out);

/* Helpers for handlers */
void tool_result_init(tool_result_t *out);
void tool_ok(tool_result_t *out, char *text_owned, const char *summary);
void tool_error(tool_result_t *out, const char *message);
void tool_result_free(tool_result_t *out);

/* Input accessors: return NULL / default if missing or wrong type */
const char *tool_arg_str(const cJSON *input, const char *name);
long tool_arg_long(const cJSON *input, const char *name, long def);
int tool_arg_bool(const cJSON *input, const char *name, int def);

/* Replace invalid UTF-8 sequences and NUL bytes in place with '?'. */
void tool_utf8_sanitize(char *s, size_t len);

#endif /* REGISTRY_H */
