/*
 * CodeOSX - Claude CLI for Mac OS X
 * anthropic.h - Anthropic API client
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#ifndef CODEOSX_ANTHROPIC_H
#define CODEOSX_ANTHROPIC_H

#include "config.h"
#include "json.h"
#include <stddef.h>

/* Message roles */
#define ROLE_USER      "user"
#define ROLE_ASSISTANT "assistant"

/* Content types */
#define CONTENT_TEXT      "text"
#define CONTENT_TOOL_USE  "tool_use"
#define CONTENT_TOOL_RESULT "tool_result"

/* Stop reasons */
#define STOP_END_TURN  "end_turn"
#define STOP_TOOL_USE  "tool_use"
#define STOP_MAX_TOKENS "max_tokens"

/* API client configuration */
typedef struct {
    char api_key[128];
    char host[64];
    int port;
    char model[64];
    int max_tokens;
} anthropic_config_t;

/* Message content block */
typedef struct {
    char type[32];           /* "text", "tool_use", "tool_result" */
    char text[32768];        /* For text blocks */
    char tool_id[64];        /* For tool_use/tool_result */
    char tool_name[64];      /* For tool_use */
    char tool_input[8192];   /* For tool_use (JSON string) */
} content_block_t;

/* API response */
typedef struct {
    char id[64];
    char model[64];
    char stop_reason[32];
    content_block_t *content;
    size_t content_count;
    int input_tokens;
    int output_tokens;
    int cache_creation_input_tokens;
    int cache_read_input_tokens;
} anthropic_response_t;

/*
 * Initialize the API client.
 * Reads configuration from environment variables.
 */
int anthropic_init(anthropic_config_t *config);

/*
 * Send a simple message to Claude.
 * This is for basic testing - sends a single user message.
 *
 * Returns COSX_OK on success, error code on failure.
 * Caller must call anthropic_response_free() when done.
 */
int anthropic_send_message(anthropic_config_t *config,
                           const char *system_prompt,
                           const char *user_message,
                           anthropic_response_t *response);

/*
 * Send a full conversation with tools.
 *
 * messages_json: JSON array of messages
 * tools_json: JSON array of tool definitions (can be NULL)
 *
 * Returns COSX_OK on success, error code on failure.
 */
int anthropic_send_request(anthropic_config_t *config,
                           const char *system_prompt,
                           const char *messages_json,
                           const char *tools_json,
                           anthropic_response_t *response);

/*
 * Free response resources.
 */
void anthropic_response_free(anthropic_response_t *response);

/*
 * Test API connection.
 * Sends a minimal request to verify connectivity.
 */
int anthropic_test_connection(anthropic_config_t *config);

/*
 * Get last error message.
 */
const char *anthropic_error_string(void);

#endif /* CODEOSX_ANTHROPIC_H */
