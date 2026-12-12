/*
 * terminal.h - Terminal control utilities for CodeOSX
 *
 * Provides raw mode input, arrow key detection and the terminal width
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef TERMINAL_H
#define TERMINAL_H

/* Key codes */
#define KEY_ENTER     '\n'
#define KEY_ESC       27
#define KEY_TAB       '\t'
#define KEY_SPACE     ' '
#define KEY_BACKSPACE 127

#define KEY_ARROW_UP    1000
#define KEY_ARROW_DOWN  1001
#define KEY_ARROW_LEFT  1002
#define KEY_ARROW_RIGHT 1003

/*
 * Terminal state for raw mode
 */
typedef struct {
    void *original_termios;  /* Opaque pointer to original settings */
    int is_raw;
} terminal_state_t;

/*
 * Enable raw mode (disable line buffering, echo)
 * Returns 0 on success, -1 on error
 */
int terminal_enable_raw_mode(terminal_state_t *state);

/*
 * Restore original terminal settings
 */
void terminal_restore_mode(terminal_state_t *state);

/*
 * Read a single key (handles arrow keys, escape sequences)
 * Returns key code (KEY_* constants for special keys)
 */
int terminal_read_key(void);

/*
 * Get terminal width
 */
int terminal_get_width(void);

#endif /* TERMINAL_H */
