/*
 * markdown.h - Markdown output, whole or streamed, with syntax highlighting
 *
 * Model text is untrusted: control characters are dropped (colour) or
 * shown as ^X (no colour) before anything reaches the terminal.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef MARKDOWN_H
#define MARKDOWN_H

#include <stddef.h>

void md_print(const char *text);

/*
 * Markdown for text that arrives in pieces (streamed text deltas). Each
 * line is shown as soon as it is complete, inside code blocks too; a table
 * is printed once its last row is in. Nothing is redrawn, and the output
 * matches md_print on the whole text.
 */
void md_stream_begin(void);
void md_stream_feed(const char *text, size_t len);
void md_stream_end(void);
int md_stream_active(void);

#endif /* MARKDOWN_H */
