/*
 * ui_viewport.c - Inline viewport implementation
 *
 * Provides a fixed-height region for rendering that preserves terminal
 * scrollback history. Inspired by Ratatui's inline viewport mode.
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_viewport.h"
#include <stdio.h>

/*
 * Initialize viewport with given height
 */
void ui_viewport_init(ui_viewport_t *vp, int height)
{
    if (vp == NULL || height <= 0) {
        return;
    }

    vp->height = height;
    vp->current_line = 0;
}

/*
 * Reserve space and position cursor at top of viewport
 *
 * Works from the CURRENT cursor position (like normal CLI output):
 * 1. Print newlines to reserve clean space
 * 2. Move cursor back up to start of reserved area
 * 3. Clear each line to remove any artifacts
 *
 * The terminal's natural scrolling handles the rest - if cursor is
 * near the bottom and we print 8 lines, the terminal scrolls automatically.
 */
void ui_viewport_begin(ui_viewport_t *vp)
{
    int i;

    if (vp == NULL) {
        return;
    }

    /* Step 1: Print newlines to reserve clean space from current position */
    for (i = 0; i < vp->height; i++) {
        printf("\n");
    }
    fflush(stdout);

    /* Step 2: Move cursor back up to start of reserved area */
    printf("\033[%dA", vp->height);
    fflush(stdout);

    /* Step 3: Clear each line (in case terminal had content there) */
    for (i = 0; i < vp->height; i++) {
        printf("\r\033[K");  /* Go to column 1, clear to end of line */
        if (i < vp->height - 1) {
            printf("\033[B");  /* Move down one line */
        }
    }
    fflush(stdout);

    /* Step 4: Move back to top of viewport */
    if (vp->height > 1) {
        printf("\033[%dA", vp->height - 1);
    }
    printf("\r");  /* Ensure at column 1 */
    fflush(stdout);

    vp->current_line = 0;
}

/*
 * Draw content at current line and advance to next line
 */
void ui_viewport_print(ui_viewport_t *vp, const char *content)
{
    if (vp == NULL) {
        return;
    }

    /* Print content and clear to end of line */
    printf("\r%s\033[K\n", content ? content : "");
    fflush(stdout);

    /* Track actual cursor position (don't clamp - reset needs accurate position) */
    vp->current_line++;
}

/*
 * Move cursor back to top of viewport (for redraw/animation)
 */
void ui_viewport_reset(ui_viewport_t *vp)
{
    if (vp == NULL) {
        return;
    }

    /* Move cursor up to line 0 */
    if (vp->current_line > 0) {
        printf("\033[%dA", vp->current_line);
        fflush(stdout);
    }

    /* Go to start of line */
    printf("\r");
    fflush(stdout);

    vp->current_line = 0;
}

/*
 * Position cursor after viewport (call when done)
 */
void ui_viewport_end(ui_viewport_t *vp)
{
    int lines_to_bottom;

    if (vp == NULL) {
        return;
    }

    /* Move to the last line of the viewport */
    lines_to_bottom = (vp->height - 1) - vp->current_line;
    if (lines_to_bottom > 0) {
        printf("\033[%dB", lines_to_bottom);
    }

    /* Print newline to move past the viewport */
    printf("\n");
    fflush(stdout);

    vp->current_line = vp->height;
}
