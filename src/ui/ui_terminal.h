/*
 * ui_terminal.h - Terminal abstraction with autoresize
 *
 * Provides a Ratatui-inspired terminal abstraction that handles:
 * - Automatic resize detection and handling
 * - Double-buffered rendering with diff-based updates
 * - Multiple viewport modes (fullscreen, inline, fixed)
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_TERMINAL_H
#define UI_TERMINAL_H

#include "ui_types.h"
#include "ui_buffer.h"
#include "ui_frame.h"

/* ============================================================================
 * Terminal Structure
 * ============================================================================
 * Manages buffer and autoresize behavior
 */

typedef struct {
    ui_buffer_t buffer;           /* Current frame buffer */
    ui_viewport_mode_t viewport;  /* Viewport mode */
    ui_rect_t viewport_area;      /* Current viewport rectangle */
    int last_known_width;         /* Previous terminal width */
    int last_known_height;        /* Previous terminal height */
    int cursor_visible;           /* Whether cursor should be visible */
    int initialized;              /* Whether terminal has been set up */
} ui_terminal_t;

/* ============================================================================
 * Render Callback
 * ============================================================================
 * User-provided function to draw content into a frame
 */

typedef void (*ui_render_fn)(ui_frame_t *frame, void *context);

/* ============================================================================
 * Terminal Lifecycle
 * ============================================================================
 */

/*
 * Initialize terminal with viewport mode
 * Returns 0 on success, -1 on error
 */
int ui_terminal_init(ui_terminal_t *term, ui_viewport_mode_t viewport);

/*
 * Clean up terminal resources
 */
void ui_terminal_cleanup(ui_terminal_t *term);

/* ============================================================================
 * Drawing
 * ============================================================================
 */

/*
 * Main draw function - handles autoresize, calls render callback, flushes
 *
 * This is the heart of the Ratatui-inspired pattern:
 * 1. Check for terminal resize (autoresize)
 * 2. Clear buffer for new frame
 * 3. Create frame context
 * 4. Call render callback to populate buffer
 * 5. Flush buffer to terminal (diff-based or full redraw)
 * 6. Handle cursor positioning
 *
 * Returns 0 on success, -1 on error
 */
int ui_terminal_draw(ui_terminal_t *term, ui_render_fn render, void *context);

/*
 * Force a full redraw on next draw() call
 * Useful after terminal state changes that invalidate the screen
 */
void ui_terminal_force_redraw(ui_terminal_t *term);

/* ============================================================================
 * Size Information
 * ============================================================================
 */

/*
 * Get current viewport area
 */
ui_rect_t ui_terminal_size(ui_terminal_t *term);

/*
 * Check if terminal was resized since last draw
 * Returns 1 if resized, 0 otherwise
 */
int ui_terminal_was_resized(ui_terminal_t *term);

/* ============================================================================
 * Viewport Configuration
 * ============================================================================
 */

/*
 * Set inline viewport height (only affects UI_VIEWPORT_INLINE mode)
 * Call after ui_terminal_init() to customize inline height
 */
void ui_terminal_set_inline_height(ui_terminal_t *term, int height);

#endif /* UI_TERMINAL_H */
