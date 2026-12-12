/*
 * agent.c - The agent loop: send the conversation, run the tools, repeat
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "agent.h"
#include "api.h"
#include "cli.h"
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
/* Conversation helpers                                                */
/* ------------------------------------------------------------------ */

/*
 * The conversation is an append-only log of serialised messages: each one
 * is printed once, when it is appended, and every request is written as
 * prefix + messages + suffix pieces. The history is never re-serialised.
 */
static int log_append(agent_t *ag, const cJSON *msg, int is_user)
{
    char *json;

    if (ag->nmsgs == ag->msgs_cap) {
        int cap = ag->msgs_cap ? ag->msgs_cap * 2 : 32;
        agent_msg_t *p = (agent_msg_t *)realloc(ag->msgs, sizeof(agent_msg_t) * cap);
        if (p == NULL) return -1;
        ag->msgs = p;
        ag->msgs_cap = cap;
    }
    json = cJSON_PrintUnformatted(msg);
    if (json == NULL) return -1;
    ag->msgs[ag->nmsgs].json = json;
    ag->msgs[ag->nmsgs].len = strlen(json);
    ag->msgs[ag->nmsgs].is_user = is_user;
    ag->nmsgs++;
    return 0;
}

/* Append msg and delete it. */
static int log_take(agent_t *ag, cJSON *msg, int is_user)
{
    int rc = log_append(ag, msg, is_user);
    cJSON_Delete(msg);
    if (rc != 0) {
        util_strncpy_safe(ag->error, "Out of memory", sizeof(ag->error));
    }
    return rc;
}

static int last_is_user(const agent_t *ag)
{
    return ag->nmsgs > 0 && ag->msgs[ag->nmsgs - 1].is_user;
}

static void truncate_messages(agent_t *ag, int keep)
{
    while (ag->nmsgs > keep) {
        ag->nmsgs--;
        free(ag->msgs[ag->nmsgs].json);
        ag->msgs[ag->nmsgs].json = NULL;
    }
    if (ag->compact_from >= ag->nmsgs) {
        ag->compact_from = 0;   /* rolled back; any older block is ahead of it */
    }
}

/*
 * The API ignores everything before a compaction block, so free it. Done
 * between turns only, where no rollback can reach back past it.
 */
static void drop_compacted(agent_t *ag)
{
    int i;
    int n = ag->compact_from;

    if (n <= 0) return;
    for (i = 0; i < n; i++) free(ag->msgs[i].json);
    memmove(ag->msgs, ag->msgs + n, sizeof(agent_msg_t) * (ag->nmsgs - n));
    ag->nmsgs -= n;
    ag->compact_from = 0;
}

/* 1 if content holds a compaction block with a summary. */
static int has_compaction(const cJSON *content)
{
    const cJSON *b;
    cJSON_ArrayForEach(b, content) {
        const char *t = tool_arg_str(b, "type");
        if (t != NULL && strcmp(t, "compaction") == 0
            && cJSON_IsString(cJSON_GetObjectItem(b, "content"))) {
            return 1;
        }
    }
    return 0;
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

    tools = registry_tools_json(ag->registry);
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
static void ui_block_start(void *ctx, int index, const char *type)
{
    (void)ctx;
    (void)index;
    if (strcmp(type, "tool_use") == 0) {
        /* Tool input can take a while to stream (e.g. a whole file). */
        cli_spinner_start("Preparing tool call");
    } else if (strcmp(type, "compaction") == 0) {
        cli_spinner_start("Compacting context");
    }
}

static void ui_text(void *ctx, int index, const char *text, size_t len)
{
    (void)ctx;
    (void)index;
    if (!cli_md_stream_active()) {
        cli_spinner_stop();
        cli_md_stream_begin();
    }
    cli_md_stream_feed(text, len);
}

static void ui_block_stop(void *ctx, int index, const char *type)
{
    (void)ctx;
    (void)index;
    (void)type;
    cli_md_stream_end();
}

static int call_api(agent_t *ag, cJSON **response)
{
    http_piece_t *pieces;
    int np;
    int i;
    unsigned long total;
    int rc;

    *response = NULL;
    ag->streamed = 0;
    ag->bad_tool_input = 0;
    /* prefix, messages from the last compaction on, separated by ",", suffix */
    pieces = (http_piece_t *)malloc(sizeof(http_piece_t) * (2 * ag->nmsgs + 2));
    if (pieces == NULL) {
        util_strncpy_safe(ag->error, "Out of memory building the request",
                          sizeof(ag->error));
        return AGENT_ERR;
    }
    np = 0;
    pieces[np].data = ag->req_prefix;
    pieces[np++].len = ag->req_prefix_len;
    for (i = ag->compact_from; i < ag->nmsgs; i++) {
        if (i > ag->compact_from) {
            pieces[np].data = ",";
            pieces[np++].len = 1;
        }
        pieces[np].data = ag->msgs[i].json;
        pieces[np++].len = ag->msgs[i].len;
    }
    pieces[np].data = ag->req_suffix;
    pieces[np++].len = ag->req_suffix_len;

    if (ag->config->debug) {
        total = 0;
        for (i = 0; i < np; i++) total += (unsigned long)pieces[i].len;
        fprintf(stderr, "[debug] request: %lu bytes, %d messages\n", total,
                ag->nmsgs - ag->compact_from);
    }

    {
        ms_callbacks_t cb;
        int flags = 0;

        memset(&cb, 0, sizeof(cb));
        cb.on_block_start = ui_block_start;
        cb.on_text = ui_text;
        cb.on_block_stop = ui_block_stop;
        rc = api_messages(pieces, np, ag->beta[0] ? ag->beta : NULL, &cb, response, &flags,
                          ag->error, sizeof(ag->error));
        free(pieces);
        if (cli_md_stream_active()) {
            cli_md_stream_end();            /* cut off mid-text */
        }
        ag->streamed = (flags & API_F_SHOWN) != 0;
        ag->bad_tool_input = (flags & API_F_BAD_INPUT) != 0;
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

static long num_of(const cJSON *o, const char *key)
{
    const cJSON *v = cJSON_GetObjectItem(o, key);
    return cJSON_IsNumber(v) ? (long)v->valuedouble : 0;
}

static void note_usage(agent_t *ag, const cJSON *resp)
{
    const cJSON *u = cJSON_GetObjectItem(resp, "usage");
    const cJSON *m = cJSON_GetObjectItem(resp, "model");
    const cJSON *it;
    long in = 0, out = 0, cr = 0, cw = 0;
    const cJSON *v;

    if (cJSON_IsObject(u)) {
        v = cJSON_GetObjectItem(u, "input_tokens");
        if (cJSON_IsNumber(v)) in = (long)v->valuedouble;
        v = cJSON_GetObjectItem(u, "output_tokens");
        if (cJSON_IsNumber(v)) out = (long)v->valuedouble;
        v = cJSON_GetObjectItem(u, "cache_read_input_tokens");
        if (cJSON_IsNumber(v)) cr = (long)v->valuedouble;
        v = cJSON_GetObjectItem(u, "cache_creation_input_tokens");
        if (cJSON_IsNumber(v)) cw = (long)v->valuedouble;
    }
    /*
     * With compaction, usage.iterations lists the summarising pass too; the
     * top-level counts leave it out. Bill-accurate totals sum the iterations.
     */
    it = cJSON_IsObject(u) ? cJSON_GetObjectItem(u, "iterations") : NULL;
    if (cJSON_IsArray(it)) {
        const cJSON *e;
        cJSON_ArrayForEach(e, it) {
            const char *t = tool_arg_str(e, "type");
            if (t != NULL && strcmp(t, "compaction") == 0) {
                in += num_of(e, "input_tokens");
                out += num_of(e, "output_tokens");
                printf("%s[context compacted: %ld input tokens summarised]%s\n",
                       display_c(C_DIM), num_of(e, "input_tokens"), display_c(C_RESET));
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
    if (cJSON_IsString(m) && strncmp(m->valuestring, ag->config->model,
                                     strlen(ag->config->model)) != 0) {
        printf("%s[answered by %s (server-side fallback)]%s\n", display_c(C_DIM),
               m->valuestring, display_c(C_RESET));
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
    cJSON *msg;
    cJSON *results;
    const cJSON *block;

    msg = cJSON_CreateObject();
    cJSON_AddStringToObject(msg, "role", "user");
    results = cJSON_AddArrayToObject(msg, "content");

    cJSON_ArrayForEach(block, content) {
        const char *type = tool_arg_str(block, "type");
        const char *id = tool_arg_str(block, "id");
        const char *name = tool_arg_str(block, "name");
        const cJSON *input = cJSON_GetObjectItem(block, "input");
        const tool_t *tool;
        const char *why;
        tool_result_t res;
        double t0;

        if (type == NULL || strcmp(type, "tool_use") != 0 || id == NULL) continue;
        if (name == NULL) name = "";

        if (*stop || util_interrupted()) {
            *stop = 1;
            cJSON_AddItemToArray(results, tool_result_block(id,
                "Not run: the user interrupted.", 1));
            continue;
        }

        tool_display_before(name, input);
        tool = registry_find(ag->registry, name);
        if (tool != NULL &&
            approval_check(&ag->approval, tool, input, &why) != APPROVE_YES) {
            *stop = 1;
            cJSON_AddItemToArray(results, tool_result_block(id, why, 1));
            continue;
        }

        t0 = util_now_ms();
        if (tool == NULL || !(tool->flags & TOOL_INTERACTIVE)) {
            cli_spinner_start("Running");
        }
        registry_execute(ag->registry, name, input, ag->config, &res);
        cli_spinner_stop();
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

static int has_tool_use(const cJSON *content)
{
    const cJSON *b;
    cJSON_ArrayForEach(b, content) {
        const char *t = tool_arg_str(b, "type");
        if (t != NULL && strcmp(t, "tool_use") == 0) return 1;
    }
    return 0;
}

static void print_text_blocks(const cJSON *content)
{
    const cJSON *b;
    cJSON_ArrayForEach(b, content) {
        const char *t = tool_arg_str(b, "type");
        const char *text = tool_arg_str(b, "text");
        if (t != NULL && strcmp(t, "text") == 0 && text != NULL && *text != '\0') {
            cli_print_markdown(text);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Public                                                              */
/* ------------------------------------------------------------------ */

int agent_init(agent_t *ag, config_t *config, tool_registry_t *registry)
{
    memset(ag, 0, sizeof(*ag));
    ag->config = config;
    ag->registry = registry;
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
    truncate_messages(ag, 0);
    ag->compact_from = 0;
    free(ag->undo_json);
    ag->undo_json = NULL;
    approval_reset(&ag->approval);
}

void agent_cleanup(agent_t *ag)
{
    truncate_messages(ag, 0);
    free(ag->msgs);
    free(ag->undo_json);
    free(ag->req_prefix);
    free(ag->req_suffix);
    free(ag->system_prompt);
    ag->msgs = NULL;
    ag->msgs_cap = 0;
    ag->undo_json = NULL;
    ag->req_prefix = NULL;
    ag->req_suffix = NULL;
    ag->system_prompt = NULL;
}

const char *agent_error(const agent_t *ag)
{
    return ag->error[0] ? ag->error : "Unknown error";
}

int agent_run(agent_t *ag, const char *user_text)
{
    int mark;
    int merged;
    int tools_ran;
    int iter;
    int rc;

    ag->error[0] = '\0';
    util_clear_interrupt();
    drop_compacted(ag);

    /*
     * If the previous turn ended on tool results that were never sent
     * (declined, interrupted), the new text joins that user message:
     * the API requires user/assistant alternation.
     */
    mark = ag->nmsgs;
    merged = 0;
    free(ag->undo_json);
    ag->undo_json = NULL;
    if (last_is_user(ag)) {
        /* Rare: re-parse the last message, add the text, print it again. */
        agent_msg_t *m = &ag->msgs[ag->nmsgs - 1];
        cJSON *msg = cJSON_Parse(m->json);
        cJSON *content = cJSON_GetObjectItem(msg, "content");
        char *json = NULL;
        if (cJSON_IsArray(content)) {
            cJSON_AddItemToArray(content, text_block(user_text));
            json = cJSON_PrintUnformatted(msg);
        }
        cJSON_Delete(msg);
        if (json == NULL) {
            util_strncpy_safe(ag->error, "Out of memory", sizeof(ag->error));
            return AGENT_ERR;
        }
        ag->undo_json = m->json;
        m->json = json;
        m->len = strlen(json);
        merged = 1;
    } else {
        cJSON *msg = cJSON_CreateObject();
        cJSON *content;
        cJSON_AddStringToObject(msg, "role", "user");
        content = cJSON_AddArrayToObject(msg, "content");
        cJSON_AddItemToArray(content, text_block(user_text));
        if (log_take(ag, msg, 1) != 0) return AGENT_ERR;
    }
    tools_ran = 0;

    for (iter = 0; iter < ag->config->max_iterations; iter++) {
        cJSON *resp;
        cJSON *content;
        char stop_reason[32];
        int stop;

        cli_spinner_start(NULL);
        rc = call_api(ag, &resp);
        cli_spinner_stop();
        if (rc != AGENT_OK) {
            goto fail;
        }
        note_usage(ag, resp);
        /* Copy: resp is freed below. */
        util_strncpy_safe(stop_reason, tool_arg_str(resp, "stop_reason") ?
                          tool_arg_str(resp, "stop_reason") : "", sizeof(stop_reason));

        if (strcmp(stop_reason, "refusal") == 0) {
            /* Never run tools from a refused turn, and keep it out of history. */
            const char *cat = tool_arg_str(cJSON_GetObjectItem(resp, "stop_details"),
                                           "category");
            if (!ag->streamed) print_text_blocks(cJSON_GetObjectItem(resp, "content"));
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
            r = log_append(ag, msg, 0);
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
            ag->compact_from = ag->nmsgs - 1;   /* later requests start here */
        }
        if (!ag->streamed) print_text_blocks(content);

        if (strcmp(stop_reason, "pause_turn") == 0) {
            cJSON_Delete(content);
            continue;   /* the server paused a long turn; send it back to resume */
        }

        if (strcmp(stop_reason, "max_tokens") == 0 ||
            (ag->bad_tool_input && has_tool_use(content))) {
            if (!has_tool_use(content)) {
                cJSON_Delete(content);
                printf("%s[response cut off: max_tokens (%d) reached; "
                       "set CODEOSX_MAX_TOKENS to raise it]%s\n",
                       display_c(C_YELLOW), ag->config->max_tokens, display_c(C_RESET));
                return AGENT_OK;
            }
            /* The last tool call may be incomplete: answer all without running. */
            {
                cJSON *msg = cJSON_CreateObject();
                cJSON *results;
                const cJSON *b;
                cJSON_AddStringToObject(msg, "role", "user");
                results = cJSON_AddArrayToObject(msg, "content");
                cJSON_ArrayForEach(b, content) {
                    const char *t = tool_arg_str(b, "type");
                    const char *id = tool_arg_str(b, "id");
                    if (t && id && strcmp(t, "tool_use") == 0) {
                        cJSON_AddItemToArray(results, tool_result_block(id,
                            "Not run: your response hit max_tokens, so this call may be "
                            "incomplete. Retry with smaller steps (e.g. shorter file "
                            "content, several edits).", 1));
                    }
                }
                cJSON_Delete(content);
                if (log_take(ag, msg, 1) != 0) {
                    rc = AGENT_ERR;
                    goto fail;
                }
            }
            printf("%s[response cut off at max_tokens; asking the model to retry "
                   "in smaller steps]%s\n", display_c(C_YELLOW), display_c(C_RESET));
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
            if (log_take(ag, results, 1) != 0) {
                rc = AGENT_ERR;
                goto fail;
            }
        }
        if (stop) {
            /* Results stay in history; the next message is merged into them. */
            if (util_interrupted()) return AGENT_INTERRUPTED;
            return AGENT_OK;
        }
    }

    snprintf(ag->error, sizeof(ag->error),
             "Stopped after %d rounds of tool use (CODEOSX_MAX_ITERATIONS). "
             "Send a message to continue.", ag->config->max_iterations);
    return AGENT_ERR;

fail:
    /*
     * Nothing ran: forget the whole turn, so the next attempt starts clean.
     * Something ran: the transcript must keep those results. If it ends on
     * an assistant message, drop it (it may hold unanswered tool calls).
     */
    if (!tools_ran) {
        truncate_messages(ag, mark);
        if (merged && ag->undo_json != NULL) {
            agent_msg_t *m = &ag->msgs[ag->nmsgs - 1];
            free(m->json);
            m->json = ag->undo_json;
            m->len = strlen(m->json);
            ag->undo_json = NULL;
        }
    } else if (ag->nmsgs > 0 && !last_is_user(ag)) {
        truncate_messages(ag, ag->nmsgs - 1);
    }
    if (rc == AGENT_INTERRUPTED) {
        util_strncpy_safe(ag->error, "Interrupted", sizeof(ag->error));
    }
    return rc;
}
