/*
 * ask_user.h - ask_user tool
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef TOOLS_ASK_USER_H
#define TOOLS_ASK_USER_H

#include "registry.h"

extern const char *ASK_USER_DESC;
extern const char *ASK_USER_SCHEMA;

void tool_ask_user(const cJSON *input, const config_t *config, tool_result_t *out);

#endif /* TOOLS_ASK_USER_H */
