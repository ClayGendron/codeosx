/*
 * lineedit.h - The input box: a small line editor between two rules
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef LINEEDIT_H
#define LINEEDIT_H

#include "util.h"

#define LE_FAIL  (-1)   /* the terminal could not be set up: read another way */
#define LE_OK    0      /* a message, in out */
#define LE_EOF   1      /* Ctrl-D on an empty box, or stdin closed */
#define LE_INTR  2      /* Ctrl-C on an empty box */

/* 1 if stdin and stdout are terminals that can take cursor movement. */
int lineedit_usable(void);

/*
 * Read a message in the input box, drawn at the start of the current
 * line: a rule, the text (wrapped; several lines if wanted), a rule, and
 * hint (or NULL) under it until a key is pressed. On Enter the box is
 * replaced by the message in grey and the cursor goes to the line below;
 * on LE_EOF and LE_INTR the box is erased and the cursor is where it was.
 * out is initialised here; the caller frees it.
 */
int lineedit_read(strbuf_t *out, const char *hint);

/*
 * Ctrl-L, called with the box erased and the cursor at the start of its
 * line, which is below a blank one: clears the screen (NULL: nothing).
 */
extern void (*lineedit_clear)(void);

#endif /* LINEEDIT_H */
