/*
 * ask_user.c - User interaction tool for CodeOSX
 *
 * Provides interactive question/answer functionality with rich UI
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ask_user.h"
#include "ask_user_ui.h"
#include "../cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
 * Ask user tool handler
 */
char* tool_ask_user(const char *input_json, void *context) {
    ui_state_t state;
    char *output_json;

    (void)context;  /* Unused */

    /* Parse questions */
    if (parse_questions(input_json, &state) != 0) {
        return create_error("Failed to parse questions");
    }

    /* Run interactive UI */
    if (run_interactive_ui(&state) != 0) {
        free_ui_state(&state);
        return create_error("User cancelled");
    }

    /* Build answers JSON */
    output_json = build_answers_json(&state);

    /* Cleanup */
    free_ui_state(&state);

    return output_json ? output_json : create_error("Failed to build answers");
}
