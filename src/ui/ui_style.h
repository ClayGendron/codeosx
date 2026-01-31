/*
 * ui_style.h - Style management for CodeOSX UI library
 *
 * Provides style presets and ANSI escape code generation
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_STYLE_H
#define UI_STYLE_H

#include "ui_types.h"

/* ============================================================================
 * Style Presets
 * ============================================================================
 * Common styles for consistent UI appearance
 */

/* Default style (no formatting) */
extern const ui_style_t UI_STYLE_DEFAULT;

/* Text emphasis */
extern const ui_style_t UI_STYLE_BOLD;
extern const ui_style_t UI_STYLE_DIM;
extern const ui_style_t UI_STYLE_UNDERLINE;
extern const ui_style_t UI_STYLE_ITALIC;

/* Semantic colors */
extern const ui_style_t UI_STYLE_ERROR;      /* Red foreground */
extern const ui_style_t UI_STYLE_WARNING;    /* Yellow foreground */
extern const ui_style_t UI_STYLE_SUCCESS;    /* Green foreground */
extern const ui_style_t UI_STYLE_INFO;       /* Cyan foreground */

/* UI elements */
extern const ui_style_t UI_STYLE_HIGHLIGHT;  /* Reverse video */
extern const ui_style_t UI_STYLE_SELECTED;   /* Bold + reverse */
extern const ui_style_t UI_STYLE_MUTED;      /* Dim text */
extern const ui_style_t UI_STYLE_BORDER;     /* Dim for borders */

/* ============================================================================
 * Style Functions
 * ============================================================================
 */

/*
 * Initialize a style with default values (no formatting)
 */
void ui_style_init(ui_style_t *style);

/*
 * Create a style with foreground color
 */
ui_style_t ui_style_fg(int color);

/*
 * Create a style with background color
 */
ui_style_t ui_style_bg(int color);

/*
 * Create a style with both foreground and background
 */
ui_style_t ui_style_colors(int fg, int bg);

/*
 * Merge two styles (second style overrides non-default values of first)
 */
ui_style_t ui_style_merge(ui_style_t base, ui_style_t overlay);

/*
 * Add bold to a style
 */
ui_style_t ui_style_add_bold(ui_style_t style);

/*
 * Add underline to a style
 */
ui_style_t ui_style_add_underline(ui_style_t style);

/*
 * Add reverse video to a style
 */
ui_style_t ui_style_add_reverse(ui_style_t style);

/*
 * Check if two styles are equal
 */
int ui_style_equals(const ui_style_t *a, const ui_style_t *b);

/* ============================================================================
 * ANSI Code Generation
 * ============================================================================
 */

/*
 * Write ANSI escape codes to apply a style to a buffer
 * Returns number of bytes written (not including null terminator)
 * Buffer should be at least 64 bytes
 */
int ui_style_to_ansi(const ui_style_t *style, char *buffer, int buffer_size);

/*
 * Write ANSI escape codes for transition from one style to another
 * Optimizes output by only changing what differs
 * Returns number of bytes written
 * Buffer should be at least 64 bytes
 */
int ui_style_transition(const ui_style_t *from, const ui_style_t *to,
                        char *buffer, int buffer_size);

/*
 * Write ANSI reset code to buffer
 * Returns number of bytes written
 */
int ui_style_reset_ansi(char *buffer, int buffer_size);

/*
 * Apply style to a cell
 */
void ui_style_apply_to_cell(ui_cell_t *cell, const ui_style_t *style);

/*
 * Extract style from a cell
 */
ui_style_t ui_style_from_cell(const ui_cell_t *cell);

/* ============================================================================
 * Border Set Functions
 * ============================================================================
 */

/*
 * Get border character set for a border type
 */
const ui_border_set_t* ui_get_border_set(ui_border_type_t type);

/*
 * Get border character set based on terminal capabilities
 * Falls back to ASCII if unicode not supported
 */
const ui_border_set_t* ui_get_border_set_safe(ui_border_type_t type, int unicode_supported);

#endif /* UI_STYLE_H */
