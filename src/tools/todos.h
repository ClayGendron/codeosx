/*
 * todos.h - Todo management tools for CodeOSX
 *
 * Provides todo list management (read/write/add/update)
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef TODOS_H
#define TODOS_H

/*
 * Read todos tool handler
 * Input: {}
 * Output: {"success": true, "todos": [...]}
 */
char* tool_todos_read(const char *input_json, void *context);

/*
 * Write todos tool handler
 * Input: {"todos": [...]}
 * Output: {"success": true, "count": N}
 */
char* tool_todos_write(const char *input_json, void *context);

#endif /* TODOS_H */
