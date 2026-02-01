/*
 * ui_types.h - Core types for CodeOSX UI library
 *
 * Provides fundamental types: rect, cell, style, and color constants
 * Designed for Ratatui-style immediate-mode rendering
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_TYPES_H
#define UI_TYPES_H

/* ============================================================================
 * Color Constants
 * ============================================================================
 * Standard 16 ANSI colors (0-15) plus special values
 * Maps to SGR parameters: 30-37 (fg), 40-47 (bg), 90-97 (bright fg), 100-107 (bright bg)
 */

/* Special color value for default/transparent */
#define UI_COLOR_DEFAULT   -1
#define UI_COLOR_RESET     -1

/* Standard colors (0-7) */
#define UI_COLOR_BLACK     0
#define UI_COLOR_RED       1
#define UI_COLOR_GREEN     2
#define UI_COLOR_YELLOW    3
#define UI_COLOR_BLUE      4
#define UI_COLOR_MAGENTA   5
#define UI_COLOR_CYAN      6
#define UI_COLOR_WHITE     7

/* Bright colors (8-15) */
#define UI_COLOR_BRIGHT_BLACK   8
#define UI_COLOR_BRIGHT_RED     9
#define UI_COLOR_BRIGHT_GREEN   10
#define UI_COLOR_BRIGHT_YELLOW  11
#define UI_COLOR_BRIGHT_BLUE    12
#define UI_COLOR_BRIGHT_MAGENTA 13
#define UI_COLOR_BRIGHT_CYAN    14
#define UI_COLOR_BRIGHT_WHITE   15

/* Aliases for common use */
#define UI_COLOR_GRAY       UI_COLOR_BRIGHT_BLACK
#define UI_COLOR_DARK_GRAY  UI_COLOR_BRIGHT_BLACK

/* ============================================================================
 * Rectangle
 * ============================================================================
 * Represents a rectangular region of the screen
 * x, y are 0-based coordinates; width, height are sizes
 */

typedef struct {
    int x;       /* Left column (0-based) */
    int y;       /* Top row (0-based) */
    int width;   /* Width in columns */
    int height;  /* Height in rows */
} ui_rect_t;

/* ============================================================================
 * Cell
 * ============================================================================
 * Represents a single character cell with styling
 * Identical to vt_cell_t for test framework interoperability
 */

typedef struct {
    char ch;           /* Character at this position ('\0' for space) */
    int bold;          /* Bold attribute (0 or 1) */
    int dim;           /* Dim attribute (0 or 1) */
    int underline;     /* Underline attribute (0 or 1) */
    int reverse;       /* Reverse video (0 or 1) */
    int fg_color;      /* Foreground color (-1 = default, 0-15 for ANSI) */
    int bg_color;      /* Background color (-1 = default, 0-15 for ANSI) */
} ui_cell_t;

/* ============================================================================
 * Style
 * ============================================================================
 * Combines all styling attributes for consistent application
 */

typedef struct {
    int fg;            /* Foreground color (UI_COLOR_*) */
    int bg;            /* Background color (UI_COLOR_*) */
    int bold;          /* Bold (0 or 1) */
    int dim;           /* Dim (0 or 1) */
    int underline;     /* Underline (0 or 1) */
    int reverse;       /* Reverse video (0 or 1) */
    int italic;        /* Italic (0 or 1) - may not be supported */
} ui_style_t;

/* ============================================================================
 * Border Types
 * ============================================================================
 * Border character sets for boxes/blocks
 */

typedef enum {
    UI_BORDER_NONE,      /* No border */
    UI_BORDER_ASCII,     /* ASCII: +--+ |  | +--+ */
    UI_BORDER_PLAIN,     /* Unicode box drawing */
    UI_BORDER_ROUNDED,   /* Unicode rounded corners */
    UI_BORDER_DOUBLE,    /* Unicode double lines */
    UI_BORDER_THICK      /* Unicode thick lines */
} ui_border_type_t;

/* Border character set (for custom borders) */
typedef struct {
    char top_left[4];     /* Up to 3 bytes UTF-8 + null */
    char top_right[4];
    char bottom_left[4];
    char bottom_right[4];
    char horizontal[4];
    char vertical[4];
} ui_border_set_t;

/* ============================================================================
 * Viewport Modes (inspired by ratatui)
 * ============================================================================
 * Controls how the terminal viewport behaves during rendering and resize
 */

typedef enum {
    UI_VIEWPORT_FULLSCREEN,  /* Covers entire terminal, auto-resizes */
    UI_VIEWPORT_FIXED,       /* Fixed size, does not auto-resize */
    UI_VIEWPORT_INLINE       /* Inline region, preserves scrollback */
} ui_viewport_mode_t;

/* ============================================================================
 * Layout Direction
 * ============================================================================
 */

typedef enum {
    UI_DIRECTION_HORIZONTAL,
    UI_DIRECTION_VERTICAL
} ui_direction_t;

/* ============================================================================
 * Constraint Types (for layout)
 * ============================================================================
 */

typedef enum {
    UI_CONSTRAINT_FIXED,     /* Fixed size in cells */
    UI_CONSTRAINT_PERCENT,   /* Percentage of available space */
    UI_CONSTRAINT_MIN,       /* Minimum size */
    UI_CONSTRAINT_MAX,       /* Maximum size */
    UI_CONSTRAINT_RATIO      /* Ratio of remaining space */
} ui_constraint_type_t;

typedef struct {
    ui_constraint_type_t type;
    int value;  /* Meaning depends on type */
} ui_constraint_t;

/* ============================================================================
 * Alignment
 * ============================================================================
 */

typedef enum {
    UI_ALIGN_LEFT,
    UI_ALIGN_CENTER,
    UI_ALIGN_RIGHT
} ui_align_t;

typedef enum {
    UI_VALIGN_TOP,
    UI_VALIGN_MIDDLE,
    UI_VALIGN_BOTTOM
} ui_valign_t;

/* ============================================================================
 * Macros for creating types
 * ============================================================================
 */

/* Create a rect inline */
#define UI_RECT(X, Y, W, H) ((ui_rect_t){(X), (Y), (W), (H)})

/* Create a constraint inline */
#define UI_FIXED(V)   ((ui_constraint_t){UI_CONSTRAINT_FIXED, (V)})
#define UI_PERCENT(V) ((ui_constraint_t){UI_CONSTRAINT_PERCENT, (V)})
#define UI_MIN(V)     ((ui_constraint_t){UI_CONSTRAINT_MIN, (V)})
#define UI_MAX(V)     ((ui_constraint_t){UI_CONSTRAINT_MAX, (V)})
#define UI_RATIO(V)   ((ui_constraint_t){UI_CONSTRAINT_RATIO, (V)})

#endif /* UI_TYPES_H */
