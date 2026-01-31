/*
 * ui_viewport.h - Inline viewport for CLI output
 *
 * Provides a fixed-height region for rendering that preserves terminal
 * scrollback history. Inspired by Ratatui's inline viewport mode.
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_VIEWPORT_H
#define UI_VIEWPORT_H

/*
 * Inline viewport structure
 *
 * Usage:
 *   ui_viewport_t vp;
 *   ui_viewport_init(&vp, 8);     // 8-line viewport
 *   ui_viewport_begin(&vp);       // Reserve space, position cursor
 *   ui_viewport_draw_line(&vp, 0, "Line 1");
 *   ui_viewport_draw_line(&vp, 1, "Line 2");
 *   ui_viewport_end(&vp);         // Position cursor after viewport
 */
typedef struct {
    int height;           /* Total lines in viewport */
    int width;            /* Terminal width (cached) */
    int reserved;         /* Whether space has been reserved */
    int current_line;     /* Current line within viewport (0-based) */
} ui_viewport_t;

/*
 * Initialize viewport with given height
 */
void ui_viewport_init(ui_viewport_t *vp, int height);

/*
 * Reserve space and position cursor at top of viewport
 *
 * This prints newlines to scroll existing content into scrollback,
 * then moves the cursor back up to the start of the reserved area.
 */
void ui_viewport_begin(ui_viewport_t *vp);

/*
 * Draw content at specific line within viewport (0-based)
 *
 * Positions cursor at the specified line, prints content,
 * and clears to end of line.
 */
void ui_viewport_draw_line(ui_viewport_t *vp, int line, const char *content);

/*
 * Draw content at current line and advance to next line
 */
void ui_viewport_print(ui_viewport_t *vp, const char *content);

/*
 * Clear a line within viewport
 */
void ui_viewport_clear_line(ui_viewport_t *vp, int line);

/*
 * Move cursor back to top of viewport (for redraw/animation)
 */
void ui_viewport_reset(ui_viewport_t *vp);

/*
 * Position cursor after viewport (call when done)
 */
void ui_viewport_end(ui_viewport_t *vp);

/*
 * Get viewport height
 */
int ui_viewport_get_height(ui_viewport_t *vp);

/*
 * Get viewport width (terminal width)
 */
int ui_viewport_get_width(ui_viewport_t *vp);

#endif /* UI_VIEWPORT_H */
