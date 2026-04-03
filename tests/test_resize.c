/*
 * test_resize.c - Test terminal resize handling
 *
 * Manual test program to verify SIGWINCH/SIGCONT signal handling
 * and responsive resize via self-pipe trick.
 *
 * Usage: Run this program and resize the terminal window.
 *        Press 'q' to quit.
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/types.h>
#include <errno.h>
#include <termios.h>

/* Include terminal module */
#include "../src/terminal.h"

/* Callback to print resize info */
static void test_resize_callback(int width, int height)
{
    (void)width;
    (void)height;
    /* Actual printing done in main loop after callback returns */
}

int main(void)
{
    int resize_fd;
    int max_fd;
    fd_set fds;
    char c;
    struct termios orig, raw;
    int n;

    /* Initialize resize pipe */
    if (terminal_init_resize_pipe() < 0) {
        fprintf(stderr, "Warning: Could not create resize pipe, "
                "will use flag-only mode\n");
    }

    /* Install resize handler */
    terminal_install_resize_handler(test_resize_callback);

    resize_fd = terminal_get_resize_fd();

    /* Calculate max_fd for select */
    max_fd = STDIN_FILENO;
    if (resize_fd > max_fd) {
        max_fd = resize_fd;
    }

    /* Set stdin to raw mode for single-char input */
    if (tcgetattr(STDIN_FILENO, &orig) == 0) {
        raw = orig;
        raw.c_lflag &= ~(ICANON | ECHO);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
    }

    printf("Terminal Resize Test\n");
    printf("====================\n");
    printf("Current size: %dx%d\n", terminal_get_width(), terminal_get_height());
    printf("\nResize the terminal window to test signal handling.\n");
    printf("Background the process (Ctrl+Z) and resize to test SIGCONT.\n");
    printf("Press 'q' to quit.\n\n");
    fflush(stdout);

    while (1) {
        FD_ZERO(&fds);
        FD_SET(STDIN_FILENO, &fds);
        if (resize_fd >= 0) {
            FD_SET(resize_fd, &fds);
        }

        if (select(max_fd + 1, &fds, NULL, NULL, NULL) < 0) {
            if (errno == EINTR) {
                /* Check flag on EINTR (fallback if pipe not working) */
                if (terminal_resize_pending()) {
                    terminal_handle_resize();
                    printf("Resized to %dx%d (via EINTR)\n",
                           terminal_get_width(), terminal_get_height());
                    fflush(stdout);
                }
                continue;
            }
            perror("select");
            break;
        }

        /* Handle resize event from pipe */
        if (resize_fd >= 0 && FD_ISSET(resize_fd, &fds)) {
            terminal_handle_resize();
            printf("Resized to %dx%d\n",
                   terminal_get_width(), terminal_get_height());
            fflush(stdout);
        }

        /* Handle stdin input */
        if (FD_ISSET(STDIN_FILENO, &fds)) {
            n = read(STDIN_FILENO, &c, 1);
            if (n > 0 && (c == 'q' || c == 'Q')) {
                break;
            }
        }
    }

    /* Restore terminal and cleanup */
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig);
    terminal_remove_resize_handler();
    terminal_cleanup_resize_pipe();

    printf("\nGoodbye!\n");
    return 0;
}
