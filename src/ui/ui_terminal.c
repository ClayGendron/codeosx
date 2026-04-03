/*
 * ui_terminal.c - Terminal abstraction with autoresize
 *
 * Provides a Ratatui-inspired terminal abstraction that handles:
 * - Automatic resize detection and handling
 * - Double-buffered rendering with diff-based updates
 * - Multiple viewport modes (fullscreen, inline, fixed)
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_terminal.h"
#include "ui_frame.h"
#include "ui_caps.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Default inline viewport height */
#define DEFAULT_INLINE_HEIGHT 3

/* ============================================================================
 * Internal: Autoresize Detection
 * ============================================================================
 */

/*
 * Check for resize and handle it
 * Returns 1 if resized, 0 otherwise
 */
static int autoresize(ui_terminal_t *term)
{
    int width;
    int height;
    int buf_height;
    int resized;

    resized = 0;

    /* Only fullscreen and inline viewports auto-resize */
    if (term->viewport == UI_VIEWPORT_FIXED) {
        return 0;
    }

    /* Get current terminal size - ui_caps_update_size() called in UI layer */
    ui_caps_update_size();
    width = ui_caps_width();
    height = ui_caps_height();

    /* Check if size changed */
    if (width != term->last_known_width || height != term->last_known_height) {
        resized = 1;

        /* Update viewport area based on mode */
        switch (term->viewport) {
            case UI_VIEWPORT_FULLSCREEN:
                term->viewport_area.x = 0;
                term->viewport_area.y = 0;
                term->viewport_area.width = width;
                term->viewport_area.height = height;
                buf_height = height;
                break;

            case UI_VIEWPORT_INLINE:
                /* Inline: adjust to new bottom, preserve height */
                term->viewport_area.x = 0;
                term->viewport_area.y = height - term->viewport_area.height;
                term->viewport_area.width = width;
                /* height stays the same */
                /* Buffer is viewport-sized, not full terminal */
                buf_height = term->viewport_area.height;
                break;

            case UI_VIEWPORT_FIXED:
                /* Fixed: no change (handled above, but for completeness) */
                buf_height = height;
                break;

            default:
                buf_height = height;
                break;
        }

        /* Resize buffer (viewport-sized for inline mode) */
        ui_buffer_resize(&term->buffer, width, buf_height);

        /* Update last known size */
        term->last_known_width = width;
        term->last_known_height = height;
    }

    return resized;
}

/* ============================================================================
 * Terminal Lifecycle
 * ============================================================================
 */

int ui_terminal_init(ui_terminal_t *term, ui_viewport_mode_t viewport)
{
    int width;
    int height;
    int buf_height;

    if (!term) {
        return -1;
    }

    memset(term, 0, sizeof(*term));
    term->viewport = viewport;

    /* Get initial terminal size - call ui_caps_update_size() here (UI layer) */
    ui_caps_update_size();
    width = ui_caps_width();
    height = ui_caps_height();

    /* Set viewport area based on mode */
    switch (viewport) {
        case UI_VIEWPORT_FULLSCREEN:
            term->viewport_area.x = 0;
            term->viewport_area.y = 0;
            term->viewport_area.width = width;
            term->viewport_area.height = height;
            buf_height = height;
            break;

        case UI_VIEWPORT_INLINE:
            /* For inline mode, only manage bottom N lines */
            term->viewport_area.x = 0;
            term->viewport_area.y = height - DEFAULT_INLINE_HEIGHT;
            term->viewport_area.width = width;
            term->viewport_area.height = DEFAULT_INLINE_HEIGHT;
            /* Buffer is viewport-sized, not full terminal */
            buf_height = DEFAULT_INLINE_HEIGHT;
            break;

        case UI_VIEWPORT_FIXED:
            /* Caller should set viewport_area after init */
            term->viewport_area.x = 0;
            term->viewport_area.y = 0;
            term->viewport_area.width = width;
            term->viewport_area.height = height;
            buf_height = height;
            break;

        default:
            buf_height = height;
            break;
    }

    /* Initialize buffer (viewport-sized for inline mode) */
    if (ui_buffer_init(&term->buffer, width, buf_height) != 0) {
        return -1;
    }

    term->last_known_width = width;
    term->last_known_height = height;
    term->cursor_visible = 1;
    term->initialized = 1;

    return 0;
}

void ui_terminal_cleanup(ui_terminal_t *term)
{
    if (!term || !term->initialized) {
        return;
    }

    ui_buffer_free(&term->buffer);
    term->initialized = 0;
}

/* ============================================================================
 * Drawing
 * ============================================================================
 */

int ui_terminal_draw(ui_terminal_t *term, ui_render_fn render, void *context)
{
    ui_frame_t frame;
    ui_rect_t render_area;
    int was_resized;
    int terminal_row;
    char pos_buf[32];

    if (!term || !term->initialized || !render) {
        return -1;
    }

    /* Step 1: Check for resize */
    was_resized = autoresize(term);

    /* Step 2: Clear buffer for new frame */
    ui_buffer_clear(&term->buffer);

    /* Step 3: Create frame context with buffer-relative area */
    frame.buffer = &term->buffer;

    /* For inline mode, frame area is buffer-relative (y=0) since buffer is small */
    if (term->viewport == UI_VIEWPORT_INLINE) {
        render_area.x = 0;
        render_area.y = 0;
        render_area.width = term->viewport_area.width;
        render_area.height = term->viewport_area.height;
    } else {
        render_area = term->viewport_area;
    }

    frame.area = render_area;
    frame.cursor_x = -1;
    frame.cursor_y = -1;

    /* Step 4: Call render callback */
    render(&frame, context);

    /* Step 5: Flush buffer to terminal */
    if (term->viewport == UI_VIEWPORT_INLINE) {
        /* Inline mode: flush at specific terminal row (1-based) */
        terminal_row = term->viewport_area.y + 1;
        ui_buffer_flush_at(&term->buffer, terminal_row);
    } else if (was_resized) {
        /* Force full redraw after resize using existing APIs */
        ui_buffer_flush_full(&term->buffer);
        ui_buffer_sync(&term->buffer);
    } else {
        /* Normal diff-based flush */
        ui_buffer_flush(&term->buffer);
    }

    /* Step 6: Handle cursor */
    if (frame.cursor_x >= 0 && frame.cursor_y >= 0) {
        /* Position cursor (1-based coordinates for terminal) */
        /* For inline mode, add viewport offset to cursor position */
        if (term->viewport == UI_VIEWPORT_INLINE) {
            snprintf(pos_buf, sizeof(pos_buf), "\033[%d;%dH",
                     term->viewport_area.y + frame.cursor_y + 1,
                     frame.cursor_x + 1);
        } else {
            snprintf(pos_buf, sizeof(pos_buf), "\033[%d;%dH",
                     frame.cursor_y + 1, frame.cursor_x + 1);
        }
        write(STDOUT_FILENO, pos_buf, strlen(pos_buf));
        /* Show cursor */
        write(STDOUT_FILENO, "\033[?25h", 6);
    } else {
        /* Hide cursor */
        write(STDOUT_FILENO, "\033[?25l", 6);
    }

    return 0;
}

void ui_terminal_force_redraw(ui_terminal_t *term)
{
    if (!term) {
        return;
    }

    /* Force full redraw on next draw by invalidating last known size */
    term->last_known_width = -1;
}

/* ============================================================================
 * Size Information
 * ============================================================================
 */

ui_rect_t ui_terminal_size(ui_terminal_t *term)
{
    ui_rect_t empty;

    if (!term) {
        empty.x = 0;
        empty.y = 0;
        empty.width = 0;
        empty.height = 0;
        return empty;
    }

    return term->viewport_area;
}

int ui_terminal_was_resized(ui_terminal_t *term)
{
    int width;
    int height;

    if (!term) {
        return 0;
    }

    ui_caps_update_size();
    width = ui_caps_width();
    height = ui_caps_height();

    return (width != term->last_known_width ||
            height != term->last_known_height);
}

/* ============================================================================
 * Viewport Configuration
 * ============================================================================
 */

void ui_terminal_set_inline_height(ui_terminal_t *term, int height)
{
    int term_height;
    int term_width;

    if (!term || height <= 0) {
        return;
    }

    /* Only affects inline viewport mode */
    if (term->viewport != UI_VIEWPORT_INLINE) {
        return;
    }

    term_height = ui_caps_height();
    term_width = ui_caps_width();
    term->viewport_area.height = height;
    term->viewport_area.y = term_height - height;

    /* Resize buffer to match new viewport height */
    ui_buffer_resize(&term->buffer, term_width, height);
}
