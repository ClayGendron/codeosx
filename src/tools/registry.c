/*
 * registry.c - Tool registry for CodeOSX
 *
 * Manages registration and execution of tools
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "registry.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define INITIAL_CAPACITY 16

/*
 * Create a new tool registry
 */
tool_registry_t* registry_create(void) {
    tool_registry_t *reg;

    reg = (tool_registry_t*)malloc(sizeof(tool_registry_t));
    if (!reg) {
        return NULL;
    }

    reg->capacity = INITIAL_CAPACITY;
    reg->num_tools = 0;
    reg->tools = (tool_t*)malloc(sizeof(tool_t) * reg->capacity);

    if (!reg->tools) {
        free(reg);
        return NULL;
    }

    return reg;
}

/*
 * Register a tool
 */
int registry_register(tool_registry_t *reg, const char *name,
                     const char *description, const char *schema,
                     tool_handler_fn handler) {
    tool_t *new_tools;
    tool_t *tool;

    if (!reg || !name || !description || !schema || !handler) {
        return -1;
    }

    /* Expand capacity if needed */
    if (reg->num_tools >= reg->capacity) {
        reg->capacity *= 2;
        new_tools = (tool_t*)realloc(reg->tools, sizeof(tool_t) * reg->capacity);
        if (!new_tools) {
            return -1;
        }
        reg->tools = new_tools;
    }

    /* Add tool */
    tool = &reg->tools[reg->num_tools];
    strncpy(tool->name, name, sizeof(tool->name) - 1);
    tool->name[sizeof(tool->name) - 1] = '\0';

    strncpy(tool->description, description, sizeof(tool->description) - 1);
    tool->description[sizeof(tool->description) - 1] = '\0';

    strncpy(tool->input_schema_json, schema, sizeof(tool->input_schema_json) - 1);
    tool->input_schema_json[sizeof(tool->input_schema_json) - 1] = '\0';

    tool->handler = handler;

    reg->num_tools++;
    return 0;
}

/*
 * Execute a tool by name
 */
char* registry_execute(tool_registry_t *reg, const char *tool_name,
                      const char *input_json, void *context) {
    int i;
    tool_t *tool;

    if (!reg || !tool_name || !input_json) {
        return NULL;
    }

    /* Find tool */
    for (i = 0; i < reg->num_tools; i++) {
        tool = &reg->tools[i];
        if (strcmp(tool->name, tool_name) == 0) {
            /* Execute handler */
            return tool->handler(input_json, context);
        }
    }

    /* Tool not found */
    return NULL;
}

/*
 * Get number of registered tools
 */
int registry_count(tool_registry_t *reg) {
    if (!reg) {
        return 0;
    }
    return reg->num_tools;
}

/*
 * Get tool by index
 */
const tool_t* registry_get_tool(tool_registry_t *reg, int index) {
    if (!reg || index < 0 || index >= reg->num_tools) {
        return NULL;
    }
    return &reg->tools[index];
}

/*
 * Get tool definitions as JSON array for Claude API
 * Returns: [{"name":"...","description":"...","input_schema":{...}}, ...]
 * Caller must free returned string
 */
char* registry_get_tools_json(tool_registry_t *reg) {
    char *buf;
    size_t offset = 0;
    size_t buf_size = 32768;
    int i;

    if (!reg || reg->num_tools == 0) {
        buf = (char*)malloc(3);
        if (buf) {
            strcpy(buf, "[]");
        }
        return buf;
    }

    buf = (char*)malloc(buf_size);
    if (buf == NULL) {
        return NULL;
    }

    offset += snprintf(buf + offset, buf_size - offset, "[");

    for (i = 0; i < reg->num_tools; i++) {
        if (i > 0) {
            offset += snprintf(buf + offset, buf_size - offset, ",");
        }
        offset += snprintf(buf + offset, buf_size - offset,
            "{\"name\":\"%s\",\"description\":\"%s\",\"input_schema\":%s}",
            reg->tools[i].name,
            reg->tools[i].description,
            reg->tools[i].input_schema_json);
    }

    offset += snprintf(buf + offset, buf_size - offset, "]");

    return buf;
}

/*
 * Destroy a registry
 */
void registry_destroy(tool_registry_t *reg) {
    if (!reg) {
        return;
    }

    if (reg->tools) {
        free(reg->tools);
    }

    free(reg);
}
