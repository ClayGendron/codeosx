/*
 * CodeOSX - Claude CLI for Mac OS X
 * tools.h - Tool registry and built-in tools
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#ifndef COSX_TOOLS_H
#define COSX_TOOLS_H

#include "config.h"
#include <stddef.h>

/* Maximum tool name length */
#define MAX_TOOL_NAME 64

/* Tool result buffer size */
#define TOOL_RESULT_SIZE 65536

/* Tool input/output types */
typedef struct {
    char *value;
    int is_error;
} tool_result_t;

/* Tool handler function type */
typedef tool_result_t (*tool_handler_t)(const char *input_json);

/* Tool definition */
typedef struct {
    char name[MAX_TOOL_NAME];
    char *description;
    char *input_schema_json;
    tool_handler_t handler;
} tool_def_t;

/* Tool registry */
typedef struct {
    tool_def_t tools[MAX_TOOLS];
    int count;
} tool_registry_t;

/*
 * Initialize the tool registry with built-in tools
 */
int tools_init(tool_registry_t *registry);

/*
 * Clean up tool registry
 */
void tools_cleanup(tool_registry_t *registry);

/*
 * Get tool by name
 */
tool_def_t *tools_get(tool_registry_t *registry, const char *name);

/*
 * Execute a tool by name with JSON input
 * Returns result that must be freed with tools_free_result()
 */
tool_result_t tools_execute(tool_registry_t *registry,
                            const char *name,
                            const char *input_json);

/*
 * Free a tool result
 */
void tools_free_result(tool_result_t *result);

/*
 * Get tools definition JSON for API (array of tool definitions)
 * Returns allocated string that must be freed
 */
char *tools_get_definitions_json(tool_registry_t *registry);

/*
 * Format tool parameters for display (truncated summary)
 */
void tools_format_params(const char *input_json, char *buf, size_t buf_size);

/*
 * Format tool result for display (short summary)
 */
void tools_format_result_summary(const char *name, tool_result_t *result,
                                 char *buf, size_t buf_size);

/*
 * Get detailed summary for tool result (returns allocated string)
 */
char *tools_get_detailed_summary(const char *name, tool_result_t *result);

/*
 * Enhanced edit result with diff information
 */
typedef struct {
    char *path;           /* File path */
    char *old_string;     /* Original string */
    char *new_string;     /* Replacement string */
    int line_number;      /* Line number where edit occurred */
    int replacements;     /* Number of replacements made */
    int additions;        /* Lines added */
    int removals;         /* Lines removed */
} edit_info_t;

/*
 * Enhanced write result with content information
 */
typedef struct {
    char *path;           /* File path */
    char *content;        /* Content written */
    int line_count;       /* Number of lines */
    size_t byte_count;    /* Bytes written */
} write_info_t;

/*
 * Read result with content information
 */
typedef struct {
    char *path;           /* File path */
    char *content;        /* Content read */
    int line_count;       /* Number of lines */
} read_info_t;

/*
 * Bash result with command and output information
 */
typedef struct {
    char *command;        /* Command executed */
    char *output;         /* Command output */
} bash_info_t;

/*
 * List directory result with path and content information
 */
typedef struct {
    char *path;           /* Directory path */
    char *content;        /* Directory listing */
    int entry_count;      /* Number of entries */
} list_info_t;

/*
 * Grep result with pattern and matches information
 */
typedef struct {
    char *pattern;        /* Search pattern */
    char *content;        /* Match results */
    int match_count;      /* Number of matches */
} grep_info_t;

/*
 * Find files result with pattern and files information
 */
typedef struct {
    char *pattern;        /* Search pattern */
    char *content;        /* File list */
    int file_count;       /* Number of files */
} find_info_t;

/*
 * Get the last edit info (for display purposes)
 */
edit_info_t *tools_get_last_edit_info(void);

/*
 * Get the last write info (for display purposes)
 */
write_info_t *tools_get_last_write_info(void);

/*
 * Get the last read info (for display purposes)
 */
read_info_t *tools_get_last_read_info(void);

/*
 * Get the last bash info (for display purposes)
 */
bash_info_t *tools_get_last_bash_info(void);

/*
 * Get the last list info (for display purposes)
 */
list_info_t *tools_get_last_list_info(void);

/*
 * Get the last grep info (for display purposes)
 */
grep_info_t *tools_get_last_grep_info(void);

/*
 * Get the last find info (for display purposes)
 */
find_info_t *tools_get_last_find_info(void);

/*
 * Clear edit/write/read/bash/list/grep/find info
 */
void tools_clear_edit_info(void);
void tools_clear_write_info(void);
void tools_clear_read_info(void);
void tools_clear_bash_info(void);
void tools_clear_list_info(void);
void tools_clear_grep_info(void);
void tools_clear_find_info(void);

/*
 * Clear read tracking (call at start of new conversation)
 */
void tools_clear_read_tracking(void);

/* Built-in tool handlers */
tool_result_t tool_read_file(const char *input_json);
tool_result_t tool_write_file(const char *input_json);
tool_result_t tool_edit_file(const char *input_json);
tool_result_t tool_list_directory(const char *input_json);
tool_result_t tool_bash(const char *input_json);
tool_result_t tool_grep(const char *input_json);
tool_result_t tool_find_files(const char *input_json);

#endif /* COSX_TOOLS_H */
