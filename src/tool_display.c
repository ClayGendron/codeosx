/* Tool Display System - Implementation
 * Shows what tools are doing with beautiful ASCII UI
 * GNU C89 compatible
 */

#include "tool_display.h"
#include "ui/ui.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* ANSI color codes - use ui_style for generation */
static char ansi_reset[32];
static char ansi_bold_cyan[32];
static char ansi_green[32];
static char ansi_red[32];
static int styles_initialized = 0;

static void init_styles(void) {
    ui_style_t style;
    ui_style_t green_style;
    ui_style_t red_style;

    if (styles_initialized) return;

    ui_style_to_ansi(&UI_STYLE_DEFAULT, ansi_reset, sizeof(ansi_reset));
    style = ui_style_add_bold(ui_style_fg(UI_COLOR_CYAN));
    ui_style_to_ansi(&style, ansi_bold_cyan, sizeof(ansi_bold_cyan));
    green_style = ui_style_fg(UI_COLOR_GREEN);
    ui_style_to_ansi(&green_style, ansi_green, sizeof(ansi_green));
    red_style = ui_style_fg(UI_COLOR_RED);
    ui_style_to_ansi(&red_style, ansi_red, sizeof(ansi_red));

    styles_initialized = 1;
}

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
        /* Support both filePath and path parameter names */
        field = cJSON_GetObjectItem(input, "filePath");
        if (!field) field = cJSON_GetObjectItem(input, "path");
        if (field && field->valuestring) {
            snprintf(output, output_size, "%s", get_basename(field->valuestring));
        } else {
            snprintf(output, output_size, "...");
        }
    }
    else if (strcmp(tool_name, "write_file") == 0) {
        field = cJSON_GetObjectItem(input, "filePath");
        if (!field) field = cJSON_GetObjectItem(input, "path");
        if (field && field->valuestring) {
            snprintf(output, output_size, "%s", get_basename(field->valuestring));
        } else {
            snprintf(output, output_size, "...");
        }
    }
    else if (strcmp(tool_name, "edit_file") == 0) {
        field = cJSON_GetObjectItem(input, "filePath");
        if (!field) field = cJSON_GetObjectItem(input, "path");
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

    init_styles();
    tool_display_extract_params(tool_name, input_json, params, sizeof(params));

    /* Display with color using UI library styles (blank line before) */
    printf("\n%s> %s(%s)%s\n",
           ansi_bold_cyan,
           tool_name,
           params,
           ansi_reset);
    fflush(stdout);
}

/* Format result for display */
void tool_display_format_result(const char *tool_name, const char *result_json,
                               int is_error, char *output, size_t output_size) {
    cJSON *result;
    cJSON *field;
    int offset = 0;

    init_styles();
    result = cJSON_Parse(result_json);

    if (is_error) {
        /* Show error message */
        if (result && cJSON_IsString(result)) {
            offset += snprintf(output + offset, output_size - offset,
                             "%s[ERROR]%s %s",
                             ansi_red, ansi_reset,
                             result->valuestring);
        } else {
            offset += snprintf(output + offset, output_size - offset,
                             "%s[ERROR]%s Operation failed",
                             ansi_red, ansi_reset);
        }
    }
    else {
        /* Tool-specific success formatting */
        if (strcmp(tool_name, "bash") == 0) {
            /* Show exit code */
            offset += snprintf(output + offset, output_size - offset,
                             "%s[OK]%s Exit code: 0",
                             ansi_green, ansi_reset);
        }
        else if (strcmp(tool_name, "read_file") == 0) {
            /* Use lines_read field if available, otherwise count lines */
            field = cJSON_GetObjectItem(result, "lines_read");
            if (field && cJSON_IsNumber(field)) {
                int lines_read = field->valueint;
                cJSON *total_field = cJSON_GetObjectItem(result, "total_lines");
                if (total_field && cJSON_IsNumber(total_field)) {
                    offset += snprintf(output + offset, output_size - offset,
                                     "%s[OK]%s Read %d of %d lines",
                                     ansi_green, ansi_reset,
                                     lines_read, total_field->valueint);
                } else {
                    offset += snprintf(output + offset, output_size - offset,
                                     "%s[OK]%s Read %d line%s",
                                     ansi_green, ansi_reset,
                                     lines_read, lines_read == 1 ? "" : "s");
                }
            } else {
                /* Fallback: count lines in content field */
                int line_count = 0;
                const char *p;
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
                                 ansi_green, ansi_reset,
                                 line_count, line_count == 1 ? "" : "s");
            }
        }
        else if (strcmp(tool_name, "write_file") == 0) {
            /* Show bytes written from size field */
            field = cJSON_GetObjectItem(result, "size");
            if (field && cJSON_IsNumber(field)) {
                offset += snprintf(output + offset, output_size - offset,
                                 "%s[OK]%s Wrote %d bytes",
                                 ansi_green, ansi_reset,
                                 field->valueint);
            } else {
                offset += snprintf(output + offset, output_size - offset,
                                 "%s[OK]%s File written",
                                 ansi_green, ansi_reset);
            }
        }
        else if (strcmp(tool_name, "edit_file") == 0) {
            offset += snprintf(output + offset, output_size - offset,
                             "%s[OK]%s File edited",
                             ansi_green, ansi_reset);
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
                             ansi_green, ansi_reset,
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
                             ansi_green, ansi_reset,
                             match_count, match_count == 1 ? "" : "es");
        }
        else if (strcmp(tool_name, "todos_write") == 0) {
            offset += snprintf(output + offset, output_size - offset,
                             "%s[OK]%s Todos updated",
                             ansi_green, ansi_reset);
        }
        else if (strcmp(tool_name, "ask_user") == 0) {
            /* Show selected answer */
            field = cJSON_GetObjectItem(result, "selected");
            if (field && field->valuestring) {
                offset += snprintf(output + offset, output_size - offset,
                                 "%s[OK]%s User selected: %s",
                                 ansi_green, ansi_reset,
                                 field->valuestring);
            } else {
                offset += snprintf(output + offset, output_size - offset,
                                 "%s[OK]%s User responded",
                                 ansi_green, ansi_reset);
            }
        }
        else {
            /* Generic success */
            offset += snprintf(output + offset, output_size - offset,
                             "%s[OK]%s Completed",
                             ansi_green, ansi_reset);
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
