/*
 * CodeOSX - Claude CLI for Mac OS X
 * syntax.h - Syntax highlighting for code blocks
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#ifndef COSX_SYNTAX_H
#define COSX_SYNTAX_H

#include <stddef.h>

/* Language IDs (normalized) */
typedef enum {
    LANG_UNKNOWN = 0,
    LANG_C,
    LANG_CPP,
    LANG_OBJC,
    LANG_PYTHON,
    LANG_JAVASCRIPT,
    LANG_BASH,
    LANG_JAVA,
    LANG_SQL,
    LANG_JSON,
    LANG_HTML,
    LANG_XML,
    LANG_CSS,
    LANG_MAKEFILE,
    LANG_YAML
} language_id_t;

/* Token types for highlighting */
typedef enum {
    TOKEN_NORMAL = 0,
    TOKEN_KEYWORD,
    TOKEN_TYPE,
    TOKEN_STRING,
    TOKEN_NUMBER,
    TOKEN_COMMENT,
    TOKEN_PREPROCESSOR,
    TOKEN_CONSTANT,
    TOKEN_BUILTIN,
    TOKEN_TAG,
    TOKEN_ATTRIBUTE
} token_type_t;

/*
 * Initialize syntax highlighting system
 * Returns 0 on success, non-zero on failure
 */
int syntax_init(void);

/*
 * Cleanup syntax highlighting system
 */
void syntax_cleanup(void);

/*
 * Detect language from markdown fence info string
 * Examples: "python", "cpp", "c", "```javascript", etc.
 * Returns language_id_t
 */
language_id_t syntax_detect_language(const char *fence_info);

/*
 * Apply syntax highlighting to code
 *
 * Parameters:
 *   code - source code to highlight
 *   lang - language identifier
 *
 * Returns: newly allocated string with ANSI escape codes for colors
 *          Caller must free() the returned string
 *          Returns NULL on error or if language is LANG_UNKNOWN
 */
char *syntax_highlight(const char *code, language_id_t lang);

#endif /* COSX_SYNTAX_H */
