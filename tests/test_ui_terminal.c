/*
 * test_ui_terminal.c - Test program for ui_terminal resize handling
 *
 * This test demonstrates the Ratatui-inspired terminal abstraction
 * with autoresize handling.
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/select.h>
#include <errno.h>

#include "ui/ui.h"
#include "terminal.h"

/* ============================================================================
 * Test State
 * ============================================================================
 */

typedef struct {
    int frame_count;
    int resize_count;
    char message[256];
} test_state_t;

/* ============================================================================
 * Render Callback
 * ============================================================================
 */

static void render_test(ui_frame_t *frame, void *context)
{
    test_state_t *state;
    ui_rect_t area;
    ui_buffer_t *buf;
    char size_str[128];
    char frame_str[64];
    char resize_str[64];
    int i;

    state = (test_state_t *)context;
    area = ui_frame_area(frame);
    buf = ui_frame_buffer(frame);

    /* Draw border */
    for (i = 0; i < area.width; i++) {
        ui_buffer_set_cell(buf, i, area.y, '-');
        ui_buffer_set_cell(buf, i, area.y + area.height - 1, '-');
    }
    for (i = 1; i < area.height - 1; i++) {
        ui_buffer_set_cell(buf, 0, area.y + i, '|');
        ui_buffer_set_cell(buf, area.width - 1, area.y + i, '|');
    }

    /* Corners */
    ui_buffer_set_cell(buf, 0, area.y, '+');
    ui_buffer_set_cell(buf, area.width - 1, area.y, '+');
    ui_buffer_set_cell(buf, 0, area.y + area.height - 1, '+');
    ui_buffer_set_cell(buf, area.width - 1, area.y + area.height - 1, '+');

    /* Size info */
    snprintf(size_str, sizeof(size_str), "Size: %dx%d", area.width, area.height);
    ui_buffer_draw_str(buf, 2, area.y + 1, size_str);

    /* Frame count */
    snprintf(frame_str, sizeof(frame_str), "Frame: %d", state->frame_count);
    ui_buffer_draw_str(buf, 2, area.y + 2, frame_str);

    /* Resize count */
    snprintf(resize_str, sizeof(resize_str), "Resizes: %d", state->resize_count);
    ui_buffer_draw_str(buf, 2, area.y + 3, resize_str);

    /* Instructions */
    if (area.height > 5) {
        ui_buffer_draw_str(buf, 2, area.y + area.height - 2,
                           "Press 'q' to quit, resize terminal to test");
    }

    state->frame_count++;
}

/* ============================================================================
 * Main
 * ============================================================================
 */

int main(void)
{
    ui_terminal_t term;
    test_state_t state;
    terminal_state_t tty_state;
    fd_set readfds;
    int resize_fd;
    int max_fd;
    char c;
    int n;
    int running;
    struct timeval timeout;

    /* Initialize test state */
    memset(&state, 0, sizeof(state));
    strcpy(state.message, "Ready");

    /* Initialize terminal with fullscreen viewport */
    if (ui_terminal_init(&term, UI_VIEWPORT_FULLSCREEN) != 0) {
        fprintf(stderr, "Failed to initialize terminal\n");
        return 1;
    }

    /* Enable raw mode for single-key input */
    if (terminal_enable_raw_mode(&tty_state) != 0) {
        fprintf(stderr, "Failed to enable raw mode\n");
        ui_terminal_cleanup(&term);
        return 1;
    }

    /* Initialize resize pipe for responsive handling */
    if (terminal_init_resize_pipe() != 0) {
        fprintf(stderr, "Warning: resize pipe failed, using flag-only mode\n");
    }

    /* Install signal handler (just sets flag + writes to pipe) */
    terminal_install_resize_handler(NULL);

    /* Initial draw */
    ui_terminal_draw(&term, render_test, &state);

    /* Main loop */
    running = 1;
    resize_fd = terminal_get_resize_fd();

    while (running) {
        /* Set up select */
        FD_ZERO(&readfds);
        FD_SET(STDIN_FILENO, &readfds);
        max_fd = STDIN_FILENO;

        if (resize_fd >= 0) {
            FD_SET(resize_fd, &readfds);
            if (resize_fd > max_fd) {
                max_fd = resize_fd;
            }
        }

        /* Timeout for periodic refresh (optional) */
        timeout.tv_sec = 1;
        timeout.tv_usec = 0;

        n = select(max_fd + 1, &readfds, NULL, NULL, &timeout);

        if (n < 0) {
            if (errno == EINTR) {
                /* Check resize flag on EINTR */
                if (terminal_resize_pending()) {
                    terminal_handle_resize();
                    state.resize_count++;
                    ui_terminal_draw(&term, render_test, &state);
                }
                continue;
            }
            break;
        }

        /* Handle resize event */
        if (resize_fd >= 0 && FD_ISSET(resize_fd, &readfds)) {
            terminal_handle_resize();
            state.resize_count++;
            ui_terminal_draw(&term, render_test, &state);
            continue;
        }

        /* Handle stdin input */
        if (FD_ISSET(STDIN_FILENO, &readfds)) {
            if (read(STDIN_FILENO, &c, 1) == 1) {
                if (c == 'q' || c == 'Q') {
                    running = 0;
                } else {
                    /* Any other key triggers a redraw */
                    ui_terminal_draw(&term, render_test, &state);
                }
            }
        }

        /* Periodic refresh on timeout (n == 0) */
        if (n == 0) {
            /* Check for resize that might have been missed */
            if (ui_terminal_was_resized(&term)) {
                state.resize_count++;
            }
            ui_terminal_draw(&term, render_test, &state);
        }
    }

    /* Cleanup */
    terminal_cleanup_resize_pipe();
    terminal_remove_resize_handler();
    terminal_restore_mode(&tty_state);
    ui_terminal_cleanup(&term);

    /* Clear screen and show exit message */
    printf("\033[2J\033[H");
    printf("Test complete!\n");
    printf("Total frames: %d\n", state.frame_count);
    printf("Total resizes: %d\n", state.resize_count);

    return 0;
}
