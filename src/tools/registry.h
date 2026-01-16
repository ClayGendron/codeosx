/*
 * registry.h - Tool registry for CodeOSX
 *
 * Manages registration and execution of tools
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef REGISTRY_H
#define REGISTRY_H

#include <stddef.h>

/* Forward declaration */
typedef struct tool_s tool_t;

/*
 * Tool handler function signature
 * Takes JSON input and context, returns JSON output (caller must free)
 */
typedef char* (*tool_handler_fn)(const char *input_json, void *context);

/*
 * Tool structure
 */
struct tool_s {
    char name[64];
    char description[2048];
    char input_schema_json[4096];
    tool_handler_fn handler;
};

/*
 * Tool registry
 */
typedef struct {
    tool_t *tools;
    int num_tools;
    int capacity;
} tool_registry_t;

/*
 * Create a new tool registry
 *
 * @return Pointer to new registry, or NULL on error
 */
tool_registry_t* registry_create(void);

/*
 * Register a tool
 *
 * @param reg Registry pointer
 * @param name Tool name
 * @param description Tool description
 * @param schema JSON schema for input validation
 * @param handler Function pointer to tool handler
 * @return 0 on success, -1 on error
 */
int registry_register(tool_registry_t *reg, const char *name,
                     const char *description, const char *schema,
                     tool_handler_fn handler);

/*
 * Execute a tool by name
 *
 * @param reg Registry pointer
 * @param tool_name Name of tool to execute
 * @param input_json JSON input string
 * @param context Context pointer passed to handler
 * @return JSON output string (caller must free), or NULL on error
 */
char* registry_execute(tool_registry_t *reg, const char *tool_name,
                      const char *input_json, void *context);

/*
 * Get number of registered tools
 *
 * @param reg Registry pointer
 * @return Number of tools
 */
int registry_count(tool_registry_t *reg);

/*
 * Get tool by index
 *
 * @param reg Registry pointer
 * @param index Tool index (0-based)
 * @return Pointer to tool, or NULL if index out of bounds
 */
const tool_t* registry_get_tool(tool_registry_t *reg, int index);

/*
 * Get tool definitions as JSON array for Claude API
 *
 * Builds a JSON array containing all tool definitions:
 * [{"name":"...","description":"...","input_schema":{...}}, ...]
 *
 * @param reg Registry pointer
 * @return JSON array string (caller must free), or NULL on error
 */
char* registry_get_tools_json(tool_registry_t *reg);

/*
 * Destroy a registry and free all resources
 *
 * @param reg Registry pointer
 */
void registry_destroy(tool_registry_t *reg);

#endif /* REGISTRY_H */
