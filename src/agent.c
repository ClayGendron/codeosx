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

/* Models that accept server-side fallback (beta). */
static const char *FALLBACK_MODELS[] = {
    "claude-opus-5-5", "claude-fable-5-2", "claude-fable-5-1",
    "claude-opus-5", "claude-sonnet-5-5", NULL
};
#define FALLBACK_BETA "server-side-fallback-2026-07-01"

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

static cJSON *last_message(agent_t *ag)
{
    int n = cJSON_GetArraySize(ag->messages);
    return n > 0 ? cJSON_GetArrayItem(ag->messages, n - 1) : NULL;
}

static const char *msg_role(const cJSON *msg)
{
    const cJSON *r = cJSON_GetObjectItem(msg, "role");
    return cJSON_IsString(r) ? r->valuestring : "";
}

static void truncate_messages(agent_t *ag, int keep)
{
    while (cJSON_GetArraySize(ag->messages) > keep) {
        cJSON_DeleteItemFromArray(ag->messages, cJSON_GetArraySize(ag->messages) - 1);
    }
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

static int model_has_fallback(const char *model)
{
    int i;
    for (i = 0; FALLBACK_MODELS[i] != NULL; i++) {
        if (strcmp(model, FALLBACK_MODELS[i]) == 0) return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* One API call                                                        */
/* ------------------------------------------------------------------ */

static int call_api(agent_t *ag, cJSON **response)
{
    cJSON *req;
    cJSON *cc;
    char *body;
    char *text;
    const char *beta;
    int rc;

    *response = NULL;
    req = cJSON_CreateObject();
    cJSON_AddStringToObject(req, "model", ag->config->model);
    cJSON_AddNumberToObject(req, "max_tokens", ag->config->max_tokens);
    cJSON_AddStringToObject(req, "system", ag->system_prompt);
    /* References: the request borrows, it does not copy or own. */
    cJSON_AddItemReferenceToObject(req, "tools", ag->tools);
    cJSON_AddItemReferenceToObject(req, "messages", ag->messages);
    cc = cJSON_CreateObject();
    cJSON_AddStringToObject(cc, "type", "ephemeral");
    cJSON_AddItemToObject(req, "cache_control", cc);
    beta = NULL;
    if (ag->config->fallbacks && model_has_fallback(ag->config->model)) {
        cJSON_AddStringToObject(req, "fallbacks", "default");
        beta = FALLBACK_BETA;
    }

    body = cJSON_PrintUnformatted(req);
    cJSON_Delete(req);
    if (body == NULL) {
        util_strncpy_safe(ag->error, "Out of memory building the request",
                          sizeof(ag->error));
        return AGENT_ERR;
    }
    if (ag->config->debug) {
        fprintf(stderr, "[debug] request: %lu bytes, %d messages\n",
                (unsigned long)strlen(body), cJSON_GetArraySize(ag->messages));
    }

    rc = api_messages(body, beta, &text, ag->error, sizeof(ag->error));
    free(body);
    if (rc == API_INTERRUPTED) return AGENT_INTERRUPTED;
    if (rc != API_OK) return AGENT_ERR;

    *response = cJSON_Parse(text);
    free(text);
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
    const cJSON *m = cJSON_GetObjectItem(resp, "model");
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
    ag->messages = cJSON_CreateArray();
    ag->tools = registry_tools_json(registry);
    ag->system_prompt = build_system_prompt();
    if (ag->messages == NULL || ag->tools == NULL || ag->system_prompt == NULL) {
        agent_cleanup(ag);
        return -1;
    }
    return 0;
}

void agent_reset(agent_t *ag)
{
    truncate_messages(ag, 0);
    approval_reset(&ag->approval);
}

void agent_cleanup(agent_t *ag)
{
    cJSON_Delete(ag->messages);
    cJSON_Delete(ag->tools);
    free(ag->system_prompt);
    ag->messages = NULL;
    ag->tools = NULL;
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
    cJSON *last;

    ag->error[0] = '\0';
    util_clear_interrupt();

    /*
     * If the previous turn ended on tool results that were never sent
     * (declined, interrupted), the new text joins that user message:
     * the API requires user/assistant alternation.
     */
    mark = cJSON_GetArraySize(ag->messages);
    last = last_message(ag);
    merged = 0;
    if (last != NULL && strcmp(msg_role(last), "user") == 0) {
        cJSON_AddItemToArray(cJSON_GetObjectItem(last, "content"), text_block(user_text));
        merged = 1;
    } else {
        cJSON *msg = cJSON_CreateObject();
        cJSON *content;
        cJSON_AddStringToObject(msg, "role", "user");
        content = cJSON_AddArrayToObject(msg, "content");
        cJSON_AddItemToArray(content, text_block(user_text));
        cJSON_AddItemToArray(ag->messages, msg);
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
            print_text_blocks(cJSON_GetObjectItem(resp, "content"));
            cJSON_Delete(resp);
            util_strncpy_safe(ag->error, "The model declined to continue with this request.",
                              sizeof(ag->error));
            rc = AGENT_ERR;
            goto fail;
        }

        /* Keep the assistant message exactly as returned. */
        content = cJSON_DetachItemFromObject(resp, "content");
        cJSON_Delete(resp);
        {
            cJSON *msg = cJSON_CreateObject();
            cJSON_AddStringToObject(msg, "role", "assistant");
            cJSON_AddItemToObject(msg, "content", content);
            cJSON_AddItemToArray(ag->messages, msg);
        }
        print_text_blocks(content);

        if (strcmp(stop_reason, "pause_turn") == 0) {
            continue;   /* the server paused a long turn; send it back to resume */
        }

        if (strcmp(stop_reason, "max_tokens") == 0) {
            if (!has_tool_use(content)) {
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
                cJSON_AddItemToArray(ag->messages, msg);
            }
            printf("%s[response cut off at max_tokens; asking the model to retry "
                   "in smaller steps]%s\n", display_c(C_YELLOW), display_c(C_RESET));
            continue;
        }

        if (!has_tool_use(content)) {
            return AGENT_OK;    /* end_turn, stop_sequence, ... */
        }

        stop = 0;
        cJSON_AddItemToArray(ag->messages, run_tools(ag, content, &stop, &tools_ran));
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
        if (merged) {
            cJSON *c = cJSON_GetObjectItem(last_message(ag), "content");
            cJSON_DeleteItemFromArray(c, cJSON_GetArraySize(c) - 1);
        }
    } else {
        last = last_message(ag);
        if (last != NULL && strcmp(msg_role(last), "assistant") == 0) {
            truncate_messages(ag, cJSON_GetArraySize(ag->messages) - 1);
        }
    }
    if (rc == AGENT_INTERRUPTED) {
        util_strncpy_safe(ag->error, "Interrupted", sizeof(ag->error));
    }
    return rc;
}
