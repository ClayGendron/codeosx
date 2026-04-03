/*
 * ui_buffer.h - Buffer management for CodeOSX UI library
 *
 * Provides double-buffered rendering with diff-based terminal updates
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_BUFFER_H
#define UI_BUFFER_H

#include "ui_types.h"
#include "ui_style.h"

/* ============================================================================
 * Buffer Structure
 * ============================================================================
 * Double-buffered screen representation for efficient updates
 */

typedef struct {
    ui_cell_t *cells;        /* Current frame buffer */
    ui_cell_t *previous;     /* Previous frame (for diff) */
    int width;               /* Buffer width in columns */
    int height;              /* Buffer height in rows */
    int cursor_x;            /* Cursor X position (0-based) */
    int cursor_y;            /* Cursor Y position (0-based) */
    int cursor_visible;      /* Cursor visibility (0 or 1) */
    ui_style_t current_style;/* Current style for drawing operations */
} ui_buffer_t;

/* ============================================================================
 * Buffer Lifecycle
 * ============================================================================
 */

/*
 * Create a new buffer with specified dimensions
 * Returns 0 on success, -1 on error
 */
int ui_buffer_init(ui_buffer_t *buf, int width, int height);

/*
 * Free buffer resources
 */
void ui_buffer_free(ui_buffer_t *buf);

/*
 * Resize buffer to new dimensions
 * Preserves content where possible
 * Returns 0 on success, -1 on error
 */
int ui_buffer_resize(ui_buffer_t *buf, int width, int height);

/*
 * Clear entire buffer with spaces and default style
 */
void ui_buffer_clear(ui_buffer_t *buf);

/*
 * Clear a rectangular region
 */
void ui_buffer_clear_rect(ui_buffer_t *buf, ui_rect_t rect);

/* ============================================================================
 * Cell Access
 * ============================================================================
 */

/*
 * Get pointer to cell at position
 * Returns NULL if out of bounds
 */
ui_cell_t* ui_buffer_get_cell(ui_buffer_t *buf, int x, int y);

/*
 * Get cell at position (const version)
 * Returns NULL if out of bounds
 */
const ui_cell_t* ui_buffer_get_cell_const(const ui_buffer_t *buf, int x, int y);

/*
 * Set cell at position with character and current style
 * Returns 0 on success, -1 if out of bounds
 */
int ui_buffer_set_cell(ui_buffer_t *buf, int x, int y, char ch);

/*
 * Set cell at position with character and explicit style
 * Returns 0 on success, -1 if out of bounds
 */
int ui_buffer_set_cell_styled(ui_buffer_t *buf, int x, int y, char ch, ui_style_t style);

/*
 * Copy cell from one position to another
 */
int ui_buffer_copy_cell(ui_buffer_t *buf, int src_x, int src_y, int dst_x, int dst_y);

/* ============================================================================
 * Drawing Operations
 * ============================================================================
 */

/*
 * Set current drawing style
 */
void ui_buffer_set_style(ui_buffer_t *buf, ui_style_t style);

/*
 * Get current drawing style
 */
ui_style_t ui_buffer_get_style(const ui_buffer_t *buf);

/*
 * Draw a string at position with current style
 * Returns number of characters drawn
 */
int ui_buffer_draw_str(ui_buffer_t *buf, int x, int y, const char *str);

/*
 * Draw a string with explicit style
 * Returns number of characters drawn
 */
int ui_buffer_draw_str_styled(ui_buffer_t *buf, int x, int y, const char *str, ui_style_t style);

/*
 * Draw a string within a rectangle (clips to bounds)
 * Returns number of characters drawn
 */
int ui_buffer_draw_str_in_rect(ui_buffer_t *buf, ui_rect_t rect, const char *str);

/*
 * Fill a rectangle with a character and style
 */
void ui_buffer_fill_rect(ui_buffer_t *buf, ui_rect_t rect, char ch, ui_style_t style);

/*
 * Draw horizontal line
 */
void ui_buffer_draw_hline(ui_buffer_t *buf, int x, int y, int width, char ch);

/*
 * Draw vertical line
 */
void ui_buffer_draw_vline(ui_buffer_t *buf, int x, int y, int height, char ch);

/*
 * Draw a border around a rectangle
 */
void ui_buffer_draw_border(ui_buffer_t *buf, ui_rect_t rect, ui_border_type_t border_type);

/*
 * Draw a border with explicit border set
 */
void ui_buffer_draw_border_set(ui_buffer_t *buf, ui_rect_t rect, const ui_border_set_t *border);

/* ============================================================================
 * Cursor Control
 * ============================================================================
 */

/*
 * Set cursor position
 */
void ui_buffer_set_cursor(ui_buffer_t *buf, int x, int y);

/*
 * Show/hide cursor
 */
void ui_buffer_show_cursor(ui_buffer_t *buf, int visible);

/* ============================================================================
 * Rendering
 * ============================================================================
 */

/*
 * Flush buffer to terminal using diff-based update
 * Only outputs changed cells
 * Returns number of cells updated
 */
int ui_buffer_flush(ui_buffer_t *buf);

/*
 * Force full redraw (ignores diff)
 * Returns number of cells drawn
 */
int ui_buffer_flush_full(ui_buffer_t *buf);

/*
 * Flush buffer starting at a specific terminal row (1-based)
 * Used for inline viewports that don't start at terminal row 1
 * Returns number of cells drawn
 */
int ui_buffer_flush_at(ui_buffer_t *buf, int terminal_row);

/*
 * Sync previous buffer to current (after full redraw)
 */
void ui_buffer_sync(ui_buffer_t *buf);

/* ============================================================================
 * Utility Functions
 * ============================================================================
 */

/*
 * Check if position is within buffer bounds
 */
int ui_buffer_in_bounds(const ui_buffer_t *buf, int x, int y);

/*
 * Check if rectangle is within buffer bounds
 */
int ui_buffer_rect_in_bounds(const ui_buffer_t *buf, ui_rect_t rect);

/*
 * Clip rectangle to buffer bounds
 */
ui_rect_t ui_buffer_clip_rect(const ui_buffer_t *buf, ui_rect_t rect);

/*
 * Get buffer dimensions as rectangle
 */
ui_rect_t ui_buffer_rect(const ui_buffer_t *buf);

#endif /* UI_BUFFER_H */
