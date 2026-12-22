/*
 * term.h - The terminal: colour, width, echo, printing untrusted text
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
#include <stdio.h>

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

/*
 * The code point of the UTF-8 sequence at s (n > 0 bytes left); *len gets
 * its length in bytes (1 for a malformed byte, which decodes as U+FFFD).
 */
unsigned long term_utf8_next(const char *s, size_t n, int *len);

/*
 * Columns a code point takes: 2 for East Asian wide characters and emoji,
 * 0 for combining marks, zero-width joiners/spaces and variation selectors.
 */
int term_cp_width(unsigned long cp);

/* Columns of stdout's terminal ($COLUMNS, else 80, if unknown). */
int term_width(void);

/* Where text for reading wraps (replies, tables, questions): that, at most TERM_TEXT. */
#define TERM_TEXT 90
int term_text_width(void);

/* Rows of stdout's terminal ($LINES, else 24, if unknown). */
int term_height(void);

/*
 * Print untrusted text to stdout with control characters (including ESC)
 * shown as ^X, so it cannot move the cursor or hide anything. Newlines and
 * tabs pass through. term_safe stops at the NUL and prints at most
 * max_bytes, then "..." (0 = no limit); term_safe_n prints exactly len bytes.
 */
void term_safe(const char *s, size_t max_bytes);
void term_safe_n(const char *s, size_t len);

/*
 * Print s to f, word-wrapped where text for reading wraps if f is a terminal,
 * col columns into the current line. A line that starts with spaces keeps
 * them as the margin of its continuation rows, or continues under the text
 * after a column gap (two or more spaces after its first word; 2 columns
 * in from the margin if that leaves too little room). A word too long for
 * a row is not moved. Control characters (ESC included) show as ^X: the
 * text may be untrusted.
 */
void term_wrap(FILE *f, const char *s, int col);

/* "Error: msg" on stderr, "Error:" in red, msg wrapped as by term_wrap. */
void term_error(const char *msg);

/*
 * Typed keys not echoed (on = 0) while output is going on, so they cannot
 * land in it; they wait in the terminal, unprocessed (Return stays \r),
 * for the line editor, which takes over with term_echo_handoff(). on = 1 puts
 * the terminal back as it was. Returns 1 if echo was off before, 0 if on, -1 if not a tty.
 */
int term_echo(int on);

/* Set when Ctrl-Z, then fg, came while echo was off: the shell has written below. */
extern volatile int term_resumed;

/*
 * The line editor starting: fill *orig with the terminal as it was before
 * term_echo(0) (or as it is now) and take over restoring it. The keys
 * typed meanwhile stay unread and unechoed. Returns 1 if echo was off, 0 if
 * not, or -1.
 */
struct termios;
int term_echo_handoff(struct termios *orig);

#endif /* TERM_H */
