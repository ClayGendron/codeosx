/*
 * files.h - read_file, write_file, edit_file tools
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef TOOLS_FILES_H
#define TOOLS_FILES_H

#include "registry.h"

extern const char *READ_FILE_DESC;
extern const char *READ_FILE_SCHEMA;
extern const char *WRITE_FILE_DESC;
extern const char *WRITE_FILE_SCHEMA;
extern const char *EDIT_FILE_DESC;
extern const char *EDIT_FILE_SCHEMA;

void tool_read_file(const cJSON *input, const config_t *config, tool_result_t *out);
void tool_write_file(const cJSON *input, const config_t *config, tool_result_t *out);
void tool_edit_file(const cJSON *input, const config_t *config, tool_result_t *out);

/* Forget all read/write bookkeeping (new conversation). */
void files_reset_state(void);

#endif /* TOOLS_FILES_H */
