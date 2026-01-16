/*
 * CodeOSX - Claude CLI for Mac OS X
 * agent.h - ReAct agent for tool-use conversations
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#ifndef COSX_AGENT_H
#define COSX_AGENT_H

#include "anthropic.h"
#include "tools.h"

/* Maximum iterations to prevent infinite loops */
#define MAX_AGENT_ITERATIONS 50

/* Maximum message history entries */
#define MAX_HISTORY_ENTRIES 100

/* Message content types */
#define MSG_TYPE_TEXT      0
#define MSG_TYPE_TOOL_USE  1
#define MSG_TYPE_TOOL_RESULT 2

/* Content block for messages */
typedef struct {
    int type;
    char *text;           /* For text content */
    char *tool_use_id;    /* For tool_use or tool_result */
    char *tool_name;      /* For tool_use */
    char *tool_input;     /* For tool_use (JSON) */
    char *tool_result;    /* For tool_result */
    int is_error;         /* For tool_result */
} content_block_t_agent;

/* Message in conversation history */
typedef struct {
    char *role;                          /* "user" or "assistant" */
    content_block_t_agent *content;       /* Array of content blocks */
    int content_count;
} message_t;

/* Token usage statistics */
typedef struct {
    int input_tokens;
    int output_tokens;
    int cache_creation_input_tokens;
    int cache_read_input_tokens;
    double cost_usd;
} usage_stats_t;

/* Agent state */
typedef struct {
    anthropic_config_t *config;
    tool_registry_t *tools;
    char *system_prompt;
    message_t *history;
    int history_count;
    int history_capacity;
    usage_stats_t usage;
} agent_t;

/*
 * Initialize agent
 */
int agent_init(agent_t *agent, anthropic_config_t *config,
               tool_registry_t *tools, const char *system_prompt);

/*
 * Clean up agent
 */
void agent_cleanup(agent_t *agent);

/*
 * Send a message and get response (runs ReAct loop)
 * Returns allocated string that must be freed
 * on_thinking_start/stop are callbacks for UI feedback
 */
char *agent_chat(agent_t *agent, const char *user_message,
                 void (*on_thinking_start)(void),
                 void (*on_thinking_stop)(void));

/*
 * Clear conversation history
 */
void agent_clear_history(agent_t *agent);

/*
 * Get default system prompt
 */
const char *agent_default_system_prompt(void);

#endif /* COSX_AGENT_H */
