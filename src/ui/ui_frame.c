/*
 * ui_frame.c - Rendering context implementation
 *
 * The frame is passed to render callbacks and provides:
 * - Access to the buffer for drawing
 * - Information about the drawable area
 * - Cursor position control
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_frame.h"
#include <stddef.h>

/* ============================================================================
 * Area Information
 * ============================================================================
 */

ui_rect_t ui_frame_area(const ui_frame_t *frame)
{
    ui_rect_t empty;

    if (!frame) {
        empty.x = 0;
        empty.y = 0;
        empty.width = 0;
        empty.height = 0;
        return empty;
    }

    return frame->area;
}

int ui_frame_width(const ui_frame_t *frame)
{
    if (!frame) {
        return 0;
    }

    return frame->area.width;
}

int ui_frame_height(const ui_frame_t *frame)
{
    if (!frame) {
        return 0;
    }

    return frame->area.height;
}

/* ============================================================================
 * Cursor Control
 * ============================================================================
 */

void ui_frame_set_cursor(ui_frame_t *frame, int x, int y)
{
    if (!frame) {
        return;
    }

    frame->cursor_x = x;
    frame->cursor_y = y;
}

void ui_frame_hide_cursor(ui_frame_t *frame)
{
    if (!frame) {
        return;
    }

    frame->cursor_x = -1;
    frame->cursor_y = -1;
}

int ui_frame_cursor_x(const ui_frame_t *frame)
{
    if (!frame) {
        return -1;
    }

    return frame->cursor_x;
}

int ui_frame_cursor_y(const ui_frame_t *frame)
{
    if (!frame) {
        return -1;
    }

    return frame->cursor_y;
}

/* ============================================================================
 * Buffer Access
 * ============================================================================
 */

ui_buffer_t* ui_frame_buffer(ui_frame_t *frame)
{
    if (!frame) {
        return NULL;
    }

    return frame->buffer;
}

const ui_buffer_t* ui_frame_buffer_const(const ui_frame_t *frame)
{
    if (!frame) {
        return NULL;
    }

    return frame->buffer;
}
