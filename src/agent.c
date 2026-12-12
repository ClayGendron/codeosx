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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/utsname.h>

/* Models that accept server-side fallback after a refusal (beta). */
static const char *FALLBACK_MODELS[] = {
    "claude-opus-5-5", "claude-fable-5-2", "claude-mythos-5-2", "claude-fable-5-1",
    "claude-mythos-5-1", "claude-opus-5", "claude-sonnet-5-5", NULL
};
#define FALLBACK_BETA "server-side-fallback-2026-07-01"

/* Models that accept server-side compaction at a token threshold (beta). */
static const char *COMPACT_MODELS[] = {
    "claude-opus-5-5", "claude-opus-5", "claude-fable-5-2", "claude-fable-5-1",
    "claude-fable-5", "claude-mythos-5-2", "claude-mythos-5-1", "claude-mythos-5",
    "claude-sonnet-5-5", "claude-sonnet-5", "claude-haiku-5-5",
    "claude-opus-4-8", "claude-opus-4-7", "claude-opus-4-6", "claude-sonnet-4-6", NULL
};
#define COMPACT_BETA "compact-2026-01-12"

/* Models that reject output_config.effort (prefixes; every newer model takes it). */
static const char *NO_EFFORT_MODELS[] = {
    "claude-3", "claude-haiku-4-5", "claude-sonnet-4-5", "claude-opus-4-1",
    "claude-opus-4-0", "claude-sonnet-4-0", "claude-opus-4-2", "claude-sonnet-4-2", NULL
};

/* ------------------------------------------------------------------ */
/* System prompt                                                       */
/* ------------------------------------------------------------------ */

/* "Mac OS X 10.4" from a Darwin release like "8.11.1". */
static void macos_name(const char *release, char *out, size_t size)
{
    int major = atoi(release);
    if (major >= 25) {
        snprintf(out, size, "macOS %d", major + 1);        /* 25 -> 26 */
    } else if (major >= 20) {
        snprintf(out, size, "macOS %d", major - 9);        /* 20 -> 11 */
    } else if (major >= 6) {
        snprintf(out, size, "Mac OS X 10.%d", major - 4);  /* 6 -> 10.2 */
    } else if (major >= 1) {
        snprintf(out, size, "Mac OS X 10.0/10.1");
    } else {
        out[0] = '\0';
    }
}

static char *build_system_prompt(void)
{
    struct utsname u;
    char cwd[1024];
    char os[512];
    char mac[64];
    char date[32];
    time_t now;
    struct tm *tm;
    strbuf_t sb;

    os[0] = '\0';
    mac[0] = '\0';
    if (uname(&u) == 0) {
        if (strcmp(u.sysname, "Darwin") == 0) {
            macos_name(u.release, mac, sizeof(mac));
        }
        snprintf(os, sizeof(os), "%s%s%s %s (%s)", mac, mac[0] ? ", " : "",
                 u.sysname, u.release, u.machine);
    }
    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        util_strncpy_safe(cwd, "(unknown)", sizeof(cwd));
    }
    now = time(NULL);
    tm = localtime(&now);
    date[0] = '\0';
    if (tm != NULL) strftime(date, sizeof(date), "%Y-%m-%d", tm);

    strbuf_init(&sb);
    strbuf_appends(&sb,
        "You are CodeOSX, a coding agent in a terminal on the user's computer. "
        "You help with software tasks by reading and editing files and running "
        "shell commands.\n\n"
        "Environment:\n");
    strbuf_appendf(&sb, "- OS: %s\n", os[0] ? os : "unknown");
    strbuf_appends(&sb, "- Working directory: ");
    strbuf_appends(&sb, cwd);
    strbuf_appendf(&sb, "\n- Date: %s\n\n", date);
    strbuf_appends(&sb,
        "Guidelines:\n"
        "- Read a file before you edit or overwrite it. Use edit_file for changes "
        "and write_file for new files.\n"
        "- Use bash to search (grep -rn, find), build and test. The machine may be "
        "an old Mac OS X with BSD tools and old compilers: prefer portable flags "
        "and check what is installed before relying on it.\n"
        "- Work in the working directory unless the user says otherwise. Do not run "
        "destructive commands (rm -rf, git reset --hard, overwriting data) unless "
        "the user asked for them.\n"
        "- Use ask_user only for decisions that are genuinely the user's; "
        "otherwise make a sensible choice and say what you chose.\n"
        "- Keep answers short; the terminal renders basic Markdown. When you are "
        "done, say what you changed and how you checked it.\n");
    return strbuf_detach(&sb);
}

/* ------------------------------------------------------------------ */
/* Transcript                                                          */
/* ------------------------------------------------------------------ */

/*
 * The transcript is an append-only list of serialised messages: each one
 * is printed once, when it is appended, and every request is written as
 * prefix + messages + suffix pieces. It is never re-serialised.
 */
static int transcript_append(transcript_t *t, const cJSON *msg, int is_user)
{
    char *json;

    if (t->n == t->cap) {
        int cap = t->cap ? t->cap * 2 : 32;
        transcript_msg_t *p = (transcript_msg_t *)realloc(t->msgs,
                                                          sizeof(transcript_msg_t) * cap);
        if (p == NULL) return -1;
        t->msgs = p;
        t->cap = cap;
    }
    json = cJSON_PrintUnformatted(msg);
    if (json == NULL) return -1;
    t->msgs[t->n].json = json;
    t->msgs[t->n].len = strlen(json);
    t->msgs[t->n].is_user = is_user;
    t->n++;
    return 0;
}

/* Append msg, then delete it (whether or not the append worked). */
static int transcript_append_and_free(agent_t *ag, cJSON *msg, int is_user)
{
    int rc = transcript_append(&ag->transcript, msg, is_user);
    cJSON_Delete(msg);
    if (rc != 0) {
        util_strncpy_safe(ag->error, "Out of memory", sizeof(ag->error));
    }
    return rc;
}

static int transcript_last_is_user(const transcript_t *t)
{
    return t->n > 0 && t->msgs[t->n - 1].is_user;
}

static void transcript_truncate(transcript_t *t, int keep)
{
    while (t->n > keep) {
        t->n--;
        free(t->msgs[t->n].json);
        t->msgs[t->n].json = NULL;
    }
    if (t->compact_from >= t->n) {
        t->compact_from = 0;    /* rolled back; any older block is ahead of it */
    }
}

/*
 * The API ignores everything before a compaction block, so free it. Done
 * between turns only, where no rollback can reach back past it.
 */
static void transcript_drop_compacted(transcript_t *t)
{
    int i;
    int n = t->compact_from;

    if (n <= 0) return;
    for (i = 0; i < n; i++) free(t->msgs[i].json);
    memmove(t->msgs, t->msgs + n, sizeof(transcript_msg_t) * (t->n - n));
    t->n -= n;
    t->compact_from = 0;
}

/* 1 if block b has this "type". */
static int is_type(const cJSON *b, const char *type)
{
    const char *t = json_str(b, "type");
    return t != NULL && strcmp(t, type) == 0;
}

/* 1 if content holds a compaction block with a summary. */
static int has_compaction(const cJSON *content)
{
    const cJSON *b;
    cJSON_ArrayForEach(b, content) {
        if (is_type(b, "compaction") && cJSON_IsString(cJSON_GetObjectItem(b, "content"))) {
            return 1;
        }
    }
    return 0;
}

/* {"role":"user","content":[]}; *content is set to the array. */
static cJSON *user_message(cJSON **content)
{
    cJSON *msg = cJSON_CreateObject();
    cJSON_AddStringToObject(msg, "role", "user");
    *content = cJSON_AddArrayToObject(msg, "content");
    return msg;
}

/* The id of a tool_use block, or NULL if b is not one. */
static const char *tool_use_id(const cJSON *b)
{
    return is_type(b, "tool_use") ? json_str(b, "id") : NULL;
}

static cJSON *text_block(const char *text)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddStringToObject(b, "type", "text");
    cJSON_AddStringToObject(b, "text", text);
    return b;
}

static cJSON *tool_result_block(const char *id, const char *text, int is_error)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddStringToObject(b, "type", "tool_result");
    cJSON_AddStringToObject(b, "tool_use_id", id);
    cJSON_AddStringToObject(b, "content", text);
    if (is_error) cJSON_AddBoolToObject(b, "is_error", 1);
    return b;
}

static int model_in(const char *model, const char *const *list)
{
    int i;
    for (i = 0; list[i] != NULL; i++) {
        if (strcmp(model, list[i]) == 0) return 1;
    }
    return 0;
}

static int model_prefixed(const char *model, const char *const *list)
{
    int i;
    for (i = 0; list[i] != NULL; i++) {
        if (strncmp(model, list[i], strlen(list[i])) == 0) return 1;
    }
    return 0;
}

static void add_beta(agent_t *ag, const char *name)
{
    if (ag->beta[0] != '\0') strcat(ag->beta, ",");
    strcat(ag->beta, name);
}

/* ------------------------------------------------------------------ */
/* One API call                                                        */
/* ------------------------------------------------------------------ */

/* Print the fixed parts of every request once. */
static int build_frame(agent_t *ag)
{
    cJSON *o;
    cJSON *tools;
    char *p;
    size_t n;
    static const char MSGS[] = ",\"messages\":[";
    static const char SUFFIX[] = "],\"cache_control\":{\"type\":\"ephemeral\"}";
    static const char FALLBACK[] = ",\"fallbacks\":\"default\"";
    static const char STREAM[] = ",\"stream\":true";
    char compact[160];

    tools = registry_tools_json();
    o = cJSON_CreateObject();
    if (tools == NULL || o == NULL) {
        cJSON_Delete(tools);
        cJSON_Delete(o);
        return -1;
    }
    /* Streamed tool input arrives as it is written; each tool checks its own
     * arguments and a cut-off input is never run (see agent_run). */
    if (ag->config->stream) {
        cJSON *t;
        cJSON_ArrayForEach(t, tools) cJSON_AddTrueToObject(t, "eager_input_streaming");
    }
    cJSON_AddStringToObject(o, "model", ag->config->model);
    cJSON_AddNumberToObject(o, "max_tokens", ag->config->max_tokens);
    if (ag->config->effort[0] != '\0'
        && !model_prefixed(ag->config->model, NO_EFFORT_MODELS)) {
        cJSON *oc = cJSON_AddObjectToObject(o, "output_config");
        if (oc != NULL) cJSON_AddStringToObject(oc, "effort", ag->config->effort);
    }
    cJSON_AddStringToObject(o, "system", ag->system_prompt);
    cJSON_AddItemToObject(o, "tools", tools);
    p = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if (p == NULL) return -1;
    n = strlen(p);                              /* ends with '}' */
    ag->req_prefix = (char *)malloc(n - 1 + sizeof(MSGS));
    if (ag->req_prefix == NULL) {
        free(p);
        return -1;
    }
    memcpy(ag->req_prefix, p, n - 1);
    free(p);
    memcpy(ag->req_prefix + n - 1, MSGS, sizeof(MSGS));
    ag->req_prefix_len = n - 1 + sizeof(MSGS) - 1;

    compact[0] = '\0';
    if (ag->config->compact_at > 0 && model_in(ag->config->model, COMPACT_MODELS)) {
        sprintf(compact, ",\"context_management\":{\"edits\":[{\"type\":"
                "\"compact_20260112\",\"trigger\":{\"type\":\"input_tokens\","
                "\"value\":%ld}}]}", ag->config->compact_at);
    }
    ag->beta[0] = '\0';
    ag->req_suffix = (char *)malloc(sizeof(SUFFIX) + sizeof(FALLBACK) + sizeof(STREAM)
                                    + strlen(compact) + 1);
    if (ag->req_suffix == NULL) return -1;
    strcpy(ag->req_suffix, SUFFIX);
    if (ag->config->stream) {
        strcat(ag->req_suffix, STREAM);
    }
    if (ag->config->fallbacks && model_in(ag->config->model, FALLBACK_MODELS)) {
        strcat(ag->req_suffix, FALLBACK);
        add_beta(ag, FALLBACK_BETA);
    }
    if (compact[0] != '\0') {
        strcat(ag->req_suffix, compact);
        add_beta(ag, COMPACT_BETA);
    }
    strcat(ag->req_suffix, "}");
    ag->req_suffix_len = strlen(ag->req_suffix);
    return 0;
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
    if (!md_stream_active()) {
        spinner_stop();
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
    int np;
    int i;
    unsigned long total;
    int rc;

    *response = NULL;
    *flags = 0;
    /* prefix, messages from the last compaction on, separated by ",", suffix */
    pieces = (http_piece_t *)malloc(sizeof(http_piece_t) * (2 * t->n + 2));
    if (pieces == NULL) {
        util_strncpy_safe(ag->error, "Out of memory building the request",
                          sizeof(ag->error));
        return AGENT_ERR;
    }
    np = 0;
    pieces[np].data = ag->req_prefix;
    pieces[np++].len = ag->req_prefix_len;
    for (i = t->compact_from; i < t->n; i++) {
        if (i > t->compact_from) {
            pieces[np].data = ",";
            pieces[np++].len = 1;
        }
        pieces[np].data = t->msgs[i].json;
        pieces[np++].len = t->msgs[i].len;
    }
    pieces[np].data = ag->req_suffix;
    pieces[np++].len = ag->req_suffix_len;

    if (ag->config->debug) {
        total = 0;
        for (i = 0; i < np; i++) total += (unsigned long)pieces[i].len;
        fprintf(stderr, "[debug] request: %lu bytes, %d messages\n", total,
                t->n - t->compact_from);
    }

    {
        ms_callbacks_t cb;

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
    }
    if (rc == API_INTERRUPTED) return AGENT_INTERRUPTED;
    if (rc != API_OK) return AGENT_ERR;
    if (*response == NULL || !cJSON_IsArray(cJSON_GetObjectItem(*response, "content"))) {
        cJSON_Delete(*response);
        *response = NULL;
        util_strncpy_safe(ag->error, "The API returned a response that could not be parsed",
                          sizeof(ag->error));
        return AGENT_ERR;
    }
    return AGENT_OK;
}

static void note_usage(agent_t *ag, const cJSON *resp)
{
    const cJSON *u = cJSON_GetObjectItem(resp, "usage");
    const char *model = json_str(resp, "model");
    const cJSON *it;
    long in = json_long(u, "input_tokens", 0);
    long out = json_long(u, "output_tokens", 0);
    long cr = json_long(u, "cache_read_input_tokens", 0);
    long cw = json_long(u, "cache_creation_input_tokens", 0);

    /*
     * With compaction, usage.iterations lists the summarising pass too; the
     * top-level counts leave it out. Bill-accurate totals sum the iterations.
     */
    it = cJSON_IsObject(u) ? cJSON_GetObjectItem(u, "iterations") : NULL;
    if (cJSON_IsArray(it)) {
        const cJSON *e;
        cJSON_ArrayForEach(e, it) {
            if (is_type(e, "compaction")) {
                in += json_long(e, "input_tokens", 0);
                out += json_long(e, "output_tokens", 0);
                printf("%s[context compacted: %ld input tokens summarised]%s\n",
                       term_c(C_DIM), json_long(e, "input_tokens", 0), term_c(C_RESET));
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
 * Run every tool_use block in content. Returns a new user message with one
 * tool_result per tool_use. *stop is set when the user declined or pressed
 * Ctrl-C: the remaining tools are not run, and the loop should stop.
 */
static cJSON *run_tools(agent_t *ag, const cJSON *content, int *stop, int *ran)
{
    cJSON *results;
    cJSON *msg = user_message(&results);
    const cJSON *block;

    cJSON_ArrayForEach(block, content) {
        const char *id = tool_use_id(block);
        const char *name = json_str(block, "name");
        const cJSON *input = cJSON_GetObjectItem(block, "input");
        const tool_t *tool;
        const char *why;
        tool_result_t res;
        double t0;

        if (id == NULL) continue;
        if (name == NULL) name = "";

        if (*stop || util_interrupted()) {
            *stop = 1;
            cJSON_AddItemToArray(results, tool_result_block(id,
                "Not run: the user interrupted.", 1));
            continue;
        }

        tool_display_before(name, input);
        tool = registry_find(name);
        if (tool != NULL &&
            approval_check(&ag->approval, tool, input, &why) != APPROVE_YES) {
            *stop = 1;
            cJSON_AddItemToArray(results, tool_result_block(id, why, 1));
            continue;
        }

        t0 = util_now_ms();
        if (tool == NULL || !(tool->flags & TOOL_INTERACTIVE)) {
            spinner_start("Running");
        }
        registry_execute(name, input, ag->config, &res);
        spinner_stop();
        *ran = 1;
        tool_display_after(&res, (util_now_ms() - t0) / 1000.0);
        if (ag->config->debug) {
            fprintf(stderr, "[debug] %s result: %lu bytes\n", name,
                    (unsigned long)strlen(res.text));
        }
        cJSON_AddItemToArray(results, tool_result_block(id, res.text, res.is_error));
        tool_result_free(&res);
        if (util_interrupted()) *stop = 1;
    }
    return msg;
}

/*
 * Answer every tool call in content with an error result, running none:
 * the API needs one tool_result per tool_use.
 */
static cJSON *refuse_tool_calls(const cJSON *content, const char *why)
{
    cJSON *results;
    cJSON *msg = user_message(&results);
    const cJSON *b;
    const char *id;

    cJSON_ArrayForEach(b, content) {
        if ((id = tool_use_id(b)) != NULL) {
            cJSON_AddItemToArray(results, tool_result_block(id, why, 1));
        }
    }
    return msg;
}

static int has_tool_use(const cJSON *content)
{
    const cJSON *b;
    cJSON_ArrayForEach(b, content) {
        if (is_type(b, "tool_use")) return 1;
    }
    return 0;
}

static void print_text_blocks(const cJSON *content)
{
    const cJSON *b;
    cJSON_ArrayForEach(b, content) {
        const char *text = json_str(b, "text");
        if (is_type(b, "text") && text != NULL && *text != '\0') {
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
    approval_init(&ag->approval, config->auto_approve);
    ag->system_prompt = build_system_prompt();
    if (ag->system_prompt == NULL || build_frame(ag) != 0) {
        agent_cleanup(ag);
        return -1;
    }
    return 0;
}

void agent_reset(agent_t *ag)
{
    transcript_truncate(&ag->transcript, 0);    /* also resets compact_from */
    free(ag->transcript.undo_json);
    ag->transcript.undo_json = NULL;
    approval_reset(&ag->approval);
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
    ag->req_prefix = NULL;
    ag->req_suffix = NULL;
    ag->system_prompt = NULL;
}

const char *agent_error(const agent_t *ag)
{
    return ag->error[0] ? ag->error : "Unknown error";
}

/*
 * Start a turn: add the user's text to the transcript. If the previous
 * turn ended on tool results that were never sent (declined, interrupted),
 * the text joins that user message, since the API requires user/assistant
 * alternation; the message it replaced is kept in undo_json. *mark is
 * where the turn starts, for turn_rollback.
 */
static int turn_begin(agent_t *ag, const char *user_text, int *mark)
{
    transcript_t *t = &ag->transcript;
    cJSON *msg;
    cJSON *content;

    *mark = t->n;
    free(t->undo_json);
    t->undo_json = NULL;
    if (transcript_last_is_user(t)) {
        /* Rare: re-parse the last message, add the text, print it again. */
        transcript_msg_t *m = &t->msgs[t->n - 1];
        char *json = NULL;
        msg = cJSON_Parse(m->json);
        content = cJSON_GetObjectItem(msg, "content");
        if (cJSON_IsArray(content)) {
            cJSON_AddItemToArray(content, text_block(user_text));
            json = cJSON_PrintUnformatted(msg);
        }
        cJSON_Delete(msg);
        if (json == NULL) {
            util_strncpy_safe(ag->error, "Out of memory", sizeof(ag->error));
            return AGENT_ERR;
        }
        t->undo_json = m->json;
        m->json = json;
        m->len = strlen(json);
        return AGENT_OK;
    }
    msg = user_message(&content);
    cJSON_AddItemToArray(content, text_block(user_text));
    return transcript_append_and_free(ag, msg, 1) == 0 ? AGENT_OK : AGENT_ERR;
}

/*
 * A turn failed. Nothing ran: forget the whole turn, so the next attempt
 * starts clean. Something ran: the transcript must keep those results; if
 * it ends on an assistant message, drop it (it may hold unanswered tool
 * calls).
 */
static void turn_rollback(agent_t *ag, int mark, int tools_ran)
{
    transcript_t *t = &ag->transcript;

    if (!tools_ran) {
        transcript_truncate(t, mark);
        if (t->undo_json != NULL) {
            transcript_msg_t *m = &t->msgs[t->n - 1];
            free(m->json);
            m->json = t->undo_json;
            m->len = strlen(m->json);
            t->undo_json = NULL;
        }
    } else if (t->n > 0 && !transcript_last_is_user(t)) {
        transcript_truncate(t, t->n - 1);
    }
}

int agent_run(agent_t *ag, const char *user_text)
{
    transcript_t *t = &ag->transcript;
    int mark;
    int tools_ran = 0;
    int iter;
    int rc;

    ag->error[0] = '\0';
    util_clear_interrupt();
    transcript_drop_compacted(t);
    if (turn_begin(ag, user_text, &mark) != AGENT_OK) {
        return AGENT_ERR;
    }

    for (iter = 0; iter < ag->config->max_iterations; iter++) {
        cJSON *resp;
        cJSON *content;
        char stop_reason[32];
        int flags;
        int stop;

        spinner_start(NULL);
        rc = call_api(ag, &resp, &flags);
        spinner_stop();
        if (rc != AGENT_OK) {
            goto fail;
        }
        note_usage(ag, resp);
        /* Copy: resp is freed below. */
        util_strncpy_safe(stop_reason, json_str(resp, "stop_reason") ?
                          json_str(resp, "stop_reason") : "", sizeof(stop_reason));

        if (strcmp(stop_reason, "refusal") == 0) {
            /* Never run tools from a refused turn, and keep it out of the transcript. */
            const char *cat = json_str(cJSON_GetObjectItem(resp, "stop_details"), "category");
            if (!(flags & API_F_SHOWN)) print_text_blocks(cJSON_GetObjectItem(resp, "content"));
            if (cat != NULL && cat[0] != '\0' && strlen(cat) < 40
                && strspn(cat, "abcdefghijklmnopqrstuvwxyz_") == strlen(cat)) {
                snprintf(ag->error, sizeof(ag->error), "The model declined to continue "
                         "with this request (safety category: %s).", cat);
            } else {
                util_strncpy_safe(ag->error, "The model declined to continue with this "
                                  "request.", sizeof(ag->error));
            }
            cJSON_Delete(resp);
            rc = AGENT_ERR;
            goto fail;
        }

        /* Keep the assistant message exactly as returned (printed once). */
        content = cJSON_DetachItemFromObject(resp, "content");
        cJSON_Delete(resp);
        {
            cJSON *msg = cJSON_CreateObject();
            int r;
            cJSON_AddStringToObject(msg, "role", "assistant");
            cJSON_AddItemToObject(msg, "content", content);
            r = transcript_append(t, msg, 0);
            cJSON_DetachItemViaPointer(msg, content);
            cJSON_Delete(msg);
            if (r != 0) {
                cJSON_Delete(content);
                util_strncpy_safe(ag->error, "Out of memory", sizeof(ag->error));
                rc = AGENT_ERR;
                goto fail;
            }
        }
        if (has_compaction(content)) {
            t->compact_from = t->n - 1;     /* later requests start here */
        }
        if (!(flags & API_F_SHOWN)) print_text_blocks(content);

        if (strcmp(stop_reason, "pause_turn") == 0) {
            cJSON_Delete(content);
            continue;   /* the server paused a long turn; send it back to resume */
        }

        if (strcmp(stop_reason, "max_tokens") == 0 ||
            ((flags & API_F_BAD_INPUT) && has_tool_use(content))) {
            cJSON *refused;
            if (!has_tool_use(content)) {
                cJSON_Delete(content);
                printf("%s[response cut off: max_tokens (%d) reached; "
                       "set CODEOSX_MAX_TOKENS to raise it]%s\n",
                       term_c(C_YELLOW), ag->config->max_tokens, term_c(C_RESET));
                return AGENT_OK;
            }
            /* The last tool call may be incomplete: answer all without running. */
            refused = refuse_tool_calls(content,
                "Not run: your response hit max_tokens, so this call may be "
                "incomplete. Retry with smaller steps (e.g. shorter file "
                "content, several edits).");
            cJSON_Delete(content);
            if (transcript_append_and_free(ag, refused, 1) != 0) {
                rc = AGENT_ERR;
                goto fail;
            }
            printf("%s[response cut off at max_tokens; asking the model to retry "
                   "in smaller steps]%s\n", term_c(C_YELLOW), term_c(C_RESET));
            continue;
        }

        if (!has_tool_use(content)) {
            cJSON_Delete(content);
            return AGENT_OK;    /* end_turn, stop_sequence, ... */
        }

        stop = 0;
        {
            cJSON *results = run_tools(ag, content, &stop, &tools_ran);
            cJSON_Delete(content);
            if (transcript_append_and_free(ag, results, 1) != 0) {
                rc = AGENT_ERR;
                goto fail;
            }
        }
        if (stop) {
            /* Results stay in the transcript; the next message is merged into them. */
            if (util_interrupted()) return AGENT_INTERRUPTED;
            return AGENT_OK;
        }
    }

    snprintf(ag->error, sizeof(ag->error),
             "Stopped after %d rounds of tool use (CODEOSX_MAX_ITERATIONS). "
             "Send a message to continue.", ag->config->max_iterations);
    return AGENT_ERR;

fail:
    turn_rollback(ag, mark, tools_ran);
    if (rc == AGENT_INTERRUPTED) {
        util_strncpy_safe(ag->error, "Interrupted", sizeof(ag->error));
    }
    return rc;
}
