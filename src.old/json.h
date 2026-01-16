/*
 * CodeOSX - Claude CLI for Mac OS X
 * json.h - Minimal JSON parser
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#ifndef CODEOSX_JSON_H
#define CODEOSX_JSON_H

#include "config.h"
#include <stddef.h>

/* JSON value types */
typedef enum {
    JSON_NULL,
    JSON_BOOL,
    JSON_NUMBER,
    JSON_STRING,
    JSON_ARRAY,
    JSON_OBJECT
} json_type_t;

/* JSON value structure */
typedef struct json_value {
    json_type_t type;
    union {
        int bool_val;
        double num_val;
        struct {
            char *str;
            size_t len;
        } string;
        struct {
            struct json_value *items;
            size_t count;
        } array;
        struct {
            char **keys;
            struct json_value *values;
            size_t count;
        } object;
    } v;
} json_value_t;

/*
 * Parse a JSON string.
 * Returns allocated json_value_t on success, NULL on error.
 * Caller must call json_free() when done.
 */
json_value_t *json_parse(const char *json, size_t len);

/*
 * Free a JSON value tree.
 */
void json_free(json_value_t *val);

/*
 * Get object field by key.
 * Returns NULL if not found or val is not an object.
 */
json_value_t *json_get(json_value_t *val, const char *key);

/*
 * Get array element by index.
 * Returns NULL if out of bounds or val is not an array.
 */
json_value_t *json_index(json_value_t *val, size_t index);

/*
 * Get string value.
 * Returns NULL if val is not a string.
 */
const char *json_string(json_value_t *val);

/*
 * Get number value.
 * Returns 0 if val is not a number.
 */
double json_number(json_value_t *val);

/*
 * Get boolean value.
 * Returns 0 if val is not a boolean.
 */
int json_bool(json_value_t *val);

/*
 * Get array length.
 * Returns 0 if val is not an array.
 */
size_t json_array_len(json_value_t *val);

/*
 * Check if value is null.
 */
int json_is_null(json_value_t *val);

/*
 * Build a JSON string with proper escaping.
 * Returns number of bytes written, or -1 on error.
 */
int json_escape_string(const char *str, char *buf, size_t buf_size);

/*
 * Get last parse error message.
 */
const char *json_error_string(void);

#endif /* CODEOSX_JSON_H */
