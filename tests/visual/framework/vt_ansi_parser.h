/* Visual Testing - ANSI Parser Header
 * Parses ANSI escape sequences from terminal output and builds 2D grid state
 * GNU C89 compatible
 */

#ifndef VT_ANSI_PARSER_H
#define VT_ANSI_PARSER_H

#include <stddef.h>  /* For size_t */

/* Maximum terminal dimensions */
#define VT_MAX_LINES 100
#define VT_MAX_COLS 200

/* Cell attributes */
typedef struct {
    char ch;           /* Character at this position */
    int bold;          /* Bold attribute (0 or 1) */
    int dim;           /* Dim attribute (0 or 1) */
    int underline;     /* Underline attribute (0 or 1) */
    int reverse;       /* Reverse video (0 or 1) */
    int fg_color;      /* Foreground color (-1 = default, 0-255) */
    int bg_color;      /* Background color (-1 = default, 0-255) */
} vt_cell_t;

/* Terminal screen state */
typedef struct {
    vt_cell_t cells[VT_MAX_LINES][VT_MAX_COLS];
    int num_lines;     /* Number of lines with content */
    int cursor_row;    /* Current cursor row (0-based) */
    int cursor_col;    /* Current cursor column (0-based) */
    int visible_cursor;/* Cursor visibility flag */
    int width;         /* Terminal width */
    int height;        /* Terminal height */
} vt_screen_state_t;

/* Parse options */
typedef struct {
    int strip_trailing_spaces;  /* Remove trailing spaces from lines */
    int normalize_colors;        /* Map all colors to basic 8 colors */
} vt_parse_options_t;

/* Initialize screen state */
void vt_screen_init(vt_screen_state_t *state, int width, int height);

/* Parse ANSI text into screen state */
int vt_parse_ansi(const char *input,
                  vt_screen_state_t *state,
                  const vt_parse_options_t *options);

/* Extract plain text without ANSI codes */
int vt_extract_text(const char *input, char *output, size_t output_size);

/* Get character at position (returns 0 if out of bounds) */
char vt_get_char(const vt_screen_state_t *state, int row, int col);

/* Get cell at position (returns NULL if out of bounds) */
const vt_cell_t* vt_get_cell(const vt_screen_state_t *state, int row, int col);

/* Get line as string (returns length, fills buffer) */
int vt_get_line(const vt_screen_state_t *state, int row, char *buffer, size_t buffer_size);

/* Export screen state to JSON */
int vt_export_json(const vt_screen_state_t *state, char *output, size_t output_size);

/* Import screen state from JSON */
int vt_import_json(const char *json, vt_screen_state_t *state);

#endif /* VT_ANSI_PARSER_H */
