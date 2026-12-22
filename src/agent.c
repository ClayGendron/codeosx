/*
 * agent.c - The agent loop: send the transcript, run the tools, repeat
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "compat.h"
#include "agent.h"
#include "api.h"
#include "lineedit.h"
#include "markdown.h"
#include "spinner.h"
#include "term.h"
#include "tool_display.h"
#include "util.h"
#include "strpack.h"
#include "tools/shell.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/utsname.h>
#ifdef __APPLE__
#include <sys/param.h>
#include <sys/mount.h>
#include <sys/sysctl.h>
#if defined(__ppc__) || defined(__ppc64__)
#include <mach-o/arch.h>
#endif
#else
#include <sys/vfs.h>
#endif

/*
 * The models, one entry per model id without its "claude-" prefix, after a
 * digit of flags: 1 accepts server-side fallback after a refusal (beta),
 * 2 accepts server-side compaction at a token threshold (beta), 4 rejects
 * output_config.effort (a prefix; every newer model takes it). Then, if
 * known, its list prices in cents per million tokens: input, cache reads,
 * and what both are multiplied by when the prompt is over 100,000 tokens.
 */
#define M_FALLBACK  1
#define M_COMPACT   2
#define M_NO_EFFORT 4
static const char MODEL_FLAGS[] =
    "3opus-5-6 400 20\0" "3sonnet-5-6 200 10\0" "3opus-5-5 400 20\0"
    "3fable-5-2 800 20\0" "3mythos-5-2 800 20\0" "3fable-5-1 1000 25\0"
    "3mythos-5-1 1000 25\0" "3opus-5 500 50\0" "3sonnet-5-5 200 10\0"
    "2fable-5 1000 100\0" "2mythos-5 1000 100\0" "2sonnet-5 200 20\0"
    "2haiku-5-5 10 1 5\0" "2opus-4-8 500 50\0" "2opus-4-7 500 50\0"
    "2opus-4-6 500 50\0" "2sonnet-4-6 300 30\0" "43\0" "4haiku-4-5 100 10\0"
    "4sonnet-4-5\0" "4opus-4-1\0" "4opus-4-0\0" "4sonnet-4-0\0" "4opus-4-2\0"
    "4sonnet-4-2\0";
#define FALLBACK_BETA "server-side-fallback-2026-07-01"
#define COMPACT_BETA "compact-2026-01-12"

/*
 * What follows the id in model's entry, if that has flag; else NULL.
 * flag 0: any entry, also for the id with a date after it.
 */
static const char *model_entry(const char *model, int flag)
{
    const char *e;
    size_t n;

    if (strncmp(model, "claude-", 7) != 0) return NULL;
    model += 7;
    for (e = MODEL_FLAGS; *e != '\0'; e += strlen(e) + 1) {
        n = strcspn(e + 1, " ");
        if ((flag == 0 || ((*e - '0') & flag)) && strncmp(model, e + 1, n) == 0
            && (flag == M_NO_EFFORT || model[n] == '\0'
                || (flag == 0 && strncmp(model + n, "-20", 3) == 0))) {
            return e + 1 + n;
        }
    }
    return NULL;
}

/* 1 if model is on the list for flag. */
static int model_is(const char *model, int flag)
{
    return model_entry(model, flag) != NULL;
}

int agent_prices(const char *model, double prompt, double *cents)
{
    const char *p = model_entry(model, 0);
    char *end;
    double in = p != NULL ? (double)strtol(p, &end, 10) : 0;
    double read = in > 0 ? (double)strtol(end, &end, 10) : 0;
    long more = in > 0 && prompt > 100000 ? strtol(end, NULL, 10) : 0;

    if (more > 0) {
        in *= more;
        read *= more;
    }
    /* The same for every model so far; the cache is the one for 5 minutes */
    cents[USED_IN] = in;
    cents[USED_WRITE] = in * 1.25;
    cents[USED_READ] = read;
    cents[USED_OUT] = in * 5;
    return in > 0;
}

/* ------------------------------------------------------------------ */
/* System prompt                                                       */
/* ------------------------------------------------------------------ */

#define FACT_MAX 128
#define PROMPT_MAX (2 * STRPACK_MAX + 5 * FACT_MAX + 1600)        /* the rest: os, cwd, date */
static const char UNKNOWN[] = "unknown";

/* "640 MB", "1.5 GB", "32 GB". k is 1024 for memory, 1000 for disks (as Finder). */
static void put_size(char *out, double bytes, double k)
{
    double n = bytes / k / k;

    if (n < k) {
        sprintf(out, "%.0f MB", n > 0 ? n : 0.0);
        return;
    }
    n /= k;
    sprintf(out, "%g GB", n < 10 ? (double)(long)(n * 10 + 0.5) / 10 : (double)(long)(n + 0.5));
}

#ifdef __APPLE__
/* By number: Mac OS X 10.0 has these, and the names came later. */
static int hw_value(int id, void *buf, size_t size)
{
    int mib[2];

    mib[0] = CTL_HW;
    mib[1] = id;
    return sysctl(mib, 2, buf, &size, NULL, 0);
}
#endif

/* The model identifier (not the computer's name, which is often its owner's),
 * the processor and the memory. What cannot be found out stays "unknown". */
static void machine_facts(char *model, char *cpu, char *ram)
{
#ifdef __APPLE__
    const char *name = NULL;
    int cores = 0;
#ifndef __LP64__
    unsigned int mem = 0;
#endif
#ifdef HW_MEMSIZE
    int64_t big = 0;            /* HW_PHYSMEM stops at 2 or 4 GB */
#endif
#if defined(__ppc__) || defined(__ppc64__)
    const NXArchInfo *arch = NXGetLocalArchInfo();      /* "PowerPC 7450" */

    if (arch != NULL) name = arch->description;
#else
    char brand[FACT_MAX - 32];
    size_t size = sizeof(brand);

    if (sysctlbyname("machdep.cpu.brand_string", brand, &size, NULL, 0) == 0) name = brand;
    size = sizeof(cores);       /* without Hyper-Threading's second threads */
    sysctlbyname("hw.physicalcpu", &cores, &size, NULL, 0);
#endif
    if (hw_value(HW_MODEL, model, FACT_MAX) != 0) strcpy(model, UNKNOWN);
    if (cores < 1) hw_value(HW_NCPU, &cores, sizeof(cores));
    snprintf(cpu, FACT_MAX, "%s, %d core%s", name != NULL ? name : UNKNOWN, cores,
             cores == 1 ? "" : "s");
#ifdef HW_MEMSIZE
    if (hw_value(HW_MEMSIZE, &big, sizeof(big)) == 0 && big > 0) {
        put_size(ram, (double)big, 1024.0);
        return;
    }
#endif
#ifndef __LP64__                /* every 64-bit system has HW_MEMSIZE */
    if (hw_value(HW_PHYSMEM, &mem, sizeof(mem)) == 0) put_size(ram, (double)mem, 1024.0);
#endif
#else
    COMPAT_UNUSED(model);
    COMPAT_UNUSED(cpu);
    COMPAT_UNUSED(ram);
#endif
}

static char *build_system_prompt(int sub_agent)
{
    struct utsname u;
    struct statfs fs;
    char fact[5][FACT_MAX];     /* model, processor, memory, disk free, disk size */
    char cwd[1024];
    char os[512];
    char mac[64];
    char date[32];
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    char *p;
    int major;
    int i;

    for (i = 0; i < 5; i++) strcpy(fact[i], UNKNOWN);
    machine_facts(fact[0], fact[1], fact[2]);
    if (statfs(".", &fs) == 0) {
        put_size(fact[3], (double)fs.f_bavail * (double)fs.f_bsize, 1000.0);
        put_size(fact[4], (double)fs.f_blocks * (double)fs.f_bsize, 1000.0);
    }
    strcpy(os, UNKNOWN);
    mac[0] = '\0';
    if (uname(&u) == 0) {
        /* "Mac OS X 10.4" from a Darwin release like "8.11.1". */
        major = atoi(u.release);
        if (strcmp(u.sysname, "Darwin") != 0 || major < 1) {
            ;
        } else if (major >= 20) {
            /* 20 -> 11 ... 24 -> 15, 25 -> 26, then the same (27 is macOS 27) */
            sprintf(mac, "macOS %d", major > 25 ? major : major == 25 ? 26 : major - 9);
        } else if (major >= 6) {
            sprintf(mac, "Mac OS X 10.%d", major - 4);   /* 6 -> 10.2 */
        } else {
            strcpy(mac, "Mac OS X 10.0/10.1");
        }
        snprintf(os, sizeof(os), "%s%s%.63s %.63s (%.63s)", mac, mac[0] ? ", " : "",
                 u.sysname, u.release, u.machine);
    }
    if (getcwd(cwd, sizeof(cwd)) == NULL) strcpy(cwd, UNKNOWN);
    date[0] = '\0';
    if (tm != NULL) strftime(date, sizeof(date), "%Y-%m-%d", tm);
    p = (char *)malloc(PROMPT_MAX);
    if (p != NULL) {
        snprintf(p, PROMPT_MAX, str_get(S_PROMPT), os, fact[0], fact[1], fact[2], fact[3],
                 fact[4], cwd, date);
        /* For a sub agent nobody types commands, and it should not start more of them */
        if (!sub_agent) strcat(p, str_get(S_ABOUT));
    }
    return p;
}

/* JSON text s with line breaks; what holds no other object or list stays on one line. */
static void json_lines(strbuf_t *sb, const char *s)
{
    int depth = 0;
    int flat = 0;
    int quoted = 0;

    for (; *s != '\0'; s++) {
        if (!quoted && !flat && (*s == '}' || *s == ']')) {
            strbuf_appendf(sb, "\n%*s", 2 * --depth, "");
        }
        strbuf_append(sb, s, 1);
        if (quoted) {
            if (*s == '\\') strbuf_append(sb, ++s, 1);
            else quoted = *s != '"';
        } else if (*s == '"') {
            quoted = 1;
        } else if (*s == '{' || *s == '[') {
            flat = strchr("}]", s[1 + strcspn(s + 1, "{}[]")]) != NULL;
            if (!flat) strbuf_appendf(sb, "\n%*s", 2 * ++depth, "");
        } else if (*s == '}' || *s == ']') {
            flat = 0;
        } else if (*s == ',' && !flat) {
            strbuf_appendf(sb, "\n%*s", 2 * depth, "");
        } else if (*s == ',' || *s == ':') {
            strbuf_appends(sb, " ");
        }
    }
    strbuf_appends(sb, "\n");
}

int agent_show_prompt(void)
{
    char *p = build_system_prompt(0);
    cJSON *tools = registry_tools_json();
    cJSON *t;
    strbuf_t sb;
    int rc = p != NULL && tools != NULL ? 0 : -1;

    if (rc == 0) {
        printf("%s=== System prompt ===%s\n\n", term_c(C_BOLD), term_c(C_RESET));
        term_wrap(stdout, p, 0);
        cJSON_ArrayForEach(t, tools) {
            printf("\n%s=== Tool %s ===%s\n\n", term_c(C_BOLD), json_str(t, "name"),
                   term_c(C_RESET));
            free(p);
            p = cJSON_PrintUnformatted(cJSON_GetObjectItem(t, "input_schema"));
            strbuf_init(&sb);
            strbuf_appendf(&sb, "%s\n\n", json_str(t, "description"));
            if (p != NULL) json_lines(&sb, p);
            if (p == NULL || sb.oom) rc = -1;
            else term_wrap(stdout, sb.data, 0);
            strbuf_free(&sb);
        }
    }
    free(p);
    cJSON_Delete(tools);
    return rc;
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
static int transcript_append(agent_t *ag, const char *role, const cJSON *content)
{
    transcript_t *t = &ag->transcript;
    char *text;
    char *json = NULL;
    transcript_msg_t *m;

    if (t->n == t->cap) {
        int cap = t->cap ? t->cap * 2 : 32;
        m = (transcript_msg_t *)realloc(t->msgs, sizeof(transcript_msg_t) * cap);
        if (m == NULL) return set_error(ag, "Out of memory");
        t->msgs = m;
        t->cap = cap;
    }
    text = cJSON_PrintUnformatted(content);
    if (text != NULL) json = (char *)malloc(strlen(text) + 48);
    if (json == NULL) {
        free(text);
        return set_error(ag, "Out of memory");
    }
    m = &t->msgs[t->n++];
    m->json = json;
    m->len = sprintf(json, "{\"role\":\"%s\",\"content\":%s}", role, text);
    m->is_user = role[0] == 'u';
    free(text);
    return AGENT_OK;
}

/* Append a user message, then delete content (whether or not the append worked). */
static int transcript_add_user(agent_t *ag, cJSON *content)
{
    int rc = transcript_append(ag, "user", content);
    cJSON_Delete(content);
    return rc;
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

/*
 * The API ignores everything before a compaction block, so free it. Only when
 * no rollback can reach back past it: between turns, or once a tool has run.
 */
static void transcript_forget(transcript_t *t)
{
    int n = t->compact_from;
    int i;

    if (n == 0) return;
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

/* A tool_result block, and later the text in it. */
static void add_tool_result(cJSON *content, const char *id)
{
    cJSON_AddStringToObject(add_block(content, "tool_result"), "tool_use_id", id);
}

static void set_tool_result(cJSON *content, const char *id, const char *text, int is_error)
{
    cJSON *b;

    cJSON_ArrayForEach(b, content) {
        const char *s = json_str(b, "tool_use_id");
        if (s != NULL && strcmp(s, id) == 0 && json_str(b, "content") == NULL) break;
    }
    cJSON_AddStringToObject(b, "content", text);
    if (is_error) cJSON_AddBoolToObject(b, "is_error", 1);
}

/* ------------------------------------------------------------------ */
/* One API call                                                        */
/* ------------------------------------------------------------------ */

/* Print the fixed parts of every request once. Out of memory: no change; -1. */
static int build_frame(agent_t *ag)
{
    const config_t *c = ag->config;
    cJSON *o;
    cJSON *tools;
    cJSON *t;
    char *p;
    strbuf_t sb;
    size_t cut;
    int fallback = c->fallbacks && model_is(c->model, M_FALLBACK);
    int compact = c->compact_at > 0 && model_is(c->model, M_COMPACT);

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
    strbuf_init(&sb);
    strbuf_append(&sb, p, strlen(p) - 1);       /* without the last '}' */
    free(p);
    strbuf_appends(&sb, ",\"messages\":[");
    cut = sb.len;
    strbuf_appendf(&sb, "],\"cache_control\":{\"type\":\"ephemeral\"}%s%s",
                   c->stream ? ",\"stream\":true" : "",
                   fallback ? ",\"fallbacks\":\"default\"" : "");
    if (compact) {
        strbuf_appendf(&sb, str_get(S_M_CONTEXT), c->compact_at + ag->put_off);
    }
    strbuf_appends(&sb, "}");
    if (sb.oom) {
        strbuf_free(&sb);
        return -1;
    }
    strbuf_free(&ag->frame);
    ag->frame = sb;
    ag->frame_cut = cut;
    snprintf(ag->beta, sizeof(ag->beta), "%s%s%s", fallback ? FALLBACK_BETA : "",
             fallback && compact ? "," : "", compact ? COMPACT_BETA : "");
    return 0;
}

/* Let the next summary come n tokens later than set (0: when it is due), below the window. */
static void put_off(agent_t *ag, long n)
{
    if (ag->config->compact_at + n > 900000) n = 900000 - ag->config->compact_at;
    if (n != ag->put_off && n >= 0) {
        ag->put_off = n;
        build_frame(ag);
    }
}

static int g_compacting;        /* a summary is being written */

/* Streaming display: text deltas go to the Markdown stream as they come. */
static void on_stream_block_start(void *ctx, int index, const char *type)
{
    (void)ctx;
    (void)index;
    if (strcmp(type, "tool_use") == 0) {
        /* It can take a while to stream; the call is shown when it has run. */
        spinner_wait();
    } else if (strcmp(type, "compaction") == 0) {
        g_compacting = 1;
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
    md_stream_end();
    if (strcmp(type, "compaction") == 0) {
        g_compacting = 0;
        spinner_again();
    }
}

static const ms_callbacks_t DISPLAY = {
    on_stream_block_start, on_stream_text, on_stream_block_stop, NULL
};

/*
 * Send the transcript. On success *response is the message and *flags
 * holds API_F_* for this call (text already shown, unparseable tool input).
 * AGENT_INTERRUPTED: it is what came so far (see ms_cut), or NULL.
 */
static int call_api(agent_t *ag, cJSON **response, int *flags)
{
    const transcript_t *t = &ag->transcript;
    http_piece_t *pieces;
    int np = 1;
    int i;
    unsigned long total = ag->frame.len;
    int rc;

    /* prefix, messages from the last compaction on, separated by ",", suffix */
    pieces = (http_piece_t *)malloc(sizeof(http_piece_t) * (2 * t->n + 2));
    if (pieces == NULL) {
        return set_error(ag, "Out of memory building the request");
    }
    pieces[0].data = ag->frame.data;
    pieces[0].len = ag->frame_cut;
    for (i = t->compact_from; i < t->n; i++) {
        pieces[np].data = ",";
        total += pieces[np++].len = i > t->compact_from;    /* none before the first */
        pieces[np].data = t->msgs[i].json;
        total += pieces[np++].len = t->msgs[i].len;
    }
    pieces[np].data = ag->frame.data + ag->frame_cut;
    pieces[np++].len = ag->frame.len - ag->frame_cut;

    if (ag->config->debug) {
        fprintf(stderr, str_get(S_M_DEBUG_REQUEST),
                total, t->n - t->compact_from);
    }

    g_compacting = 0;
    rc = api_messages(pieces, np, ag->beta[0] ? ag->beta : NULL, &DISPLAY, response, flags,
                      ag->error, sizeof(ag->error));
    free(pieces);
    if (md_stream_active()) {
        md_stream_end();            /* cut off mid-text */
    }
    if (rc == API_INTERRUPTED) return AGENT_INTERRUPTED;
    if (rc != API_OK) return AGENT_ERR;
    return AGENT_OK;            /* "content" is an array: see msgstream.c */
}

/*
 * Add what one pass of model used, u, to the totals, at list prices. An
 * attempt that was declined before any output is as a rule not billed.
 */
static void add_usage(agent_t *ag, const cJSON *u, const char *model)
{
    double n[USED_ALL];
    double cents[USED_ALL];
    int i;

    n[USED_IN] = json_long(u, "input_tokens", 0);
    n[USED_WRITE] = json_long(u, "cache_creation_input_tokens", 0);
    n[USED_READ] = json_long(u, "cache_read_input_tokens", 0);
    n[USED_OUT] = json_long(u, "output_tokens", 0);
    if (ag->config->debug) {
        fprintf(stderr, str_get(S_M_DEBUG_USAGE),
                n[USED_IN], n[USED_READ], n[USED_WRITE], n[USED_OUT]);
    }
    if (n[USED_OUT] == 0) return;
    if (!agent_prices(model, n[USED_IN] + n[USED_WRITE] + n[USED_READ], cents)) {
        util_strncpy_safe(ag->unpriced, model, sizeof(ag->unpriced));
    }
    for (i = 0; i < USED_ALL; i++) {
        ag->tokens[i] += n[i];
        ag->tokens[USED_ALL] += n[i];
        ag->cost[i] += n[i] * cents[i];
        ag->cost[USED_ALL] += n[i] * cents[i];
    }
}

static void note_usage(agent_t *ag, const cJSON *resp)
{
    const cJSON *u = cJSON_GetObjectItem(resp, "usage");
    const cJSON *e = cJSON_IsObject(u) ? cJSON_GetObjectItem(u, "iterations") : NULL;
    const char *asked = ag->config->model;
    const char *model = json_str(resp, "model");
    const char *ran;
    long n;

    if (model == NULL) model = asked;
    /*
     * usage.iterations lists every pass: a declined attempt and the fallback
     * after it, each with its model, and a compaction, which the model asked
     * for does. The top-level counts leave those out.
     */
    if (cJSON_IsArray(e) && e->child != NULL) {
        cJSON_ArrayForEach(e, e) {
            ran = json_str(e, "model");
            if (is_type(e, "compaction")) {
                n = json_long(e, "input_tokens", 0);
                printf(str_get(S_M_COMPACTED),
                       term_c(C_DIM), n, term_c(C_RESET));
                spinner_blank();        /* the spinner's blank line is used up */
                ran = asked;
            }
            add_usage(ag, e, ran != NULL ? ran : model);
        }
    } else {
        add_usage(ag, u, model);
    }
    /* Tell the user when a fallback model answered. */
    if (strncmp(model, asked, strlen(asked)) != 0) {
        printf(str_get(S_M_FELL_BACK), term_c(C_DIM), model,
               term_c(C_RESET));
        spinner_blank();
    }
}

/* ------------------------------------------------------------------ */
/* Tools                                                               */
/* ------------------------------------------------------------------ */

/* Start the command of a call, if it is a bash call and there is room for it. */
static int start_command(const agent_t *ag, const cJSON *call)
{
    const char *name = json_str(call, "name");

    if (name == NULL || strcmp(name, "bash") != 0) return 0;
    spinner_wait();             /* a start flushes the output: not without the spinner */
    return shell_start(cJSON_GetObjectItem(call, "input"), ag->config);
}

/*
 * Run every tool_use block in content (why == NULL), or answer each with
 * the error why, running none: the API needs one tool_result per tool_use.
 * They run in order, but bash calls in a row at the same time, and those are
 * shown in the order they end. The results are in the order of the calls.
 * Returns the content of the next user message. *stop is set when the user
 * pressed Esc or Ctrl-C: the remaining tools are not run (commands that were already
 * started give what they have), and the loop should stop.
 */
static cJSON *run_tools(agent_t *ag, const cJSON *content, const char *why, int *stop,
                        int *ran)
{
    cJSON *results = cJSON_CreateArray();
    const cJSON *next = content->child;     /* what has not been started yet */
    const cJSON *block;
    int running = 0;

    cJSON_ArrayForEach(block, content) {    /* (their text comes when they end) */
        if (tool_use_id(block) != NULL) add_tool_result(results, tool_use_id(block));
    }
    for (;;) {
        const char *id;
        const char *name;
        const cJSON *input;
        const tool_t *tool;
        tool_result_t res;
        char *news;
        int talk;

        if (util_interrupted()) *stop = 1;
        while (next != NULL && (tool_use_id(next) == NULL ||
                                (why == NULL && !*stop && start_command(ag, next)))) {
            if (tool_use_id(next) != NULL) running++;
            next = next->next;
        }
        if (running > 0) {
            running--;
            spinner_wait();
            input = shell_next();
            block = content->child;
            while (cJSON_GetObjectItem(block, "input") != input) block = block->next;
        } else if (next != NULL) {
            block = next;
            next = next->next;
        } else {
            break;
        }
        id = tool_use_id(block);
        name = json_str(block, "name");
        input = cJSON_GetObjectItem(block, "input");
        if (why != NULL) {
            set_tool_result(results, id, why, 1);
            continue;
        }
        if (name == NULL) name = "";
        tool = registry_find(name);
        talk = tool != NULL && (tool->flags & TOOL_INTERACTIVE);
        if (talk) lineedit_settle();    /* not in the middle of a word */
        if ((*stop || util_interrupted()) && !shell_started(input)) {
            set_tool_result(results, id, str_get(S_M_NOT_RUN), 1);
            continue;
        }

        tool_display_start(name, input, talk);
        registry_execute(name, input, ag->config, &res);
        *ran = 1;
        tool_display_end(name, input, &res);
        if (ag->config->debug) {
            fprintf(stderr, "[debug] %s result: %lu bytes\n", name,
                    (unsigned long)strlen(res.text));
        }
        news = shell_job_news(NULL);
        if (news != NULL) {     /* a job ended: the user sees it here, the model below */
            strbuf_t sb;

            tool_display_note(news);
            strbuf_init(&sb);
            strbuf_appendf(&sb, "%s\n%s", res.text, news);
            free(news);
            if (!sb.oom) {
                free(res.text);
                res.text = strbuf_detach(&sb);
            }
            strbuf_free(&sb);
        }
        set_tool_result(results, id, res.text, res.is_error);
        tool_result_free(&res);
    }
    return results;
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
    ag->system_prompt = build_system_prompt(config->sub_agent);
    if (ag->system_prompt == NULL || build_frame(ag) != 0) {
        agent_cleanup(ag);
        return -1;
    }
    return 0;
}

/*
 * Set a config string (model or effort) and rebuild the request frame.
 * Out of memory: the old value and frame stay; -1.
 */
static int set_and_rebuild(agent_t *ag, char *field, size_t size, const char *value)
{
    char old[MAX_MODEL_LEN];

    util_strncpy_safe(old, field, sizeof(old));
    util_strncpy_safe(field, value, size);
    if (build_frame(ag) == 0) return 0;
    util_strncpy_safe(field, old, size);
    return -1;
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
    shell_jobs_stop();
    transcript_truncate(&ag->transcript, 0);    /* also resets compact_from */
    free(ag->transcript.undo_json);
    ag->transcript.undo_json = NULL;
    put_off(ag, 0);
}

void agent_cleanup(agent_t *ag)
{
    agent_reset(ag);
    free(ag->transcript.msgs);
    strbuf_free(&ag->frame);
    free(ag->system_prompt);
    ag->transcript.msgs = NULL;
    ag->transcript.cap = 0;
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
 * alternation; the message it replaced is kept in undo_json.
 */
static int turn_begin(agent_t *ag, const char *user_text)
{
    transcript_t *t = &ag->transcript;
    transcript_msg_t *m;
    cJSON *content = cJSON_CreateArray();
    char *text;
    char *json = NULL;

    add_text_block(content, user_text);
    if (!transcript_last_is_user(t)) return transcript_add_user(ag, content);
    /* Rare: put the text block before the "]}" at the end of the last message. */
    m = &t->msgs[t->n - 1];
    text = cJSON_PrintUnformatted(content);
    cJSON_Delete(content);
    if (text != NULL) json = (char *)malloc(m->len + strlen(text) + 1);
    if (json != NULL) {
        t->undo_json = m->json;
        m->len = sprintf(json, "%.*s%s%s}", (int)m->len - 2, m->json,
                         m->json[m->len - 3] == '[' ? "" : ",", text + 1);
        m->json = json;
    }
    free(text);
    return json != NULL ? AGENT_OK : set_error(ag, "Out of memory");
}

static void print_note(const char *s)
{
    spinner_stop();             /* a reply that came whole put it back below the text */
    printf("%s", term_c(C_YELLOW));
    term_wrap(stdout, s, 0);
    printf("%s\n", term_c(C_RESET));
    spinner_blank();            /* the spinner's blank line is used up */
}

/*
 * What the user sent while the tools ran goes to the model with their results,
 * as text after them in the same message (the API wants it there).
 */
static int add_sent(agent_t *ag)
{
    strbuf_t sb;
    int rc = AGENT_OK;

    strbuf_init(&sb);
    if (lineedit_take(&sb, 0)) {
        rc = sb.oom ? set_error(ag, "Out of memory") : turn_begin(ag, sb.data);
        tool_display_reset();
    }
    strbuf_free(&sb);
    return rc;
}

/*
 * The user stopped the turn. All that came stays, every tool call in it has a
 * result, and the model is told; the next message joins this one.
 */
static int user_stopped(agent_t *ag)
{
    transcript_t *t = &ag->transcript;

    free(t->undo_json);
    t->undo_json = NULL;
    if (g_compacting) put_off(ag, ag->put_off + 100000);    /* or it starts again at once */
    return turn_begin(ag, str_get(S_M_STOPPED)) == AGENT_OK ? AGENT_INTERRUPTED : AGENT_ERR;
}

int agent_run(agent_t *ag, const char *user_text)
{
    char cut[128];
    transcript_t *t = &ag->transcript;
    transcript_msg_t *m;
    cJSON *resp;
    cJSON *content;
    cJSON *msg;
    const char *s;
    const char *stop_reason;
    int mark;
    int tools_ran = 0;
    int refused = 0;
    int cuts = 0;               /* replies in a row cut off in a tool call */
    int rc;
    int flags;
    int stop;
    int halted;

    ag->error[0] = '\0';
    util_clear_interrupt();
    transcript_forget(t);
    mark = t->n;                /* where the turn starts, for the rollback */
    free(t->undo_json);
    t->undo_json = NULL;
    ag->forgot = 1;
    if (turn_begin(ag, user_text) != AGENT_OK) {
        return AGENT_ERR;
    }
    ag->forgot = 0;
    tool_display_reset();       /* the user's message is above */

    for (;;) {                  /* until the model is done or stuck, or the user stops it */
        if (tools_ran && transcript_last_is_user(t)) transcript_forget(t);
        /* A blank line below the user's message, or the tool calls */
        spinner_start(NULL);
        rc = call_api(ag, &resp, &flags);
        spinner_stop();
        if (rc == AGENT_ERR) goto fail;
        halted = rc == AGENT_INTERRUPTED;
        if (resp == NULL) return user_stopped(ag);
        note_usage(ag, resp);   /* (halted: what it had read, as the reply's start says) */
        stop_reason = json_str(resp, "stop_reason");
        if (stop_reason == NULL) stop_reason = "";
        content = cJSON_GetObjectItem(resp, "content");

        rc = AGENT_ERR;
        if (strcmp(stop_reason, "refusal") == 0) {
            /* Never run tools from a refused turn, and keep it out of the transcript. */
            s = json_str(cJSON_GetObjectItem(resp, "stop_details"), "category");
            if (!(flags & API_F_SHOWN)) print_text_blocks(content);
            if (s != NULL && s[0] != '\0' && strlen(s) < 40
                && strspn(s, "abcdefghijklmnopqrstuvwxyz_") == strlen(s)) {
                snprintf(ag->error, sizeof(ag->error), str_get(S_M_REFUSED_WHY), s);
            } else {
                set_error(ag, str_get(S_M_REFUSED));
            }
            cJSON_Delete(resp);
            refused = 1;        /* perhaps for what came with the message: drop that too */
            goto fail;
        }

        /*
         * Keep the assistant message exactly as returned (printed once). One
         * that says nothing is left out: the API refuses an empty message.
         */
        if (content->child != NULL && transcript_append(ag, "assistant", content) != 0) {
            cJSON_Delete(resp);
            goto fail;
        }
        if (has_block(content, "compaction")) {
            t->compact_from = t->n - 1;     /* later requests start here */
            put_off(ag, 0);
        }
        if (!(flags & API_F_SHOWN)) print_text_blocks(content);

        stop = 0;
        msg = NULL;
        if (halted) {               /* calls that came whole: they did not run */
            if (has_block(content, "tool_use")) {
                msg = run_tools(ag, content, str_get(S_M_NOT_RUN), &stop, &tools_ran);
            }
            stop = 1;
        } else if (strcmp(stop_reason, "pause_turn") == 0) {
            /* the server paused a long turn; send it back to resume */
        } else if (!has_block(content, "tool_use")) {
            if (strcmp(stop_reason, "max_tokens") == 0) {
                snprintf(cut, sizeof(cut), str_get(S_M_CUT_REPLY), ag->config->max_tokens);
                print_note(cut);
            }
            cJSON_Delete(resp);
            return AGENT_OK;    /* end_turn, stop_sequence, ... */
        } else if (strcmp(stop_reason, "max_tokens") == 0 || (flags & API_F_BAD_INPUT)) {
            /* The last tool call may be incomplete: answer all without running. */
            msg = run_tools(ag, content,
                str_get(S_M_CUT_CALL), &stop, &tools_ran);
            stop = -1;
        } else {
            msg = run_tools(ag, content, NULL, &stop, &tools_ran);
            cuts = 0;
        }
        cJSON_Delete(resp);
        if (msg != NULL && transcript_add_user(ag, msg) != 0) {
            goto fail;
        }
        if (tools_ran) {            /* what the turn began with stays */
            free(t->undo_json);
            t->undo_json = NULL;
        }
        if (stop < 0) {
            if (++cuts == 3) {      /* it may never end; the next message goes on from here */
                return set_error(ag, str_get(S_M_THREE_CUTS));
            }
            print_note(str_get(S_M_CUT_RETRY));
            tool_display_reset();
        } else if (stop) {
            return user_stopped(ag);
        } else if (msg != NULL && tools_ran && add_sent(ag) != AGENT_OK) {
            goto fail;
        }
    }

fail:
    /*
     * Nothing ran: forget the whole turn, so the next attempt starts clean.
     * Something ran: the transcript must keep those results; if it ends on
     * an assistant message, drop it (it may hold unanswered tool calls).
     * What was sent with the results goes too if the model refused it.
     */
    if (!tools_ran) {
        ag->forgot = !refused;
        transcript_truncate(t, mark);
    } else if (t->n > 0 && !transcript_last_is_user(t)) {
        transcript_truncate(t, t->n - 1);
    }
    if (t->undo_json != NULL && (!tools_ran || refused)) {
        m = &t->msgs[t->n - 1];
        free(m->json);
        m->json = t->undo_json;
        m->len = strlen(m->json);
        t->undo_json = NULL;
    }
    return rc;
}
