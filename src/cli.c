/*
 * cli.c - Command-line interface for CodeOSX
 *
 * Provides interactive REPL and command processing
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "cli.h"
#include "http_client.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Build a simple Claude API request
 */
static char* build_api_request(const config_t *config, const char *user_message) {
    cJSON *root;
    cJSON *messages;
    cJSON *message;
    char *json_str;

    /* Create request object */
    root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "model", config->model);
    cJSON_AddNumberToObject(root, "max_tokens", config->max_tokens);

    /* Create messages array */
    messages = cJSON_CreateArray();
    message = cJSON_CreateObject();
    cJSON_AddStringToObject(message, "role", "user");
    cJSON_AddStringToObject(message, "content", user_message);
    cJSON_AddItemToArray(messages, message);
    cJSON_AddItemToObject(root, "messages", messages);

    /* Render to string */
    json_str = cJSON_Print(root);
    cJSON_Delete(root);

    return json_str;
}

/*
 * Extract text from Claude API response
 */
static char* extract_response_text(const char *response_json) {
    cJSON *root;
    cJSON *content;
    cJSON *content_block;
    cJSON *text;
    char *result;

    root = cJSON_Parse(response_json);
    if (!root) {
        return NULL;
    }

    /* Get content array */
    content = cJSON_GetObjectItemCaseSensitive(root, "content");
    if (!cJSON_IsArray(content) || cJSON_GetArraySize(content) == 0) {
        cJSON_Delete(root);
        return NULL;
    }

    /* Get first content block */
    content_block = cJSON_GetArrayItem(content, 0);
    text = cJSON_GetObjectItemCaseSensitive(content_block, "text");
    if (!cJSON_IsString(text)) {
        cJSON_Delete(root);
        return NULL;
    }

    /* Copy text */
    result = strdup(text->valuestring);
    cJSON_Delete(root);

    return result;
}

/*
 * Process a single command
 */
int cli_process_command(config_t *config, const char *command) {
    char *request_json;
    char *response_body;
    char *response_text;
    size_t response_len;
    int result;

    /* Check for quit command */
    if (strcmp(command, "/quit") == 0 || strcmp(command, "/exit") == 0) {
        return 1;
    }

    /* Check for help command */
    if (strcmp(command, "/help") == 0) {
        printf("\nCodeOSX Commands:\n");
        printf("  /help   - Show this help message\n");
        printf("  /quit   - Exit the program\n");
        printf("  /exit   - Exit the program\n");
        printf("\nOr type any message to send to Claude.\n\n");
        return 0;
    }

    /* Skip empty commands */
    if (strlen(command) == 0) {
        return 0;
    }

    /* Build API request */
    request_json = build_api_request(config, command);
    if (!request_json) {
        fprintf(stderr, "Error: Failed to build API request\n");
        return -1;
    }

    /* Send to Claude API */
    printf("\nThinking...\n");
    result = http_post_json("/v1/messages", request_json, &response_body, &response_len);
    free(request_json);

    if (result != 0) {
        fprintf(stderr, "Error: API request failed: %s\n", http_get_error());
        return -1;
    }

    /* Extract response text */
    response_text = extract_response_text(response_body);
    free(response_body);

    if (!response_text) {
        fprintf(stderr, "Error: Failed to parse API response\n");
        return -1;
    }

    /* Display response */
    printf("\n%s\n\n", response_text);
    free(response_text);

    return 0;
}

/*
 * Run the CLI in interactive mode
 */
int cli_run_interactive(config_t *config) {
    char input[4096];
    int result;

    printf("CodeOSX Interactive Mode\n");
    printf("Type /help for commands, /quit to exit\n\n");

    while (1) {
        /* Prompt */
        printf("> ");
        fflush(stdout);

        /* Read input */
        if (!fgets(input, sizeof(input), stdin)) {
            break;
        }

        /* Remove trailing newline */
        input[strcspn(input, "\n")] = '\0';

        /* Process command */
        result = cli_process_command(config, input);
        if (result == 1) {
            /* Exit requested */
            printf("Goodbye!\n");
            break;
        } else if (result < 0) {
            /* Error occurred */
            fprintf(stderr, "Command failed, try again\n");
        }
    }

    return 0;
}
