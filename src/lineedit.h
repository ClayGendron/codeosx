/*
 * lineedit.h - The input line: a small line editor after "> ", also while a turn runs
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef LINEEDIT_H
#define LINEEDIT_H

#include "util.h"

#define LE_FAIL  (-1)   /* the terminal could not be set up: read another way */
#define LE_OK    0      /* a message, in out */
#define LE_EOF   1      /* Ctrl-D with nothing typed, or stdin closed */
#define LE_INTR  2      /* Ctrl-C with nothing typed */
#define LE_WAKE  3      /* lineedit_idle wants the terminal */

/* 1 if stdin and stdout are terminals that can take cursor movement. */
int lineedit_usable(void);

/*
 * Read a message after "> ", drawn at the start of the current line (the
 * text wrapped; several lines if wanted). On Enter the message is drawn
 * again in grey where it was typed and the cursor goes to the line below;
 * on the others it is erased and the cursor is at the start of its first
 * line. out is initialised here; the caller frees it. What was sent while a
 * turn ran comes first, without reading: lineedit_take(out, 1).
 */
int lineedit_read(strbuf_t *out);

/*
 * on = 1: a turn starts, and until on = 0 the prompt stays below the
 * spinner (spinner_bottom), its keys taken by the tick of every loop that
 * waits. Enter turns a message grey, and it waits there for lineedit_take.
 * Text not sent is still there in the next lineedit_read. Esc alone sets
 * util_esc: whoever waits stops, as for Ctrl-C. Needs
 * lineedit_usable() and term_echo(0). Returns whether it was on.
 */
int lineedit_turn(int on);

/*
 * The messages sent so far, joined with newlines, added to out and printed
 * grey at the start of the cursor's line. Shell commands and "/" commands stay
 * for the end of the turn, with what was sent after them: all = 0 leaves them,
 * and prints below a blank line; all = 1 gives one, alone, when it is first.
 * Returns 0 if there was nothing to take.
 */
int lineedit_take(strbuf_t *out, int all);

/* 1 if a message was sent that waits for the next turn (not only "/" and "!" lines). */
int lineedit_waiting(void);

/*
 * The answer to a question, typed after lead (w columns, the space after it
 * included, which is not in lead), with the keys of lineedit_read. What was
 * typed stays, and the cursor goes to the line below. LE_OK (out may be empty),
 * LE_EOF for Ctrl-D, LE_INTR for Esc and Ctrl-C (see util_interrupted), LE_FAIL.
 */
int lineedit_answer(const char *lead, int w, strbuf_t *out);

/* During a turn: wait until no key was typed for a second (a question comes). */
void lineedit_settle(void);

/*
 * Asked while no key comes: > 0 ends the reading (LE_WAKE; what is typed is
 * there again in the next one), 0 to be asked again soon, < 0 to wait for keys
 * only. NULL: never asked.
 */
extern int (*lineedit_idle)(void);

/* After lineedit_read: 1 if keys other than Ctrl-C were pressed in it. */
extern int lineedit_typed;

/*
 * After LE_OK: 1 if the message was sent from the "!" prompt, a shell
 * command (out starts with that "!"); 0 from ">", even if out starts with
 * a "!" (what was before it was deleted).
 */
extern int lineedit_shell;

/*
 * Ctrl-L, called with the input erased and the cursor at the start of
 * its line, which is below a blank one: clears the screen and leaves the
 * cursor at the start of a line below a blank one (NULL: nothing).
 */
extern void (*lineedit_clear)(void);

#endif /* LINEEDIT_H */
