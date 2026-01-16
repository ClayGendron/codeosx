/*
 * filesystem.h - File system tools for CodeOSX
 *
 * Provides read, write, edit, and list file operations
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef FILESYSTEM_H
#define FILESYSTEM_H

/*
 * Read file tool handler
 * Input: {"path": "/path/to/file"}
 * Output: {"content": "...", "path": "...", "size": N}
 */
char* tool_read_file(const char *input_json, void *context);

/*
 * Write file tool handler
 * Input: {"path": "/path/to/file", "content": "..."}
 * Output: {"success": true, "path": "...", "size": N}
 */
char* tool_write_file(const char *input_json, void *context);

/*
 * Edit file tool handler
 * Input: {"path": "/path/to/file", "old_string": "...", "new_string": "..."}
 * Output: {"success": true, "path": "...", "replacements": N}
 */
char* tool_edit_file(const char *input_json, void *context);

/*
 * List directory tool handler
 * Input: {"path": "/path/to/dir"}
 * Output: {"entries": [...], "count": N}
 */
char* tool_list_directory(const char *input_json, void *context);

#endif /* FILESYSTEM_H */
