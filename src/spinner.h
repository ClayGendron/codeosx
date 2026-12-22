/*
 * spinner.h - A spinner on the current line while something runs
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef SPINNER_H
#define SPINNER_H

/*
 * A spinner a blank line below the cursor's line, which must be at the
 * start of a line (no-op when stdout is not a terminal). spinner_stop
 * erases it and leaves the cursor on its line. Starting it while it is up
 * only changes the label (if not NULL).
 */
void spinner_start(const char *label);   /* NULL: a random phrase */
void spinner_stop(void);

/* The last random phrase, right here: no blank line is made above it. */
void spinner_again(void);

/* Print a blank line unless one is above, and have spinner_blank say so. */
void spinner_space(void);

/*
 * 1 if the last spinner_stop left the cursor under a blank line (asking
 * clears it, and any spinner start does): output after it adds none.
 */
int spinner_blank(void);

/*
 * Erase the spinner and leave the cursor under a blank line: its own line
 * becomes that line unless one was already above it. Returns 1 if it was
 * up, else 0 (nothing done).
 */
int spinner_clear(void);

/*
 * The spinner at the end of a line: text, two spaces, the frame. They must
 * fit (text: SPINNER_COLS less than the line), and text, which ends without
 * a colour, must stay valid while it is up.
 */
#define SPINNER_COLS 3
void spinner_line(const char *text);

int spinner_usable(void);                /* stdout is a terminal that can draw it */
void spinner_tick(void);                 /* safe to call often */

#endif /* SPINNER_H */
