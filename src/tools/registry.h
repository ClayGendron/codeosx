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
#define TOOL_READ_ONLY   1  /* changes nothing */
#define TOOL_INTERACTIVE 2  /* talks to the terminal itself (no spinner) */

typedef struct {
    char *text;             /* malloc'd result text for the model (UTF-8 clean) */
    int is_error;
    char summary[160];      /* short summary for the terminal ("12 lines", "exit 2") */
    int is_output;          /* text is a command's output: the terminal shows its ends */
    int failed;             /* failed for the terminal (exit != 0), even if not is_error */
    int created;            /* write made a new file */
    int by_user;            /* the user's own !COMMAND */
    double secs;            /* how long it took */
    char *old_text;         /* the file before an edit or overwrite (malloc'd), or NULL... */
    size_t old_len;
    char *new_text;         /* ...and after an edit (after a write: the input's content) */
    size_t new_len;
} tool_result_t;

typedef void (*tool_handler_fn)(const cJSON *input, const config_t *config,
                                tool_result_t *out);

typedef struct {
    const char *name;
    short description;      /* str_get() ids (strpack.h) */
    short schema;           /* JSON Schema text */
    int flags;
    tool_handler_fn handler;
} tool_t;

/* The tools (a fixed table: read, write, edit, bash, ask). */
const tool_t *registry_find(const char *name);

/* Build the API "tools" array (new cJSON; caller deletes). */
cJSON *registry_tools_json(void);

/*
 * Run a tool. Unknown tools and handler failures produce an error result.
 * out->text is always set (possibly to an error message) and UTF-8 clean.
 */
void registry_execute(const char *name, const cJSON *input, const config_t *config,
                      tool_result_t *out);

/* Helpers for handlers */
void tool_result_init(tool_result_t *out);
void tool_ok(tool_result_t *out, char *text_owned, const char *summary);
void tool_error(tool_result_t *out, const char *message);
void tool_result_free(tool_result_t *out);

/* Replace invalid UTF-8 sequences and NUL bytes in place with '?'. */
void tool_utf8_sanitize(char *s, size_t len);

#endif /* REGISTRY_H */
