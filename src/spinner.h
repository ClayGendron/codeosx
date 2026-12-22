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

/* If it is up: the last random phrase again as its label. */
void spinner_again(void);

/* The last random phrase a blank line below the output, unless it is up already. */
void spinner_wait(void);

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
 * The prompt that stays below the spinner while a turn runs (NULL: none).
 * It draws the block at the start of the cursor's line: a blank line if gap,
 * the spinner's row (w columns, under SPINNER_ROW bytes), and the prompt; and
 * it takes the keys typed. row NULL: it erases the block, and the cursor is
 * where the block began.
 */
#define SPINNER_ROW 64
extern void (*spinner_bottom)(const char *row, int w, int gap);

/*
 * With such a block: erase it, the cursor right below the output, for more of
 * the same (the next line of a reply). The next tick draws it again.
 */
void spinner_lift(void);

int spinner_usable(void);                /* stdout is a terminal that can draw it */
void spinner_tick(void);                 /* safe to call often */

#endif /* SPINNER_H */
