/*
 * todos.c - Todo management tools for CodeOSX
 *
 * Provides todo list management (read/write/add/update)
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "todos.h"
#include "../cJSON.h"
#include "../util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define TODOS_FILE_PATH "/.codeosx/todos.json"

/*
 * Get full path to todos file
 */
static void get_todos_path(char *path, size_t size) {
    const char *home;

    home = getenv("HOME");
    if (!home) {
        home = "/tmp";
    }

    snprintf(path, size, "%s%s", home, TODOS_FILE_PATH);
}

/*
 * Ensure .codeosx directory exists
 */
static int ensure_codeosx_dir(void) {
    const char *home;
    char dir_path[512];

    home = getenv("HOME");
    if (!home) {
        return 0;  /* Use /tmp, no need to create */
    }

    snprintf(dir_path, sizeof(dir_path), "%s/.codeosx", home);
    return util_mkdir_p(dir_path);
}

/*
 * Create error response JSON
 */
static char* create_error(const char *message) {
    cJSON *root;
    char *json_str;

    root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "success", 0);
    cJSON_AddStringToObject(root, "error", message);

    json_str = cJSON_Print(root);
    cJSON_Delete(root);

    return json_str;
}

/*
 * Read todos tool handler
 */
char* tool_todos_read(const char *input_json, void *context) {
    char todos_path[512];
    FILE *fp;
    long file_size;
    char *file_content;
    cJSON *todos_array;
    cJSON *output;
    char *output_str;

    (void)input_json;  /* Unused */
    (void)context;  /* Unused */

    get_todos_path(todos_path, sizeof(todos_path));

    /* Try to open todos file */
    fp = fopen(todos_path, "r");
    if (!fp) {
        /* File doesn't exist, return empty array */
        output = cJSON_CreateObject();
        cJSON_AddBoolToObject(output, "success", 1);
        cJSON_AddItemToObject(output, "todos", cJSON_CreateArray());
        output_str = cJSON_Print(output);
        cJSON_Delete(output);
        return output_str;
    }

    /* Read file */
    fseek(fp, 0, SEEK_END);
    file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    file_content = (char*)malloc(file_size + 1);
    if (!file_content) {
        fclose(fp);
        return create_error("Out of memory");
    }

    fread(file_content, 1, file_size, fp);
    file_content[file_size] = '\0';
    fclose(fp);

    /* Parse todos */
    todos_array = cJSON_Parse(file_content);
    free(file_content);

    if (!todos_array || !cJSON_IsArray(todos_array)) {
        if (todos_array) cJSON_Delete(todos_array);
        return create_error("Invalid todos file format");
    }

    /* Create output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    cJSON_AddItemToObject(output, "todos", todos_array);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}

/*
 * Write todos tool handler
 */
char* tool_todos_write(const char *input_json, void *context) {
    cJSON *input;
    cJSON *todos_item;
    char todos_path[512];
    FILE *fp;
    char *todos_str;
    cJSON *output;
    char *output_str;
    int count;

    (void)context;  /* Unused */

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    todos_item = cJSON_GetObjectItemCaseSensitive(input, "todos");
    if (!cJSON_IsArray(todos_item)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid 'todos' parameter");
    }

    /* Ensure directory exists */
    if (ensure_codeosx_dir() != 0) {
        cJSON_Delete(input);
        return create_error("Cannot create .codeosx directory");
    }

    get_todos_path(todos_path, sizeof(todos_path));

    /* Write to file */
    fp = fopen(todos_path, "w");
    if (!fp) {
        cJSON_Delete(input);
        return create_error("Cannot open todos file for writing");
    }

    todos_str = cJSON_Print(todos_item);
    if (todos_str) {
        fprintf(fp, "%s", todos_str);
        free(todos_str);
    }

    fclose(fp);

    count = cJSON_GetArraySize(todos_item);

    /* Create output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    cJSON_AddNumberToObject(output, "count", count);

    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}
