/*
 * terminal.c - Terminal control utilities for CodeOSX
 *
 * Provides raw mode input, arrow key detection, and cursor control
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "terminal.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <string.h>
#include <signal.h>
#include <errno.h>
#include <fcntl.h>

/* Resize callback storage */
static void (*g_resize_callback)(int width, int height) = NULL;

/* Signal-safe resize flag */
static volatile sig_atomic_t g_resize_pending = 0;

/* Self-pipe for waking select() on resize */
static int g_resize_pipe[2] = {-1, -1};

/*
 * Enable raw mode (disable line buffering, echo)
 */
int terminal_enable_raw_mode(terminal_state_t *state) {
    struct termios *orig;
    struct termios raw;

    if (!state) return -1;

    /* Allocate and save original settings */
    orig = (struct termios*)malloc(sizeof(struct termios));
    if (!orig) return -1;

    if (tcgetattr(STDIN_FILENO, orig) == -1) {
        free(orig);
        return -1;
    }

    state->original_termios = orig;
    state->is_raw = 1;

    /* Create raw mode settings */
    raw = *orig;

    /* Disable canonical mode, echo, signals, and special processing */
    raw.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);

    /* Disable input processing */
    raw.c_iflag &= ~(IXON | ICRNL | BRKINT | INPCK | ISTRIP);

    /* Disable output processing */
    raw.c_oflag &= ~(OPOST);

    /* Set character size to 8 bits */
    raw.c_cflag |= (CS8);

    /* Set read timeout */
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 1;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) {
        free(orig);
        state->original_termios = NULL;
        state->is_raw = 0;
        return -1;
    }

    return 0;
}

/*
 * Restore original terminal settings
 */
void terminal_restore_mode(terminal_state_t *state) {
    if (!state || !state->is_raw || !state->original_termios) {
        return;
    }

    tcsetattr(STDIN_FILENO, TCSAFLUSH, (struct termios*)state->original_termios);
    free(state->original_termios);
    state->original_termios = NULL;
    state->is_raw = 0;
}

/*
 * Read a single key (handles arrow keys, escape sequences)
 */
int terminal_read_key(void) {
    int nread;
    char c;
    char seq[3];

    while ((nread = read(STDIN_FILENO, &c, 1)) != 1) {
        if (nread == -1) return -1;
    }

    /* Handle escape sequences */
    if (c == KEY_ESC) {
        if (read(STDIN_FILENO, &seq[0], 1) != 1) return KEY_ESC;
        if (read(STDIN_FILENO, &seq[1], 1) != 1) return KEY_ESC;

        if (seq[0] == '[') {
            switch (seq[1]) {
                case 'A': return KEY_ARROW_UP;
                case 'B': return KEY_ARROW_DOWN;
                case 'C': return KEY_ARROW_RIGHT;
                case 'D': return KEY_ARROW_LEFT;
            }
        }

        return KEY_ESC;
    }

    /* Handle carriage return (\r) as Enter on Mac */
    if (c == '\r') {
        return KEY_ENTER;
    }

    return c;
}

/*
 * Clear screen
 */
void terminal_clear_screen(void) {
    util_write_all(STDOUT_FILENO, "\033[2J", 4);
    util_write_all(STDOUT_FILENO, "\033[H", 3);
}

/*
 * Move cursor to position (1-based)
 */
void terminal_move_cursor(int row, int col) {
    char buf[32];
    snprintf(buf, sizeof(buf), "\033[%d;%dH", row, col);
    util_write_all(STDOUT_FILENO, buf, strlen(buf));
}

/*
 * Hide cursor
 */
void terminal_hide_cursor(void) {
    util_write_all(STDOUT_FILENO, "\033[?25l", 6);
}

/*
 * Show cursor
 */
void terminal_show_cursor(void) {
    util_write_all(STDOUT_FILENO, "\033[?25h", 6);
}

/*
 * Clear current line
 */
void terminal_clear_line(void) {
    util_write_all(STDOUT_FILENO, "\033[2K", 4);
}

/*
 * Get terminal width
 */
int terminal_get_width(void) {
    struct winsize ws;

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1) {
        return 80; /* Default */
    }

    return ws.ws_col;
}

/*
 * Get terminal height
 */
int terminal_get_height(void) {
    struct winsize ws;

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1) {
        return 24; /* Default */
    }

    return ws.ws_row;
}

/*
 * SIGWINCH signal handler (signal-safe)
 * Sets flag and writes to pipe to wake select() - does NOT call callback directly
 */
static void sigwinch_handler(int sig) {
    int saved_errno = errno;
    (void)sig;
    g_resize_pending = 1;
    /* Write to pipe to wake select() - write() is async-signal-safe */
    /* Ignore EAGAIN - pipe is non-blocking, may be full */
    if (g_resize_pipe[1] >= 0) {
        if (write(g_resize_pipe[1], "R", 1) < 0) { /* full pipe: a wakeup is already pending */ }
    }
    errno = saved_errno;
}

/*
 * SIGCONT handler - process resumed from background
 * Triggers resize check since SIGWINCH isn't sent to background processes
 */
static void sigcont_handler(int sig) {
    int saved_errno = errno;
    (void)sig;
    /* Force size check on resume */
    g_resize_pending = 1;
    if (g_resize_pipe[1] >= 0) {
        if (write(g_resize_pipe[1], "C", 1) < 0) { /* full pipe: a wakeup is already pending */ }
    }
    errno = saved_errno;
}

/*
 * Install SIGWINCH and SIGCONT handlers for terminal resize
 *
 * The signal handler always sets the flag and writes to the pipe (signal-safe).
 * The optional callback is invoked later from terminal_handle_resize() (main loop).
 * Pass NULL for callback if you only need flag+pipe notification.
 */
void terminal_install_resize_handler(void (*callback)(int width, int height)) {
    struct sigaction sa_winch;
    struct sigaction sa_cont;

    g_resize_callback = callback;

    /* Always install signal handlers for flag+pipe notification */
    memset(&sa_winch, 0, sizeof(sa_winch));
    sa_winch.sa_handler = sigwinch_handler;
    sa_winch.sa_flags = SA_RESTART;
    sigemptyset(&sa_winch.sa_mask);
    sigaction(SIGWINCH, &sa_winch, NULL);

    memset(&sa_cont, 0, sizeof(sa_cont));
    sa_cont.sa_handler = sigcont_handler;
    sa_cont.sa_flags = SA_RESTART;
    sigemptyset(&sa_cont.sa_mask);
    sigaction(SIGCONT, &sa_cont, NULL);
}

/*
 * Remove resize handler
 */
void terminal_remove_resize_handler(void) {
    struct sigaction sa;

    g_resize_callback = NULL;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = SIG_DFL;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGWINCH, &sa, NULL);
    sigaction(SIGCONT, &sa, NULL);  /* Reset SIGCONT too */
}

/*
 * Initialize resize notification pipe
 * Returns 0 on success, -1 on failure
 * On failure, caller should fall back to flag-only mode
 */
int terminal_init_resize_pipe(void) {
    int flags;

    if (pipe(g_resize_pipe) < 0) {
        return -1;
    }

    /* Set non-blocking on BOTH ends, preserving existing flags */
    flags = fcntl(g_resize_pipe[0], F_GETFL);
    if (flags >= 0) {
        fcntl(g_resize_pipe[0], F_SETFL, flags | O_NONBLOCK);
    }
    flags = fcntl(g_resize_pipe[1], F_GETFL);
    if (flags >= 0) {
        fcntl(g_resize_pipe[1], F_SETFL, flags | O_NONBLOCK);
    }

    /* Set close-on-exec so pipe doesn't leak to subprocesses */
    fcntl(g_resize_pipe[0], F_SETFD, FD_CLOEXEC);
    fcntl(g_resize_pipe[1], F_SETFD, FD_CLOEXEC);

    return 0;
}

/*
 * Get the read fd for select()/poll()
 * Returns -1 if pipe not initialized
 */
int terminal_get_resize_fd(void) {
    return g_resize_pipe[0];
}

/*
 * Clean up resize pipe
 */
void terminal_cleanup_resize_pipe(void) {
    if (g_resize_pipe[0] >= 0) {
        close(g_resize_pipe[0]);
        g_resize_pipe[0] = -1;
    }
    if (g_resize_pipe[1] >= 0) {
        close(g_resize_pipe[1]);
        g_resize_pipe[1] = -1;
    }
}

/*
 * Check if resize is pending (non-blocking)
 * Returns 1 if resize pending, 0 otherwise
 */
int terminal_resize_pending(void) {
    return g_resize_pending;
}

/*
 * Handle pending resize - call from main loop, NOT signal handler
 * Drains pipe, invokes callback (caller handles UI updates)
 */
void terminal_handle_resize(void) {
    char buf[16];
    int width, height;

    if (!g_resize_pending) {
        return;
    }

    g_resize_pending = 0;

    /* Drain the pipe */
    if (g_resize_pipe[0] >= 0) {
        while (read(g_resize_pipe[0], buf, sizeof(buf)) > 0) {
            /* discard */
        }
    }

    /* Now safe to call non-signal-safe functions */
    if (g_resize_callback) {
        width = terminal_get_width();
        height = terminal_get_height();
        g_resize_callback(width, height);
    }
}

/*
 * Set scroll region (1-based, inclusive)
 */
void terminal_set_scroll_region(int top, int bottom) {
    char buf[32];
    snprintf(buf, sizeof(buf), "\033[%d;%dr", top, bottom);
    util_write_all(STDOUT_FILENO, buf, strlen(buf));
}

/*
 * Reset scroll region to full screen
 */
void terminal_reset_scroll_region(void) {
    util_write_all(STDOUT_FILENO, "\033[r", 3);
}

/*
 * Save cursor position (DECSC)
 */
void terminal_save_cursor(void) {
    util_write_all(STDOUT_FILENO, "\0337", 2);
}

/*
 * Restore cursor position (DECRC)
 */
void terminal_restore_cursor(void) {
    util_write_all(STDOUT_FILENO, "\0338", 2);
}
