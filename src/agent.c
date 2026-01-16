/*
 * agent.c - Agent coordinator for CodeOSX
 *
 * Implements ReAct (Reason + Act) loop for autonomous task completion
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "agent.h"
#include "cli.h"
#include "cJSON.h"
#include "http_client.h"
#include "util.h"
#include "tools/registry.h"
#include "tool_display.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#define DEFAULT_MAX_ITERATIONS 10
#define DEFAULT_TIMEOUT 300

/*
 * Free content block
 */
static void free_content_block(content_block_t *block) {
    if (!block) {
        return;
    }

    if (block->text) {
        free(block->text);
    }
    if (block->tool_use_id) {
        free(block->tool_use_id);
    }
    if (block->tool_name) {
        free(block->tool_name);
    }
    if (block->tool_input_json) {
        free(block->tool_input_json);
    }
    if (block->tool_result_content) {
        free(block->tool_result_content);
    }
}

/*
 * Free message
 */
static void free_message(agent_message_t *msg) {
    int i;

    if (!msg) {
        return;
    }

    if (msg->role) {
        free(msg->role);
    }

    if (msg->content) {
        for (i = 0; i < msg->content_count; i++) {
            free_content_block(&msg->content[i]);
        }
        free(msg->content);
    }
}

/*
 * Add message to history (internal)
 */
static int add_agent_message_to_history(agent_context_t *ctx, agent_message_t *msg) {
    int new_capacity;
    agent_message_t *new_messages;

    if (!ctx || !msg) {
        return -1;
    }

    /* Ensure capacity */
    if (ctx->num_messages >= ctx->messages_capacity) {
        new_capacity = ctx->messages_capacity == 0 ? 8 : ctx->messages_capacity * 2;
        new_messages = (agent_message_t*)realloc(ctx->messages, new_capacity * sizeof(agent_message_t));
        if (!new_messages) {
            return -1;
        }
        ctx->messages = new_messages;
        ctx->messages_capacity = new_capacity;
    }

    /* Add message */
    ctx->messages[ctx->num_messages] = *msg;
    ctx->num_messages++;

    return 0;
}

/*
 * Add text message to history
 */
static int add_text_message(agent_context_t *ctx, const char *role, const char *text) {
    agent_message_t msg;
    content_block_t *block;

    if (!ctx || !role || !text) {
        return -1;
    }

    /* Create text content block */
    block = (content_block_t*)calloc(1, sizeof(content_block_t));
    if (!block) {
        return -1;
    }

    block->type = CONTENT_TYPE_TEXT;
    block->text = strdup(text);

    /* Create message with single text block */
    msg.role = strdup(role);
    msg.content = block;
    msg.content_count = 1;

    return add_agent_message_to_history(ctx, &msg);
}

/*
 * Add assistant response from API response to history
 */
static int add_assistant_response(agent_context_t *ctx, cJSON *response) {
    agent_message_t msg;
    cJSON *content_array;
    cJSON *content_item;
    cJSON *type;
    content_block_t *blocks;
    int block_count;
    int i;

    if (!ctx || !response) {
        return -1;
    }

    /* Extract content array from response */
    content_array = cJSON_GetObjectItem(response, "content");
    if (!content_array || !cJSON_IsArray(content_array)) {
        return -1;
    }

    /* Count and allocate blocks */
    block_count = cJSON_GetArraySize(content_array);
    if (block_count == 0) {
        return -1;
    }

    blocks = (content_block_t*)calloc(block_count, sizeof(content_block_t));
    if (!blocks) {
        return -1;
    }

    /* Parse each content item */
    i = 0;
    cJSON_ArrayForEach(content_item, content_array) {
        type = cJSON_GetObjectItem(content_item, "type");
        if (!type || !cJSON_IsString(type)) {
            continue;
        }

        if (strcmp(type->valuestring, "text") == 0) {
            cJSON *text = cJSON_GetObjectItem(content_item, "text");
            if (text && cJSON_IsString(text)) {
                blocks[i].type = CONTENT_TYPE_TEXT;
                blocks[i].text = strdup(text->valuestring);
                i++;
            }
        }
        else if (strcmp(type->valuestring, "tool_use") == 0) {
            cJSON *id = cJSON_GetObjectItem(content_item, "id");
            cJSON *name = cJSON_GetObjectItem(content_item, "name");
            cJSON *input = cJSON_GetObjectItem(content_item, "input");

            if (id && name && input) {
                blocks[i].type = CONTENT_TYPE_TOOL_USE;
                blocks[i].tool_use_id = strdup(id->valuestring);
                blocks[i].tool_name = strdup(name->valuestring);
                blocks[i].tool_input_json = cJSON_Print(input);
                i++;
            }
        }
    }

    /* Build message */
    msg.role = strdup("assistant");
    msg.content = blocks;
    msg.content_count = i;

    return add_agent_message_to_history(ctx, &msg);
}

/*
 * Add tool results as user message
 */
static int add_tool_results(agent_context_t *ctx, content_block_t *results, int count) {
    agent_message_t msg;

    if (!ctx || !results || count == 0) {
        return -1;
    }

    msg.role = strdup("user");
    msg.content = results;  /* Takes ownership */
    msg.content_count = count;

    return add_agent_message_to_history(ctx, &msg);
}

/*
 * Build messages JSON array for API request
 */
static char* build_messages_json(agent_context_t *ctx) {
    cJSON *messages_array;
    cJSON *message_obj;
    cJSON *content_array;
    cJSON *content_item;
    cJSON *input_obj;
    char *json_str;
    int i, j;
    agent_message_t *msg;
    content_block_t *block;

    if (!ctx) {
        return NULL;
    }

    messages_array = cJSON_CreateArray();
    if (!messages_array) {
        return NULL;
    }

    /* For each message in history */
    for (i = 0; i < ctx->num_messages; i++) {
        msg = &ctx->messages[i];

        message_obj = cJSON_CreateObject();
        cJSON_AddStringToObject(message_obj, "role", msg->role);

        content_array = cJSON_CreateArray();

        /* For each content block */
        for (j = 0; j < msg->content_count; j++) {
            block = &msg->content[j];
            content_item = cJSON_CreateObject();

            switch (block->type) {
                case CONTENT_TYPE_TEXT:
                    cJSON_AddStringToObject(content_item, "type", "text");
                    cJSON_AddStringToObject(content_item, "text", block->text);
                    break;

                case CONTENT_TYPE_TOOL_USE:
                    cJSON_AddStringToObject(content_item, "type", "tool_use");
                    cJSON_AddStringToObject(content_item, "id", block->tool_use_id);
                    cJSON_AddStringToObject(content_item, "name", block->tool_name);
                    input_obj = cJSON_Parse(block->tool_input_json);
                    if (input_obj) {
                        cJSON_AddItemToObject(content_item, "input", input_obj);
                    }
                    break;

                case CONTENT_TYPE_TOOL_RESULT:
                    cJSON_AddStringToObject(content_item, "type", "tool_result");
                    cJSON_AddStringToObject(content_item, "tool_use_id", block->tool_use_id);
                    cJSON_AddStringToObject(content_item, "content", block->tool_result_content);
                    if (block->is_error) {
                        cJSON_AddBoolToObject(content_item, "is_error", 1);
                    }
                    break;
            }

            cJSON_AddItemToArray(content_array, content_item);
        }

        cJSON_AddItemToObject(message_obj, "content", content_array);
        cJSON_AddItemToArray(messages_array, message_obj);
    }

    json_str = cJSON_Print(messages_array);
    cJSON_Delete(messages_array);

    return json_str;
}

/*
 * Extract text content from API response
 */
static char* extract_text_content(cJSON *response) {
    cJSON *content_array;
    cJSON *content_item;
    cJSON *type;
    cJSON *text;
    char *result;
    size_t total_len;
    size_t offset;

    if (!response) {
        return NULL;
    }

    content_array = cJSON_GetObjectItem(response, "content");
    if (!content_array || !cJSON_IsArray(content_array)) {
        return NULL;
    }

    /* Calculate total length needed */
    total_len = 0;
    cJSON_ArrayForEach(content_item, content_array) {
        type = cJSON_GetObjectItem(content_item, "type");
        if (type && cJSON_IsString(type) && strcmp(type->valuestring, "text") == 0) {
            text = cJSON_GetObjectItem(content_item, "text");
            if (text && cJSON_IsString(text)) {
                total_len += strlen(text->valuestring);
            }
        }
    }

    if (total_len == 0) {
        return strdup("");
    }

    /* Allocate and concatenate */
    result = (char*)malloc(total_len + 1);
    if (!result) {
        return NULL;
    }

    offset = 0;
    cJSON_ArrayForEach(content_item, content_array) {
        type = cJSON_GetObjectItem(content_item, "type");
        if (type && cJSON_IsString(type) && strcmp(type->valuestring, "text") == 0) {
            text = cJSON_GetObjectItem(content_item, "text");
            if (text && cJSON_IsString(text)) {
                strcpy(result + offset, text->valuestring);
                offset += strlen(text->valuestring);
            }
        }
    }
    result[offset] = '\0';

    return result;
}

/*
 * Extract tool_use blocks from API response
 */
static int extract_tool_uses(cJSON *response, content_block_t **tool_uses_out) {
    cJSON *content_array;
    cJSON *content_item;
    cJSON *type;
    content_block_t *tool_uses;
    int count;
    int i;

    if (!response || !tool_uses_out) {
        return 0;
    }

    content_array = cJSON_GetObjectItem(response, "content");
    if (!content_array || !cJSON_IsArray(content_array)) {
        *tool_uses_out = NULL;
        return 0;
    }

    /* Count tool_use blocks */
    count = 0;
    cJSON_ArrayForEach(content_item, content_array) {
        type = cJSON_GetObjectItem(content_item, "type");
        if (type && cJSON_IsString(type) && strcmp(type->valuestring, "tool_use") == 0) {
            count++;
        }
    }

    if (count == 0) {
        *tool_uses_out = NULL;
        return 0;
    }

    /* Extract tool_use blocks */
    tool_uses = (content_block_t*)calloc(count, sizeof(content_block_t));
    if (!tool_uses) {
        *tool_uses_out = NULL;
        return 0;
    }

    i = 0;
    cJSON_ArrayForEach(content_item, content_array) {
        type = cJSON_GetObjectItem(content_item, "type");
        if (type && cJSON_IsString(type) && strcmp(type->valuestring, "tool_use") == 0) {
            cJSON *id = cJSON_GetObjectItem(content_item, "id");
            cJSON *name = cJSON_GetObjectItem(content_item, "name");
            cJSON *input = cJSON_GetObjectItem(content_item, "input");

            if (id && name && input) {
                tool_uses[i].type = CONTENT_TYPE_TOOL_USE;
                tool_uses[i].tool_use_id = strdup(id->valuestring);
                tool_uses[i].tool_name = strdup(name->valuestring);
                tool_uses[i].tool_input_json = cJSON_Print(input);
                i++;
            }
        }
    }

    *tool_uses_out = tool_uses;
    return i;
}

/*
 * Execute tools and return results
 */
static content_block_t* execute_tools(agent_context_t *ctx, content_block_t *tool_uses, int count) {
    content_block_t *results;
    char *tool_result_str;
    int i;

    if (!ctx || !tool_uses || count == 0) {
        return NULL;
    }

    results = (content_block_t*)calloc(count, sizeof(content_block_t));
    if (!results) {
        return NULL;
    }

    for (i = 0; i < count; i++) {
        struct timeval start_time, end_time;
        double elapsed;

        /* Display tool call to stdout (always) */
        tool_display_before(tool_uses[i].tool_name, tool_uses[i].tool_input_json);

        /* Debug info to stderr */
        if (ctx->config->debug) {
            fprintf(stderr, "\n[Tool] Using %s\n", tool_uses[i].tool_name);
        }

        /* Check if tool needs approval */
        if (approval_get_mode(&ctx->approval_ctx) != APPROVAL_MODE_AUTO &&
            approval_needs_approval(tool_uses[i].tool_name)) {

            /* Prompt user for approval */
            if (!approval_prompt_user(tool_uses[i].tool_name, tool_uses[i].tool_input_json)) {
                /* User denied - create error result */
                results[i].type = CONTENT_TYPE_TOOL_RESULT;
                results[i].tool_use_id = strdup(tool_uses[i].tool_use_id);
                results[i].tool_result_content = strdup("Operation cancelled by user");
                results[i].is_error = 1;

                /* Display cancellation */
                tool_display_after(tool_uses[i].tool_name,
                                 results[i].tool_result_content,
                                 1, -1);
                continue;
            }
        }

        /* Start timing */
        gettimeofday(&start_time, NULL);

        /* Execute tool via registry */
        tool_result_str = registry_execute(
            ctx->registry,
            tool_uses[i].tool_name,
            tool_uses[i].tool_input_json,
            ctx->config
        );

        /* Calculate elapsed time */
        gettimeofday(&end_time, NULL);
        elapsed = (end_time.tv_sec - start_time.tv_sec) +
                 (end_time.tv_usec - start_time.tv_usec) / 1000000.0;

        if (!tool_result_str) {
            /* Tool execution failed */
            results[i].type = CONTENT_TYPE_TOOL_RESULT;
            results[i].tool_use_id = strdup(tool_uses[i].tool_use_id);
            results[i].tool_result_content = strdup("Tool execution failed");
            results[i].is_error = 1;

            /* Display failure */
            tool_display_after(tool_uses[i].tool_name,
                             results[i].tool_result_content,
                             1, elapsed);

            /* Debug info */
            if (ctx->config->debug) {
                fprintf(stderr, "[Error] Tool execution failed\n");
            }
        } else {
            /* Tool succeeded */
            results[i].type = CONTENT_TYPE_TOOL_RESULT;
            results[i].tool_use_id = strdup(tool_uses[i].tool_use_id);
            results[i].tool_result_content = tool_result_str;  /* Takes ownership */
            results[i].is_error = 0;

            /* Display success */
            tool_display_after(tool_uses[i].tool_name,
                             tool_result_str,
                             0, elapsed);

            /* Debug info */
            if (ctx->config->debug) {
                if (strlen(tool_result_str) > 200) {
                    fprintf(stderr, "[Result] %.200s... (%zu bytes)\n", tool_result_str, strlen(tool_result_str));
                } else {
                    fprintf(stderr, "[Result] %s\n", tool_result_str);
                }
            }
        }
    }

    return results;
}

/*
 * Send API request and get response
 */
static int send_api_request(agent_context_t *ctx, cJSON **response_out) {
    cJSON *root;
    cJSON *tools_array;
    char *tools_json_str;
    char *messages_json_str;
    char *request_body;
    char *response_body;
    size_t response_len;
    int http_result;

    if (!ctx || !response_out) {
        return -1;
    }

    /* Build request JSON */
    root = cJSON_CreateObject();
    if (!root) {
        return -1;
    }

    cJSON_AddStringToObject(root, "model", ctx->config->model);
    cJSON_AddNumberToObject(root, "max_tokens", ctx->config->max_tokens);

    /* Add tools */
    tools_json_str = registry_get_tools_json(ctx->registry);
    if (tools_json_str) {
        tools_array = cJSON_Parse(tools_json_str);
        if (tools_array) {
            cJSON_AddItemToObject(root, "tools", tools_array);
        }
        free(tools_json_str);
    }

    /* Add messages */
    messages_json_str = build_messages_json(ctx);
    if (messages_json_str) {
        cJSON *messages_array = cJSON_Parse(messages_json_str);
        if (messages_array) {
            cJSON_AddItemToObject(root, "messages", messages_array);
        }
        free(messages_json_str);
    }

    request_body = cJSON_Print(root);
    cJSON_Delete(root);

    if (!request_body) {
        return -1;
    }

    /* Send HTTP request */
    http_result = http_post_json("/v1/messages", request_body, &response_body, &response_len);
    free(request_body);

    if (http_result != 0) {
        return -1;
    }

    /* Parse response */
    *response_out = cJSON_Parse(response_body);
    free(response_body);

    return (*response_out) ? 0 : -1;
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

    /* Initialize approval context */
    approval_init(&ctx->approval_ctx);

    return 0;
}

/*
 * Run agent with user query (ReAct loop)
 */
int agent_run(agent_context_t *ctx, const char *user_query) {
    cJSON *response;
    content_block_t *tool_uses;
    content_block_t *tool_results;
    int tool_count;
    char *final_text;
    int i;

    if (!ctx || !user_query) {
        return -1;
    }

    /* Add initial user message */
    if (add_text_message(ctx, "user", user_query) != 0) {
        ctx->last_error = "Failed to add user message";
        ctx->state = AGENT_STATE_ERROR;
        return -1;
    }

    /* ReAct loop */
    for (ctx->iteration = 0; ctx->iteration < ctx->agent_config.max_iterations; ctx->iteration++) {
        /* 1. BUILD AND SEND API REQUEST */
        ctx->state = AGENT_STATE_REASONING;

        if (send_api_request(ctx, &response) != 0) {
            ctx->last_error = http_get_error();
            ctx->state = AGENT_STATE_ERROR;
            return -1;
        }

        /* 2. EXTRACT TOOL USES */
        tool_count = extract_tool_uses(response, &tool_uses);

        /* 3. DECISION POINT */
        if (tool_count == 0) {
            /* No tool uses - final response */
            final_text = extract_text_content(response);

            /* CRITICAL: Add assistant response to history before returning */
            add_assistant_response(ctx, response);

            /* Print final text */
            if (final_text) {
                printf("\n");
                cli_print_markdown(final_text);
                printf("\n");
                free(final_text);
            }

            cJSON_Delete(response);
            ctx->state = AGENT_STATE_COMPLETE;
            return 0;
        }

        /* 4. ADD ASSISTANT RESPONSE TO HISTORY (with tool_use blocks) */
        add_assistant_response(ctx, response);

        /* 4.5. PRINT ANY TEXT CONTENT THAT CAME WITH THE TOOL USES */
        final_text = extract_text_content(response);
        if (final_text && strlen(final_text) > 0) {
            printf("\n");
            cli_print_markdown(final_text);
            printf("\n");
            free(final_text);
        }

        cJSON_Delete(response);
        response = NULL;

        /* 5. EXECUTE TOOLS */
        ctx->state = AGENT_STATE_ACTING;
        tool_results = execute_tools(ctx, tool_uses, tool_count);

        if (!tool_results) {
            /* Free tool_uses */
            for (i = 0; i < tool_count; i++) {
                free_content_block(&tool_uses[i]);
            }
            free(tool_uses);

            ctx->last_error = "Failed to execute tools";
            ctx->state = AGENT_STATE_ERROR;
            return -1;
        }

        /* 6. ADD TOOL RESULTS TO HISTORY */
        add_tool_results(ctx, tool_results, tool_count);

        /* 7. CLEANUP tool_uses (tool_results now owned by history) */
        for (i = 0; i < tool_count; i++) {
            free_content_block(&tool_uses[i]);
        }
        free(tool_uses);

        /* Continue loop */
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
        free_message(&ctx->messages[i]);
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
