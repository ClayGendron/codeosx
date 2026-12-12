/*
 * shell.h - bash tool
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef TOOLS_SHELL_H
#define TOOLS_SHELL_H

#include "registry.h"

extern const char *BASH_DESC;
extern const char *BASH_SCHEMA;

void tool_bash(const cJSON *input, const config_t *config, tool_result_t *out);

/* Called about every 100 ms while a command runs (spinner). */
void shell_set_tick(void (*tick)(void));

#endif /* TOOLS_SHELL_H */
