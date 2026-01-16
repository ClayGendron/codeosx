/*
 * search.c - Search tools for CodeOSX
 *
 * Provides grep and find_files functionality
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "search.h"
#include "../cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <regex.h>
#include <dirent.h>
#include <sys/stat.h>
#include <fnmatch.h>

#define MAX_RESULTS 100
#define MAX_LINE_LEN 4096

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
 * Recursively search for pattern in files
 */
static void grep_recursive(const char *path, regex_t *regex, cJSON *matches, int *count) {
    DIR *dir;
    struct dirent *entry;
    struct stat st;
    char full_path[1024];
    FILE *fp;
    char line[MAX_LINE_LEN];
    int line_num;
    cJSON *match;

    if (*count >= MAX_RESULTS) {
        return;
    }

    dir = opendir(path);
    if (!dir) {
        return;
    }

    while ((entry = readdir(dir)) != NULL && *count < MAX_RESULTS) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);

        if (stat(full_path, &st) != 0) {
            continue;
        }

        if (S_ISDIR(st.st_mode)) {
            grep_recursive(full_path, regex, matches, count);
        } else if (S_ISREG(st.st_mode)) {
            /* Search in file */
            fp = fopen(full_path, "r");
            if (!fp) {
                continue;
            }

            line_num = 0;
            while (fgets(line, sizeof(line), fp) && *count < MAX_RESULTS) {
                line_num++;
                if (regexec(regex, line, 0, NULL, 0) == 0) {
                    /* Match found */
                    match = cJSON_CreateObject();
                    cJSON_AddStringToObject(match, "file", full_path);
                    cJSON_AddNumberToObject(match, "line", line_num);
                    cJSON_AddStringToObject(match, "content", line);
                    cJSON_AddItemToArray(matches, match);
                    (*count)++;
                }
            }

            fclose(fp);
        }
    }

    closedir(dir);
}

/*
 * Grep tool handler
 */
char* tool_grep(const char *input_json, void *context) {
    cJSON *input;
    cJSON *pattern_item;
    cJSON *path_item;
    cJSON *case_item;
    const char *pattern;
    const char *path;
    int case_insensitive;
    regex_t regex;
    int regex_flags;
    cJSON *output;
    cJSON *matches;
    int count;
    char *output_str;

    (void)context;  /* Unused */

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    pattern_item = cJSON_GetObjectItemCaseSensitive(input, "pattern");
    path_item = cJSON_GetObjectItemCaseSensitive(input, "path");

    if (!cJSON_IsString(pattern_item) || !cJSON_IsString(path_item)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid parameters");
    }

    pattern = pattern_item->valuestring;
    path = path_item->valuestring;

    /* Check for case insensitive flag */
    case_item = cJSON_GetObjectItemCaseSensitive(input, "case_insensitive");
    case_insensitive = cJSON_IsTrue(case_item);

    /* Compile regex */
    regex_flags = REG_EXTENDED | REG_NEWLINE;
    if (case_insensitive) {
        regex_flags |= REG_ICASE;
    }

    if (regcomp(&regex, pattern, regex_flags) != 0) {
        cJSON_Delete(input);
        return create_error("Invalid regex pattern");
    }

    /* Search */
    matches = cJSON_CreateArray();
    count = 0;
    grep_recursive(path, &regex, matches, &count);

    regfree(&regex);

    /* Create output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    cJSON_AddItemToObject(output, "matches", matches);
    cJSON_AddNumberToObject(output, "count", count);

    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}

/*
 * Recursively find files matching pattern
 */
static void find_files_recursive(const char *path, const char *pattern,
                                cJSON *files, int *count) {
    DIR *dir;
    struct dirent *entry;
    struct stat st;
    char full_path[1024];

    if (*count >= MAX_RESULTS) {
        return;
    }

    dir = opendir(path);
    if (!dir) {
        return;
    }

    while ((entry = readdir(dir)) != NULL && *count < MAX_RESULTS) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);

        if (stat(full_path, &st) != 0) {
            continue;
        }

        if (S_ISDIR(st.st_mode)) {
            find_files_recursive(full_path, pattern, files, count);
        } else {
            /* Check if filename matches pattern */
            if (fnmatch(pattern, entry->d_name, 0) == 0) {
                cJSON_AddItemToArray(files, cJSON_CreateString(full_path));
                (*count)++;
            }
        }
    }

    closedir(dir);
}

/*
 * Find files tool handler
 */
char* tool_find_files(const char *input_json, void *context) {
    cJSON *input;
    cJSON *pattern_item;
    cJSON *path_item;
    const char *pattern;
    const char *path;
    cJSON *output;
    cJSON *files;
    int count;
    char *output_str;

    (void)context;  /* Unused */

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    pattern_item = cJSON_GetObjectItemCaseSensitive(input, "pattern");
    path_item = cJSON_GetObjectItemCaseSensitive(input, "path");

    if (!cJSON_IsString(pattern_item) || !cJSON_IsString(path_item)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid parameters");
    }

    pattern = pattern_item->valuestring;
    path = path_item->valuestring;

    /* Search */
    files = cJSON_CreateArray();
    count = 0;
    find_files_recursive(path, pattern, files, &count);

    /* Create output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    cJSON_AddItemToObject(output, "files", files);
    cJSON_AddNumberToObject(output, "count", count);

    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}
