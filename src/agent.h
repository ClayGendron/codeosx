/*
 * agent.h - The agent loop: send the conversation, run the tools, repeat
 *
 * The conversation is kept as the exact JSON the API returned (thinking
 * blocks included) and is only ever appended to, except that a turn which
 * failed before any tool ran is rolled back as if it never happened, and
 * that messages before a server-side compaction block are dropped.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef AGENT_H
#define AGENT_H

#include "config.h"
#include "cJSON.h"
#include "tools/registry.h"
#include "tool_approval.h"

#define AGENT_OK            0
#define AGENT_ERR          -1
#define AGENT_INTERRUPTED  -2

/* One message of the conversation, serialised once when appended. */
typedef struct {
    char *json;             /* {"role":...,"content":[...]} unformatted */
    size_t len;
    int is_user;
} agent_msg_t;

typedef struct {
    config_t *config;
    tool_registry_t *registry;
    approval_t approval;
    agent_msg_t *msgs;      /* the conversation, append-only JSON log */
    int nmsgs;
    int msgs_cap;
    char *undo_json;        /* last message before a merge, for rollback */
    char *req_prefix;       /* {"model":..,"system":..,"tools":[..],"messages":[ */
    size_t req_prefix_len;
    char *req_suffix;       /* ],"cache_control":..} */
    size_t req_suffix_len;
    char beta[96];          /* anthropic-beta header value, "" for none */
    int compact_from;       /* newest message holding a compaction block:
                               requests start there; older ones are freed
                               at the next turn */
    char *system_prompt;
    long usage_in;          /* totals for /cost-style reporting */
    long usage_out;
    long usage_cache_read;
    int streamed;           /* last response's text was already shown */
    int bad_tool_input;     /* last response had an unparseable tool input */
    char error[512];
} agent_t;

int agent_init(agent_t *ag, config_t *config, tool_registry_t *registry);

/* Send one user message and work until the model is done. */
int agent_run(agent_t *ag, const char *user_text);

/* Forget the conversation (keeps settings). */
void agent_reset(agent_t *ag);

void agent_cleanup(agent_t *ag);

const char *agent_error(const agent_t *ag);

#endif /* AGENT_H */
