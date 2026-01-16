/*
 * ask_user.c - User interaction tool for CodeOSX
 *
 * Provides interactive question/answer functionality
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ask_user.h"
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
    cJSON *input;
    cJSON *questions;
    cJSON *question_obj;
    cJSON *question_text;
    cJSON *options;
    cJSON *option;
    cJSON *answers;
    char question_id[64];
    char input_buf[256];
    int choice;
    int i;
    int num_options;
    cJSON *output;
    char *output_str;

    (void)context;  /* Unused */

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    questions = cJSON_GetObjectItemCaseSensitive(input, "questions");
    if (!cJSON_IsArray(questions)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid 'questions' parameter");
    }

    /* Process each question */
    answers = cJSON_CreateObject();

    cJSON_ArrayForEach(question_obj, questions) {
        question_text = cJSON_GetObjectItemCaseSensitive(question_obj, "question");
        options = cJSON_GetObjectItemCaseSensitive(question_obj, "options");

        if (!cJSON_IsString(question_text) || !cJSON_IsArray(options)) {
            continue;
        }

        /* Display question */
        printf("\n%s\n\n", question_text->valuestring);

        /* Display options */
        num_options = cJSON_GetArraySize(options);
        for (i = 0; i < num_options; i++) {
            option = cJSON_GetArrayItem(options, i);
            if (cJSON_IsString(option)) {
                printf("%d. %s\n", i + 1, option->valuestring);
            }
        }

        /* Get user input */
        printf("\nEnter choice (1-%d): ", num_options);
        fflush(stdout);

        if (!fgets(input_buf, sizeof(input_buf), stdin)) {
            break;
        }

        choice = atoi(input_buf);
        if (choice < 1 || choice > num_options) {
            printf("Invalid choice, skipping question\n");
            continue;
        }

        /* Store answer */
        option = cJSON_GetArrayItem(options, choice - 1);
        if (cJSON_IsString(option)) {
            snprintf(question_id, sizeof(question_id), "question_%d",
                    cJSON_GetArraySize(answers));
            cJSON_AddStringToObject(answers, question_id, option->valuestring);
        }
    }

    /* Create output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    cJSON_AddItemToObject(output, "answers", answers);

    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}
