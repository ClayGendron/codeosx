/*
 * shell.h - bash tool
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef TOOLS_SHELL_H
#define TOOLS_SHELL_H

#include "registry.h"

extern const tool_t TOOL_BASH;

/* Called about every 100 ms while a command runs (spinner). */
void shell_set_tick(void (*tick)(void));

#endif /* TOOLS_SHELL_H */
