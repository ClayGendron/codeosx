/*
 * ui_text.h - Text utilities for CodeOSX UI library
 *
 * Provides text width calculation, truncation with ellipsis, and word wrapping
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_TEXT_H
#define UI_TEXT_H

#include "ui_types.h"

/* Maximum wrapped lines */
#define UI_TEXT_MAX_LINES 256

/* ============================================================================
 * Text Width Calculation
 * ============================================================================
 */

/*
 * Get display width of a string (accounting for wide characters if supported)
 * For now, treats each byte as one column (ASCII-only)
 */
int ui_text_width(const char *text);

/*
 * Get display width of first n bytes
 */
int ui_text_width_n(const char *text, int n);

/*
 * Get number of bytes that fit within a given width
 */
int ui_text_bytes_for_width(const char *text, int max_width);

/* ============================================================================
 * Text Truncation
 * ============================================================================
 */

/* Truncation mode */
typedef enum {
    UI_TRUNCATE_END,    /* Truncate at end: "Hello..." */
    UI_TRUNCATE_START,  /* Truncate at start: "...World" */
    UI_TRUNCATE_MIDDLE  /* Truncate in middle: "Hel...rld" */
} ui_truncate_mode_t;

/*
 * Truncate text to fit within max_width columns
 * Writes result to output buffer (must be at least max_width + 1 bytes)
 * Returns number of bytes written (excluding null terminator)
 */
int ui_text_truncate(const char *text, int max_width,
                     ui_truncate_mode_t mode,
                     char *output, int output_size);

/*
 * Truncate text with custom ellipsis string
 */
int ui_text_truncate_with(const char *text, int max_width,
                          ui_truncate_mode_t mode,
                          const char *ellipsis,
                          char *output, int output_size);

/* ============================================================================
 * Word Wrapping
 * ============================================================================
 */

/*
 * Wrapped text result
 */
typedef struct {
    const char *lines[UI_TEXT_MAX_LINES];  /* Pointers into original text */
    int lengths[UI_TEXT_MAX_LINES];        /* Length of each line */
    int count;                             /* Number of lines */
} ui_wrap_result_t;

/*
 * Wrap text to fit within width
 * Modifies text in place (replaces spaces with nulls)
 * Returns number of lines
 */
int ui_text_wrap(char *text, int width, ui_wrap_result_t *result);

/*
 * Wrap text without modifying original (copies to buffer)
 * Returns number of lines
 */
int ui_text_wrap_copy(const char *text, int width,
                      char *buffer, int buffer_size,
                      ui_wrap_result_t *result);

/*
 * Get required height for wrapped text
 */
int ui_text_wrap_height(const char *text, int width);

/* ============================================================================
 * Text Line Iteration
 * ============================================================================
 */

/*
 * Line iterator state
 */
typedef struct {
    const char *text;     /* Original text */
    const char *current;  /* Current position */
    int width;            /* Wrap width */
} ui_line_iter_t;

/*
 * Initialize line iterator
 */
void ui_line_iter_init(ui_line_iter_t *iter, const char *text, int width);

/*
 * Get next line
 * Returns pointer to start of line, sets *length to line length
 * Returns NULL when no more lines
 */
const char* ui_line_iter_next(ui_line_iter_t *iter, int *length);

/* ============================================================================
 * String Utilities
 * ============================================================================
 */

/*
 * Check if character is whitespace
 */
int ui_char_is_space(char c);

/*
 * Check if character is word boundary
 */
int ui_char_is_word_boundary(char c);

/*
 * Skip leading whitespace
 */
const char* ui_text_skip_space(const char *text);

/*
 * Find next whitespace
 */
const char* ui_text_find_space(const char *text);

/*
 * Find next word boundary
 */
const char* ui_text_find_word_end(const char *text);

/*
 * Copy string with length limit
 * Always null-terminates
 * Returns number of bytes copied (excluding null)
 */
int ui_text_copy(char *dest, const char *src, int max_len);

/*
 * Pad string to width with spaces
 * Returns number of bytes written
 */
int ui_text_pad(char *output, int output_size, const char *text, int width, ui_align_t align);

#endif /* UI_TEXT_H */
