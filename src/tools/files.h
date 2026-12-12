/*
 * files.h - read_file, write_file, edit_file tools
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef TOOLS_FILES_H
#define TOOLS_FILES_H

#include "registry.h"

extern const tool_t TOOL_READ_FILE;
extern const tool_t TOOL_WRITE_FILE;
extern const tool_t TOOL_EDIT_FILE;

/* Forget all read/write bookkeeping (new conversation). */
void files_reset_state(void);

#endif /* TOOLS_FILES_H */
