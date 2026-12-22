/*
 * agent.h - The agent loop: send the transcript, run the tools, repeat
 *
 * The transcript is kept as the exact JSON the API returned (thinking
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
#include "util.h"
#include "tools/registry.h"

#define AGENT_OK            0
#define AGENT_ERR          -1
#define AGENT_INTERRUPTED  -2

/* One message of the transcript, serialised once when appended. */
typedef struct {
    char *json;             /* {"role":...,"content":[...]} unformatted */
    size_t len;
    int is_user;
} transcript_msg_t;

/*
 * The transcript: the conversation as an append-only list of serialised
 * messages. Requests send msgs[compact_from..n).
 */
typedef struct {
    transcript_msg_t *msgs;
    int n;
    int cap;
    int compact_from;       /* newest message holding a compaction block:
                               requests start there; older ones are freed
                               as soon as no rollback can need them */
    char *undo_json;        /* last message before this turn merged into it */
} transcript_t;

typedef struct {
    config_t *config;
    transcript_t transcript;
    strbuf_t frame;         /* {"model":..,"system":..,"tools":[..],"messages":[ */
    size_t frame_cut;       /* the messages go here; then ],"cache_control":..} */
    char beta[96];          /* anthropic-beta header value, "" for none */
    char *system_prompt;
    int forgot;             /* the last turn failed and left nothing in the transcript */
    long usage_in;          /* totals for /usage */
    long usage_out;
    long usage_cache_read;
    char error[512];
} agent_t;

int agent_init(agent_t *ag, config_t *config);

/*
 * --system-prompt: print the system prompt and the tools as they would be
 * sent from here (the schemas with line breaks). -1 if out of memory.
 */
int agent_show_prompt(void);

/* Send one user message and work until the model is done. */
int agent_run(agent_t *ag, const char *user_text);

/*
 * Use another model from the next request on. Only at the start of a
 * conversation: returns -1 if it has messages, -2 if out of memory (the
 * model is then unchanged), else 0.
 */
int agent_set_model(agent_t *ag, const char *model);

/*
 * Use another effort level from the next request on, at any time. Returns
 * 0, or -1 if out of memory (the level is then unchanged).
 */
int agent_set_effort(agent_t *ag, const char *effort);

/* 1 if the current model takes an effort level (it is sent), else 0. */
int agent_takes_effort(const agent_t *ag);

/* Forget the transcript, for a new conversation (keeps settings). */
void agent_reset(agent_t *ag);

void agent_cleanup(agent_t *ag);

const char *agent_error(const agent_t *ag);

#endif /* AGENT_H */
