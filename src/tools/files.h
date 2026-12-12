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

/* How write_file/edit_file make data durable before the rename. */
#define FILES_SYNC_NONE   0   /* fastest; a crash can leave a short file */
#define FILES_SYNC_FSYNC  1   /* fsync() (default) */
#define FILES_SYNC_FULL   2   /* F_FULLFSYNC on Mac OS X: also flushes the drive cache */
void files_set_sync_mode(int mode);

/* Forget all read/write bookkeeping (new conversation). */
void files_reset_state(void);

#endif /* TOOLS_FILES_H */
