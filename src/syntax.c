/*
 * CodeOSX - Claude CLI for Mac OS X
 * syntax.c - Syntax highlighting implementation
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#include "syntax.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* ANSI color codes (8-color compatible) */
#define COLOR_KEYWORD      "\033[34m"  /* Blue */
#define COLOR_TYPE         "\033[36m"  /* Cyan */
#define COLOR_STRING       "\033[32m"  /* Green */
#define COLOR_NUMBER       "\033[33m"  /* Yellow */
#define COLOR_COMMENT      "\033[2m"   /* Dim */
#define COLOR_PREPROCESSOR "\033[33m"  /* Yellow */
#define COLOR_CONSTANT     "\033[35m"  /* Magenta */
#define COLOR_RESET        "\033[0m"

/* Lexer states */
typedef enum {
    STATE_NORMAL,
    STATE_STRING,
    STATE_CHAR_LITERAL,
    STATE_COMMENT_SINGLE,
    STATE_COMMENT_MULTI,
    STATE_PREPROCESSOR
} lexer_state_t;

/* Forward declarations */
static int is_keyword(const char *word, int len, language_id_t lang);
static int is_type(const char *word, int len, language_id_t lang);
static int is_constant(const char *word, int len, language_id_t lang);
static int is_identifier_char(char c);
static char *highlight_generic(const char *code, language_id_t lang);

/* ======================== Keyword Tables ======================== */

/* C keywords */
static const char *C_KEYWORDS[] = {
    "auto", "break", "case", "char", "const", "continue", "default", "do",
    "double", "else", "enum", "extern", "float", "for", "goto", "if",
    "int", "long", "register", "return", "short", "signed", "sizeof", "static",
    "struct", "switch", "typedef", "union", "unsigned", "void", "volatile", "while",
    NULL
};

/* C types */
static const char *C_TYPES[] = {
    "size_t", "ssize_t", "ptrdiff_t", "intptr_t", "uintptr_t",
    "int8_t", "int16_t", "int32_t", "int64_t",
    "uint8_t", "uint16_t", "uint32_t", "uint64_t",
    "FILE", "NULL",
    NULL
};

/* C++ keywords (includes C keywords) */
static const char *CPP_KEYWORDS[] = {
    "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor",
    "bool", "break", "case", "catch", "char", "char16_t", "char32_t", "class",
    "compl", "const", "constexpr", "const_cast", "continue", "decltype", "default",
    "delete", "do", "double", "dynamic_cast", "else", "enum", "explicit", "export",
    "extern", "false", "float", "for", "friend", "goto", "if", "inline", "int",
    "long", "mutable", "namespace", "new", "noexcept", "not", "not_eq", "nullptr",
    "operator", "or", "or_eq", "private", "protected", "public", "register",
    "reinterpret_cast", "return", "short", "signed", "sizeof", "static",
    "static_assert", "static_cast", "struct", "switch", "template", "this",
    "thread_local", "throw", "true", "try", "typedef", "typeid", "typename",
    "union", "unsigned", "using", "virtual", "void", "volatile", "wchar_t",
    "while", "xor", "xor_eq",
    NULL
};

/* Objective-C keywords (includes C keywords) */
static const char *OBJC_KEYWORDS[] = {
    "auto", "break", "case", "char", "const", "continue", "default", "do",
    "double", "else", "enum", "extern", "float", "for", "goto", "if",
    "int", "long", "register", "return", "short", "signed", "sizeof", "static",
    "struct", "switch", "typedef", "union", "unsigned", "void", "volatile", "while",
    "@interface", "@implementation", "@protocol", "@end", "@private", "@protected",
    "@public", "@class", "@selector", "@encode", "@synchronized", "@try", "@catch",
    "@finally", "@throw", "@property", "@synthesize", "@dynamic", "@required",
    "@optional", "id", "nil", "YES", "NO", "self", "super",
    NULL
};

/* Python keywords */
static const char *PYTHON_KEYWORDS[] = {
    "False", "None", "True", "and", "as", "assert", "async", "await", "break",
    "class", "continue", "def", "del", "elif", "else", "except", "finally",
    "for", "from", "global", "if", "import", "in", "is", "lambda", "nonlocal",
    "not", "or", "pass", "raise", "return", "try", "while", "with", "yield",
    NULL
};

/* Python builtins */
static const char *PYTHON_BUILTINS[] = {
    "abs", "all", "any", "ascii", "bin", "bool", "bytearray", "bytes", "callable",
    "chr", "classmethod", "compile", "complex", "delattr", "dict", "dir", "divmod",
    "enumerate", "eval", "exec", "filter", "float", "format", "frozenset", "getattr",
    "globals", "hasattr", "hash", "help", "hex", "id", "input", "int", "isinstance",
    "issubclass", "iter", "len", "list", "locals", "map", "max", "memoryview", "min",
    "next", "object", "oct", "open", "ord", "pow", "print", "property", "range",
    "repr", "reversed", "round", "set", "setattr", "slice", "sorted", "staticmethod",
    "str", "sum", "super", "tuple", "type", "vars", "zip",
    NULL
};

/* JavaScript keywords */
static const char *JS_KEYWORDS[] = {
    "async", "await", "break", "case", "catch", "class", "const", "continue",
    "debugger", "default", "delete", "do", "else", "export", "extends", "false",
    "finally", "for", "function", "if", "import", "in", "instanceof", "let", "new",
    "null", "return", "static", "super", "switch", "this", "throw", "true", "try",
    "typeof", "undefined", "var", "void", "while", "with", "yield",
    NULL
};

/* Bash keywords */
static const char *BASH_KEYWORDS[] = {
    "if", "then", "else", "elif", "fi", "case", "in", "esac", "for", "while",
    "until", "do", "done", "function", "return", "export", "local", "readonly",
    "declare", "typeset", "unset", "shift", "break", "continue", "exit", "select",
    NULL
};

/* Bash builtins */
static const char *BASH_BUILTINS[] = {
    "echo", "printf", "read", "cd", "pwd", "pushd", "popd", "dirs", "let", "eval",
    "exec", "source", "alias", "unalias", "set", "unset", "test", "kill", "jobs",
    "bg", "fg", "wait", "trap", "true", "false",
    NULL
};

/* Java keywords */
static const char *JAVA_KEYWORDS[] = {
    "abstract", "assert", "boolean", "break", "byte", "case", "catch", "char",
    "class", "const", "continue", "default", "do", "double", "else", "enum",
    "extends", "false", "final", "finally", "float", "for", "goto", "if",
    "implements", "import", "instanceof", "int", "interface", "long", "native",
    "new", "null", "package", "private", "protected", "public", "return", "short",
    "static", "strictfp", "super", "switch", "synchronized", "this", "throw",
    "throws", "transient", "true", "try", "void", "volatile", "while",
    NULL
};

/* SQL keywords (case insensitive) */
static const char *SQL_KEYWORDS[] = {
    "SELECT", "FROM", "WHERE", "INSERT", "UPDATE", "DELETE", "CREATE", "DROP",
    "ALTER", "TABLE", "INDEX", "VIEW", "JOIN", "LEFT", "RIGHT", "INNER", "OUTER",
    "ON", "AS", "AND", "OR", "NOT", "IN", "EXISTS", "BETWEEN", "LIKE", "NULL",
    "IS", "ORDER", "BY", "GROUP", "HAVING", "LIMIT", "OFFSET", "DISTINCT", "COUNT",
    "SUM", "AVG", "MIN", "MAX", "PRIMARY", "KEY", "FOREIGN", "REFERENCES",
    "CONSTRAINT", "DEFAULT", "AUTO_INCREMENT", "UNIQUE", "CHECK",
    NULL
};

/* ======================== Helper Functions ======================== */

int syntax_init(void)
{
    return 0;  /* Nothing to initialize for now */
}

void syntax_cleanup(void)
{
    /* Nothing to cleanup for now */
}

language_id_t syntax_detect_language(const char *fence_info)
{
    char lang[32];
    int i, j;

    if (fence_info == NULL) return LANG_UNKNOWN;

    /* Skip leading whitespace and backticks */
    i = 0;
    while (fence_info[i] && (fence_info[i] == ' ' || fence_info[i] == '`')) {
        i++;
    }

    /* Extract language name (alphanumeric + dash, plus, #) */
    j = 0;
    while (fence_info[i] && j < 31 &&
           (isalnum(fence_info[i]) || fence_info[i] == '-' ||
            fence_info[i] == '+' || fence_info[i] == '#')) {
        lang[j++] = tolower(fence_info[i++]);
    }
    lang[j] = '\0';

    if (j == 0) return LANG_UNKNOWN;

    /* Match language names and aliases */
    if (strcmp(lang, "c") == 0) return LANG_C;
    if (strcmp(lang, "c++") == 0 || strcmp(lang, "cpp") == 0 ||
        strcmp(lang, "cxx") == 0 || strcmp(lang, "cc") == 0) return LANG_CPP;
    if (strcmp(lang, "objective-c") == 0 || strcmp(lang, "objc") == 0 ||
        strcmp(lang, "objectivec") == 0) return LANG_OBJC;
    if (strcmp(lang, "python") == 0 || strcmp(lang, "py") == 0) return LANG_PYTHON;
    if (strcmp(lang, "javascript") == 0 || strcmp(lang, "js") == 0) return LANG_JAVASCRIPT;
    if (strcmp(lang, "bash") == 0 || strcmp(lang, "sh") == 0 ||
        strcmp(lang, "shell") == 0) return LANG_BASH;
    if (strcmp(lang, "java") == 0) return LANG_JAVA;
    if (strcmp(lang, "sql") == 0) return LANG_SQL;
    if (strcmp(lang, "json") == 0) return LANG_JSON;
    if (strcmp(lang, "html") == 0 || strcmp(lang, "htm") == 0) return LANG_HTML;
    if (strcmp(lang, "xml") == 0) return LANG_XML;
    if (strcmp(lang, "css") == 0) return LANG_CSS;
    if (strcmp(lang, "makefile") == 0 || strcmp(lang, "make") == 0) return LANG_MAKEFILE;
    if (strcmp(lang, "yaml") == 0 || strcmp(lang, "yml") == 0) return LANG_YAML;

    return LANG_UNKNOWN;
}

static int is_identifier_char(char c)
{
    return isalnum(c) || c == '_';
}

static int is_keyword(const char *word, int len, language_id_t lang)
{
    const char **keywords = NULL;
    int i;

    switch (lang) {
        case LANG_C:       keywords = C_KEYWORDS; break;
        case LANG_CPP:     keywords = CPP_KEYWORDS; break;
        case LANG_OBJC:    keywords = OBJC_KEYWORDS; break;
        case LANG_PYTHON:  keywords = PYTHON_KEYWORDS; break;
        case LANG_JAVASCRIPT: keywords = JS_KEYWORDS; break;
        case LANG_BASH:    keywords = BASH_KEYWORDS; break;
        case LANG_JAVA:    keywords = JAVA_KEYWORDS; break;
        case LANG_SQL:     keywords = SQL_KEYWORDS; break;
        default: return 0;
    }

    for (i = 0; keywords[i] != NULL; i++) {
        if ((int)strlen(keywords[i]) == len &&
            strncmp(word, keywords[i], len) == 0) {
            return 1;
        }
        /* SQL is case insensitive */
        if (lang == LANG_SQL) {
            if ((int)strlen(keywords[i]) == len &&
                strncasecmp(word, keywords[i], len) == 0) {
                return 1;
            }
        }
    }

    /* Check builtins for Python and Bash */
    if (lang == LANG_PYTHON) {
        for (i = 0; PYTHON_BUILTINS[i] != NULL; i++) {
            if ((int)strlen(PYTHON_BUILTINS[i]) == len &&
                strncmp(word, PYTHON_BUILTINS[i], len) == 0) {
                return 1;
            }
        }
    } else if (lang == LANG_BASH) {
        for (i = 0; BASH_BUILTINS[i] != NULL; i++) {
            if ((int)strlen(BASH_BUILTINS[i]) == len &&
                strncmp(word, BASH_BUILTINS[i], len) == 0) {
                return 1;
            }
        }
    }

    return 0;
}

static int is_type(const char *word, int len, language_id_t lang)
{
    const char **types = NULL;
    int i;

    if (lang == LANG_C || lang == LANG_CPP || lang == LANG_OBJC) {
        types = C_TYPES;
    }

    if (types == NULL) return 0;

    for (i = 0; types[i] != NULL; i++) {
        if ((int)strlen(types[i]) == len &&
            strncmp(word, types[i], len) == 0) {
            return 1;
        }
    }

    /* Check for Objective-C NS* types */
    if (lang == LANG_OBJC && len > 2 && word[0] == 'N' && word[1] == 'S') {
        return 1;
    }

    return 0;
}

static int is_constant(const char *word, int len, language_id_t lang)
{
    /* Common constants across languages */
    if ((len == 4 && strncmp(word, "true", len) == 0) ||
        (len == 5 && strncmp(word, "false", len) == 0) ||
        (len == 4 && strncmp(word, "null", len) == 0) ||
        (len == 4 && strncmp(word, "NULL", len) == 0) ||
        (len == 9 && strncmp(word, "undefined", len) == 0)) {
        return 1;
    }

    /* Python constants */
    if (lang == LANG_PYTHON) {
        if ((len == 4 && strncmp(word, "True", len) == 0) ||
            (len == 5 && strncmp(word, "False", len) == 0) ||
            (len == 4 && strncmp(word, "None", len) == 0)) {
            return 1;
        }
    }

    /* Objective-C constants */
    if (lang == LANG_OBJC) {
        if ((len == 3 && strncmp(word, "YES", len) == 0) ||
            (len == 2 && strncmp(word, "NO", len) == 0) ||
            (len == 3 && strncmp(word, "nil", len) == 0)) {
            return 1;
        }
    }

    return 0;
}

/* ======================== Generic Highlighter ======================== */

static char *highlight_generic(const char *code, language_id_t lang)
{
    lexer_state_t state = STATE_NORMAL;
    int i, len, output_size, output_pos;
    char *output;
    char prev_char, next_char;
    int in_escape = 0;

    if (code == NULL) return NULL;

    len = strlen(code);
    /* Allocate output buffer (generous size for ANSI codes) */
    output_size = len * 5 + 1024;
    output = (char *)malloc(output_size);
    if (output == NULL) return NULL;

    output_pos = 0;

    #define APPEND_STR(s) do { \
        const char *_s = (s); \
        while (*_s && output_pos < output_size - 1) { \
            output[output_pos++] = *_s++; \
        } \
    } while (0)

    #define APPEND_CHAR(c) do { \
        if (output_pos < output_size - 1) { \
            output[output_pos++] = (c); \
        } \
    } while (0)

    for (i = 0; i < len; i++) {
        char c = code[i];
        prev_char = (i > 0) ? code[i-1] : '\0';
        next_char = (i < len - 1) ? code[i+1] : '\0';

        /* Handle escape sequences in strings */
        if ((state == STATE_STRING || state == STATE_CHAR_LITERAL) &&
            c == '\\' && !in_escape) {
            in_escape = 1;
            APPEND_CHAR(c);
            continue;
        }
        if (in_escape) {
            in_escape = 0;
            APPEND_CHAR(c);
            continue;
        }

        /* State transitions */
        switch (state) {
            case STATE_NORMAL:
                /* Check for preprocessor directive (C/C++/Objective-C) */
                if (c == '#' && (prev_char == '\0' || prev_char == '\n') &&
                    (lang == LANG_C || lang == LANG_CPP || lang == LANG_OBJC)) {
                    state = STATE_PREPROCESSOR;
                    APPEND_STR(COLOR_PREPROCESSOR);
                    APPEND_CHAR(c);
                    continue;
                }

                /* Check for single-line comments */
                if (c == '/' && next_char == '/' &&
                    (lang == LANG_C || lang == LANG_CPP || lang == LANG_OBJC ||
                     lang == LANG_JAVASCRIPT || lang == LANG_JAVA)) {
                    state = STATE_COMMENT_SINGLE;
                    APPEND_STR(COLOR_COMMENT);
                    APPEND_CHAR(c);
                    continue;
                }

                /* Check for Python/Bash comments */
                if (c == '#' && (lang == LANG_PYTHON || lang == LANG_BASH)) {
                    state = STATE_COMMENT_SINGLE;
                    APPEND_STR(COLOR_COMMENT);
                    APPEND_CHAR(c);
                    continue;
                }

                /* Check for multi-line comments */
                if (c == '/' && next_char == '*' &&
                    (lang == LANG_C || lang == LANG_CPP || lang == LANG_OBJC ||
                     lang == LANG_JAVASCRIPT || lang == LANG_JAVA || lang == LANG_CSS)) {
                    state = STATE_COMMENT_MULTI;
                    APPEND_STR(COLOR_COMMENT);
                    APPEND_CHAR(c);
                    continue;
                }

                /* Check for Python triple quotes (must come before regular strings) */
                if (c == '"' && i + 2 < len && code[i+1] == '"' && code[i+2] == '"' &&
                    lang == LANG_PYTHON) {
                    state = STATE_COMMENT_MULTI;
                    APPEND_STR(COLOR_STRING);
                    APPEND_CHAR(c);
                    APPEND_CHAR(code[++i]);
                    APPEND_CHAR(code[++i]);
                    continue;
                }

                /* Check for strings */
                if (c == '"') {
                    state = STATE_STRING;
                    APPEND_STR(COLOR_STRING);
                    APPEND_CHAR(c);
                    continue;
                }

                /* Check for character literals */
                if (c == '\'' && (lang == LANG_C || lang == LANG_CPP ||
                                  lang == LANG_OBJC || lang == LANG_JAVA)) {
                    state = STATE_CHAR_LITERAL;
                    APPEND_STR(COLOR_STRING);
                    APPEND_CHAR(c);
                    continue;
                }

                /* Check for numbers */
                if (isdigit(c) || (c == '.' && isdigit(next_char))) {
                    if (!is_identifier_char(prev_char)) {
                        int num_start = i;
                        /* Scan entire number */
                        while (i < len && (isdigit(code[i]) || code[i] == '.' ||
                               code[i] == 'x' || code[i] == 'X' ||
                               ((code[i] == 'e' || code[i] == 'E') &&
                                (i + 1 < len && (isdigit(code[i+1]) ||
                                 code[i+1] == '+' || code[i+1] == '-'))) ||
                               (i > num_start && tolower(code[i-1]) == 'x' &&
                                isxdigit(code[i])) ||
                               (i > 0 && tolower(code[i]) == 'l') ||
                               (i > 0 && tolower(code[i]) == 'u') ||
                               (i > 0 && tolower(code[i]) == 'f'))) {
                            i++;
                        }
                        APPEND_STR(COLOR_NUMBER);
                        for (; num_start < i; num_start++) {
                            APPEND_CHAR(code[num_start]);
                        }
                        APPEND_STR(COLOR_RESET);
                        i--;
                        continue;
                    }
                }

                /* Check for identifiers (keywords, types, etc) */
                if (is_identifier_char(c)) {
                    int id_start = i;
                    int id_len;

                    /* Scan entire identifier */
                    while (i < len && is_identifier_char(code[i])) {
                        i++;
                    }
                    id_len = i - id_start;

                    /* Check what kind of identifier it is */
                    if (is_keyword(code + id_start, id_len, lang)) {
                        APPEND_STR(COLOR_KEYWORD);
                        for (; id_start < i; id_start++) {
                            APPEND_CHAR(code[id_start]);
                        }
                        APPEND_STR(COLOR_RESET);
                    } else if (is_type(code + id_start, id_len, lang)) {
                        APPEND_STR(COLOR_TYPE);
                        for (; id_start < i; id_start++) {
                            APPEND_CHAR(code[id_start]);
                        }
                        APPEND_STR(COLOR_RESET);
                    } else if (is_constant(code + id_start, id_len, lang)) {
                        APPEND_STR(COLOR_CONSTANT);
                        for (; id_start < i; id_start++) {
                            APPEND_CHAR(code[id_start]);
                        }
                        APPEND_STR(COLOR_RESET);
                    } else {
                        /* Regular identifier - no color */
                        for (; id_start < i; id_start++) {
                            APPEND_CHAR(code[id_start]);
                        }
                    }
                    i--;
                    continue;
                }

                /* Handle Objective-C @ keywords */
                if (c == '@' && lang == LANG_OBJC) {
                    int id_start = i;
                    int id_len;

                    i++; /* Skip @ */
                    while (i < len && is_identifier_char(code[i])) {
                        i++;
                    }
                    id_len = i - id_start;

                    if (is_keyword(code + id_start, id_len, lang)) {
                        APPEND_STR(COLOR_KEYWORD);
                        for (; id_start < i; id_start++) {
                            APPEND_CHAR(code[id_start]);
                        }
                        APPEND_STR(COLOR_RESET);
                    } else {
                        for (; id_start < i; id_start++) {
                            APPEND_CHAR(code[id_start]);
                        }
                    }
                    i--;
                    continue;
                }

                /* Regular character */
                APPEND_CHAR(c);
                break;

            case STATE_STRING:
                APPEND_CHAR(c);
                if (c == '"' && !in_escape) {
                    APPEND_STR(COLOR_RESET);
                    state = STATE_NORMAL;
                }
                break;

            case STATE_CHAR_LITERAL:
                APPEND_CHAR(c);
                if (c == '\'' && !in_escape) {
                    APPEND_STR(COLOR_RESET);
                    state = STATE_NORMAL;
                }
                break;

            case STATE_COMMENT_SINGLE:
                APPEND_CHAR(c);
                if (c == '\n') {
                    APPEND_STR(COLOR_RESET);
                    state = STATE_NORMAL;
                }
                break;

            case STATE_COMMENT_MULTI:
                /* Check for Python triple-quote end */
                if (lang == LANG_PYTHON && c == '"' &&
                    i + 2 < len && code[i+1] == '"' && code[i+2] == '"') {
                    APPEND_CHAR(c);
                    APPEND_CHAR(code[++i]);
                    APPEND_CHAR(code[++i]);
                    APPEND_STR(COLOR_RESET);
                    state = STATE_NORMAL;
                } else if (c == '*' && next_char == '/') {
                    APPEND_CHAR(c);
                    APPEND_CHAR(code[++i]);
                    APPEND_STR(COLOR_RESET);
                    state = STATE_NORMAL;
                } else {
                    APPEND_CHAR(c);
                }
                break;

            case STATE_PREPROCESSOR:
                APPEND_CHAR(c);
                if (c == '\n' && prev_char != '\\') {
                    APPEND_STR(COLOR_RESET);
                    state = STATE_NORMAL;
                }
                break;
        }
    }

    /* Reset color at end if needed */
    if (state != STATE_NORMAL) {
        APPEND_STR(COLOR_RESET);
    }

    output[output_pos] = '\0';

    #undef APPEND_STR
    #undef APPEND_CHAR

    return output;
}

/* ======================== Public API ======================== */

char *syntax_highlight(const char *code, language_id_t lang)
{
    if (code == NULL || lang == LANG_UNKNOWN) {
        return NULL;
    }

    /* Use generic highlighter for all supported languages */
    return highlight_generic(code, lang);
}
