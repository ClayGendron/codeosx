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

/*
 * Word lists are packed "a\0b\0...\0\0" strings, not pointer arrays: no
 * relocations, no writable data, and half the size.
 */
/* C keywords */
static const char C_KEYWORDS[] =
    "auto\0" "break\0" "case\0" "char\0" "const\0" "continue\0" "default\0"
    "do\0" "double\0" "else\0" "enum\0" "extern\0" "float\0" "for\0" "goto\0"
    "if\0" "int\0" "long\0" "register\0" "return\0" "short\0" "signed\0"
    "sizeof\0" "static\0" "struct\0" "switch\0" "typedef\0" "union\0"
    "unsigned\0" "void\0" "volatile\0" "while\0";

/* C types */
static const char C_TYPES[] =
    "size_t\0" "ssize_t\0" "ptrdiff_t\0" "intptr_t\0" "uintptr_t\0" "int8_t\0"
    "int16_t\0" "int32_t\0" "int64_t\0" "uint8_t\0" "uint16_t\0" "uint32_t\0"
    "uint64_t\0" "FILE\0" "NULL\0";

/* C++ additions (C keywords are checked too) */
static const char CPP_KEYWORDS[] =
    "alignas\0" "alignof\0" "and\0" "and_eq\0" "asm\0" "bitand\0" "bitor\0"
    "bool\0" "catch\0" "char16_t\0" "char32_t\0" "class\0" "compl\0"
    "constexpr\0" "const_cast\0" "decltype\0" "delete\0" "dynamic_cast\0"
    "explicit\0" "export\0" "false\0" "friend\0" "inline\0" "mutable\0"
    "namespace\0" "new\0" "noexcept\0" "not\0" "not_eq\0" "nullptr\0"
    "operator\0" "or\0" "or_eq\0" "private\0" "protected\0" "public\0"
    "reinterpret_cast\0" "static_assert\0" "static_cast\0" "template\0"
    "this\0" "thread_local\0" "throw\0" "true\0" "try\0" "typeid\0"
    "typename\0" "using\0" "virtual\0" "wchar_t\0" "xor\0" "xor_eq\0";

/* Objective-C additions (C keywords are checked too) */
static const char OBJC_KEYWORDS[] =
    "@interface\0" "@implementation\0" "@protocol\0" "@end\0" "@private\0"
    "@protected\0" "@public\0" "@class\0" "@selector\0" "@encode\0"
    "@synchronized\0" "@try\0" "@catch\0" "@finally\0" "@throw\0"
    "@property\0" "@synthesize\0" "@dynamic\0" "@required\0" "@optional\0"
    "id\0" "nil\0" "YES\0" "NO\0" "self\0" "super\0";

/* Python keywords */
static const char PYTHON_KEYWORDS[] =
    "False\0" "None\0" "True\0" "and\0" "as\0" "assert\0" "async\0" "await\0"
    "break\0" "class\0" "continue\0" "def\0" "del\0" "elif\0" "else\0"
    "except\0" "finally\0" "for\0" "from\0" "global\0" "if\0" "import\0"
    "in\0" "is\0" "lambda\0" "nonlocal\0" "not\0" "or\0" "pass\0" "raise\0"
    "return\0" "try\0" "while\0" "with\0" "yield\0";

/* Python builtins */
static const char PYTHON_BUILTINS[] =
    "abs\0" "all\0" "any\0" "ascii\0" "bin\0" "bool\0" "bytearray\0" "bytes\0"
    "callable\0" "chr\0" "classmethod\0" "compile\0" "complex\0" "delattr\0"
    "dict\0" "dir\0" "divmod\0" "enumerate\0" "eval\0" "exec\0" "filter\0"
    "float\0" "format\0" "frozenset\0" "getattr\0" "globals\0" "hasattr\0"
    "hash\0" "help\0" "hex\0" "id\0" "input\0" "int\0" "isinstance\0"
    "issubclass\0" "iter\0" "len\0" "list\0" "locals\0" "map\0" "max\0"
    "memoryview\0" "min\0" "next\0" "object\0" "oct\0" "open\0" "ord\0"
    "pow\0" "print\0" "property\0" "range\0" "repr\0" "reversed\0" "round\0"
    "set\0" "setattr\0" "slice\0" "sorted\0" "staticmethod\0" "str\0" "sum\0"
    "super\0" "tuple\0" "type\0" "vars\0" "zip\0";

/* JavaScript keywords */
static const char JS_KEYWORDS[] =
    "async\0" "await\0" "break\0" "case\0" "catch\0" "class\0" "const\0"
    "continue\0" "debugger\0" "default\0" "delete\0" "do\0" "else\0"
    "export\0" "extends\0" "false\0" "finally\0" "for\0" "function\0" "if\0"
    "import\0" "in\0" "instanceof\0" "let\0" "new\0" "null\0" "return\0"
    "static\0" "super\0" "switch\0" "this\0" "throw\0" "true\0" "try\0"
    "typeof\0" "undefined\0" "var\0" "void\0" "while\0" "with\0" "yield\0";

/* Bash keywords */
static const char BASH_KEYWORDS[] =
    "if\0" "then\0" "else\0" "elif\0" "fi\0" "case\0" "in\0" "esac\0" "for\0"
    "while\0" "until\0" "do\0" "done\0" "function\0" "return\0" "export\0"
    "local\0" "readonly\0" "declare\0" "typeset\0" "unset\0" "shift\0"
    "break\0" "continue\0" "exit\0" "select\0";

/* Bash builtins */
static const char BASH_BUILTINS[] =
    "echo\0" "printf\0" "read\0" "cd\0" "pwd\0" "pushd\0" "popd\0" "dirs\0"
    "let\0" "eval\0" "exec\0" "source\0" "alias\0" "unalias\0" "set\0"
    "unset\0" "test\0" "kill\0" "jobs\0" "bg\0" "fg\0" "wait\0" "trap\0"
    "true\0" "false\0";

/* Java keywords */
static const char JAVA_KEYWORDS[] =
    "abstract\0" "assert\0" "boolean\0" "break\0" "byte\0" "case\0" "catch\0"
    "char\0" "class\0" "const\0" "continue\0" "default\0" "do\0" "double\0"
    "else\0" "enum\0" "extends\0" "false\0" "final\0" "finally\0" "float\0"
    "for\0" "goto\0" "if\0" "implements\0" "import\0" "instanceof\0" "int\0"
    "interface\0" "long\0" "native\0" "new\0" "null\0" "package\0" "private\0"
    "protected\0" "public\0" "return\0" "short\0" "static\0" "strictfp\0"
    "super\0" "switch\0" "synchronized\0" "this\0" "throw\0" "throws\0"
    "transient\0" "true\0" "try\0" "void\0" "volatile\0" "while\0";

/* SQL keywords (case insensitive) */
static const char SQL_KEYWORDS[] =
    "SELECT\0" "FROM\0" "WHERE\0" "INSERT\0" "UPDATE\0" "DELETE\0" "CREATE\0"
    "DROP\0" "ALTER\0" "TABLE\0" "INDEX\0" "VIEW\0" "JOIN\0" "LEFT\0"
    "RIGHT\0" "INNER\0" "OUTER\0" "ON\0" "AS\0" "AND\0" "OR\0" "NOT\0" "IN\0"
    "EXISTS\0" "BETWEEN\0" "LIKE\0" "NULL\0" "IS\0" "ORDER\0" "BY\0" "GROUP\0"
    "HAVING\0" "LIMIT\0" "OFFSET\0" "DISTINCT\0" "COUNT\0" "SUM\0" "AVG\0"
    "MIN\0" "MAX\0" "PRIMARY\0" "KEY\0" "FOREIGN\0" "REFERENCES\0"
    "CONSTRAINT\0" "DEFAULT\0" "AUTO_INCREMENT\0" "UNIQUE\0" "CHECK\0";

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

/* Is word[0..len) in a packed list? */
static int in_list(const char *list, const char *word, int len, int nocase)
{
    const char *p;
    int n;

    for (p = list; *p != '\0'; p += n + 1) {
        n = (int)strlen(p);
        if (n == len && (nocase ? strncasecmp(word, p, len)
                                : strncmp(word, p, len)) == 0) {
            return 1;
        }
    }
    return 0;
}

static int is_keyword(const char *word, int len, language_id_t lang)
{
    switch (lang) {
        case LANG_C:       return in_list(C_KEYWORDS, word, len, 0);
        case LANG_CPP:     return in_list(C_KEYWORDS, word, len, 0)
                               || in_list(CPP_KEYWORDS, word, len, 0);
        case LANG_OBJC:    return in_list(C_KEYWORDS, word, len, 0)
                               || in_list(OBJC_KEYWORDS, word, len, 0);
        case LANG_PYTHON:  return in_list(PYTHON_KEYWORDS, word, len, 0)
                               || in_list(PYTHON_BUILTINS, word, len, 0);
        case LANG_JAVASCRIPT: return in_list(JS_KEYWORDS, word, len, 0);
        case LANG_BASH:    return in_list(BASH_KEYWORDS, word, len, 0)
                               || in_list(BASH_BUILTINS, word, len, 0);
        case LANG_JAVA:    return in_list(JAVA_KEYWORDS, word, len, 0);
        case LANG_SQL:     return in_list(SQL_KEYWORDS, word, len, 1);
        default:           return 0;
    }
}

static int is_type(const char *word, int len, language_id_t lang)
{
    if (lang != LANG_C && lang != LANG_CPP && lang != LANG_OBJC) {
        return 0;
    }
    if (in_list(C_TYPES, word, len, 0)) {
        return 1;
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
