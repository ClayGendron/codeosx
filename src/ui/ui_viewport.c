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
#include <unistd.h>
#include <sys/ioctl.h>

/*
 * Get terminal width
 */
static int get_terminal_width(void)
{
    struct winsize ws;

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1) {
        return 80; /* Default */
    }

    return ws.ws_col > 0 ? ws.ws_col : 80;
}

/*
 * Initialize viewport with given height
 */
void ui_viewport_init(ui_viewport_t *vp, int height)
{
    if (vp == NULL || height <= 0) {
        return;
    }

    vp->height = height;
    vp->width = get_terminal_width();
    vp->reserved = 0;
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

    /* Update width in case terminal was resized */
    vp->width = get_terminal_width();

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

    vp->reserved = 1;
    vp->current_line = 0;
}

/*
 * Draw content at specific line within viewport (0-based)
 */
void ui_viewport_draw_line(ui_viewport_t *vp, int line, const char *content)
{
    int move_amount;

    if (vp == NULL || line < 0 || line >= vp->height) {
        return;
    }

    /* Calculate how many lines to move from current position */
    move_amount = line - vp->current_line;

    if (move_amount > 0) {
        /* Move down */
        printf("\033[%dB", move_amount);
    } else if (move_amount < 0) {
        /* Move up */
        printf("\033[%dA", -move_amount);
    }
    /* If move_amount == 0, we're already at the right line */

    /* Go to start of line and print content */
    printf("\r%s\033[K", content ? content : "");
    fflush(stdout);

    vp->current_line = line;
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
 * Clear a line within viewport
 */
void ui_viewport_clear_line(ui_viewport_t *vp, int line)
{
    ui_viewport_draw_line(vp, line, "");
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
    vp->reserved = 0;
}

/*
 * Get viewport height
 */
int ui_viewport_get_height(ui_viewport_t *vp)
{
    if (vp == NULL) {
        return 0;
    }
    return vp->height;
}

/*
 * Get viewport width (terminal width)
 */
int ui_viewport_get_width(ui_viewport_t *vp)
{
    if (vp == NULL) {
        return 80;
    }
    return vp->width;
}
