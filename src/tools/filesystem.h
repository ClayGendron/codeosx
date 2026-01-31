/*
 * filesystem.h - File system tools for CodeOSX
 *
 * Provides read, write, edit, list, and glob file operations
 * OpenCode-compatible implementation
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef FILESYSTEM_H
#define FILESYSTEM_H

/*
 * Read file tool handler - OpenCode compatible
 * Input: {"filePath": "/path/to/file", "offset": 0, "limit": 2000}
 * Output: {"success": true, "content": "00001| ...", "lines_read": N, "total_lines": N}
 *
 * Features:
 * - Line numbers in "00001| " format
 * - offset/limit for pagination (offset is 0-based line number)
 * - Binary file detection
 * - Similar filename suggestions on error
 * - Max 2000 chars per line, max 50KB total
 */
char* tool_read_file(const char *input_json, void *context);

/*
 * Write file tool handler
 * Input: {"filePath": "/path/to/file", "content": "..."}
 * Output: {"success": true, "path": "...", "size": N}
 */
char* tool_write_file(const char *input_json, void *context);

/*
 * Edit file tool handler - OpenCode compatible
 * Input: {"filePath": "/path/to/file", "oldString": "...", "newString": "...", "replaceAll": false}
 * Output: {"success": true, "path": "...", "replacements": N}
 *
 * Error handling:
 * - "oldString not found in content" if no match
 * - "oldString found N times..." if multiple matches and replaceAll=false
 */
char* tool_edit_file(const char *input_json, void *context);

/*
 * List directory tool handler
 * Input: {"path": "/path/to/dir"}
 * Output: {"success": true, "entries": [...], "count": N}
 */
char* tool_list_directory(const char *input_json, void *context);

/*
 * Glob tool handler - Find files matching pattern
 * Input: {"pattern": "*.c", "path": "/search/dir"}
 * Output: {"success": true, "files": [...], "count": N}
 *
 * Features:
 * - Supports double-star for recursive matching
 * - Returns files sorted by modification time (newest first)
 * - Limited to 100 results
 */
char* tool_glob(const char *input_json, void *context);

#endif /* FILESYSTEM_H */
