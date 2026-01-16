/* Tool Display System - Implementation
 * Shows what tools are doing with beautiful ASCII UI
 * GNU C89 compatible
 */

#include "tool_display.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* ANSI color codes */
#define ANSI_RESET "\033[0m"
#define ANSI_BOLD "\033[1m"
#define ANSI_GREEN "\033[32m"
#define ANSI_RED "\033[31m"
#define ANSI_CYAN "\033[36m"
#define ANSI_YELLOW "\033[33m"

/* Extract basename from path */
static const char* get_basename(const char *path) {
    const char *last_slash;
    if (!path) return "";

    last_slash = strrchr(path, '/');
    return last_slash ? last_slash + 1 : path;
}

/* Extract compact parameters from input JSON */
void tool_display_extract_params(const char *tool_name, const char *input_json,
                                 char *output, size_t output_size) {
    cJSON *input;
    cJSON *field;

    input = cJSON_Parse(input_json);
    if (!input) {
        snprintf(output, output_size, "...");
        return;
    }

    /* Tool-specific parameter extraction */
    if (strcmp(tool_name, "bash") == 0) {
        field = cJSON_GetObjectItem(input, "command");
        if (field && field->valuestring) {
            /* Truncate long commands */
            if (strlen(field->valuestring) > 50) {
                snprintf(output, output_size, "%.47s...", field->valuestring);
            } else {
                snprintf(output, output_size, "%s", field->valuestring);
            }
        } else {
            snprintf(output, output_size, "...");
        }
    }
    else if (strcmp(tool_name, "read_file") == 0) {
        field = cJSON_GetObjectItem(input, "path");
        if (field && field->valuestring) {
            snprintf(output, output_size, "%s", get_basename(field->valuestring));
        } else {
            snprintf(output, output_size, "...");
        }
    }
    else if (strcmp(tool_name, "write_file") == 0) {
        field = cJSON_GetObjectItem(input, "path");
        if (field && field->valuestring) {
            snprintf(output, output_size, "%s", get_basename(field->valuestring));
        } else {
            snprintf(output, output_size, "...");
        }
    }
    else if (strcmp(tool_name, "edit_file") == 0) {
        field = cJSON_GetObjectItem(input, "path");
        if (field && field->valuestring) {
            snprintf(output, output_size, "%s", get_basename(field->valuestring));
        } else {
            snprintf(output, output_size, "...");
        }
    }
    else if (strcmp(tool_name, "list_directory") == 0) {
        field = cJSON_GetObjectItem(input, "path");
        if (field && field->valuestring) {
            snprintf(output, output_size, "%s", field->valuestring);
        } else {
            snprintf(output, output_size, ".");
        }
    }
    else if (strcmp(tool_name, "grep") == 0) {
        field = cJSON_GetObjectItem(input, "pattern");
        if (field && field->valuestring) {
            snprintf(output, output_size, "\"%s\"", field->valuestring);
        } else {
            snprintf(output, output_size, "...");
        }
    }
    else if (strcmp(tool_name, "glob") == 0) {
        field = cJSON_GetObjectItem(input, "pattern");
        if (field && field->valuestring) {
            snprintf(output, output_size, "\"%s\"", field->valuestring);
        } else {
            snprintf(output, output_size, "...");
        }
    }
    else if (strcmp(tool_name, "todos_write") == 0) {
        /* Count todos */
        field = cJSON_GetObjectItem(input, "todos");
        if (field && cJSON_IsArray(field)) {
            snprintf(output, output_size, "%d items", cJSON_GetArraySize(field));
        } else {
            snprintf(output, output_size, "...");
        }
    }
    else if (strcmp(tool_name, "ask_user") == 0) {
        /* Count questions */
        field = cJSON_GetObjectItem(input, "questions");
        if (field && cJSON_IsArray(field)) {
            int count = cJSON_GetArraySize(field);
            snprintf(output, output_size, "%d question%s", count, count == 1 ? "" : "s");
        } else {
            snprintf(output, output_size, "...");
        }
    }
    else {
        snprintf(output, output_size, "...");
    }

    cJSON_Delete(input);
}

/* Display tool call before execution */
void tool_display_before(const char *tool_name, const char *input_json) {
    char params[128];

    tool_display_extract_params(tool_name, input_json, params, sizeof(params));

    /* Display with color */
    printf("\n%s> %s(%s)%s\n",
           ANSI_BOLD ANSI_CYAN,
           tool_name,
           params,
           ANSI_RESET);
    fflush(stdout);
}

/* Format result for display */
void tool_display_format_result(const char *tool_name, const char *result_json,
                               int is_error, char *output, size_t output_size) {
    cJSON *result;
    cJSON *field;
    int offset = 0;

    result = cJSON_Parse(result_json);

    if (is_error) {
        /* Show error message */
        if (result && cJSON_IsString(result)) {
            offset += snprintf(output + offset, output_size - offset,
                             "%s[ERROR]%s %s",
                             ANSI_RED, ANSI_RESET,
                             result->valuestring);
        } else {
            offset += snprintf(output + offset, output_size - offset,
                             "%s[ERROR]%s Operation failed",
                             ANSI_RED, ANSI_RESET);
        }
    }
    else {
        /* Tool-specific success formatting */
        if (strcmp(tool_name, "bash") == 0) {
            /* Show exit code */
            offset += snprintf(output + offset, output_size - offset,
                             "%s[OK]%s Exit code: 0",
                             ANSI_GREEN, ANSI_RESET);
        }
        else if (strcmp(tool_name, "read_file") == 0) {
            /* Count lines in content field */
            int line_count = 0;
            const char *p;
            /* Result is an object with {"success":true, "content":"..."} */
            field = cJSON_GetObjectItem(result, "content");
            if (field && field->valuestring) {
                p = field->valuestring;
                while (*p) {
                    if (*p == '\n') line_count++;
                    p++;
                }
            }
            offset += snprintf(output + offset, output_size - offset,
                             "%s[OK]%s Read %d line%s",
                             ANSI_GREEN, ANSI_RESET,
                             line_count, line_count == 1 ? "" : "s");
        }
        else if (strcmp(tool_name, "write_file") == 0) {
            /* Show bytes written from size field */
            field = cJSON_GetObjectItem(result, "size");
            if (field && cJSON_IsNumber(field)) {
                offset += snprintf(output + offset, output_size - offset,
                                 "%s[OK]%s Wrote %d bytes",
                                 ANSI_GREEN, ANSI_RESET,
                                 field->valueint);
            } else {
                offset += snprintf(output + offset, output_size - offset,
                                 "%s[OK]%s File written",
                                 ANSI_GREEN, ANSI_RESET);
            }
        }
        else if (strcmp(tool_name, "edit_file") == 0) {
            offset += snprintf(output + offset, output_size - offset,
                             "%s[OK]%s File edited",
                             ANSI_GREEN, ANSI_RESET);
        }
        else if (strcmp(tool_name, "list_directory") == 0) {
            /* Count files from count field */
            int file_count = 0;
            /* Result is {"success":true, "entries":[...], "count":N} */
            field = cJSON_GetObjectItem(result, "count");
            if (field && cJSON_IsNumber(field)) {
                file_count = field->valueint;
            } else {
                /* Fallback: count entries array */
                field = cJSON_GetObjectItem(result, "entries");
                if (field && cJSON_IsArray(field)) {
                    file_count = cJSON_GetArraySize(field);
                }
            }
            offset += snprintf(output + offset, output_size - offset,
                             "%s[OK]%s Found %d item%s",
                             ANSI_GREEN, ANSI_RESET,
                             file_count, file_count == 1 ? "" : "s");
        }
        else if (strcmp(tool_name, "grep") == 0 || strcmp(tool_name, "glob") == 0) {
            /* Count matches from count field */
            int match_count = 0;
            /* For grep: {"success":true, "matches":[...], "count":N} */
            /* For glob: {"success":true, "files":[...], "count":N} */
            field = cJSON_GetObjectItem(result, "count");
            if (field && cJSON_IsNumber(field)) {
                match_count = field->valueint;
            } else {
                /* Fallback: try "matches" or "files" array */
                field = cJSON_GetObjectItem(result, "matches");
                if (!field) field = cJSON_GetObjectItem(result, "files");
                if (field && cJSON_IsArray(field)) {
                    match_count = cJSON_GetArraySize(field);
                }
            }
            offset += snprintf(output + offset, output_size - offset,
                             "%s[OK]%s Found %d match%s",
                             ANSI_GREEN, ANSI_RESET,
                             match_count, match_count == 1 ? "" : "es");
        }
        else if (strcmp(tool_name, "todos_write") == 0) {
            offset += snprintf(output + offset, output_size - offset,
                             "%s[OK]%s Todos updated",
                             ANSI_GREEN, ANSI_RESET);
        }
        else if (strcmp(tool_name, "ask_user") == 0) {
            /* Show selected answer */
            field = cJSON_GetObjectItem(result, "selected");
            if (field && field->valuestring) {
                offset += snprintf(output + offset, output_size - offset,
                                 "%s[OK]%s User selected: %s",
                                 ANSI_GREEN, ANSI_RESET,
                                 field->valuestring);
            } else {
                offset += snprintf(output + offset, output_size - offset,
                                 "%s[OK]%s User responded",
                                 ANSI_GREEN, ANSI_RESET);
            }
        }
        else {
            /* Generic success */
            offset += snprintf(output + offset, output_size - offset,
                             "%s[OK]%s Completed",
                             ANSI_GREEN, ANSI_RESET);
        }
    }

    if (result) {
        cJSON_Delete(result);
    }
}

/* Display tool result after execution */
void tool_display_after(const char *tool_name, const char *result_json,
                       int is_error, double elapsed_seconds) {
    char formatted[512];

    tool_display_format_result(tool_name, result_json, is_error,
                               formatted, sizeof(formatted));

    /* Display with timing */
    if (elapsed_seconds >= 0) {
        printf("  |_ %s (%.2fs)\n", formatted, elapsed_seconds);
    } else {
        printf("  |_ %s\n", formatted);
    }

    fflush(stdout);
}
