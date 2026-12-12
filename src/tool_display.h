/*
 * tool_display.h - How tool calls look in the terminal
 *
 *   > bash(make test)
 *     |_ make test (exit 2)  1.4s
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef TOOL_DISPLAY_H
#define TOOL_DISPLAY_H

#include <stddef.h>
#include "cJSON.h"
#include "tools/registry.h"

#define C_RESET  "\033[0m"
#define C_BOLD   "\033[1m"
#define C_DIM    "\033[2m"
#define C_RED    "\033[31m"
#define C_GREEN  "\033[32m"
#define C_YELLOW "\033[33m"
#define C_CYAN   "\033[36m"

/* 1 if stdout is a capable terminal and NO_COLOR is unset. */
int display_use_color(void);

/* Returns code when colors are on, "" otherwise. */
const char *display_c(const char *code);

/*
 * Print untrusted text to stdout with control characters (including ESC)
 * shown as ^X, so it cannot move the cursor or hide anything. Newlines and
 * tabs pass through. At most max_bytes are printed (0 = no limit).
 */
void display_safe(const char *s, size_t max_bytes);

/* The text shown in parentheses after the tool name. */
const char *display_tool_arg(const char *tool_name, const cJSON *input);

void tool_display_before(const char *tool_name, const cJSON *input);
void tool_display_after(const tool_result_t *res, double elapsed_s);

#endif /* TOOL_DISPLAY_H */
