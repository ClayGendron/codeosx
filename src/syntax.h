/*
 * syntax.h - Syntax highlighting for fenced code blocks, one line at a time
 *
 * Code is highlighted as each line arrives (streamed replies), so the
 * lexer state that spans lines (block comments, multi-line strings,
 * continued preprocessor lines, tags) is kept in a syntax_state_t.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef COSX_SYNTAX_H
#define COSX_SYNTAX_H

#include <stddef.h>
#include "util.h"

typedef struct {
    int lang;               /* index into the language table, -1: none */
    int state;              /* lexer state carried to the next line */
    int depth;              /* nesting of block comments */
    char quote;             /* the quote that closes the open string */
    char triple;            /* the open string is a triple-quoted one */
} syntax_state_t;

/*
 * Start a block whose fence info string is info ("python", "c++",
 * "js title=x", ...). Returns 1 if the language is known, else 0 (the
 * block is then shown without highlighting).
 */
int syntax_begin(syntax_state_t *s, const char *info);

/*
 * Append line[0..len) (no newline) to out with colour codes, continuing
 * from *s. Leaves the colours reset at the end of the line.
 */
void syntax_line(syntax_state_t *s, const char *line, size_t len, strbuf_t *out);

#endif /* COSX_SYNTAX_H */
