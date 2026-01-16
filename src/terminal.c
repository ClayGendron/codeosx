/*
 * terminal.c - Terminal control utilities for CodeOSX
 *
 * Provides raw mode input, arrow key detection, and cursor control
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "terminal.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <string.h>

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
    write(STDOUT_FILENO, "\033[2J", 4);
    write(STDOUT_FILENO, "\033[H", 3);
}

/*
 * Move cursor to position (1-based)
 */
void terminal_move_cursor(int row, int col) {
    char buf[32];
    snprintf(buf, sizeof(buf), "\033[%d;%dH", row, col);
    write(STDOUT_FILENO, buf, strlen(buf));
}

/*
 * Hide cursor
 */
void terminal_hide_cursor(void) {
    write(STDOUT_FILENO, "\033[?25l", 6);
}

/*
 * Show cursor
 */
void terminal_show_cursor(void) {
    write(STDOUT_FILENO, "\033[?25h", 6);
}

/*
 * Clear current line
 */
void terminal_clear_line(void) {
    write(STDOUT_FILENO, "\033[2K", 4);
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
