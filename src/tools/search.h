/*
 * search.h - Search tools for CodeOSX
 *
 * Provides grep and find_files functionality
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef SEARCH_H
#define SEARCH_H

/*
 * Grep tool handler
 * Input: {"pattern": "regex", "path": "/dir", "case_insensitive": false}
 * Output: {"success": true, "matches": [...], "count": N}
 */
char* tool_grep(const char *input_json, void *context);

/*
 * Find files tool handler
 * Input: {"pattern": "*.c", "path": "/dir"}
 * Output: {"success": true, "files": [...], "count": N}
 */
char* tool_find_files(const char *input_json, void *context);

#endif /* SEARCH_H */
