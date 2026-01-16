/*
 * filesystem.c - File system tools for CodeOSX
 *
 * Provides read, write, edit, and list file operations
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "filesystem.h"
#include "../cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>

#define MAX_FILE_SIZE (1024 * 1024)  /* 1MB max */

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
 * Read file tool handler
 */
char* tool_read_file(const char *input_json, void *context) {
    cJSON *input;
    cJSON *path_item;
    const char *path;
    FILE *fp;
    char *content;
    long file_size;
    size_t read_size;
    cJSON *output;
    char *output_str;

    (void)context;  /* Unused */

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    path_item = cJSON_GetObjectItemCaseSensitive(input, "path");
    if (!cJSON_IsString(path_item)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid 'path' parameter");
    }
    path = path_item->valuestring;

    /* Open file */
    fp = fopen(path, "r");
    if (!fp) {
        cJSON_Delete(input);
        return create_error("Cannot open file");
    }

    /* Get file size */
    fseek(fp, 0, SEEK_END);
    file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    if (file_size > MAX_FILE_SIZE) {
        fclose(fp);
        cJSON_Delete(input);
        return create_error("File too large (> 1MB)");
    }

    /* Read content */
    content = (char*)malloc(file_size + 1);
    if (!content) {
        fclose(fp);
        cJSON_Delete(input);
        return create_error("Out of memory");
    }

    read_size = fread(content, 1, file_size, fp);
    content[read_size] = '\0';
    fclose(fp);

    /* Create output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    cJSON_AddStringToObject(output, "content", content);
    cJSON_AddStringToObject(output, "path", path);
    cJSON_AddNumberToObject(output, "size", (double)read_size);

    free(content);
    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}

/*
 * Write file tool handler
 */
char* tool_write_file(const char *input_json, void *context) {
    cJSON *input;
    cJSON *path_item;
    cJSON *content_item;
    const char *path;
    const char *content;
    FILE *fp;
    size_t content_len;
    size_t written;
    cJSON *output;
    char *output_str;

    (void)context;  /* Unused */

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    path_item = cJSON_GetObjectItemCaseSensitive(input, "path");
    content_item = cJSON_GetObjectItemCaseSensitive(input, "content");

    if (!cJSON_IsString(path_item) || !cJSON_IsString(content_item)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid parameters");
    }

    path = path_item->valuestring;
    content = content_item->valuestring;
    content_len = strlen(content);

    /* Open file for writing */
    fp = fopen(path, "w");
    if (!fp) {
        cJSON_Delete(input);
        return create_error("Cannot open file for writing");
    }

    /* Write content */
    written = fwrite(content, 1, content_len, fp);
    fclose(fp);

    if (written != content_len) {
        cJSON_Delete(input);
        return create_error("Write failed");
    }

    /* Create output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    cJSON_AddStringToObject(output, "path", path);
    cJSON_AddNumberToObject(output, "size", (double)written);

    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}

/*
 * Edit file tool handler
 */
char* tool_edit_file(const char *input_json, void *context) {
    cJSON *input;
    cJSON *path_item;
    cJSON *old_item;
    cJSON *new_item;
    const char *path;
    const char *old_string;
    const char *new_string;
    FILE *fp;
    char *content;
    char *new_content;
    char *ptr;
    char *out_ptr;
    long file_size;
    size_t old_len;
    size_t new_len;
    int replacements;
    cJSON *output;
    char *output_str;

    (void)context;  /* Unused */

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    path_item = cJSON_GetObjectItemCaseSensitive(input, "path");
    old_item = cJSON_GetObjectItemCaseSensitive(input, "old_string");
    new_item = cJSON_GetObjectItemCaseSensitive(input, "new_string");

    if (!cJSON_IsString(path_item) || !cJSON_IsString(old_item) ||
        !cJSON_IsString(new_item)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid parameters");
    }

    path = path_item->valuestring;
    old_string = old_item->valuestring;
    new_string = new_item->valuestring;
    old_len = strlen(old_string);
    new_len = strlen(new_string);

    /* Read file */
    fp = fopen(path, "r");
    if (!fp) {
        cJSON_Delete(input);
        return create_error("Cannot open file");
    }

    fseek(fp, 0, SEEK_END);
    file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    content = (char*)malloc(file_size + 1);
    if (!content) {
        fclose(fp);
        cJSON_Delete(input);
        return create_error("Out of memory");
    }

    fread(content, 1, file_size, fp);
    content[file_size] = '\0';
    fclose(fp);

    /* Count replacements and allocate new buffer */
    replacements = 0;
    ptr = content;
    while ((ptr = strstr(ptr, old_string)) != NULL) {
        replacements++;
        ptr += old_len;
    }

    if (replacements == 0) {
        free(content);
        cJSON_Delete(input);
        return create_error("String not found");
    }

    new_content = (char*)malloc(file_size + replacements * (new_len - old_len) + 1);
    if (!new_content) {
        free(content);
        cJSON_Delete(input);
        return create_error("Out of memory");
    }

    /* Perform replacement */
    ptr = content;
    out_ptr = new_content;
    while (*ptr) {
        if (strncmp(ptr, old_string, old_len) == 0) {
            strcpy(out_ptr, new_string);
            out_ptr += new_len;
            ptr += old_len;
        } else {
            *out_ptr++ = *ptr++;
        }
    }
    *out_ptr = '\0';

    /* Write back */
    fp = fopen(path, "w");
    if (!fp) {
        free(content);
        free(new_content);
        cJSON_Delete(input);
        return create_error("Cannot write file");
    }

    fwrite(new_content, 1, strlen(new_content), fp);
    fclose(fp);

    free(content);
    free(new_content);

    /* Create output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    cJSON_AddStringToObject(output, "path", path);
    cJSON_AddNumberToObject(output, "replacements", replacements);

    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}

/*
 * List directory tool handler
 */
char* tool_list_directory(const char *input_json, void *context) {
    cJSON *input;
    cJSON *path_item;
    const char *path;
    DIR *dir;
    struct dirent *entry;
    struct stat st;
    char full_path[1024];
    cJSON *output;
    cJSON *entries;
    cJSON *entry_obj;
    char *output_str;
    int count;

    (void)context;  /* Unused */

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    path_item = cJSON_GetObjectItemCaseSensitive(input, "path");
    if (!cJSON_IsString(path_item)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid 'path' parameter");
    }
    path = path_item->valuestring;

    /* Open directory */
    dir = opendir(path);
    if (!dir) {
        cJSON_Delete(input);
        return create_error("Cannot open directory");
    }

    /* Create output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    entries = cJSON_CreateArray();
    count = 0;

    /* Read entries */
    while ((entry = readdir(dir)) != NULL) {
        /* Skip . and .. */
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        /* Get file info */
        snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);
        if (stat(full_path, &st) != 0) {
            continue;
        }

        /* Add entry */
        entry_obj = cJSON_CreateObject();
        cJSON_AddStringToObject(entry_obj, "name", entry->d_name);
        cJSON_AddStringToObject(entry_obj, "type", S_ISDIR(st.st_mode) ? "directory" : "file");
        cJSON_AddNumberToObject(entry_obj, "size", (double)st.st_size);

        cJSON_AddItemToArray(entries, entry_obj);
        count++;
    }

    closedir(dir);
    cJSON_AddItemToObject(output, "entries", entries);
    cJSON_AddNumberToObject(output, "count", count);

    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}
