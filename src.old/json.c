/*
 * CodeOSX - Claude CLI for Mac OS X
 * json.c - Minimal JSON parser
 *
 * A simple recursive descent JSON parser.
 * Optimized for parsing Anthropic API responses.
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#include "json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Parser state */
typedef struct {
    const char *json;
    size_t len;
    size_t pos;
    char error[256];
} parser_t;

static char error_msg[256];

/* Forward declarations */
static json_value_t *parse_value(parser_t *p);

/*
 * Skip whitespace
 */
static void skip_ws(parser_t *p)
{
    while (p->pos < p->len) {
        char c = p->json[p->pos];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
            break;
        }
        p->pos++;
    }
}

/*
 * Peek current character
 */
static char peek(parser_t *p)
{
    skip_ws(p);
    if (p->pos >= p->len) {
        return '\0';
    }
    return p->json[p->pos];
}

/*
 * Consume expected character
 */
static int expect(parser_t *p, char c)
{
    skip_ws(p);
    if (p->pos >= p->len || p->json[p->pos] != c) {
        snprintf(p->error, sizeof(p->error),
                 "Expected '%c' at position %zu", c, p->pos);
        return 0;
    }
    p->pos++;
    return 1;
}

/*
 * Parse a string
 */
static char *parse_string(parser_t *p, size_t *out_len)
{
    size_t start;
    size_t len;
    char *str;
    size_t i, j;
    char c;

    if (!expect(p, '"')) {
        return NULL;
    }

    start = p->pos;

    /* Find end of string */
    while (p->pos < p->len) {
        c = p->json[p->pos];
        if (c == '"') {
            break;
        }
        if (c == '\\') {
            p->pos++;  /* Skip escaped char */
            if (p->pos >= p->len) {
                snprintf(p->error, sizeof(p->error), "Unterminated string");
                return NULL;
            }
        }
        p->pos++;
    }

    if (p->pos >= p->len) {
        snprintf(p->error, sizeof(p->error), "Unterminated string");
        return NULL;
    }

    len = p->pos - start;
    str = (char *)malloc(len + 1);
    if (str == NULL) {
        return NULL;
    }

    /* Copy and unescape */
    j = 0;
    for (i = start; i < p->pos; i++) {
        c = p->json[i];
        if (c == '\\' && i + 1 < p->pos) {
            i++;
            switch (p->json[i]) {
                case '"':  str[j++] = '"';  break;
                case '\\': str[j++] = '\\'; break;
                case '/':  str[j++] = '/';  break;
                case 'b':  str[j++] = '\b'; break;
                case 'f':  str[j++] = '\f'; break;
                case 'n':  str[j++] = '\n'; break;
                case 'r':  str[j++] = '\r'; break;
                case 't':  str[j++] = '\t'; break;
                case 'u':
                    /* Unicode escape - simplified handling */
                    str[j++] = '?';
                    i += 4;
                    break;
                default:
                    str[j++] = p->json[i];
                    break;
            }
        } else {
            str[j++] = c;
        }
    }
    str[j] = '\0';

    if (out_len != NULL) {
        *out_len = j;
    }

    p->pos++;  /* Skip closing quote */
    return str;
}

/*
 * Parse a number
 */
static json_value_t *parse_number(parser_t *p)
{
    json_value_t *val;
    size_t start;
    char buf[64];
    size_t len;

    start = p->pos;

    /* Optional minus */
    if (p->json[p->pos] == '-') {
        p->pos++;
    }

    /* Integer part */
    while (p->pos < p->len && isdigit((unsigned char)p->json[p->pos])) {
        p->pos++;
    }

    /* Decimal part */
    if (p->pos < p->len && p->json[p->pos] == '.') {
        p->pos++;
        while (p->pos < p->len && isdigit((unsigned char)p->json[p->pos])) {
            p->pos++;
        }
    }

    /* Exponent */
    if (p->pos < p->len && (p->json[p->pos] == 'e' || p->json[p->pos] == 'E')) {
        p->pos++;
        if (p->pos < p->len && (p->json[p->pos] == '+' || p->json[p->pos] == '-')) {
            p->pos++;
        }
        while (p->pos < p->len && isdigit((unsigned char)p->json[p->pos])) {
            p->pos++;
        }
    }

    len = p->pos - start;
    if (len >= sizeof(buf)) {
        len = sizeof(buf) - 1;
    }
    memcpy(buf, p->json + start, len);
    buf[len] = '\0';

    val = (json_value_t *)calloc(1, sizeof(json_value_t));
    if (val == NULL) {
        return NULL;
    }

    val->type = JSON_NUMBER;
    val->v.num_val = atof(buf);
    return val;
}

/*
 * Parse an array
 */
static json_value_t *parse_array(parser_t *p)
{
    json_value_t *val;
    json_value_t *item;
    json_value_t *new_items;
    size_t capacity;

    if (!expect(p, '[')) {
        return NULL;
    }

    val = (json_value_t *)calloc(1, sizeof(json_value_t));
    if (val == NULL) {
        return NULL;
    }
    val->type = JSON_ARRAY;
    val->v.array.items = NULL;
    val->v.array.count = 0;
    capacity = 0;

    if (peek(p) == ']') {
        p->pos++;
        return val;
    }

    for (;;) {
        item = parse_value(p);
        if (item == NULL) {
            json_free(val);
            return NULL;
        }

        /* Grow array if needed */
        if (val->v.array.count >= capacity) {
            capacity = capacity == 0 ? 4 : capacity * 2;
            new_items = (json_value_t *)realloc(val->v.array.items,
                                                 capacity * sizeof(json_value_t));
            if (new_items == NULL) {
                json_free(item);
                json_free(val);
                return NULL;
            }
            val->v.array.items = new_items;
        }

        val->v.array.items[val->v.array.count] = *item;
        val->v.array.count++;
        free(item);  /* Free container, contents moved */

        skip_ws(p);
        if (p->pos < p->len && p->json[p->pos] == ',') {
            p->pos++;
        } else {
            break;
        }
    }

    if (!expect(p, ']')) {
        json_free(val);
        return NULL;
    }

    return val;
}

/*
 * Parse an object
 */
static json_value_t *parse_object(parser_t *p)
{
    json_value_t *val;
    json_value_t *item;
    char *key;
    char **new_keys;
    json_value_t *new_values;
    size_t capacity;

    if (!expect(p, '{')) {
        return NULL;
    }

    val = (json_value_t *)calloc(1, sizeof(json_value_t));
    if (val == NULL) {
        return NULL;
    }
    val->type = JSON_OBJECT;
    val->v.object.keys = NULL;
    val->v.object.values = NULL;
    val->v.object.count = 0;
    capacity = 0;

    if (peek(p) == '}') {
        p->pos++;
        return val;
    }

    for (;;) {
        /* Parse key */
        key = parse_string(p, NULL);
        if (key == NULL) {
            json_free(val);
            return NULL;
        }

        if (!expect(p, ':')) {
            free(key);
            json_free(val);
            return NULL;
        }

        /* Parse value */
        item = parse_value(p);
        if (item == NULL) {
            free(key);
            json_free(val);
            return NULL;
        }

        /* Grow arrays if needed */
        if (val->v.object.count >= capacity) {
            capacity = capacity == 0 ? 4 : capacity * 2;
            new_keys = (char **)realloc(val->v.object.keys,
                                        capacity * sizeof(char *));
            new_values = (json_value_t *)realloc(val->v.object.values,
                                                  capacity * sizeof(json_value_t));
            if (new_keys == NULL || new_values == NULL) {
                free(key);
                json_free(item);
                json_free(val);
                return NULL;
            }
            val->v.object.keys = new_keys;
            val->v.object.values = new_values;
        }

        val->v.object.keys[val->v.object.count] = key;
        val->v.object.values[val->v.object.count] = *item;
        val->v.object.count++;
        free(item);  /* Free container, contents moved */

        skip_ws(p);
        if (p->pos < p->len && p->json[p->pos] == ',') {
            p->pos++;
        } else {
            break;
        }
    }

    if (!expect(p, '}')) {
        json_free(val);
        return NULL;
    }

    return val;
}

/*
 * Parse any value
 */
static json_value_t *parse_value(parser_t *p)
{
    json_value_t *val;
    char c;
    char *str;
    size_t len;

    c = peek(p);

    if (c == '{') {
        return parse_object(p);
    }
    if (c == '[') {
        return parse_array(p);
    }
    if (c == '"') {
        str = parse_string(p, &len);
        if (str == NULL) {
            return NULL;
        }
        val = (json_value_t *)calloc(1, sizeof(json_value_t));
        if (val == NULL) {
            free(str);
            return NULL;
        }
        val->type = JSON_STRING;
        val->v.string.str = str;
        val->v.string.len = len;
        return val;
    }
    if (c == '-' || isdigit((unsigned char)c)) {
        return parse_number(p);
    }
    if (strncmp(p->json + p->pos, "true", 4) == 0) {
        p->pos += 4;
        val = (json_value_t *)calloc(1, sizeof(json_value_t));
        if (val == NULL) return NULL;
        val->type = JSON_BOOL;
        val->v.bool_val = 1;
        return val;
    }
    if (strncmp(p->json + p->pos, "false", 5) == 0) {
        p->pos += 5;
        val = (json_value_t *)calloc(1, sizeof(json_value_t));
        if (val == NULL) return NULL;
        val->type = JSON_BOOL;
        val->v.bool_val = 0;
        return val;
    }
    if (strncmp(p->json + p->pos, "null", 4) == 0) {
        p->pos += 4;
        val = (json_value_t *)calloc(1, sizeof(json_value_t));
        if (val == NULL) return NULL;
        val->type = JSON_NULL;
        return val;
    }

    snprintf(p->error, sizeof(p->error),
             "Unexpected character '%c' at position %zu", c, p->pos);
    return NULL;
}

json_value_t *json_parse(const char *json, size_t len)
{
    parser_t p;
    json_value_t *val;

    p.json = json;
    p.len = len;
    p.pos = 0;
    p.error[0] = '\0';

    val = parse_value(&p);

    if (val == NULL && p.error[0] != '\0') {
        strncpy(error_msg, p.error, sizeof(error_msg) - 1);
        error_msg[sizeof(error_msg) - 1] = '\0';
    }

    return val;
}

/*
 * Free contents of a json_value without freeing the value struct itself
 * Used for inline/embedded values in arrays and objects
 */
static void json_free_contents(json_value_t *val)
{
    size_t i;

    if (val == NULL) {
        return;
    }

    switch (val->type) {
        case JSON_STRING:
            free(val->v.string.str);
            val->v.string.str = NULL;
            break;

        case JSON_ARRAY:
            for (i = 0; i < val->v.array.count; i++) {
                json_free_contents(&val->v.array.items[i]);
            }
            free(val->v.array.items);
            val->v.array.items = NULL;
            break;

        case JSON_OBJECT:
            for (i = 0; i < val->v.object.count; i++) {
                free(val->v.object.keys[i]);
                json_free_contents(&val->v.object.values[i]);
            }
            free(val->v.object.keys);
            free(val->v.object.values);
            val->v.object.keys = NULL;
            val->v.object.values = NULL;
            break;

        default:
            break;
    }
}

void json_free(json_value_t *val)
{
    if (val == NULL) {
        return;
    }

    json_free_contents(val);
    free(val);
}

json_value_t *json_get(json_value_t *val, const char *key)
{
    size_t i;

    if (val == NULL || val->type != JSON_OBJECT) {
        return NULL;
    }

    for (i = 0; i < val->v.object.count; i++) {
        if (strcmp(val->v.object.keys[i], key) == 0) {
            return &val->v.object.values[i];
        }
    }

    return NULL;
}

json_value_t *json_index(json_value_t *val, size_t index)
{
    if (val == NULL || val->type != JSON_ARRAY) {
        return NULL;
    }

    if (index >= val->v.array.count) {
        return NULL;
    }

    return &val->v.array.items[index];
}

const char *json_string(json_value_t *val)
{
    if (val == NULL || val->type != JSON_STRING) {
        return NULL;
    }
    return val->v.string.str;
}

double json_number(json_value_t *val)
{
    if (val == NULL || val->type != JSON_NUMBER) {
        return 0.0;
    }
    return val->v.num_val;
}

int json_bool(json_value_t *val)
{
    if (val == NULL || val->type != JSON_BOOL) {
        return 0;
    }
    return val->v.bool_val;
}

size_t json_array_len(json_value_t *val)
{
    if (val == NULL || val->type != JSON_ARRAY) {
        return 0;
    }
    return val->v.array.count;
}

int json_is_null(json_value_t *val)
{
    return val != NULL && val->type == JSON_NULL;
}

int json_escape_string(const char *str, char *buf, size_t buf_size)
{
    size_t i, j;
    unsigned char c;

    j = 0;

    /* Opening quote */
    if (j < buf_size) buf[j++] = '"';

    for (i = 0; str[i] != '\0' && j < buf_size - 2; i++) {
        c = (unsigned char)str[i];

        if (c == '"' || c == '\\') {
            if (j + 2 >= buf_size) break;
            buf[j++] = '\\';
            buf[j++] = (char)c;
        } else if (c == '\n') {
            if (j + 2 >= buf_size) break;
            buf[j++] = '\\';
            buf[j++] = 'n';
        } else if (c == '\r') {
            if (j + 2 >= buf_size) break;
            buf[j++] = '\\';
            buf[j++] = 'r';
        } else if (c == '\t') {
            if (j + 2 >= buf_size) break;
            buf[j++] = '\\';
            buf[j++] = 't';
        } else if (c < 32) {
            /* Control character - skip or use \uXXXX */
            if (j + 6 >= buf_size) break;
            j += snprintf(buf + j, buf_size - j, "\\u%04x", c);
        } else {
            buf[j++] = (char)c;
        }
    }

    /* Closing quote */
    if (j < buf_size) buf[j++] = '"';
    if (j < buf_size) buf[j] = '\0';

    return (int)j;
}

const char *json_error_string(void)
{
    return error_msg;
}
