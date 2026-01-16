/*
 * agent.h - Agent coordinator for CodeOSX
 *
 * Implements ReAct (Reason + Act) loop for autonomous task completion
 * Integrates with tool registry for tool execution
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef AGENT_H
#define AGENT_H

#include "config.h"
#include "tools/registry.h"
#include "tool_approval.h"

/*
 * Content block types for message contents
 */
typedef enum {
    CONTENT_TYPE_TEXT,
    CONTENT_TYPE_TOOL_USE,
    CONTENT_TYPE_TOOL_RESULT
} content_type_t;

/*
 * Content block structure
 * Represents a single block within a message's content array
 */
typedef struct {
    content_type_t type;

    /* For text blocks */
    char *text;

    /* For tool_use blocks */
    char *tool_use_id;
    char *tool_name;
    char *tool_input_json;

    /* For tool_result blocks */
    char *tool_result_content;
    int is_error;
} content_block_t;

/*
 * Agent message structure
 * Represents a complete message with role and content blocks
 * (distinct from session.h message_t used for DB persistence)
 */
typedef struct {
    char *role;                   /* "user" or "assistant" */
    content_block_t *content;     /* Array of content blocks */
    int content_count;
} agent_message_t;

/*
 * Agent state
 */
typedef enum {
    AGENT_STATE_IDLE,
    AGENT_STATE_REASONING,
    AGENT_STATE_ACTING,
    AGENT_STATE_COMPLETE,
    AGENT_STATE_ERROR
} agent_state_t;

/*
 * Agent configuration
 */
typedef struct {
    int max_iterations;      /* Maximum ReAct loop iterations */
    int timeout_seconds;     /* Timeout for entire agent run */
    int verbose;             /* Print debug info */
} agent_config_t;

/*
 * Agent context (maintains state across iterations)
 */
typedef struct {
    agent_state_t state;
    tool_registry_t *registry;
    config_t *config;
    agent_config_t agent_config;

    /* Conversation history */
    agent_message_t *messages;     /* Array of message structures */
    int num_messages;
    int messages_capacity;

    /* Current iteration */
    int iteration;
    const char *last_error;

    /* Tool approval */
    approval_context_t approval_ctx;
} agent_context_t;

/*
 * Initialize agent context
 */
int agent_init(agent_context_t *ctx, config_t *config, tool_registry_t *registry);

/*
 * Run agent with user query (ReAct loop)
 * Returns 0 on success, -1 on error
 */
int agent_run(agent_context_t *ctx, const char *user_query);

/*
 * Clean up agent context
 */
void agent_cleanup(agent_context_t *ctx);

/*
 * Get last error message
 */
const char* agent_get_error(agent_context_t *ctx);

#endif /* AGENT_H */
