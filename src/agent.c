/*
 * agent.c - Agent coordinator for CodeOSX
 *
 * Implements ReAct (Reason + Act) loop for autonomous task completion
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "agent.h"
#include "cJSON.h"
#include "http_client.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_MESSAGE_SIZE 8192
#define DEFAULT_MAX_ITERATIONS 10
#define DEFAULT_TIMEOUT 300

/*
 * Add message to conversation history
 */
static int add_message(agent_context_t *ctx, const char *role, const char *content) {
    char *message;
    int new_capacity;
    char **new_messages;

    /* Ensure capacity */
    if (ctx->num_messages >= ctx->messages_capacity) {
        new_capacity = ctx->messages_capacity == 0 ? 8 : ctx->messages_capacity * 2;
        new_messages = (char**)realloc(ctx->messages, new_capacity * sizeof(char*));
        if (!new_messages) {
            return -1;
        }
        ctx->messages = new_messages;
        ctx->messages_capacity = new_capacity;
    }

    /* Create message JSON */
    message = (char*)malloc(MAX_MESSAGE_SIZE);
    if (!message) {
        return -1;
    }

    snprintf(message, MAX_MESSAGE_SIZE, "{\"role\":\"%s\",\"content\":\"%s\"}", role, content);
    ctx->messages[ctx->num_messages++] = message;

    return 0;
}

/*
 * Build API request with conversation history
 */
static char* build_api_request(agent_context_t *ctx) {
    cJSON *root;
    cJSON *messages_array;
    cJSON *message_obj;
    char *request_str;
    int i;

    root = cJSON_CreateObject();
    if (!root) {
        return NULL;
    }

    cJSON_AddStringToObject(root, "model", ctx->config->model);
    cJSON_AddNumberToObject(root, "max_tokens", ctx->config->max_tokens);

    /* Add messages */
    messages_array = cJSON_CreateArray();
    for (i = 0; i < ctx->num_messages; i++) {
        message_obj = cJSON_Parse(ctx->messages[i]);
        if (message_obj) {
            cJSON_AddItemToArray(messages_array, message_obj);
        }
    }
    cJSON_AddItemToObject(root, "messages", messages_array);

    request_str = cJSON_Print(root);
    cJSON_Delete(root);

    return request_str;
}

/*
 * Parse tool calls from API response
 */
static int parse_tool_calls(const char *response_json, cJSON **tool_calls_out) {
    cJSON *root;
    cJSON *content_array;
    cJSON *content_item;
    cJSON *tool_calls;
    cJSON *tool_call;

    root = cJSON_Parse(response_json);
    if (!root) {
        return -1;
    }

    /* Extract content array from response */
    content_array = cJSON_GetObjectItemCaseSensitive(root, "content");
    if (!cJSON_IsArray(content_array)) {
        cJSON_Delete(root);
        return -1;
    }

    /* Look for tool_use blocks */
    tool_calls = cJSON_CreateArray();

    cJSON_ArrayForEach(content_item, content_array) {
        cJSON *type = cJSON_GetObjectItemCaseSensitive(content_item, "type");
        if (cJSON_IsString(type) && strcmp(type->valuestring, "tool_use") == 0) {
            /* Found a tool call, extract it */
            tool_call = cJSON_Duplicate(content_item, 1);
            cJSON_AddItemToArray(tool_calls, tool_call);
        }
    }

    cJSON_Delete(root);

    *tool_calls_out = tool_calls;
    return cJSON_GetArraySize(tool_calls);
}

/*
 * Execute tool calls and return results
 */
static char* execute_tool_calls(agent_context_t *ctx, cJSON *tool_calls) {
    cJSON *results_array;
    cJSON *tool_call;
    cJSON *name_obj;
    cJSON *input_obj;
    char *tool_name;
    char *tool_input;
    char *tool_output;
    cJSON *result_obj;
    char *results_str;

    results_array = cJSON_CreateArray();

    cJSON_ArrayForEach(tool_call, tool_calls) {
        name_obj = cJSON_GetObjectItemCaseSensitive(tool_call, "name");
        input_obj = cJSON_GetObjectItemCaseSensitive(tool_call, "input");

        if (!cJSON_IsString(name_obj) || !input_obj) {
            continue;
        }

        tool_name = name_obj->valuestring;
        tool_input = cJSON_Print(input_obj);

        if (ctx->agent_config.verbose) {
            printf("\n[Agent] Executing tool: %s\n", tool_name);
        }

        /* Execute tool via registry */
        tool_output = registry_execute(ctx->registry, tool_name, tool_input, ctx->config);

        /* Build result object */
        result_obj = cJSON_CreateObject();
        cJSON_AddStringToObject(result_obj, "type", "tool_result");
        cJSON_AddStringToObject(result_obj, "tool_name", tool_name);
        cJSON_AddStringToObject(result_obj, "content", tool_output ? tool_output : "null");

        cJSON_AddItemToArray(results_array, result_obj);

        free(tool_input);
        if (tool_output) {
            free(tool_output);
        }
    }

    results_str = cJSON_Print(results_array);
    cJSON_Delete(results_array);

    return results_str;
}

/*
 * Check if response indicates completion
 */
static int is_complete(const char *response_json) {
    cJSON *root;
    cJSON *stop_reason;
    int complete = 0;

    root = cJSON_Parse(response_json);
    if (!root) {
        return 0;
    }

    stop_reason = cJSON_GetObjectItemCaseSensitive(root, "stop_reason");
    if (cJSON_IsString(stop_reason)) {
        if (strcmp(stop_reason->valuestring, "end_turn") == 0) {
            complete = 1;
        }
    }

    cJSON_Delete(root);
    return complete;
}

/*
 * Initialize agent context
 */
int agent_init(agent_context_t *ctx, config_t *config, tool_registry_t *registry) {
    if (!ctx || !config || !registry) {
        return -1;
    }

    memset(ctx, 0, sizeof(agent_context_t));

    ctx->state = AGENT_STATE_IDLE;
    ctx->config = config;
    ctx->registry = registry;

    /* Set default config */
    ctx->agent_config.max_iterations = DEFAULT_MAX_ITERATIONS;
    ctx->agent_config.timeout_seconds = DEFAULT_TIMEOUT;
    ctx->agent_config.verbose = 1;

    return 0;
}

/*
 * Run agent with user query (ReAct loop)
 */
int agent_run(agent_context_t *ctx, const char *user_query) {
    char *request_json;
    char *response_body;
    size_t response_len;
    cJSON *tool_calls;
    char *tool_results;
    int num_tool_calls;
    int http_result;

    if (!ctx || !user_query) {
        return -1;
    }

    /* Add initial user message */
    if (add_message(ctx, "user", user_query) != 0) {
        ctx->last_error = "Failed to add user message";
        ctx->state = AGENT_STATE_ERROR;
        return -1;
    }

    /* ReAct loop */
    for (ctx->iteration = 0; ctx->iteration < ctx->agent_config.max_iterations; ctx->iteration++) {
        if (ctx->agent_config.verbose) {
            printf("\n[Agent] Iteration %d/%d\n", ctx->iteration + 1, ctx->agent_config.max_iterations);
        }

        /* Reasoning phase */
        ctx->state = AGENT_STATE_REASONING;

        request_json = build_api_request(ctx);
        if (!request_json) {
            ctx->last_error = "Failed to build API request";
            ctx->state = AGENT_STATE_ERROR;
            return -1;
        }

        http_result = http_post_json("/v1/messages", request_json, &response_body, &response_len);
        free(request_json);

        if (http_result != 0) {
            ctx->last_error = http_get_error();
            ctx->state = AGENT_STATE_ERROR;
            return -1;
        }

        /* Check if complete */
        if (is_complete(response_body)) {
            if (ctx->agent_config.verbose) {
                printf("[Agent] Task complete\n");
            }
            free(response_body);
            ctx->state = AGENT_STATE_COMPLETE;
            return 0;
        }

        /* Parse tool calls */
        num_tool_calls = parse_tool_calls(response_body, &tool_calls);
        if (num_tool_calls < 0) {
            free(response_body);
            ctx->last_error = "Failed to parse API response";
            ctx->state = AGENT_STATE_ERROR;
            return -1;
        }

        if (num_tool_calls == 0) {
            /* No tool calls, we're done */
            free(response_body);
            ctx->state = AGENT_STATE_COMPLETE;
            return 0;
        }

        /* Acting phase */
        ctx->state = AGENT_STATE_ACTING;

        tool_results = execute_tool_calls(ctx, tool_calls);
        cJSON_Delete(tool_calls);
        free(response_body);

        if (!tool_results) {
            ctx->last_error = "Failed to execute tools";
            ctx->state = AGENT_STATE_ERROR;
            return -1;
        }

        /* Add tool results to conversation */
        if (add_message(ctx, "user", tool_results) != 0) {
            free(tool_results);
            ctx->last_error = "Failed to add tool results";
            ctx->state = AGENT_STATE_ERROR;
            return -1;
        }

        free(tool_results);
    }

    /* Max iterations reached */
    ctx->last_error = "Maximum iterations reached";
    ctx->state = AGENT_STATE_ERROR;
    return -1;
}

/*
 * Clean up agent context
 */
void agent_cleanup(agent_context_t *ctx) {
    int i;

    if (!ctx) {
        return;
    }

    /* Free messages */
    for (i = 0; i < ctx->num_messages; i++) {
        free(ctx->messages[i]);
    }
    free(ctx->messages);

    memset(ctx, 0, sizeof(agent_context_t));
}

/*
 * Get last error message
 */
const char* agent_get_error(agent_context_t *ctx) {
    if (!ctx) {
        return "Invalid context";
    }
    return ctx->last_error ? ctx->last_error : "Unknown error";
}
