/* Tool Approval System - Simple Implementation
 * Just prompts for bash, write_file, and edit_file
 * GNU C89 compatible
 */

#include "tool_approval.h"
#include "cJSON.h"
#include "terminal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Initialize approval context */
void approval_init(approval_context_t *ctx) {
    ctx->mode = APPROVAL_MODE_NORMAL;
}

/* Set approval mode */
void approval_set_mode(approval_context_t *ctx, approval_mode_t mode) {
    ctx->mode = mode;
}

/* Get current mode */
approval_mode_t approval_get_mode(const approval_context_t *ctx) {
    return ctx->mode;
}

/* Check if tool needs approval */
int approval_needs_approval(const char *tool_name) {
    /* Only these tools need approval */
    if (strcmp(tool_name, "bash") == 0) return 1;
    if (strcmp(tool_name, "write_file") == 0) return 1;
    if (strcmp(tool_name, "edit_file") == 0) return 1;
    return 0;
}

/* Extract key info from input JSON for display */
static void extract_display_info(const char *tool_name, const char *input_json,
                                 char *info, size_t info_size) {
    cJSON *input;
    cJSON *field;

    input = cJSON_Parse(input_json);
    if (!input) {
        snprintf(info, info_size, "(invalid JSON)");
        return;
    }

    if (strcmp(tool_name, "bash") == 0) {
        field = cJSON_GetObjectItem(input, "command");
        if (field && field->valuestring) {
            /* Truncate if too long */
            if (strlen(field->valuestring) > 60) {
                snprintf(info, info_size, "%.57s...", field->valuestring);
            } else {
                snprintf(info, info_size, "%s", field->valuestring);
            }
        } else {
            snprintf(info, info_size, "(no command)");
        }
    }
    else if (strcmp(tool_name, "write_file") == 0) {
        field = cJSON_GetObjectItem(input, "path");
        if (field && field->valuestring) {
            snprintf(info, info_size, "%s", field->valuestring);
        } else {
            snprintf(info, info_size, "(no path)");
        }
    }
    else if (strcmp(tool_name, "edit_file") == 0) {
        field = cJSON_GetObjectItem(input, "path");
        if (field && field->valuestring) {
            snprintf(info, info_size, "%s", field->valuestring);
        } else {
            snprintf(info, info_size, "(no path)");
        }
    }
    else {
        snprintf(info, info_size, "(unknown)");
    }

    cJSON_Delete(input);
}

/* Prompt user for approval */
int approval_prompt_user(const char *tool_name, const char *input_json) {
    char info[256];
    char response[10];
    char *newline;

    /* Extract display info */
    extract_display_info(tool_name, input_json, info, sizeof(info));

    /* Display prompt */
    printf("\n");
    printf("+--- Tool Approval Required ---+\n");
    printf("\n");
    printf("Tool: %s\n", tool_name);

    if (strcmp(tool_name, "bash") == 0) {
        printf("Command: %s\n", info);
    } else {
        printf("File: %s\n", info);
    }

    printf("\n");
    printf("Allow this operation? [y/n]: ");
    fflush(stdout);

    /* Read response */
    if (!fgets(response, sizeof(response), stdin)) {
        return 0;
    }

    /* Remove newline */
    newline = strchr(response, '\n');
    if (newline) *newline = '\0';

    /* Check response */
    if (response[0] == 'y' || response[0] == 'Y') {
        printf("Approved.\n\n");
        return 1;
    } else {
        printf("Denied.\n\n");
        return 0;
    }
}
