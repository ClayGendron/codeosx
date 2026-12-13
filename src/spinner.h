/*
 * spinner.h - A spinner on the current line while something runs
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef SPINNER_H
#define SPINNER_H

/*
 * A spinner on the cursor's line, which must be at the start of a line
 * (no-op when stdout is not a terminal); spinner_start_below leaves a blank
 * line first. spinner_stop erases it and leaves the cursor on its line.
 * Starting it while it is up only changes the label (if not NULL).
 */
void spinner_start(const char *label);   /* NULL: a random phrase */
void spinner_start_below(const char *label);
void spinner_stop(void);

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
 * The spinner as part of a line: "\r" pre, the frame, a space, text, then the
 * seconds after 2 s (dim). text must fit with 6 columns to spare; both must
 * stay valid while it is up.
 */
void spinner_line(const char *pre, const char *text);

int spinner_usable(void);                /* stdout is a terminal that can draw it */
void spinner_tick(void);                 /* safe to call often */

#endif /* SPINNER_H */
