/*
 * term.h - The terminal: colour, width, raw keys, printing untrusted text
 *
 * Colour is on only when stdout is a terminal, TERM is not dumb and
 * NO_COLOR is unset; print every code through term_c() so that "off"
 * means no escape codes at all.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef TERM_H
#define TERM_H

#include <stddef.h>

#define C_RESET     "\033[0m"
#define C_BOLD      "\033[1m"
#define C_DIM       "\033[2m"
#define C_ITALIC    "\033[3m"
#define C_UNDERLINE "\033[4m"
#define C_RED       "\033[31m"
#define C_GREEN     "\033[32m"
#define C_YELLOW    "\033[33m"
#define C_BLUE      "\033[34m"
#define C_MAGENTA   "\033[35m"
#define C_CYAN      "\033[36m"

/* 1 if TERM is unset, empty or "dumb": no colour, no cursor tricks. */
int term_is_dumb(void);

/* 1 if stdout is a capable terminal and NO_COLOR is unset. */
int term_color(void);

/* Returns code when colours are on, "" otherwise. */
const char *term_c(const char *code);

/* 1 if the terminal can show non-ASCII glyphs: not dumb, UTF-8 locale. */
int term_utf8(void);

/* Columns of stdout's terminal ($COLUMNS, else 80, if unknown). */
int term_width(void);

/*
 * Print untrusted text to stdout with control characters (including ESC)
 * shown as ^X, so it cannot move the cursor or hide anything. Newlines and
 * tabs pass through. term_safe stops at the NUL and prints at most
 * max_bytes, then "..." (0 = no limit); term_safe_n prints exactly len bytes.
 */
void term_safe(const char *s, size_t max_bytes);
void term_safe_n(const char *s, size_t len);

/* Keys returned by term_read_key (other keys are returned as their byte). */
#define KEY_ENTER       '\n'
#define KEY_ESC         27
#define KEY_TAB         '\t'
#define KEY_SPACE       ' '
#define KEY_ARROW_UP    1000
#define KEY_ARROW_DOWN  1001
#define KEY_ARROW_LEFT  1002
#define KEY_ARROW_RIGHT 1003

/* Raw mode on stdin (no echo, no line buffering). Returns 0 or -1. */
int term_raw_on(void);
void term_raw_off(void);

/* Read one key in raw mode; arrow keys as KEY_ARROW_*, -1 on error. */
int term_read_key(void);

#endif /* TERM_H */
