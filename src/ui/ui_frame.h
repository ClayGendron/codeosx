/*
 * ui_frame.h - Rendering context for UI callbacks
 *
 * The frame is passed to render callbacks and provides:
 * - Access to the buffer for drawing
 * - Information about the drawable area
 * - Cursor position control
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_FRAME_H
#define UI_FRAME_H

#include "ui_types.h"
#include "ui_buffer.h"

/* ============================================================================
 * Frame Structure
 * ============================================================================
 * Rendering context passed to render callbacks
 */

typedef struct ui_frame {
    ui_buffer_t *buffer;      /* Buffer to render into */
    ui_rect_t area;           /* Drawable area (viewport rectangle) */
    int cursor_x;             /* Cursor X position (-1 = hidden) */
    int cursor_y;             /* Cursor Y position (-1 = hidden) */
} ui_frame_t;

/* ============================================================================
 * Area Information
 * ============================================================================
 */

/*
 * Get the drawable area
 * Returns the rectangle that can be rendered to
 */
ui_rect_t ui_frame_area(const ui_frame_t *frame);

/*
 * Get the width of the drawable area
 */
int ui_frame_width(const ui_frame_t *frame);

/*
 * Get the height of the drawable area
 */
int ui_frame_height(const ui_frame_t *frame);

/* ============================================================================
 * Cursor Control
 * ============================================================================
 */

/*
 * Set cursor position (will be applied after render)
 * Coordinates are relative to the viewport area
 */
void ui_frame_set_cursor(ui_frame_t *frame, int x, int y);

/*
 * Hide cursor
 */
void ui_frame_hide_cursor(ui_frame_t *frame);

/*
 * Get current cursor X position (-1 if hidden)
 */
int ui_frame_cursor_x(const ui_frame_t *frame);

/*
 * Get current cursor Y position (-1 if hidden)
 */
int ui_frame_cursor_y(const ui_frame_t *frame);

/* ============================================================================
 * Buffer Access
 * ============================================================================
 */

/*
 * Get buffer for direct cell access
 * Use this to call ui_buffer_* drawing functions
 */
ui_buffer_t* ui_frame_buffer(ui_frame_t *frame);

/*
 * Get buffer (const version) for reading
 */
const ui_buffer_t* ui_frame_buffer_const(const ui_frame_t *frame);

#endif /* UI_FRAME_H */
