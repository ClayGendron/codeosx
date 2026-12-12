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

#include "cJSON.h"
#include "tools/registry.h"

/* The text shown in parentheses after the tool name. */
const char *display_tool_arg(const char *tool_name, const cJSON *input);

void tool_display_before(const char *tool_name, const cJSON *input);
void tool_display_after(const tool_result_t *res, double elapsed_s);

#endif /* TOOL_DISPLAY_H */
