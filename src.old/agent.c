/*
 * CodeOSX - Claude CLI for Mac OS X
 * agent.c - ReAct agent for tool-use conversations
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#include "agent.h"
#include "cli.h"
#include "http.h"
#include "json.h"
#include "config.h"
#include "tools.h"
#include "pricing.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Debug mode flag from main.c */
extern int g_debug_mode;

/* Headers buffer (small, static is fine) */
static char headers_buf[1024];

/* Default system prompt */
static const char *DEFAULT_SYSTEM_PROMPT =
"You are CodeOSX, a helpful AI assistant running on vintage Mac OS X.\n"
"You have access to various tools that allow you to interact with the system.\n\n"
"## Your Capabilities\n\n"
"You can assist with:\n"
"- File operations: reading, writing, searching, and analyzing files\n"
"- Shell commands: executing bash scripts and system commands\n"
"- Code analysis: understanding and working with codebases\n"
"- General problem-solving and conversation\n\n"
"## Tool Usage Guidelines\n\n"
"- Be intentional: Only use tools when necessary\n"
"- Be efficient: Minimize redundant tool calls\n"
"- Be thorough: Gather all information needed\n"
"- Handle errors gracefully: Explain what went wrong\n\n"
"## Response Guidelines\n\n"
"- Be concise but complete\n"
"- Be transparent about your reasoning\n"
"- Be accurate: Use tools to verify facts\n"
"- Be helpful: Focus on solving the actual problem\n"
"- IMPORTANT: Do NOT use emojis - they are not supported on legacy systems\n"
"- Use classic text emoticons instead if needed: :) :( ;) :D :P etc.\n\n"
"## Safety\n\n"
"- Do not execute commands that could harm the system\n"
"- Respect privacy\n"
"- Acknowledge limitations";

const char *agent_default_system_prompt(void)
{
    return DEFAULT_SYSTEM_PROMPT;
}

/* Build dynamic system prompt with environment context */
static char *build_system_prompt(void)
{
    char cwd[1024];
    char ls_output[4096];
    char sys_info[2048];
    char *full_prompt;
    FILE *fp;
    size_t prompt_size;
    size_t bytes_read;
    char line[256];
    size_t sys_offset;
    size_t len;

    /* Get current working directory */
    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        strncpy(cwd, "(unknown)", sizeof(cwd) - 1);
        cwd[sizeof(cwd) - 1] = '\0';
    }

    /* Get directory listing */
    ls_output[0] = '\0';
    fp = popen("ls -la 2>/dev/null | head -20", "r");
    if (fp != NULL) {
        bytes_read = fread(ls_output, 1, sizeof(ls_output) - 1, fp);
        ls_output[bytes_read] = '\0';
        pclose(fp);
    }

    /* Gather system information */
    sys_info[0] = '\0';
    sys_offset = 0;
    
    /* macOS Version */
    fp = popen("sw_vers 2>/dev/null", "r");
    if (fp != NULL) {
        while (fgets(line, sizeof(line), fp) != NULL && sys_offset < sizeof(sys_info) - 1) {
            len = strlen(line);
            if (sys_offset + len < sizeof(sys_info) - 1) {
                memcpy(sys_info + sys_offset, line, len);
                sys_offset += len;
            }
        }
        pclose(fp);
    }
    
    /* Hardware Architecture */
    fp = popen("uname -m 2>/dev/null", "r");
    if (fp != NULL && fgets(line, sizeof(line), fp) != NULL) {
        /* Remove newline */
        len = strlen(line);
        if (len > 0 && line[len-1] == '\n') line[len-1] = '\0';
        
        sys_offset += snprintf(sys_info + sys_offset, sizeof(sys_info) - sys_offset,
                               "Architecture: %s\n", line);
        pclose(fp);
    }
    
    /* Mac Model */
    fp = popen("sysctl -n hw.model 2>/dev/null", "r");
    if (fp != NULL && fgets(line, sizeof(line), fp) != NULL) {
        len = strlen(line);
        if (len > 0 && line[len-1] == '\n') line[len-1] = '\0';
        
        sys_offset += snprintf(sys_info + sys_offset, sizeof(sys_info) - sys_offset,
                               "Model: %s\n", line);
        pclose(fp);
    }
    
    /* CPU Count */
    fp = popen("sysctl -n hw.ncpu 2>/dev/null", "r");
    if (fp != NULL && fgets(line, sizeof(line), fp) != NULL) {
        sys_offset += snprintf(sys_info + sys_offset, sizeof(sys_info) - sys_offset,
                               "CPU Cores: %s", line);
        pclose(fp);
    }
    
    /* RAM Size */
    fp = popen("sysctl -n hw.memsize 2>/dev/null", "r");
    if (fp != NULL && fgets(line, sizeof(line), fp) != NULL) {
        long long mem_bytes = atoll(line);
        double mem_gb = mem_bytes / (1024.0 * 1024.0 * 1024.0);
        sys_offset += snprintf(sys_info + sys_offset, sizeof(sys_info) - sys_offset,
                               "Memory: %.1f GB\n", mem_gb);
        pclose(fp);
    }
    
    sys_info[sys_offset] = '\0';

    /* Build full prompt */
    prompt_size = strlen(DEFAULT_SYSTEM_PROMPT) + strlen(cwd) + strlen(ls_output) + 
                  strlen(sys_info) + 1024;
    full_prompt = (char *)malloc(prompt_size);
    if (full_prompt == NULL) {
        return strdup(DEFAULT_SYSTEM_PROMPT);
    }

    snprintf(full_prompt, prompt_size,
        "%s\n\n"
        "## System Information\n\n"
        "%s\n"
        "## Current Environment\n\n"
        "Working Directory: %s\n\n"
        "Directory Contents:\n"
        "```\n%s```\n",
        DEFAULT_SYSTEM_PROMPT, sys_info, cwd, ls_output);

    return full_prompt;
}

int agent_init(agent_t *agent, anthropic_config_t *config,
               tool_registry_t *tools, const char *system_prompt)
{
    memset(agent, 0, sizeof(agent_t));

    agent->config = config;
    agent->tools = tools;

    if (system_prompt != NULL) {
        agent->system_prompt = strdup(system_prompt);
    } else {
        agent->system_prompt = build_system_prompt();
    }

    /* Allocate initial history */
    agent->history_capacity = 32;
    agent->history = (message_t *)calloc(agent->history_capacity, sizeof(message_t));
    if (agent->history == NULL) {
        free(agent->system_prompt);
        return COSX_ERR_MEMORY;
    }

    agent->history_count = 0;

    return COSX_OK;
}

static void free_content_block(content_block_t_agent *block)
{
    if (block->text) free(block->text);
    if (block->tool_use_id) free(block->tool_use_id);
    if (block->tool_name) free(block->tool_name);
    if (block->tool_input) free(block->tool_input);
    if (block->tool_result) free(block->tool_result);
}

static void free_message(message_t *msg)
{
    int i;
    if (msg->role) free(msg->role);
    if (msg->content) {
        for (i = 0; i < msg->content_count; i++) {
            free_content_block(&msg->content[i]);
        }
        free(msg->content);
    }
}

void agent_cleanup(agent_t *agent)
{
    int i;

    if (agent->system_prompt) {
        free(agent->system_prompt);
        agent->system_prompt = NULL;
    }

    if (agent->history) {
        for (i = 0; i < agent->history_count; i++) {
            free_message(&agent->history[i]);
        }
        free(agent->history);
        agent->history = NULL;
    }

    agent->history_count = 0;
    agent->history_capacity = 0;
}

void agent_clear_history(agent_t *agent)
{
    int i;

    for (i = 0; i < agent->history_count; i++) {
        free_message(&agent->history[i]);
    }
    memset(agent->history, 0, agent->history_capacity * sizeof(message_t));
    agent->history_count = 0;

    /* Clear file read tracking when conversation resets */
    tools_clear_read_tracking();
}

/* Add a message to history */
static int add_message(agent_t *agent, const char *role, content_block_t_agent *content, int content_count)
{
    message_t *msg;

    if (agent->history_count >= agent->history_capacity) {
        /* Grow history */
        int new_cap = agent->history_capacity * 2;
        message_t *new_hist = (message_t *)realloc(agent->history, new_cap * sizeof(message_t));
        if (new_hist == NULL) return COSX_ERR_MEMORY;
        agent->history = new_hist;
        agent->history_capacity = new_cap;
    }

    msg = &agent->history[agent->history_count];
    msg->role = strdup(role);
    msg->content = content;
    msg->content_count = content_count;
    agent->history_count++;

    return COSX_OK;
}

/* Add simple text message to history */
static int add_text_message(agent_t *agent, const char *role, const char *text)
{
    content_block_t_agent *block = (content_block_t_agent *)calloc(1, sizeof(content_block_t_agent));
    if (block == NULL) return COSX_ERR_MEMORY;

    block->type = MSG_TYPE_TEXT;
    block->text = strdup(text);

    return add_message(agent, role, block, 1);
}

/* Build messages JSON array from history with cache_control on last user message */
static int build_messages_json(agent_t *agent, char *buf, size_t buf_size)
{
    size_t offset = 0;
    int i, j;
    char *escaped;
    size_t escaped_size;
    int ret;
    int wrote;
    int last_user_idx = -1;
    int is_last_user;
    int is_last_block;

    /* Find the last user message for cache_control placement */
    for (i = 0; i < agent->history_count; i++) {
        if (strcmp(agent->history[i].role, "user") == 0) {
            last_user_idx = i;
        }
    }

    /* Allocate larger escaped buffer - 64KB to handle large tool results */
    escaped_size = 65536;
    escaped = (char *)malloc(escaped_size);
    if (escaped == NULL) {
        return -1;
    }

    wrote = snprintf(buf + offset, buf_size - offset, "[");
    if (wrote < 0 || offset + (size_t)wrote >= buf_size) {
        free(escaped);
        return -1;
    }
    offset += (size_t)wrote;

    for (i = 0; i < agent->history_count; i++) {
        message_t *msg = &agent->history[i];
        is_last_user = (i == last_user_idx);

        if (i > 0) {
            wrote = snprintf(buf + offset, buf_size - offset, ",");
            if (wrote < 0 || offset + (size_t)wrote >= buf_size) {
                free(escaped);
                return -1;
            }
            offset += (size_t)wrote;
        }

        wrote = snprintf(buf + offset, buf_size - offset,
                           "{\"role\":\"%s\",\"content\":", msg->role);
        if (wrote < 0 || offset + (size_t)wrote >= buf_size) {
            free(escaped);
            return -1;
        }
        offset += (size_t)wrote;

        if (msg->content_count == 1 && msg->content[0].type == MSG_TYPE_TEXT) {
            /* Simple text content - always use array format for cache consistency */
            ret = json_escape_string(msg->content[0].text, escaped, escaped_size);
            if (ret < 0 || (size_t)ret >= escaped_size) {
                free(escaped);
                return -1;
            }
            if (is_last_user) {
                wrote = snprintf(buf + offset, buf_size - offset,
                    "[{\"type\":\"text\",\"text\":%s,\"cache_control\":{\"type\":\"ephemeral\"}}]",
                    escaped);
            } else {
                wrote = snprintf(buf + offset, buf_size - offset,
                    "[{\"type\":\"text\",\"text\":%s}]",
                    escaped);
            }
            if (wrote < 0 || offset + (size_t)wrote >= buf_size) {
                free(escaped);
                return -1;
            }
            offset += (size_t)wrote;
        } else {
            /* Array of content blocks */
            wrote = snprintf(buf + offset, buf_size - offset, "[");
            if (wrote < 0 || offset + (size_t)wrote >= buf_size) {
                free(escaped);
                return -1;
            }
            offset += (size_t)wrote;

            for (j = 0; j < msg->content_count; j++) {
                content_block_t_agent *block = &msg->content[j];
                is_last_block = (j == msg->content_count - 1);

                if (j > 0) {
                    wrote = snprintf(buf + offset, buf_size - offset, ",");
                    if (wrote < 0 || offset + (size_t)wrote >= buf_size) {
                        free(escaped);
                        return -1;
                    }
                    offset += (size_t)wrote;
                }

                if (block->type == MSG_TYPE_TEXT) {
                    ret = json_escape_string(block->text, escaped, escaped_size);
                    if (ret < 0 || (size_t)ret >= escaped_size) {
                        free(escaped);
                        return -1;
                    }
                    if (is_last_user && is_last_block) {
                        wrote = snprintf(buf + offset, buf_size - offset,
                            "{\"type\":\"text\",\"text\":%s,\"cache_control\":{\"type\":\"ephemeral\"}}",
                            escaped);
                    } else {
                        wrote = snprintf(buf + offset, buf_size - offset,
                            "{\"type\":\"text\",\"text\":%s}", escaped);
                    }
                    if (wrote < 0 || offset + (size_t)wrote >= buf_size) {
                        free(escaped);
                        return -1;
                    }
                    offset += (size_t)wrote;
                } else if (block->type == MSG_TYPE_TOOL_USE) {
                    wrote = snprintf(buf + offset, buf_size - offset,
                                       "{\"type\":\"tool_use\",\"id\":\"%s\",\"name\":\"%s\",\"input\":%s}",
                                       block->tool_use_id, block->tool_name, block->tool_input);
                    if (wrote < 0 || offset + (size_t)wrote >= buf_size) {
                        free(escaped);
                        return -1;
                    }
                    offset += (size_t)wrote;
                } else if (block->type == MSG_TYPE_TOOL_RESULT) {
                    ret = json_escape_string(block->tool_result, escaped, escaped_size);
                    if (ret < 0 || (size_t)ret >= escaped_size) {
                        free(escaped);
                        return -1;
                    }
                    if (is_last_user && is_last_block) {
                        wrote = snprintf(buf + offset, buf_size - offset,
                            "{\"type\":\"tool_result\",\"tool_use_id\":\"%s\",\"content\":%s%s,"
                            "\"cache_control\":{\"type\":\"ephemeral\"}}",
                            block->tool_use_id, escaped,
                            block->is_error ? ",\"is_error\":true" : "");
                    } else {
                        wrote = snprintf(buf + offset, buf_size - offset,
                            "{\"type\":\"tool_result\",\"tool_use_id\":\"%s\",\"content\":%s%s}",
                            block->tool_use_id, escaped,
                            block->is_error ? ",\"is_error\":true" : "");
                    }
                    if (wrote < 0 || offset + (size_t)wrote >= buf_size) {
                        free(escaped);
                        return -1;
                    }
                    offset += (size_t)wrote;
                }
            }

            wrote = snprintf(buf + offset, buf_size - offset, "]");
            if (wrote < 0 || offset + (size_t)wrote >= buf_size) {
                free(escaped);
                return -1;
            }
            offset += (size_t)wrote;
        }

        wrote = snprintf(buf + offset, buf_size - offset, "}");
        if (wrote < 0 || offset + (size_t)wrote >= buf_size) {
            free(escaped);
            return -1;
        }
        offset += (size_t)wrote;
    }

    wrote = snprintf(buf + offset, buf_size - offset, "]");
    if (wrote < 0 || offset + (size_t)wrote >= buf_size) {
        free(escaped);
        return -1;
    }
    offset += (size_t)wrote;

    free(escaped);
    return (int)offset;
}

/* Buffer sizes for API requests */
#define MESSAGES_BUF_SIZE (64 * 1024 * 1024)  /* 64MB for messages JSON */
#define REQUEST_BUF_SIZE  (65 * 1024 * 1024)  /* 65MB for full request */

/* Send request to API with tools */
static int send_api_request(agent_t *agent, json_value_t **response_out)
{
    char *tools_json;
    char *messages_json;
    char *request_buf;
    char escaped_system[8192];
    http_response_t http_resp;
    int len;
    int ret;

    /* Allocate large buffer for messages JSON (16MB) */
    messages_json = (char *)malloc(MESSAGES_BUF_SIZE);
    if (messages_json == NULL) {
        return COSX_ERR_MEMORY;
    }

    /* Build messages JSON */
    ret = build_messages_json(agent, messages_json, MESSAGES_BUF_SIZE);
    if (ret < 0) {
        free(messages_json);
        fprintf(stderr, "Error: Conversation too long (exceeded 64MB limit)\n");
        fprintf(stderr, "Start a new conversation with /clear\n");
        return COSX_ERR_MEMORY;
    }

    /* Get tools JSON */
    tools_json = tools_get_definitions_json(agent->tools);
    if (tools_json == NULL) {
        free(messages_json);
        return COSX_ERR_MEMORY;
    }

    /* Escape system prompt */
    ret = json_escape_string(agent->system_prompt, escaped_system, sizeof(escaped_system));
    if (ret < 0 || (size_t)ret >= sizeof(escaped_system)) {
        free(messages_json);
        free(tools_json);
        fprintf(stderr, "Error: System prompt too large to escape\n");
        return COSX_ERR_MEMORY;
    }

    /* Allocate request buffer (17MB for messages + overhead) */
    request_buf = (char *)malloc(REQUEST_BUF_SIZE);
    if (request_buf == NULL) {
        free(messages_json);
        free(tools_json);
        return COSX_ERR_MEMORY;
    }

    /* Build request body with cache_control on system prompt */
    len = snprintf(request_buf, REQUEST_BUF_SIZE,
        "{"
        "\"model\":\"%s\","
        "\"max_tokens\":%d,"
        "\"system\":[{\"type\":\"text\",\"text\":%s,\"cache_control\":{\"type\":\"ephemeral\"}}],"
        "\"tools\":%s,"
        "\"messages\":%s"
        "}",
        agent->config->model,
        agent->config->max_tokens,
        escaped_system,
        tools_json,
        messages_json);

    free(tools_json);
    free(messages_json);

    if (len < 0 || (size_t)len >= REQUEST_BUF_SIZE) {
        free(request_buf);
        fprintf(stderr, "Error: Conversation too long (exceeded 64MB limit)\n");
        fprintf(stderr, "Start a new conversation with /clear\n");
        return COSX_ERR_HTTP;
    }

    /* Build headers */
    snprintf(headers_buf, sizeof(headers_buf),
             "Content-Type: application/json\r\n"
             "x-api-key: %s\r\n"
             "anthropic-version: %s\r\n",
             agent->config->api_key,
             DEFAULT_API_VERSION);

    /* Debug: print raw request */
    if (g_debug_mode) {
        fprintf(stderr, "\n=== DEBUG: RAW REQUEST ===\n");
        fprintf(stderr, "POST /v1/messages\n");
        fprintf(stderr, "Host: %s:%d\n", agent->config->host, agent->config->port);
        fprintf(stderr, "Headers:\n%s\n", headers_buf);
        fprintf(stderr, "Body:\n%s\n", request_buf);
        fprintf(stderr, "=== END REQUEST ===\n\n");
    }

    /* Send request */
    ret = http_post(agent->config->host, agent->config->port, "/v1/messages",
                    headers_buf, request_buf, (size_t)len, &http_resp);

    free(request_buf);

    if (ret != COSX_OK) {
        fprintf(stderr, "Error: HTTP request failed - %s\n", http_error_string());
        return ret;
    }

    /* Debug: print raw response */
    if (g_debug_mode) {
        fprintf(stderr, "\n=== DEBUG: RAW RESPONSE ===\n");
        fprintf(stderr, "Status: %d\n", http_resp.status_code);
        fprintf(stderr, "Body:\n%.*s\n", (int)http_resp.body_len, http_resp.body);
        fprintf(stderr, "=== END RESPONSE ===\n\n");
    }

    if (http_resp.status_code != 200) {
        /* Try to extract error message from API response */
        fprintf(stderr, "Error: API returned status %d\n", http_resp.status_code);
        if (http_resp.body && http_resp.body_len > 0) {
            /* Parse error response to get message */
            json_value_t *err_json = json_parse(http_resp.body, http_resp.body_len);
            if (err_json) {
                json_value_t *err_obj = json_get(err_json, "error");
                if (err_obj) {
                    const char *err_type_str = json_string(json_get(err_obj, "type"));
                    const char *err_msg_str = json_string(json_get(err_obj, "message"));
                    if (err_type_str) {
                        fprintf(stderr, "  Type: %s\n", err_type_str);
                    }
                    if (err_msg_str) {
                        fprintf(stderr, "  Message: %s\n", err_msg_str);
                    }
                }
                json_free(err_json);
            } else {
                /* Couldn't parse as JSON, print raw (truncated) */
                size_t print_len = http_resp.body_len < 200 ? http_resp.body_len : 200;
                fprintf(stderr, "  Response: %.*s%s\n", (int)print_len, http_resp.body,
                        http_resp.body_len > 200 ? "..." : "");
            }
        }
        http_response_free(&http_resp);
        return COSX_ERR_API;
    }

    /* Parse response */
    *response_out = json_parse(http_resp.body, http_resp.body_len);
    if (*response_out == NULL) {
        fprintf(stderr, "Error: Failed to parse API response as JSON\n");
        if (http_resp.body && http_resp.body_len > 0) {
            size_t print_len = http_resp.body_len < 200 ? http_resp.body_len : 200;
            fprintf(stderr, "  Response: %.*s%s\n", (int)print_len, http_resp.body,
                    http_resp.body_len > 200 ? "..." : "");
        }
        http_response_free(&http_resp);
        return COSX_ERR_JSON;
    }

    http_response_free(&http_resp);
    return COSX_OK;
}

/* Extract tool uses from API response */
static int extract_tool_uses(json_value_t *response, content_block_t_agent **tool_uses_out, int *count_out)
{
    json_value_t *content;
    json_value_t *block;
    json_value_t *val;
    const char *type;
    size_t i;
    int tool_count = 0;
    content_block_t_agent *tools = NULL;
    size_t content_len;

    content = json_get(response, "content");
    if (content == NULL || content->type != JSON_ARRAY) {
        *tool_uses_out = NULL;
        *count_out = 0;
        return COSX_OK;
    }

    content_len = json_array_len(content);

    /* First pass: count tool uses */
    for (i = 0; i < content_len; i++) {
        block = json_index(content, i);
        if (block == NULL) continue;

        val = json_get(block, "type");
        if (val == NULL) continue;

        type = json_string(val);
        if (type != NULL && strcmp(type, "tool_use") == 0) {
            tool_count++;
        }
    }

    if (tool_count == 0) {
        *tool_uses_out = NULL;
        *count_out = 0;
        return COSX_OK;
    }

    /* Allocate tool uses array */
    tools = (content_block_t_agent *)calloc(tool_count, sizeof(content_block_t_agent));
    if (tools == NULL) {
        return COSX_ERR_MEMORY;
    }

    /* Second pass: extract tool uses */
    tool_count = 0;
    for (i = 0; i < content_len; i++) {
        block = json_index(content, i);
        if (block == NULL) continue;

        val = json_get(block, "type");
        if (val == NULL) continue;

        type = json_string(val);
        if (type == NULL || strcmp(type, "tool_use") != 0) continue;

        tools[tool_count].type = MSG_TYPE_TOOL_USE;

        /* Extract id */
        val = json_get(block, "id");
        if (val != NULL) {
            const char *s = json_string(val);
            if (s) tools[tool_count].tool_use_id = strdup(s);
        }

        /* Extract name */
        val = json_get(block, "name");
        if (val != NULL) {
            const char *s = json_string(val);
            if (s) tools[tool_count].tool_name = strdup(s);
        }

        /* Extract input as JSON string */
        val = json_get(block, "input");
        if (val != NULL && val->type == JSON_OBJECT) {
            /* Reconstruct input JSON - with overflow checking */
            char input_buf[8192];
            char escaped[4096];
            size_t j, off = 0;
            int wrote;

            wrote = snprintf(input_buf + off, sizeof(input_buf) - off, "{");
            if (wrote < 0 || off + (size_t)wrote >= sizeof(input_buf)) {
                tools[tool_count].tool_input = strdup("{}");
            } else {
                off += (size_t)wrote;

                for (j = 0; j < val->v.object.count; j++) {
                    const char *key = val->v.object.keys[j];
                    json_value_t *v = &val->v.object.values[j];

                    if (j > 0) {
                        wrote = snprintf(input_buf + off, sizeof(input_buf) - off, ",");
                        if (wrote < 0 || off + (size_t)wrote >= sizeof(input_buf)) break;
                        off += (size_t)wrote;
                    }

                    if (v->type == JSON_STRING) {
                        wrote = json_escape_string(v->v.string.str, escaped, sizeof(escaped));
                        if (wrote < 0 || (size_t)wrote >= sizeof(escaped)) {
                            /* String too long to escape, skip this field */
                            continue;
                        }
                        wrote = snprintf(input_buf + off, sizeof(input_buf) - off,
                                        "\"%s\":%s", key, escaped);
                        if (wrote < 0 || off + (size_t)wrote >= sizeof(input_buf)) break;
                        off += (size_t)wrote;
                    } else if (v->type == JSON_NUMBER) {
                        wrote = snprintf(input_buf + off, sizeof(input_buf) - off,
                                        "\"%s\":%g", key, v->v.num_val);
                        if (wrote < 0 || off + (size_t)wrote >= sizeof(input_buf)) break;
                        off += (size_t)wrote;
                    } else if (v->type == JSON_BOOL) {
                        wrote = snprintf(input_buf + off, sizeof(input_buf) - off,
                                        "\"%s\":%s", key, v->v.bool_val ? "true" : "false");
                        if (wrote < 0 || off + (size_t)wrote >= sizeof(input_buf)) break;
                        off += (size_t)wrote;
                    }
                }

                wrote = snprintf(input_buf + off, sizeof(input_buf) - off, "}");
                if (wrote < 0 || off + (size_t)wrote >= sizeof(input_buf)) {
                    input_buf[off] = '\0';
                } else {
                    off += (size_t)wrote;
                }
                tools[tool_count].tool_input = strdup(input_buf);
            }
        }

        tool_count++;
    }

    *tool_uses_out = tools;
    *count_out = tool_count;
    return COSX_OK;
}

/* Extract and accumulate usage stats from API response */
static void accumulate_usage(agent_t *agent, json_value_t *response)
{
    json_value_t *usage;
    json_value_t *val;
    int tier;
    double cost;

    usage = json_get(response, "usage");
    if (usage == NULL) return;

    val = json_get(usage, "input_tokens");
    if (val != NULL) {
        agent->usage.input_tokens += (int)json_number(val);
    }

    val = json_get(usage, "output_tokens");
    if (val != NULL) {
        agent->usage.output_tokens += (int)json_number(val);
    }

    val = json_get(usage, "cache_creation_input_tokens");
    if (val != NULL) {
        agent->usage.cache_creation_input_tokens += (int)json_number(val);
    }

    val = json_get(usage, "cache_read_input_tokens");
    if (val != NULL) {
        agent->usage.cache_read_input_tokens += (int)json_number(val);
    }

    tier = pricing_get_model_tier(agent->config->model);
    cost = pricing_calculate_cost(&agent->usage, tier);
    if (cost >= 0.0) {
        agent->usage.cost_usd = cost;
    }
}

/* Extract text content from API response */
static char *extract_text_content(json_value_t *response)
{
    json_value_t *content;
    json_value_t *block;
    json_value_t *val;
    const char *type;
    const char *text;
    size_t i;
    char *result = NULL;
    size_t result_len = 0;
    size_t result_cap = 0;
    size_t content_len;

    content = json_get(response, "content");
    if (content == NULL || content->type != JSON_ARRAY) {
        return strdup("");
    }

    content_len = json_array_len(content);

    for (i = 0; i < content_len; i++) {
        block = json_index(content, i);
        if (block == NULL) continue;

        val = json_get(block, "type");
        if (val == NULL) continue;

        type = json_string(val);
        if (type == NULL || strcmp(type, "text") != 0) continue;

        val = json_get(block, "text");
        if (val == NULL) continue;

        text = json_string(val);
        if (text == NULL) continue;

        /* Append text */
        size_t text_len = strlen(text);
        if (result_len + text_len + 1 > result_cap) {
            result_cap = (result_len + text_len + 1) * 2;
            char *new_result = (char *)realloc(result, result_cap);
            if (new_result == NULL) {
                free(result);
                return strdup("");
            }
            result = new_result;
        }

        memcpy(result + result_len, text, text_len);
        result_len += text_len;
        result[result_len] = '\0';
    }

    if (result == NULL) {
        return strdup("");
    }

    return result;
}

/* Add assistant response to history */
static int add_assistant_response(agent_t *agent, json_value_t *response)
{
    json_value_t *content_arr;
    json_value_t *block;
    json_value_t *val;
    const char *type;
    content_block_t_agent *blocks;
    int block_count = 0;
    size_t i;
    size_t content_len;

    content_arr = json_get(response, "content");
    if (content_arr == NULL || content_arr->type != JSON_ARRAY) {
        return COSX_ERR_JSON;
    }

    content_len = json_array_len(content_arr);
    blocks = (content_block_t_agent *)calloc(content_len, sizeof(content_block_t_agent));
    if (blocks == NULL) {
        return COSX_ERR_MEMORY;
    }

    for (i = 0; i < content_len; i++) {
        block = json_index(content_arr, i);
        if (block == NULL) continue;

        val = json_get(block, "type");
        if (val == NULL) continue;

        type = json_string(val);
        if (type == NULL) continue;

        if (strcmp(type, "text") == 0) {
            val = json_get(block, "text");
            if (val != NULL) {
                blocks[block_count].type = MSG_TYPE_TEXT;
                blocks[block_count].text = strdup(json_string(val) ? json_string(val) : "");
                block_count++;
            }
        } else if (strcmp(type, "tool_use") == 0) {
            blocks[block_count].type = MSG_TYPE_TOOL_USE;

            val = json_get(block, "id");
            if (val) blocks[block_count].tool_use_id = strdup(json_string(val) ? json_string(val) : "");

            val = json_get(block, "name");
            if (val) blocks[block_count].tool_name = strdup(json_string(val) ? json_string(val) : "");

            /* Extract input as JSON string */
            val = json_get(block, "input");
            if (val != NULL && val->type == JSON_OBJECT) {
                /* Reconstruct input JSON - same approach as extract_tool_uses */
                char input_buf[8192];
                size_t j, off = 0;

                off += snprintf(input_buf + off, sizeof(input_buf) - off, "{");

                for (j = 0; j < val->v.object.count; j++) {
                    const char *key = val->v.object.keys[j];
                    json_value_t *v = &val->v.object.values[j];

                    if (j > 0) off += snprintf(input_buf + off, sizeof(input_buf) - off, ",");

                    if (v->type == JSON_STRING) {
                        char escaped[4096];
                        json_escape_string(v->v.string.str, escaped, sizeof(escaped));
                        off += snprintf(input_buf + off, sizeof(input_buf) - off,
                                        "\"%s\":%s", key, escaped);
                    } else if (v->type == JSON_NUMBER) {
                        off += snprintf(input_buf + off, sizeof(input_buf) - off,
                                        "\"%s\":%g", key, v->v.num_val);
                    } else if (v->type == JSON_BOOL) {
                        off += snprintf(input_buf + off, sizeof(input_buf) - off,
                                        "\"%s\":%s", key, v->v.bool_val ? "true" : "false");
                    }
                }

                off += snprintf(input_buf + off, sizeof(input_buf) - off, "}");
                blocks[block_count].tool_input = strdup(input_buf);
            } else {
                blocks[block_count].tool_input = strdup("{}");
            }

            block_count++;
        }
    }

    return add_message(agent, "assistant", blocks, block_count);
}

char *agent_chat(agent_t *agent, const char *user_message,
                 void (*on_thinking_start)(void),
                 void (*on_thinking_stop)(void))
{
    json_value_t *response = NULL;
    content_block_t_agent *tool_uses = NULL;
    int tool_count = 0;
    int iteration;
    int ret;
    char *final_text = NULL;
    int i;

    /* Add user message to history */
    ret = add_text_message(agent, "user", user_message);
    if (ret != COSX_OK) {
        return strdup("Error: Failed to add message to history");
    }

    /* ReAct loop */
    for (iteration = 0; iteration < MAX_AGENT_ITERATIONS; iteration++) {
        /* Signal thinking started */
        if (on_thinking_start) on_thinking_start();

        /* Send API request */
        ret = send_api_request(agent, &response);

        /* Signal thinking stopped */
        if (on_thinking_stop) on_thinking_stop();

        if (ret != COSX_OK) {
            /* Detailed error already printed by send_api_request */
            return strdup("(See error details above)");
        }

        /* Extract tool uses */
        ret = extract_tool_uses(response, &tool_uses, &tool_count);
        if (ret != COSX_OK) {
            json_free(response);
            return strdup("Error: Failed to parse response");
        }

        /* Accumulate usage stats */
        accumulate_usage(agent, response);

        /* If no tool uses, we have the final response */
        if (tool_count == 0) {
            final_text = extract_text_content(response);
            add_assistant_response(agent, response);
            json_free(response);
            return final_text;
        }

        /* Add assistant response (with tool uses) to history */
        add_assistant_response(agent, response);
        json_free(response);
        response = NULL;

        /* Execute tools and collect results */
        content_block_t_agent *results = (content_block_t_agent *)calloc(tool_count, sizeof(content_block_t_agent));
        if (results == NULL) {
            /* Free tool_uses */
            for (i = 0; i < tool_count; i++) {
                free_content_block(&tool_uses[i]);
            }
            free(tool_uses);
            return strdup("Error: Memory allocation failed");
        }

        for (i = 0; i < tool_count; i++) {
            char params_buf[128];
            tool_result_t result;
            int approved = 1;

            /* Format params for approval prompt if needed */
            tools_format_params(tool_uses[i].tool_input, params_buf, sizeof(params_buf));

            /* Check if approval is needed */
            if (cli_get_control_mode() == CONTROL_APPROVAL) {
                approved = cli_prompt_tool_approval(tool_uses[i].tool_name, params_buf);
            }

            if (approved) {
                /* Execute tool */
                result = tools_execute(agent->tools, tool_uses[i].tool_name, tool_uses[i].tool_input);

                /* Print result using enhanced formatting for each tool type */
                if (result.is_error) {
                    /* Handle errors with simple output */
                    printf("%s Error: %s\n", TOOL_ICON, result.value);
                } else if (strcmp(tool_uses[i].tool_name, "write_file") == 0) {
                    write_info_t *wi = tools_get_last_write_info();
                    if (wi && wi->path) {
                        cli_print_write_result(wi->path, wi->content,
                                               wi->line_count, wi->byte_count);
                    }
                } else if (strcmp(tool_uses[i].tool_name, "edit_file") == 0) {
                    edit_info_t *ei = tools_get_last_edit_info();
                    if (ei && ei->path) {
                        cli_print_edit_result(ei->path, ei->old_string, ei->new_string,
                                              ei->line_number, ei->additions, ei->removals);
                    }
                } else if (strcmp(tool_uses[i].tool_name, "read_file") == 0) {
                    read_info_t *ri = tools_get_last_read_info();
                    if (ri && ri->path) {
                        cli_print_read_result(ri->path, ri->content, ri->line_count);
                    }
                } else if (strcmp(tool_uses[i].tool_name, "bash") == 0) {
                    bash_info_t *bi = tools_get_last_bash_info();
                    if (bi && bi->command) {
                        cli_print_bash_result(bi->command, bi->output);
                    }
                } else if (strcmp(tool_uses[i].tool_name, "list_directory") == 0) {
                    list_info_t *li = tools_get_last_list_info();
                    if (li && li->path) {
                        cli_print_list_result(li->path, li->content, li->entry_count);
                    }
                } else if (strcmp(tool_uses[i].tool_name, "grep") == 0) {
                    grep_info_t *gi = tools_get_last_grep_info();
                    if (gi && gi->pattern) {
                        cli_print_grep_result(gi->pattern, gi->content, gi->match_count);
                    }
                } else if (strcmp(tool_uses[i].tool_name, "find_files") == 0) {
                    find_info_t *fi = tools_get_last_find_info();
                    if (fi && fi->pattern) {
                        cli_print_find_result(fi->pattern, fi->content, fi->file_count);
                    }
                } else {
                    /* Unknown tool - use generic display */
                    printf("%s %s executed\n", TOOL_ICON, tool_uses[i].tool_name);
                    if (result.value && result.value[0] != '\0') {
                        printf("  %s  %s\n", RESULT_ICON, result.value);
                    }
                }

                /* Build tool result block */
                results[i].type = MSG_TYPE_TOOL_RESULT;
                results[i].tool_use_id = strdup(tool_uses[i].tool_use_id);
                results[i].tool_result = result.value;  /* Take ownership */
                results[i].is_error = result.is_error;
            } else {
                /* User denied tool execution */
                results[i].type = MSG_TYPE_TOOL_RESULT;
                results[i].tool_use_id = strdup(tool_uses[i].tool_use_id);
                results[i].tool_result = strdup("Tool execution denied by user");
                results[i].is_error = 1;
                printf("%s Tool execution denied by user\n", TOOL_ICON);
            }
        }

        /* Add tool results as user message */
        add_message(agent, "user", results, tool_count);

        /* Free tool_uses (but not results, they're now owned by history) */
        for (i = 0; i < tool_count; i++) {
            free_content_block(&tool_uses[i]);
        }
        free(tool_uses);
        tool_uses = NULL;
        tool_count = 0;
    }

    return strdup("Error: Maximum iterations exceeded");
}
