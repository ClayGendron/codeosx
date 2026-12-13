/*
 * tool_display.h - How tool calls look in the terminal
 *
 *   • Read src/main.c  120 lines
 *   • Edit src/main.c  +2 -1
 *     | 3 -     return 0;
 *     | 3 +     puts("hi");
 *   x Run make test  exit 2  1.4s
 *     | cc -c main.c
 *     | … +40 lines
 *     | FAILED test_61
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef TOOL_DISPLAY_H
#define TOOL_DISPLAY_H

#include "cJSON.h"
#include "tools/registry.h"

/* "Read", "Run", ...: what the user sees a tool called. */
const char *tool_display_name(const char *tool);

/* A new turn. (Every call gets a blank line above it.) */
void tool_display_reset(void);

/* Set while nothing has been printed (-p into a pipe): no blank line yet. */
extern int tool_display_top;

/* Text is about to be printed: after tool lines, a blank line first. */
void tool_display_text(void);

/*
 * The header line, after a blank line. talk: the tool
 * talks to the terminal itself (ask_user), so the header is printed for
 * good first; else it is a live line with a spinner until the call ends.
 */
void tool_display_start(const char *tool, const cJSON *input, int talk);

/* The call ended: the final header (or status line) and what is worth seeing. */
void tool_display_end(const char *tool, const cJSON *input, const tool_result_t *res,
                      double elapsed_s);

#endif /* TOOL_DISPLAY_H */
