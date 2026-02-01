/*
 * terminal.h - Terminal control utilities for CodeOSX
 *
 * Provides raw mode input, arrow key detection, and cursor control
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
 * Clear screen
 */
void terminal_clear_screen(void);

/*
 * Move cursor to position (1-based)
 */
void terminal_move_cursor(int row, int col);

/*
 * Hide cursor
 */
void terminal_hide_cursor(void);

/*
 * Show cursor
 */
void terminal_show_cursor(void);

/*
 * Clear current line
 */
void terminal_clear_line(void);

/*
 * Get terminal width
 */
int terminal_get_width(void);

/*
 * Get terminal height
 */
int terminal_get_height(void);

/*
 * Install SIGWINCH handler for terminal resize
 * Calls the provided callback when terminal is resized
 * Pass NULL to remove handler
 */
void terminal_install_resize_handler(void (*callback)(int width, int height));

/*
 * Remove resize handler
 */
void terminal_remove_resize_handler(void);

/*
 * Resize handling - signal-safe API
 */

/*
 * Initialize resize notification pipe for responsive resize handling
 * Returns 0 on success, -1 on failure
 * On failure, fall back to flag-only mode (resize on next input)
 */
int terminal_init_resize_pipe(void);

/*
 * Get the read fd for select()/poll() multiplexing
 * Returns -1 if pipe not initialized
 */
int terminal_get_resize_fd(void);

/*
 * Clean up resize pipe - call before exit
 */
void terminal_cleanup_resize_pipe(void);

/*
 * Check if resize is pending (non-blocking)
 * Returns 1 if resize pending, 0 otherwise
 */
int terminal_resize_pending(void);

/*
 * Handle pending resize - call from main loop, NOT signal handler
 * Safe to call non-signal-safe functions after this
 */
void terminal_handle_resize(void);

/*
 * Set scroll region (1-based, inclusive)
 * Lines outside the region are protected from scrolling
 */
void terminal_set_scroll_region(int top, int bottom);

/*
 * Reset scroll region to full screen
 */
void terminal_reset_scroll_region(void);

/*
 * Save cursor position (DECSC)
 */
void terminal_save_cursor(void);

/*
 * Restore cursor position (DECRC)
 */
void terminal_restore_cursor(void);

#endif /* TERMINAL_H */
