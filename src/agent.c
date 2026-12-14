/*
 * agent.c - The agent loop: send the transcript, run the tools, repeat
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "agent.h"
#include "api.h"
#include "markdown.h"
#include "spinner.h"
#include "term.h"
#include "tool_display.h"
#include "util.h"
#include "strpack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/utsname.h>

/*
 * Model lists, one entry per model id without its "claude-" prefix, after a
 * digit of flags: 1 accepts server-side fallback after a refusal (beta),
 * 2 accepts server-side compaction at a token threshold (beta), 4 rejects
 * output_config.effort (a prefix; every newer model takes it).
 */
#define M_FALLBACK  1
#define M_COMPACT   2
#define M_NO_EFFORT 4
static const char MODEL_FLAGS[] =
    "3opus-5-5\0" "3fable-5-2\0" "3mythos-5-2\0" "3fable-5-1\0" "3mythos-5-1\0"
    "3opus-5\0" "3sonnet-5-5\0" "2fable-5\0" "2mythos-5\0" "2sonnet-5\0"
    "2haiku-5-5\0" "2opus-4-8\0" "2opus-4-7\0" "2opus-4-6\0" "2sonnet-4-6\0"
    "43\0" "4haiku-4-5\0" "4sonnet-4-5\0" "4opus-4-1\0" "4opus-4-0\0"
    "4sonnet-4-0\0" "4opus-4-2\0" "4sonnet-4-2\0";
#define FALLBACK_BETA "server-side-fallback-2026-07-01"
#define COMPACT_BETA "compact-2026-01-12"

/* 1 if model is on the list for flag. */
static int model_is(const char *model, int flag)
{
    const char *e;
    size_t n;

    if (strncmp(model, "claude-", 7) != 0) return 0;
    model += 7;
    for (e = MODEL_FLAGS; *e != '\0'; e += n + 2) {
        n = strlen(e + 1);
        if (((*e - '0') & flag)
            && (flag == M_NO_EFFORT ? strncmp(model, e + 1, n) : strcmp(model, e + 1)) == 0) {
            return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* System prompt                                                       */
/* ------------------------------------------------------------------ */


static char *build_system_prompt(void)
{
    struct utsname u;
    char cwd[1024];
    char os[512];
    char mac[64];
    char date[32];
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    char *p;
    const char *fmt;
    int major;

    strcpy(os, "unknown");
    mac[0] = '\0';
    if (uname(&u) == 0) {
        /* "Mac OS X 10.4" from a Darwin release like "8.11.1". */
        major = atoi(u.release);
        if (strcmp(u.sysname, "Darwin") != 0 || major < 1) {
            ;
        } else if (major >= 20) {
            sprintf(mac, "macOS %d", major >= 25 ? major + 1 : major - 9);
        } else if (major >= 6) {
            sprintf(mac, "Mac OS X 10.%d", major - 4);   /* 6 -> 10.2 */
        } else {
            strcpy(mac, "Mac OS X 10.0/10.1");
        }
        snprintf(os, sizeof(os), "%s%s%.63s %.63s (%.63s)", mac, mac[0] ? ", " : "",
                 u.sysname, u.release, u.machine);
    }
    if (getcwd(cwd, sizeof(cwd)) == NULL) strcpy(cwd, "(unknown)");
    date[0] = '\0';
    if (tm != NULL) strftime(date, sizeof(date), "%Y-%m-%d", tm);
    fmt = str_get(S_PROMPT);
    p = (char *)malloc(strlen(fmt) + strlen(os) + strlen(cwd) + strlen(date));
    if (p != NULL) sprintf(p, fmt, os, cwd, date);
    return p;
}

/* ------------------------------------------------------------------ */
/* Transcript                                                          */
/* ------------------------------------------------------------------ */

static int set_error(agent_t *ag, const char *msg)
{
    util_strncpy_safe(ag->error, msg, sizeof(ag->error));
    return AGENT_ERR;
}

/*
 * The transcript is an append-only list of serialised messages: each one
 * is printed once, when it is appended, and every request is written as
 * prefix + messages + suffix pieces. It is never re-serialised.
 */
static int transcript_append(transcript_t *t, const cJSON *msg, int is_user)
{
    char *json;
    transcript_msg_t *m;

    if (t->n == t->cap) {
        int cap = t->cap ? t->cap * 2 : 32;
        m = (transcript_msg_t *)realloc(t->msgs, sizeof(transcript_msg_t) * cap);
        if (m == NULL) return -1;
        t->msgs = m;
        t->cap = cap;
    }
    json = cJSON_PrintUnformatted(msg);
    if (json == NULL) return -1;
    m = &t->msgs[t->n++];
    m->json = json;
    m->len = strlen(json);
    m->is_user = is_user;
    return 0;
}

/* Append msg, then delete it (whether or not the append worked). */
static int transcript_append_and_free(agent_t *ag, cJSON *msg, int is_user)
{
    int rc = transcript_append(&ag->transcript, msg, is_user);
    cJSON_Delete(msg);
    return rc != 0 ? set_error(ag, "Out of memory") : AGENT_OK;
}

static int transcript_last_is_user(const transcript_t *t)
{
    return t->n > 0 && t->msgs[t->n - 1].is_user;
}

static void transcript_truncate(transcript_t *t, int keep)
{
    while (t->n > keep) {
        free(t->msgs[--t->n].json);
    }
    if (t->compact_from >= t->n) {
        t->compact_from = 0;    /* rolled back; any older block is ahead of it */
    }
}

/* 1 if block b has this "type". */
static int is_type(const cJSON *b, const char *type)
{
    const char *t = json_str(b, "type");
    return t != NULL && strcmp(t, type) == 0;
}

/* 1 if content holds a block of this type (for "compaction": with a summary). */
static int has_block(const cJSON *content, const char *type)
{
    const cJSON *b;
    cJSON_ArrayForEach(b, content) {
        if (is_type(b, type) && (type[0] == 't' || json_str(b, "content") != NULL)) {
            return 1;
        }
    }
    return 0;
}

/* {"role":role,"content":[]}; *content is set to the array. */
static cJSON *new_message(const char *role, cJSON **content)
{
    cJSON *msg = cJSON_CreateObject();
    cJSON_AddStringToObject(msg, "role", role);
    *content = cJSON_AddArrayToObject(msg, "content");
    return msg;
}

/* The id of a tool_use block, or NULL if b is not one. */
static const char *tool_use_id(const cJSON *b)
{
    return is_type(b, "tool_use") ? json_str(b, "id") : NULL;
}

static cJSON *add_block(cJSON *content, const char *type)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddStringToObject(b, "type", type);
    cJSON_AddItemToArray(content, b);
    return b;
}

static void add_text_block(cJSON *content, const char *text)
{
    cJSON_AddStringToObject(add_block(content, "text"), "text", text);
}

static void add_tool_result(cJSON *content, const char *id, const char *text, int is_error)
{
    cJSON *b = add_block(content, "tool_result");
    cJSON_AddStringToObject(b, "tool_use_id", id);
    cJSON_AddStringToObject(b, "content", text);
    if (is_error) cJSON_AddBoolToObject(b, "is_error", 1);
}

/* ------------------------------------------------------------------ */
/* One API call                                                        */
/* ------------------------------------------------------------------ */

/* Print the fixed parts of every request once. */
static int build_frame(agent_t *ag)
{
    const config_t *c = ag->config;
    cJSON *o;
    cJSON *tools;
    cJSON *t;
    char *p;
    char *q;
    size_t n;
    char suffix[256];
    static const char MSGS[] = ",\"messages\":[";

    tools = registry_tools_json();
    o = cJSON_CreateObject();
    if (tools == NULL || o == NULL) {
        cJSON_Delete(tools);
        cJSON_Delete(o);
        return -1;
    }
    /* Streamed tool input arrives as it is written; each tool checks its own
     * arguments and a cut-off input is never run (see agent_run). */
    if (c->stream) {
        cJSON_ArrayForEach(t, tools) cJSON_AddTrueToObject(t, "eager_input_streaming");
    }
    cJSON_AddStringToObject(o, "model", c->model);
    cJSON_AddNumberToObject(o, "max_tokens", c->max_tokens);
    if (c->effort[0] != '\0' && !model_is(c->model, M_NO_EFFORT)) {
        cJSON_AddStringToObject(cJSON_AddObjectToObject(o, "output_config"), "effort",
                                c->effort);
    }
    cJSON_AddStringToObject(o, "system", ag->system_prompt);
    cJSON_AddItemToObject(o, "tools", tools);
    p = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if (p == NULL) return -1;
    n = strlen(p) - 1;                          /* ends with '}' */
    q = (char *)realloc(p, n + sizeof(MSGS));
    if (q == NULL) {
        free(p);
        return -1;
    }
    ag->req_prefix = q;
    memcpy(ag->req_prefix + n, MSGS, sizeof(MSGS));
    ag->req_prefix_len = n + sizeof(MSGS) - 1;

    ag->beta[0] = '\0';
    n = sprintf(suffix, "],\"cache_control\":{\"type\":\"ephemeral\"}%s",
                c->stream ? ",\"stream\":true" : "");
    if (c->fallbacks && model_is(c->model, M_FALLBACK)) {
        n += sprintf(suffix + n, ",\"fallbacks\":\"default\"");
        strcpy(ag->beta, FALLBACK_BETA);
    }
    if (c->compact_at > 0 && model_is(c->model, M_COMPACT)) {
        n += sprintf(suffix + n, ",\"context_management\":{\"edits\":[{\"type\":"
                     "\"compact_20260112\",\"trigger\":{\"type\":\"input_tokens\","
                     "\"value\":%ld}}]}", c->compact_at);
        sprintf(ag->beta + strlen(ag->beta), "%s" COMPACT_BETA, ag->beta[0] ? "," : "");
    }
    strcpy(suffix + n, "}");
    ag->req_suffix = util_strdup(suffix);
    ag->req_suffix_len = n + 1;
    return ag->req_suffix != NULL ? 0 : -1;
}

/* Streaming display: text deltas go to the Markdown stream as they come. */
static void on_stream_block_start(void *ctx, int index, const char *type)
{
    (void)ctx;
    (void)index;
    if (strcmp(type, "tool_use") == 0) {
        /* Tool input can take a while to stream (e.g. a whole file). */
        spinner_start("Preparing tool call");
    } else if (strcmp(type, "compaction") == 0) {
        spinner_start("Compacting context");
    }
}

static void on_stream_text(void *ctx, int index, const char *text, size_t len)
{
    (void)ctx;
    (void)index;
    /* The spinner stays up until the first line is shown (markdown.c). */
    if (!md_stream_active()) {
        tool_display_text();
        md_stream_begin();
    }
    md_stream_feed(text, len);
}

static void on_stream_block_stop(void *ctx, int index, const char *type)
{
    (void)ctx;
    (void)index;
    (void)type;
    md_stream_end();
}

/*
 * Send the transcript. On success *response is the message and *flags
 * holds API_F_* for this call (text already shown, unparseable tool input).
 */
static int call_api(agent_t *ag, cJSON **response, int *flags)
{
    const transcript_t *t = &ag->transcript;
    http_piece_t *pieces;
    ms_callbacks_t cb;
    int np = 1;
    int i;
    unsigned long total = ag->req_prefix_len + ag->req_suffix_len;
    int rc;

    /* prefix, messages from the last compaction on, separated by ",", suffix */
    pieces = (http_piece_t *)malloc(sizeof(http_piece_t) * (2 * t->n + 2));
    if (pieces == NULL) {
        return set_error(ag, "Out of memory building the request");
    }
    pieces[0].data = ag->req_prefix;
    pieces[0].len = ag->req_prefix_len;
    for (i = t->compact_from; i < t->n; i++) {
        if (i > t->compact_from) {
            pieces[np].data = ",";
            total += pieces[np++].len = 1;
        }
        pieces[np].data = t->msgs[i].json;
        total += pieces[np++].len = t->msgs[i].len;
    }
    pieces[np].data = ag->req_suffix;
    pieces[np++].len = ag->req_suffix_len;

    if (ag->config->debug) {
        fprintf(stderr, "[debug] request: %lu bytes, %d messages\n",
                total, t->n - t->compact_from);
    }

    memset(&cb, 0, sizeof(cb));
    cb.on_block_start = on_stream_block_start;
    cb.on_text = on_stream_text;
    cb.on_block_stop = on_stream_block_stop;
    rc = api_messages(pieces, np, ag->beta[0] ? ag->beta : NULL, &cb, response, flags,
                      ag->error, sizeof(ag->error));
    free(pieces);
    if (md_stream_active()) {
        md_stream_end();            /* cut off mid-text */
    }
    if (rc == API_INTERRUPTED) return AGENT_INTERRUPTED;
    if (rc != API_OK) return AGENT_ERR;
    if (!cJSON_IsArray(cJSON_GetObjectItem(*response, "content"))) {
        cJSON_Delete(*response);
        return set_error(ag, "The API returned a response that could not be parsed");
    }
    return AGENT_OK;
}

static void note_usage(agent_t *ag, const cJSON *resp)
{
    const cJSON *u = cJSON_GetObjectItem(resp, "usage");
    const char *model = json_str(resp, "model");
    const cJSON *e = cJSON_IsObject(u) ? cJSON_GetObjectItem(u, "iterations") : NULL;
    long in = json_long(u, "input_tokens", 0);
    long out = json_long(u, "output_tokens", 0);
    long cr = json_long(u, "cache_read_input_tokens", 0);
    long cw = json_long(u, "cache_creation_input_tokens", 0);
    long n;

    /*
     * With compaction, usage.iterations lists the summarising pass too; the
     * top-level counts leave it out. Bill-accurate totals sum the iterations.
     */
    if (cJSON_IsArray(e)) {
        cJSON_ArrayForEach(e, e) {
            if (is_type(e, "compaction")) {
                in += n = json_long(e, "input_tokens", 0);
                out += json_long(e, "output_tokens", 0);
                printf("%s[context compacted: %ld input tokens summarised]%s\n",
                       term_c(C_DIM), n, term_c(C_RESET));
            }
        }
    }
    ag->usage_in += in + cr + cw;
    ag->usage_out += out;
    ag->usage_cache_read += cr;
    if (ag->config->debug) {
        fprintf(stderr, "[debug] usage: in=%ld cache_read=%ld cache_write=%ld out=%ld\n",
                in, cr, cw, out);
    }
    /* Tell the user when a fallback model answered. */
    if (model != NULL && strncmp(model, ag->config->model, strlen(ag->config->model)) != 0) {
        printf("%s[answered by %s (server-side fallback)]%s\n", term_c(C_DIM), model,
               term_c(C_RESET));
    }
}

/* ------------------------------------------------------------------ */
/* Tools                                                               */
/* ------------------------------------------------------------------ */

/*
 * Run every tool_use block in content (why == NULL), or answer each with
 * the error why, running none: the API needs one tool_result per tool_use.
 * Returns a new user message. *stop is set when the user pressed Ctrl-C:
 * the remaining tools are not run, and the loop should stop.
 */
static cJSON *run_tools(agent_t *ag, const cJSON *content, const char *why, int *stop,
                        int *ran)
{
    cJSON *results;
    cJSON *msg = new_message("user", &results);
    const cJSON *block;

    cJSON_ArrayForEach(block, content) {
        const char *id = tool_use_id(block);
        const char *name = json_str(block, "name");
        const cJSON *input = cJSON_GetObjectItem(block, "input");
        const tool_t *tool;
        tool_result_t res;
        double t0;

        if (id == NULL) continue;
        if (why != NULL) {
            add_tool_result(results, id, why, 1);
            continue;
        }
        if (name == NULL) name = "";

        if (*stop || util_interrupted()) {
            *stop = 1;
            add_tool_result(results, id, "Not run: the user interrupted.", 1);
            continue;
        }

        tool = registry_find(name);
        tool_display_start(name, input, tool != NULL && (tool->flags & TOOL_INTERACTIVE));
        t0 = util_now_ms();
        registry_execute(name, input, ag->config, &res);
        *ran = 1;
        tool_display_end(name, input, &res, (util_now_ms() - t0) / 1000.0);
        if (ag->config->debug) {
            fprintf(stderr, "[debug] %s result: %lu bytes\n", name,
                    (unsigned long)strlen(res.text));
        }
        add_tool_result(results, id, res.text, res.is_error);
        tool_result_free(&res);
        if (util_interrupted()) *stop = 1;
    }
    return msg;
}

static void print_text_blocks(const cJSON *content)
{
    const cJSON *b;
    cJSON_ArrayForEach(b, content) {
        const char *text = json_str(b, "text");
        if (is_type(b, "text") && text != NULL && *text != '\0') {
            tool_display_text();
            md_print(text);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Public                                                              */
/* ------------------------------------------------------------------ */

int agent_init(agent_t *ag, config_t *config)
{
    memset(ag, 0, sizeof(*ag));
    ag->config = config;
    ag->system_prompt = build_system_prompt();
    if (ag->system_prompt == NULL || build_frame(ag) != 0) {
        agent_cleanup(ag);
        return -1;
    }
    return 0;
}

/*
 * Set a config string (model or effort) and rebuild the request frame. Out
 * of memory: back to the old value (its frame is smaller or equal); -1.
 */
static int set_and_rebuild(agent_t *ag, char *field, size_t size, const char *value)
{
    char old[MAX_MODEL_LEN];
    int rc = 0;

    util_strncpy_safe(old, field, sizeof(old));
    for (;;) {
        util_strncpy_safe(field, value, size);
        free(ag->req_prefix);
        free(ag->req_suffix);
        ag->req_prefix = ag->req_suffix = NULL;
        ag->req_prefix_len = ag->req_suffix_len = 0;
        if (build_frame(ag) == 0 || rc != 0) return rc;
        rc = -1;
        value = old;
    }
}

int agent_set_model(agent_t *ag, const char *model)
{
    if (ag->transcript.n > 0) return -1;
    return set_and_rebuild(ag, ag->config->model, sizeof(ag->config->model), model) * 2;
}

int agent_set_effort(agent_t *ag, const char *effort)
{
    return set_and_rebuild(ag, ag->config->effort, sizeof(ag->config->effort), effort);
}

int agent_takes_effort(const agent_t *ag)
{
    return !model_is(ag->config->model, M_NO_EFFORT);
}

void agent_reset(agent_t *ag)
{
    transcript_truncate(&ag->transcript, 0);    /* also resets compact_from */
    free(ag->transcript.undo_json);
    ag->transcript.undo_json = NULL;
}

void agent_cleanup(agent_t *ag)
{
    agent_reset(ag);
    free(ag->transcript.msgs);
    free(ag->req_prefix);
    free(ag->req_suffix);
    free(ag->system_prompt);
    ag->transcript.msgs = NULL;
    ag->transcript.cap = 0;
    ag->req_prefix = ag->req_suffix = ag->system_prompt = NULL;
}

const char *agent_error(const agent_t *ag)
{
    return ag->error[0] ? ag->error : "Unknown error";
}

/*
 * Start a turn: add the user's text to the transcript. If the previous
 * turn ended on tool results that were never sent (declined, interrupted),
 * the text joins that user message, since the API requires user/assistant
 * alternation; the message it replaced is kept in undo_json.
 */
static int turn_begin(agent_t *ag, const char *user_text)
{
    transcript_t *t = &ag->transcript;
    transcript_msg_t *m;
    cJSON *msg;
    cJSON *content;
    char *json = NULL;

    if (!transcript_last_is_user(t)) {
        msg = new_message("user", &content);
        add_text_block(content, user_text);
        return transcript_append_and_free(ag, msg, 1);
    }
    /* Rare: re-parse the last message, add the text, print it again. */
    m = &t->msgs[t->n - 1];
    msg = cJSON_Parse(m->json);
    content = cJSON_GetObjectItem(msg, "content");
    if (cJSON_IsArray(content)) {
        add_text_block(content, user_text);
        json = cJSON_PrintUnformatted(msg);
    }
    cJSON_Delete(msg);
    if (json == NULL) return set_error(ag, "Out of memory");
    t->undo_json = m->json;
    m->json = json;
    m->len = strlen(json);
    return AGENT_OK;
}

int agent_run(agent_t *ag, const char *user_text)
{
    transcript_t *t = &ag->transcript;
    transcript_msg_t *m;
    cJSON *resp;
    cJSON *content;
    cJSON *msg;
    const char *s;
    char stop_reason[32];
    int mark;
    int tools_ran = 0;
    int iter;
    int rc;
    int flags;
    int stop;
    int n;

    ag->error[0] = '\0';
    util_clear_interrupt();
    /*
     * The API ignores everything before a compaction block, so free it. Done
     * between turns only, where no rollback can reach back past it.
     */
    if ((n = t->compact_from) > 0) {
        for (iter = 0; iter < n; iter++) free(t->msgs[iter].json);
        memmove(t->msgs, t->msgs + n, sizeof(transcript_msg_t) * (t->n - n));
        t->n -= n;
        t->compact_from = 0;
    }
    mark = t->n;                /* where the turn starts, for the rollback */
    free(t->undo_json);
    t->undo_json = NULL;
    if (turn_begin(ag, user_text) != AGENT_OK) {
        return AGENT_ERR;
    }
    tool_display_reset();       /* the user's message is above */

    for (iter = 0; iter < ag->config->max_iterations; iter++) {
        /* The first one a blank line below the user's message */
        if (iter == 0) spinner_start_below(NULL);
        else spinner_start(NULL);
        rc = call_api(ag, &resp, &flags);
        spinner_stop();
        if (rc != AGENT_OK) {
            goto fail;
        }
        note_usage(ag, resp);
        /* Copy: resp is freed below. */
        s = json_str(resp, "stop_reason");
        util_strncpy_safe(stop_reason, s ? s : "", sizeof(stop_reason));

        rc = AGENT_ERR;
        if (strcmp(stop_reason, "refusal") == 0) {
            /* Never run tools from a refused turn, and keep it out of the transcript. */
            s = json_str(cJSON_GetObjectItem(resp, "stop_details"), "category");
            if (!(flags & API_F_SHOWN)) print_text_blocks(cJSON_GetObjectItem(resp, "content"));
            if (s != NULL && s[0] != '\0' && strlen(s) < 40
                && strspn(s, "abcdefghijklmnopqrstuvwxyz_") == strlen(s)) {
                snprintf(ag->error, sizeof(ag->error), "The model declined to continue "
                         "with this request (safety category: %s).", s);
            } else {
                set_error(ag, "The model declined to continue with this request.");
            }
            cJSON_Delete(resp);
            goto fail;
        }

        /* Keep the assistant message exactly as returned (printed once). */
        content = cJSON_DetachItemFromObject(resp, "content");
        cJSON_Delete(resp);
        msg = cJSON_CreateObject();
        cJSON_AddStringToObject(msg, "role", "assistant");
        cJSON_AddItemToObject(msg, "content", content);
        n = transcript_append(t, msg, 0);
        cJSON_DetachItemViaPointer(msg, content);
        cJSON_Delete(msg);
        if (n != 0) {
            cJSON_Delete(content);
            set_error(ag, "Out of memory");
            goto fail;
        }
        if (has_block(content, "compaction")) {
            t->compact_from = t->n - 1;     /* later requests start here */
        }
        if (!(flags & API_F_SHOWN)) print_text_blocks(content);

        stop = 0;
        msg = NULL;
        if (strcmp(stop_reason, "pause_turn") == 0) {
            /* the server paused a long turn; send it back to resume */
        } else if (!has_block(content, "tool_use")) {
            if (strcmp(stop_reason, "max_tokens") == 0) {
                printf("%s[response cut off: max_tokens (%d) reached; "
                       "set CODEOSX_MAX_TOKENS to raise it]%s\n",
                       term_c(C_YELLOW), ag->config->max_tokens, term_c(C_RESET));
            }
            cJSON_Delete(content);
            return AGENT_OK;    /* end_turn, stop_sequence, ... */
        } else if (strcmp(stop_reason, "max_tokens") == 0 || (flags & API_F_BAD_INPUT)) {
            /* The last tool call may be incomplete: answer all without running. */
            msg = run_tools(ag, content,
                "Not run: your response hit max_tokens, so this call may be "
                "incomplete. Retry with smaller steps (e.g. shorter file "
                "content, several edits).", &stop, &tools_ran);
            stop = -1;
        } else {
            msg = run_tools(ag, content, NULL, &stop, &tools_ran);
        }
        cJSON_Delete(content);
        if (msg != NULL && transcript_append_and_free(ag, msg, 1) != 0) {
            goto fail;
        }
        if (stop < 0) {
            printf("%s[response cut off at max_tokens; asking the model to retry "
                   "in smaller steps]%s\n", term_c(C_YELLOW), term_c(C_RESET));
            tool_display_reset();
        } else if (stop) {
            /* Results stay in the transcript; the next message is merged into them. */
            return util_interrupted() ? AGENT_INTERRUPTED : AGENT_OK;
        }
    }

    snprintf(ag->error, sizeof(ag->error),
             "Stopped after %d rounds of tool use (CODEOSX_MAX_ITERATIONS). "
             "Send a message to continue.", ag->config->max_iterations);
    return AGENT_ERR;

fail:
    /*
     * Nothing ran: forget the whole turn, so the next attempt starts clean.
     * Something ran: the transcript must keep those results; if it ends on
     * an assistant message, drop it (it may hold unanswered tool calls).
     */
    if (!tools_ran) {
        transcript_truncate(t, mark);
        if (t->undo_json != NULL) {
            m = &t->msgs[t->n - 1];
            free(m->json);
            m->json = t->undo_json;
            m->len = strlen(m->json);
            t->undo_json = NULL;
        }
    } else if (t->n > 0 && !transcript_last_is_user(t)) {
        transcript_truncate(t, t->n - 1);
    }
    if (rc == AGENT_INTERRUPTED) {
        set_error(ag, "Interrupted");
    }
    return rc;
}
