/*
 * CodeOSX - Claude CLI for Mac OS X
 * anthropic.c - Anthropic API client
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#include "anthropic.h"
#include "http.h"
#include "json.h"
#include "tls.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Static buffers */
static char request_buf[65536];
static char headers_buf[1024];
static char error_msg[512];

int anthropic_init(anthropic_config_t *config)
{
    char *env;

    memset(config, 0, sizeof(anthropic_config_t));

    /* API Key (required) */
    env = getenv("ANTHROPIC_API_KEY");
    if (env == NULL || env[0] == '\0') {
        snprintf(error_msg, sizeof(error_msg),
                 "ANTHROPIC_API_KEY environment variable not set");
        return COSX_ERR_ARGS;
    }
    strncpy(config->api_key, env, sizeof(config->api_key) - 1);

    /* Host */
    env = getenv("CODEOSX_API_HOST");
    if (env != NULL && env[0] != '\0') {
        strncpy(config->host, env, sizeof(config->host) - 1);
    } else {
        strcpy(config->host, DEFAULT_API_HOST);
    }

    /* Port */
    env = getenv("CODEOSX_API_PORT");
    if (env != NULL && env[0] != '\0') {
        config->port = atoi(env);
    } else {
        config->port = DEFAULT_API_PORT;
    }

    /* Model */
    env = getenv("CODEOSX_MODEL");
    if (env != NULL && env[0] != '\0') {
        strncpy(config->model, env, sizeof(config->model) - 1);
    } else {
        strcpy(config->model, DEFAULT_MODEL);
    }

    /* Max tokens */
    env = getenv("CODEOSX_MAX_TOKENS");
    if (env != NULL && env[0] != '\0') {
        config->max_tokens = atoi(env);
    } else {
        config->max_tokens = DEFAULT_MAX_TOKENS;
    }

    /* Initialize TLS subsystem */
    return tls_init();
}

/*
 * Parse API response JSON into response structure
 */
static int parse_response(const char *json_str, size_t json_len,
                          anthropic_response_t *response)
{
    json_value_t *root;
    json_value_t *val;
    json_value_t *content;
    json_value_t *item;
    json_value_t *usage;
    const char *str;
    size_t i;
    size_t count;

    memset(response, 0, sizeof(anthropic_response_t));

    root = json_parse(json_str, json_len);
    if (root == NULL) {
        snprintf(error_msg, sizeof(error_msg),
                 "Failed to parse response JSON: %s", json_error_string());
        return COSX_ERR_JSON;
    }

    /* Check for error response */
    val = json_get(root, "error");
    if (val != NULL) {
        json_value_t *msg = json_get(val, "message");
        if (msg != NULL) {
            str = json_string(msg);
            if (str != NULL) {
                snprintf(error_msg, sizeof(error_msg), "API error: %s", str);
            }
        }
        json_free(root);
        return COSX_ERR_API;
    }

    /* Parse response fields */
    val = json_get(root, "id");
    if (val != NULL) {
        str = json_string(val);
        if (str != NULL) {
            strncpy(response->id, str, sizeof(response->id) - 1);
        }
    }

    val = json_get(root, "model");
    if (val != NULL) {
        str = json_string(val);
        if (str != NULL) {
            strncpy(response->model, str, sizeof(response->model) - 1);
        }
    }

    val = json_get(root, "stop_reason");
    if (val != NULL) {
        str = json_string(val);
        if (str != NULL) {
            strncpy(response->stop_reason, str, sizeof(response->stop_reason) - 1);
        }
    }

    /* Parse usage */
    usage = json_get(root, "usage");
    if (usage != NULL) {
        val = json_get(usage, "input_tokens");
        if (val != NULL) {
            response->input_tokens = (int)json_number(val);
        }
        val = json_get(usage, "output_tokens");
        if (val != NULL) {
            response->output_tokens = (int)json_number(val);
        }
        val = json_get(usage, "cache_creation_input_tokens");
        if (val != NULL) {
            response->cache_creation_input_tokens = (int)json_number(val);
        }
        val = json_get(usage, "cache_read_input_tokens");
        if (val != NULL) {
            response->cache_read_input_tokens = (int)json_number(val);
        }
    }

    /* Parse content array */
    content = json_get(root, "content");
    if (content != NULL && content->type == JSON_ARRAY) {
        count = json_array_len(content);
        if (count > 0) {
            response->content = (content_block_t *)calloc(count, sizeof(content_block_t));
            if (response->content == NULL) {
                json_free(root);
                return COSX_ERR_MEMORY;
            }
            response->content_count = count;

            for (i = 0; i < count; i++) {
                item = json_index(content, i);
                if (item == NULL) continue;

                /* Type */
                val = json_get(item, "type");
                if (val != NULL) {
                    str = json_string(val);
                    if (str != NULL) {
                        strncpy(response->content[i].type, str,
                                sizeof(response->content[i].type) - 1);
                    }
                }

                /* Text content */
                val = json_get(item, "text");
                if (val != NULL) {
                    str = json_string(val);
                    if (str != NULL) {
                        strncpy(response->content[i].text, str,
                                sizeof(response->content[i].text) - 1);
                    }
                }

                /* Tool use */
                val = json_get(item, "id");
                if (val != NULL) {
                    str = json_string(val);
                    if (str != NULL) {
                        strncpy(response->content[i].tool_id, str,
                                sizeof(response->content[i].tool_id) - 1);
                    }
                }

                val = json_get(item, "name");
                if (val != NULL) {
                    str = json_string(val);
                    if (str != NULL) {
                        strncpy(response->content[i].tool_name, str,
                                sizeof(response->content[i].tool_name) - 1);
                    }
                }

                /* Tool input - store as JSON string */
                val = json_get(item, "input");
                if (val != NULL && val->type == JSON_OBJECT) {
                    /* For simplicity, we'll need to reconstruct the JSON */
                    /* In a full implementation, we'd serialize the object */
                    strcpy(response->content[i].tool_input, "{}");
                }
            }
        }
    }

    json_free(root);
    return COSX_OK;
}

int anthropic_send_message(anthropic_config_t *config,
                           const char *system_prompt,
                           const char *user_message,
                           anthropic_response_t *response)
{
    char escaped_system[8192];
    char escaped_message[16384];
    int len;
    http_response_t http_resp;
    int ret;

    /* Escape strings for JSON */
    json_escape_string(system_prompt ? system_prompt : "You are a helpful assistant.",
                       escaped_system, sizeof(escaped_system));
    json_escape_string(user_message, escaped_message, sizeof(escaped_message));

    /* Build request body */
    len = snprintf(request_buf, sizeof(request_buf),
        "{"
        "\"model\":\"%s\","
        "\"max_tokens\":%d,"
        "\"system\":%s,"
        "\"messages\":["
            "{\"role\":\"user\",\"content\":%s}"
        "]"
        "}",
        config->model,
        config->max_tokens,
        escaped_system,
        escaped_message);

    if (len < 0 || (size_t)len >= sizeof(request_buf)) {
        snprintf(error_msg, sizeof(error_msg), "Request too large");
        return COSX_ERR_HTTP;
    }

    /* Build headers */
    snprintf(headers_buf, sizeof(headers_buf),
             "Content-Type: application/json\r\n"
             "x-api-key: %s\r\n"
             "anthropic-version: %s\r\n",
             config->api_key,
             DEFAULT_API_VERSION);

    /* Send request */
    ret = http_post(config->host, config->port, "/v1/messages",
                    headers_buf, request_buf, (size_t)len, &http_resp);

    if (ret != COSX_OK) {
        snprintf(error_msg, sizeof(error_msg),
                 "HTTP request failed: %s", http_error_string());
        return ret;
    }

    /* Check HTTP status */
    if (http_resp.status_code != 200) {
        snprintf(error_msg, sizeof(error_msg),
                 "API returned status %d: %.*s",
                 http_resp.status_code,
                 (int)(http_resp.body_len > 200 ? 200 : http_resp.body_len),
                 http_resp.body ? http_resp.body : "");
        http_response_free(&http_resp);
        return COSX_ERR_API;
    }

    /* Parse response */
    ret = parse_response(http_resp.body, http_resp.body_len, response);
    http_response_free(&http_resp);

    return ret;
}

int anthropic_send_request(anthropic_config_t *config,
                           const char *system_prompt,
                           const char *messages_json,
                           const char *tools_json,
                           anthropic_response_t *response)
{
    char escaped_system[8192];
    int len;
    http_response_t http_resp;
    int ret;

    /* Escape system prompt for JSON */
    json_escape_string(system_prompt ? system_prompt : "You are a helpful assistant.",
                       escaped_system, sizeof(escaped_system));

    /* Build request body */
    if (tools_json != NULL && tools_json[0] != '\0') {
        len = snprintf(request_buf, sizeof(request_buf),
            "{"
            "\"model\":\"%s\","
            "\"max_tokens\":%d,"
            "\"system\":%s,"
            "\"tools\":%s,"
            "\"messages\":%s"
            "}",
            config->model,
            config->max_tokens,
            escaped_system,
            tools_json,
            messages_json);
    } else {
        len = snprintf(request_buf, sizeof(request_buf),
            "{"
            "\"model\":\"%s\","
            "\"max_tokens\":%d,"
            "\"system\":%s,"
            "\"messages\":%s"
            "}",
            config->model,
            config->max_tokens,
            escaped_system,
            messages_json);
    }

    if (len < 0 || (size_t)len >= sizeof(request_buf)) {
        snprintf(error_msg, sizeof(error_msg), "Request too large");
        return COSX_ERR_HTTP;
    }

    /* Build headers */
    snprintf(headers_buf, sizeof(headers_buf),
             "Content-Type: application/json\r\n"
             "x-api-key: %s\r\n"
             "anthropic-version: %s\r\n",
             config->api_key,
             DEFAULT_API_VERSION);

    /* Send request */
    ret = http_post(config->host, config->port, "/v1/messages",
                    headers_buf, request_buf, (size_t)len, &http_resp);

    if (ret != COSX_OK) {
        snprintf(error_msg, sizeof(error_msg),
                 "HTTP request failed: %s", http_error_string());
        return ret;
    }

    /* Check HTTP status */
    if (http_resp.status_code != 200) {
        snprintf(error_msg, sizeof(error_msg),
                 "API returned status %d: %.*s",
                 http_resp.status_code,
                 (int)(http_resp.body_len > 200 ? 200 : http_resp.body_len),
                 http_resp.body ? http_resp.body : "");
        http_response_free(&http_resp);
        return COSX_ERR_API;
    }

    /* Parse response */
    ret = parse_response(http_resp.body, http_resp.body_len, response);
    http_response_free(&http_resp);

    return ret;
}

void anthropic_response_free(anthropic_response_t *response)
{
    if (response != NULL) {
        if (response->content != NULL) {
            free(response->content);
            response->content = NULL;
        }
        response->content_count = 0;
    }
}

int anthropic_test_connection(anthropic_config_t *config)
{
    anthropic_response_t response;
    int ret;

    ret = anthropic_send_message(config, "You are a test assistant.",
                                 "Say 'OK' and nothing else.",
                                 &response);

    if (ret == COSX_OK) {
        anthropic_response_free(&response);
    }

    return ret;
}

const char *anthropic_error_string(void)
{
    return error_msg;
}
