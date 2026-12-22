/*
 * tool_display.h - How tool calls look in the terminal
 *
 *   • Read src/main.c  120 lines
 *   • Edit src/main.c  +1 -1
 *     | 2   {
 *     | 3 -     return 0;
 *     | 3 +     puts("hi");
 *     | 4   }
 *   x Bash make test  exit 2  1.4s
 *     | cc -c main.c
 *     | … +90 lines
 *     | FAILED test_61
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef TOOL_DISPLAY_H
#define TOOL_DISPLAY_H

#include "cJSON.h"
#include "tools/registry.h"

/* "Read", "Bash", ...: what the user sees a tool called. */
const char *tool_display_name(const char *tool);

/* A new turn. (Every call gets a blank line above it.) */
void tool_display_reset(void);

/* Set while nothing has been printed (-p into a pipe): no blank line yet. */
extern int tool_display_top;

/* Text is about to be printed: after tool lines, a blank line first. */
void tool_display_text(void);

/*
 * Calls are shown as the model writes them, before any runs (that is once
 * the whole reply is in), on a terminal only. tool_display_written: a call
 * is complete; it is the live line. tool_display_block: a block starts, so
 * the call before it goes for good into a list of what will run, one line
 * each ("· Read src/main.c"), and the spinner's phrase is below it.
 * tool_display_replied: the reply ended or failed. The spinner is gone; the
 * list, if there is one, is complete and a blank line is below it. A lone
 * call is not listed: it runs on the line it is on.
 */
void tool_display_block(int index);
void tool_display_written(const char *tool, const cJSON *input);
void tool_display_replied(void);

/*
 * The header line, after a blank line. talk: the tool
 * talks to the terminal itself (ask), so the header is printed for
 * good first; else it is a live line, a spinner at its end, until the call ends.
 */
void tool_display_start(const char *tool, const cJSON *input, int talk);

/* The call ended: the final header (or status line) and what is worth seeing. */
void tool_display_end(const char *tool, const cJSON *input, const tool_result_t *res,
                      double elapsed_s);

/* A dim note in a block of its own, such as the end of a background job. */
void tool_display_note(const char *text);

/* /show: the last call again, its block uncut. Returns 0 if there is none. */
int tool_display_show(void);

/* /clear: there is no last call any more. */
void tool_display_forget(void);

#endif /* TOOL_DISPLAY_H */
