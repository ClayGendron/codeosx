/*
 * ui_text.c - Text utilities for CodeOSX UI library
 *
 * Provides text width calculation, truncation with ellipsis, and word wrapping
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_text.h"
#include <string.h>

/* ============================================================================
 * Text Width Calculation
 * ============================================================================
 */

int ui_text_width(const char *text)
{
    if (!text) return 0;
    return (int)strlen(text);
}

int ui_text_width_n(const char *text, int n)
{
    int len;
    if (!text || n <= 0) return 0;
    len = (int)strlen(text);
    return n < len ? n : len;
}

int ui_text_bytes_for_width(const char *text, int max_width)
{
    int len;
    if (!text || max_width <= 0) return 0;
    len = (int)strlen(text);
    return len < max_width ? len : max_width;
}

/* ============================================================================
 * Text Truncation
 * ============================================================================
 */

int ui_text_truncate(const char *text, int max_width,
                     ui_truncate_mode_t mode,
                     char *output, int output_size)
{
    return ui_text_truncate_with(text, max_width, mode, "...", output, output_size);
}

int ui_text_truncate_with(const char *text, int max_width,
                          ui_truncate_mode_t mode,
                          const char *ellipsis,
                          char *output, int output_size)
{
    int text_len;
    int ellipsis_len;
    int copy_len;
    int out_pos = 0;

    if (!output || output_size <= 0) return 0;
    output[0] = '\0';

    if (!text || max_width <= 0) return 0;

    text_len = (int)strlen(text);
    ellipsis_len = ellipsis ? (int)strlen(ellipsis) : 0;

    /* If text fits, just copy it */
    if (text_len <= max_width) {
        copy_len = text_len < output_size - 1 ? text_len : output_size - 1;
        memcpy(output, text, copy_len);
        output[copy_len] = '\0';
        return copy_len;
    }

    /* Need to truncate */
    if (ellipsis_len >= max_width) {
        /* Ellipsis itself is too long, just copy what we can */
        copy_len = max_width < output_size - 1 ? max_width : output_size - 1;
        memcpy(output, text, copy_len);
        output[copy_len] = '\0';
        return copy_len;
    }

    switch (mode) {
        case UI_TRUNCATE_END:
            /* "Hello..." */
            copy_len = max_width - ellipsis_len;
            if (copy_len > output_size - ellipsis_len - 1) {
                copy_len = output_size - ellipsis_len - 1;
            }
            if (copy_len > 0) {
                memcpy(output, text, copy_len);
                out_pos = copy_len;
            }
            if (ellipsis && out_pos + ellipsis_len < output_size) {
                memcpy(output + out_pos, ellipsis, ellipsis_len);
                out_pos += ellipsis_len;
            }
            output[out_pos] = '\0';
            break;

        case UI_TRUNCATE_START:
            /* "...World" */
            if (ellipsis && ellipsis_len < output_size) {
                memcpy(output, ellipsis, ellipsis_len);
                out_pos = ellipsis_len;
            }
            copy_len = max_width - ellipsis_len;
            if (copy_len > output_size - out_pos - 1) {
                copy_len = output_size - out_pos - 1;
            }
            if (copy_len > 0) {
                memcpy(output + out_pos, text + text_len - copy_len, copy_len);
                out_pos += copy_len;
            }
            output[out_pos] = '\0';
            break;

        case UI_TRUNCATE_MIDDLE: {
            /* "Hel...rld" */
            int left_len, right_len;
            int avail = max_width - ellipsis_len;
            left_len = avail / 2;
            right_len = avail - left_len;

            /* Copy left part */
            if (left_len > output_size - 1) {
                left_len = output_size - 1;
            }
            if (left_len > 0) {
                memcpy(output, text, left_len);
                out_pos = left_len;
            }

            /* Copy ellipsis */
            if (ellipsis && out_pos + ellipsis_len < output_size) {
                memcpy(output + out_pos, ellipsis, ellipsis_len);
                out_pos += ellipsis_len;
            }

            /* Copy right part */
            if (right_len > output_size - out_pos - 1) {
                right_len = output_size - out_pos - 1;
            }
            if (right_len > 0) {
                memcpy(output + out_pos, text + text_len - right_len, right_len);
                out_pos += right_len;
            }
            output[out_pos] = '\0';
            break;
        }
    }

    return out_pos;
}

/* ============================================================================
 * Word Wrapping
 * ============================================================================
 */

int ui_text_wrap(char *text, int width, ui_wrap_result_t *result)
{
    char *line_start;
    char *last_space;
    char *p;
    int col;

    if (!result) return 0;
    result->count = 0;

    if (!text || width <= 0) return 0;

    line_start = text;
    last_space = NULL;
    p = text;
    col = 0;

    while (*p && result->count < UI_TEXT_MAX_LINES) {
        if (*p == '\n') {
            /* Explicit line break */
            result->lines[result->count] = line_start;
            result->lengths[result->count] = (int)(p - line_start);
            result->count++;
            *p = '\0';
            p++;
            line_start = p;
            last_space = NULL;
            col = 0;
            continue;
        }

        if (*p == ' ') {
            last_space = p;
        }

        col++;

        if (col > width) {
            /* Need to wrap */
            if (last_space && last_space > line_start) {
                /* Break at last space */
                result->lines[result->count] = line_start;
                result->lengths[result->count] = (int)(last_space - line_start);
                result->count++;
                *last_space = '\0';
                line_start = last_space + 1;
                col = (int)(p - line_start) + 1;
                last_space = NULL;
            } else {
                /* No space found, break mid-word */
                result->lines[result->count] = line_start;
                result->lengths[result->count] = (int)(p - line_start);
                result->count++;
                line_start = p;
                col = 1;
                last_space = NULL;
            }
        }

        p++;
    }

    /* Add final line if any content remains */
    if (p > line_start && result->count < UI_TEXT_MAX_LINES) {
        result->lines[result->count] = line_start;
        result->lengths[result->count] = (int)(p - line_start);
        result->count++;
    }

    return result->count;
}

int ui_text_wrap_copy(const char *text, int width,
                      char *buffer, int buffer_size,
                      ui_wrap_result_t *result)
{
    int len;

    if (!result) return 0;
    result->count = 0;

    if (!text || !buffer || buffer_size <= 0 || width <= 0) return 0;

    /* Copy text to buffer */
    len = (int)strlen(text);
    if (len >= buffer_size) {
        len = buffer_size - 1;
    }
    memcpy(buffer, text, len);
    buffer[len] = '\0';

    return ui_text_wrap(buffer, width, result);
}

int ui_text_wrap_height(const char *text, int width)
{
    const char *p;
    int col = 0;
    int lines = 1;
    const char *last_space = NULL;
    const char *line_start;

    if (!text || width <= 0) return 0;
    if (*text == '\0') return 0;

    line_start = text;
    p = text;

    while (*p) {
        if (*p == '\n') {
            lines++;
            col = 0;
            p++;
            line_start = p;
            last_space = NULL;
            continue;
        }

        if (*p == ' ') {
            last_space = p;
        }

        col++;

        if (col > width) {
            lines++;
            if (last_space && last_space > line_start) {
                p = last_space + 1;
                col = 0;
                line_start = p;
            } else {
                col = 1;
                line_start = p;
            }
            last_space = NULL;
            continue;
        }

        p++;
    }

    return lines;
}

/* ============================================================================
 * Text Line Iteration
 * ============================================================================
 */

void ui_line_iter_init(ui_line_iter_t *iter, const char *text, int width)
{
    if (iter) {
        iter->text = text;
        iter->current = text;
        iter->width = width > 0 ? width : 80;
    }
}

const char* ui_line_iter_next(ui_line_iter_t *iter, int *length)
{
    const char *start;
    const char *p;
    const char *last_space;
    int col;

    if (!iter || !iter->current || *iter->current == '\0') {
        if (length) *length = 0;
        return NULL;
    }

    start = iter->current;
    p = start;
    last_space = NULL;
    col = 0;

    while (*p) {
        if (*p == '\n') {
            /* Explicit line break */
            if (length) *length = (int)(p - start);
            iter->current = p + 1;
            return start;
        }

        if (*p == ' ') {
            last_space = p;
        }

        col++;

        if (col > iter->width) {
            /* Need to wrap */
            if (last_space && last_space > start) {
                if (length) *length = (int)(last_space - start);
                iter->current = last_space + 1;
            } else {
                if (length) *length = (int)(p - start);
                iter->current = p;
            }
            return start;
        }

        p++;
    }

    /* End of text */
    if (length) *length = (int)(p - start);
    iter->current = p;
    return start;
}

/* ============================================================================
 * String Utilities
 * ============================================================================
 */

int ui_char_is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

int ui_char_is_word_boundary(char c)
{
    return ui_char_is_space(c) || c == '-' || c == '/' || c == '\\' ||
           c == '.' || c == ',' || c == ';' || c == ':' ||
           c == '!' || c == '?' || c == '\0';
}

const char* ui_text_skip_space(const char *text)
{
    if (!text) return NULL;
    while (*text && ui_char_is_space(*text)) {
        text++;
    }
    return text;
}

const char* ui_text_find_space(const char *text)
{
    if (!text) return NULL;
    while (*text && !ui_char_is_space(*text)) {
        text++;
    }
    return text;
}

const char* ui_text_find_word_end(const char *text)
{
    if (!text) return NULL;
    while (*text && !ui_char_is_word_boundary(*text)) {
        text++;
    }
    return text;
}

int ui_text_copy(char *dest, const char *src, int max_len)
{
    int len;

    if (!dest || max_len <= 0) return 0;
    dest[0] = '\0';

    if (!src) return 0;

    len = (int)strlen(src);
    if (len >= max_len) {
        len = max_len - 1;
    }

    memcpy(dest, src, len);
    dest[len] = '\0';

    return len;
}

int ui_text_pad(char *output, int output_size, const char *text, int width, ui_align_t align)
{
    int text_len;
    int pad_left, pad_right;
    int out_pos = 0;
    int i;

    if (!output || output_size <= 0) return 0;
    output[0] = '\0';

    if (!text) text = "";
    text_len = (int)strlen(text);

    if (text_len >= width) {
        /* No padding needed, just copy */
        return ui_text_copy(output, text, output_size);
    }

    switch (align) {
        case UI_ALIGN_LEFT:
            pad_left = 0;
            pad_right = width - text_len;
            break;
        case UI_ALIGN_CENTER:
            pad_left = (width - text_len) / 2;
            pad_right = width - text_len - pad_left;
            break;
        case UI_ALIGN_RIGHT:
            pad_left = width - text_len;
            pad_right = 0;
            break;
        default:
            pad_left = 0;
            pad_right = 0;
    }

    /* Left padding */
    for (i = 0; i < pad_left && out_pos < output_size - 1; i++) {
        output[out_pos++] = ' ';
    }

    /* Text */
    for (i = 0; i < text_len && out_pos < output_size - 1; i++) {
        output[out_pos++] = text[i];
    }

    /* Right padding */
    for (i = 0; i < pad_right && out_pos < output_size - 1; i++) {
        output[out_pos++] = ' ';
    }

    output[out_pos] = '\0';
    return out_pos;
}
