/*
 * repl.c - Interactive prompt, slash commands and one-shot mode
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "repl.h"
#include "strpack.h"
#include "agent.h"
#include "apikey.h"
#include "lineedit.h"
#include "net.h"
#include "spinner.h"
#include "term.h"
#include "tool_display.h"
#include "util.h"
#include "tools/files.h"
#include "tools/registry.h"
#include "tools/shell.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>

/* ------------------------------------------------------------------ */
/* Banner                                                              */
/* ------------------------------------------------------------------ */

/* Printed once: no animation, nothing redrawn. */
static void print_banner(void)
{
    /* The logo is 42 columns wide */
    fputs(term_width() > 42 ? str_get(S_LOGO) : "CodeOSX", stdout);
    term_wrap(stdout, "\nA terminal AI agent for Mac OS X (v" CODEOSX_VERSION ")\n"
                      "Type /help for commands\n\n", 0);
}

/* A line (or more) for the user, word-wrapped; dim: as a note. */
static void say(int dim, const char *fmt, ...)
{
    char buf[640];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    fputs(term_c(dim ? C_DIM : ""), stdout);
    term_wrap(stdout, buf, 0);
    printf("%s\n", term_c(dim ? C_RESET : ""));
}

/* ------------------------------------------------------------------ */
/* Input                                                               */
/* ------------------------------------------------------------------ */

#define READ_OK    0
#define READ_EOF   1
#define READ_INTR  2

/*
 * Read one logical line of any length. A trailing backslash continues the
 * input on the next line (for multi-line messages). Returns READ_*.
 */
static int read_input(strbuf_t *out)
{
    int c;
    char ch;

    strbuf_init(out);
    for (;;) {
        c = getchar();
        if (c == EOF) {
            c = util_interrupted();
            clearerr(stdin);
            if (c) return READ_INTR;
            return out->len > 0 ? READ_OK : READ_EOF;
        }
        if (c == '\n') {
            if (out->len == 0 || out->data[out->len - 1] != '\\') return READ_OK;
            out->data[out->len - 1] = '\n';
            printf(". ");
            fflush(stdout);
            continue;
        }
        ch = (char)c;
        strbuf_append(out, &ch, 1);
    }
}

/* ------------------------------------------------------------------ */
/* /model, /effort, /cost, /status, /help                              */
/* ------------------------------------------------------------------ */

/* Index of s in list, or the list's length if it is not there. */
static int find(const char *const *list, const char *s)
{
    int i;

    for (i = 0; list[i] != NULL && strcmp(list[i], s) != 0; i++) {
    }
    return i;
}

/* "opus", or in full "opus (claude-opus-5-6)"; the id if it is not on the list. */
static const char *model_name(const char *id, int full)
{
    static char s[64];
    int n;

    if (config_models[find(config_models, id)] == NULL) return id;
    n = config_name_len(id);
    sprintf(s, "%.*s (%s)", n, id + 7, id);
    if (!full) s[n] = '\0';
    return s;
}

/* An amount in agent_t's unit (1e8 is a dollar) as "$1.25", or "<$0.01". */
static const char *money(char *out, double c)
{
    int less = c > 0 && c < 1e6;

    sprintf(out, "%s$%.2f", less ? "<" : "", less ? 0.01 : c / 1e8);
    return out;
}

/*
 * The list, numbered (cur in bold; models with their prices), a hint, then
 * "Number or name (Enter keeps opus): " and one line read into buf.
 * Returns it without surrounding spaces, or NULL if nothing was typed.
 */
static const char *pick(const char *const *list, const char *cur, char *buf, size_t size)
{
    char line[MAX_MODEL_LEN + 64];
    double cents[USED_ALL];
    char in[32];
    char out[32];
    size_t n;
    char *s;
    int i;
    int k = find(list, cur);
    int c;
    int models = list == config_models;

    if (models) printf("%18s%9s\n", "Input", "Output");
    for (i = 0; list[i] != NULL; i++) {
        printf("%s  %d. ", term_c(i == k ? C_BOLD : ""), i + 1);
        if (models) {
            agent_prices(list[i], 0, cents);
            printf("%-7s%6s%9s", model_name(list[i], 0), money(in, cents[USED_IN] * 1e6),
                   money(out, cents[USED_OUT] * 1e6));
        } else {
            printf("%s", list[i]);
        }
        printf("%s%s\n", i == k ? "  (current)" : "", term_c(i == k ? C_RESET : ""));
    }
    say(0, str_get(models ? S_MODEL_HINT : S_EFFORT_HINT));
    snprintf(line, sizeof(line), "\nNumber or name (Enter keeps %s): ",
             models ? model_name(cur, 0) : *cur != '\0' ? cur : "default");
    term_wrap(stdout, line, 0);
    fflush(stdout);
    if (fgets(buf, (int)size, stdin) == NULL) {
        clearerr(stdin);
        util_clear_interrupt();
        /* Ctrl-C, then Enter before we got here: the terminal echoed it */
        if (ioctl(STDIN_FILENO, FIONREAD, &k) == 0 && k > 0) {
            tcflush(STDIN_FILENO, TCIFLUSH);
        } else {
            printf("\n");
        }
        return NULL;
    }
    n = strlen(buf);
    if (n > 0 && buf[n - 1] != '\n') {     /* longer than buf: drop the rest */
        while ((c = getchar()) != EOF && c != '\n') {
        }
    }
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == ' ')) buf[--n] = '\0';
    for (s = buf; *s == ' '; s++) {
    }
    return *s != '\0' ? s : NULL;
}

/* "1".."9": that entry of list if there is one; else arg itself. */
static const char *by_number(const char *const *list, const char *arg)
{
    int i = arg[0] - '1';

    if (i >= 0 && i < 9 && arg[1] == '\0' && i < find(list, "")) return list[i];
    return arg;
}

static void model_command(agent_t *ag, const char *arg)
{
    char buf[MAX_MODEL_LEN + 2];
    const char *model = ag->config->model;
    const char *name;
    size_t i;

    if (ag->transcript.n > 0) {
        say(0, "Model: %s", model_name(model, 1));
        say(1, str_get(S_MODEL_LATER));
        return;
    }
    if (*arg == '\0' && (arg = pick(config_models, model, buf, sizeof(buf))) == NULL) return;
    name = by_number(config_models, arg);
    if (name == arg && arg[strspn(arg, "0123456789")] == '\0') {
        say(0, str_get(S_MODEL_NONE), arg);
        return;
    }
    if (config_model(name) != NULL) name = config_model(name);
    for (i = 0; name[i] > ' ' && (unsigned char)name[i] < 0x7f; i++) {
    }
    if (name[i] != '\0' || i == 0 || i >= MAX_MODEL_LEN || name[0] == '/') {
        say(0, str_get(S_MODEL_BAD));
        return;
    }
    if (agent_set_model(ag, name) != 0) {
        say(0, "Not changed (out of memory).");
        return;
    }
    say(0, "Model: %s", model_name(name, 1));
    if (model_name(name, 0) == name) say(1, str_get(S_MODEL_OTHER));
}

static void effort_command(agent_t *ag, const char *arg)
{
    char buf[16];
    const char *e = ag->config->effort;
    const char *cur = e[0] != '\0' ? e : "default";
    size_t n;

    if (*arg == '\0' && (arg = pick(config_efforts, e, buf, sizeof(buf))) == NULL) return;
    arg = by_number(config_efforts, arg);
    if (strlen(arg) >= sizeof(buf)) arg = "?";
    memmove(buf, arg, strlen(arg) + 1);
    n = strlen(buf);
    while (n > 0 && buf[n - 1] == ' ') buf[--n] = '\0';
    if (!config_effort_ok(buf)) {
        say(0, str_get(S_EFFORT_BAD));
        return;
    }
    if (strcmp(buf, e) == 0) {
        say(0, "Effort: %s (unchanged)", cur);
        return;
    }
    if (agent_set_effort(ag, buf) != 0) {
        say(0, "Not changed (out of memory).");
        return;
    }
    say(0, "Effort: %s", buf[0] != '\0' ? buf : "default (the API chooses)");
    if (!agent_takes_effort(ag)) {
        say(1, str_get(S_EFFORT_NONE), ag->config->model);
    } else if (ag->transcript.n > 0) {
        say(1, str_get(S_EFFORT_LATER));
    }
}

/* What the session has used and what that costs, by kind of tokens. */
static void cost_command(const agent_t *ag)
{
    const char *name = "Input\0Cache writes\0Cache reads\0Output\0Total";
    char num[32];
    char count[48];
    char cost[32];
    const char *s;
    char *p;
    int unknown = ag->unpriced[0] != '\0';
    int i;
    int k;

    if (ag->tokens[USED_ALL] == 0) {
        say(0, str_get(S_COST_ZERO));
        return;
    }
    printf("%28s%10s\n", "Tokens", "Cost");
    for (i = 0; i <= USED_ALL; i++, name += strlen(name) + 1) {
        k = sprintf(num, "%.0f", ag->tokens[i]);
        for (s = num, p = count; k > 0; ) {     /* 1234567 as 1,234,567 */
            *p++ = *s++;
            if (--k % 3 == 0 && k > 0) *p++ = ',';
        }
        *p = '\0';
        money(cost, ag->cost[i]);
        printf("%s  %-13s%13s%10s%s\n", term_c(i == USED_ALL ? C_BOLD : ""), name, count,
               unknown && ag->cost[USED_ALL] == 0 ? "?" : cost,
               term_c(i == USED_ALL ? C_RESET : ""));
    }
    if (unknown) say(0, str_get(S_COST_UNKNOWN), ag->unpriced);
    say(1, str_get(S_COST_NOTE));
}

static void print_help(void)
{
    int i;

    for (i = 0; i < 2; i++) {
        printf("%s%s%s\n", term_c(C_BOLD), i == 0 ? "Commands:" : "\nKeys:", term_c(C_RESET));
        term_wrap(stdout, str_get(i == 0 ? S_HELP_CMDS : S_HELP_KEYS), 0);
    }
}

static void status_command(const agent_t *ag)
{
    const config_t *c = ag->config;
    char cwd[1024];
    char tls[512];
    char cost[32];
    char out[2600];

    if (getcwd(cwd, sizeof(cwd)) == NULL) strcpy(cwd, "?");
    if (c->use_https) {
        net_tls_status(tls, sizeof(tls));
    } else {
        strcpy(tls, "off (CODEOSX_USE_HTTPS=0)");
    }
    snprintf(out, sizeof(out), str_get(S_STATUS), model_name(c->model, 1),
             c->effort[0] != '\0' ? c->effort : "default",
             agent_takes_effort(ag) ? "" : "  (not sent: this model has none)",
             ag->unpriced[0] != '\0' ? "not known" : money(cost, ag->cost[USED_ALL]), cwd,
             c->api_key_source == KEY_FROM_ENV ? "ANTHROPIC_API_KEY" : apikey_store_name(),
             tls, CODEOSX_VERSION);
    term_wrap(stdout, out, 0);
}

/*
 * What the user said in a turn that failed before the model did anything, if
 * they said more meanwhile: that may make no sense without it.
 */
static strbuf_t g_again;

/*
 * !COMMAND: run it the way the model's shell tool does, shown the same way,
 * and add the command and its output to pending. Returns 1 if they are to be
 * sent now, 0 if the user stopped it: then they go with the next message.
 */
static int shell_command(agent_t *ag, const char *cmd, strbuf_t *pending)
{
    cJSON *input = cJSON_CreateObject();
    tool_result_t res;

    while (*cmd == ' ') cmd++;
    if (input == NULL || cJSON_AddStringToObject(input, "command", cmd) == NULL) {
        cJSON_Delete(input);
        fprintf(stderr, "Error: out of memory\n");
        return 0;
    }
    tool_result_init(&res);
    term_echo(0);
    lineedit_turn(shell_wakes && !ag->config->debug);
    tool_display_reset();
    tool_display_start("bash", input, 0);
    shell_own = 1;
    registry_execute("bash", input, ag->config, &res);
    shell_own = 0;
    res.by_user = 1;
    tool_display_end("bash", input, &res);
    lineedit_turn(0);
    strbuf_appends(pending, "<user-shell-command>\n$ ");
    strbuf_appends(pending, cmd);
    strbuf_appends(pending, "\n");
    strbuf_appends(pending, res.text != NULL ? res.text : "");
    strbuf_appends(pending, "\n</user-shell-command>\n\n");
    tool_result_free(&res);
    cJSON_Delete(input);
    return !util_interrupted();
}

/*
 * Like the terminal's clear, without erasing anything: from the start of
 * a line below a blank one, newlines push the screen up into the
 * scrollback (that line becomes the screen's first, so the blank line
 * stays in the scrollback), the cursor goes to the top, then the banner.
 * Ctrl-L at the prompt, too.
 */
static void clear_screen(void)
{
    int rows = term_height();

    if (rows < 2) rows = 24;
    while (--rows > 0) putchar('\n');
    printf("\033[H");
    print_banner();
}

#define CMD_DONE     0
#define CMD_QUIT     1

/* cmd is name alone or name, spaces, an argument: the argument; else NULL. */
static const char *word(const char *cmd, const char *name)
{
    size_t n = strlen(name);

    if (strncmp(cmd, name, n) != 0 || (cmd[n] != '\0' && cmd[n] != ' ')) return NULL;
    for (cmd += n; *cmd == ' '; cmd++) {
    }
    return cmd;
}

static int handle_command(agent_t *ag, const char *cmd, strbuf_t *pending)
{
    const char *arg;

    if (strcmp(cmd, "/quit") == 0 || strcmp(cmd, "/exit") == 0) return CMD_QUIT;
    putchar('\n');             /* a blank line between the command and its answer */
    if ((arg = word(cmd, "/model")) != NULL) {
        model_command(ag, arg);
    } else if (strcmp(cmd, "/help") == 0) {
        print_help();
    } else if (strcmp(cmd, "/clear") == 0) {
        strbuf_free(pending);
        strbuf_free(&g_again);
        agent_reset(ag);
        files_reset_state();    /* files read before do not count as read now */
        tool_display_forget();
        if (isatty(STDOUT_FILENO) && !term_is_dumb()) {
            term_echo(0);       /* keys typed now wait for the prompt */
            clear_screen();     /* the blank line above stays in the scrollback */
        }
        say(1, str_get(S_NEW_CHAT), model_name(ag->config->model, 0));
    } else if ((arg = word(cmd, "/effort")) != NULL) {
        effort_command(ag, arg);
    } else if (strcmp(cmd, "/show") == 0) {
        if (!tool_display_show()) say(0, "No tool call to show yet.");
    } else if (strcmp(cmd, "/status") == 0) {
        status_command(ag);
    } else if (strcmp(cmd, "/cost") == 0 || strcmp(cmd, "/usage") == 0) {
        cost_command(ag);
    } else {
        say(0, str_get(S_NO_COMMAND));
    }
    return CMD_DONE;
}

static void report(agent_t *ag, int rc)
{
    /* A blank line above, unless the spinner left one */
    const char *gap = rc != AGENT_OK && spinner_blank() ? "" : "\n";

    if (rc == AGENT_INTERRUPTED) {
        printf("%s%s[interrupted]%s\n", gap, term_c(C_YELLOW), term_c(C_RESET));
    } else if (rc != AGENT_OK) {
        fflush(stdout);
        fputs(gap, stderr);
        term_error(agent_error(ag));
        if (strstr(agent_error(ag), "API error 401") != NULL
            && ag->config->api_key_source >= KEY_FROM_SAVED) {
            term_wrap(stderr, str_get(S_M_KEY_REJECTED), 0);
        }
    }
}

/*
 * Background jobs that ended: shown now, and told to the model with the next
 * message. Returns 1 if it should be told right away.
 */
static int job_news(strbuf_t *pending)
{
    int wake;
    char *news = shell_job_news(&wake);

    if (news == NULL) return 0;
    tool_display_note(news);
    strbuf_appendf(pending, "%s\n\n", news);
    free(news);
    return wake;
}

int repl_run_interactive(config_t *config)
{
    agent_t ag;
    strbuf_t line;
    strbuf_t pending;               /* !COMMAND output, ended jobs: start the next message */
    int r;
    int gap;                        /* a blank line is due before the prompt */
    int ctrl_c = 0;
    int woken;                      /* a job's end starts the turn, not the user */
    int stopped = 0;                /* the user stopped the last turn: it does not */
    size_t keep;                    /* length of pending in the message */
    int box = lineedit_usable();    /* the line editor; else a plain prompt */
    int keys = 0;                   /* Esc is seen while the model works */

    strbuf_init(&pending);
    strbuf_init(&line);
    /* All output of a step in one write, so the prompt does not flicker */
    if (box) setvbuf(stdout, NULL, _IOFBF, 8192);
    if (agent_init(&ag, config) != 0) {
        fprintf(stderr, "Error: out of memory\n");
        return 1;
    }
    print_banner();
    lineedit_clear = clear_screen;
    lineedit_idle = shell_jobs_ended;
    term_echo(1);
    util_clear_interrupt();
    if (apikey_resolve(config, 1) != 0) {
        agent_cleanup(&ag);
        return 1;
    }
    /* The banner ends with a blank line; the key prompt does not */
    gap = config->api_key_source == KEY_FROM_PROMPT;

    for (;; strbuf_free(&line)) {
        shell_wakes = box;
        if (util_interrupted()) {   /* what ran was stopped: with Ctrl-C, for good */
            stopped = 1;
            if (keys && util_interrupted() == UTIL_CTRL_C) break;
            util_clear_interrupt();
        }
        if (!box) job_news(&pending);
        /* A blank line, then "> " (on Enter the message turns grey in place) */
        if (!spinner_blank() && gap) putchar('\n');     /* (an empty reply left one) */
        gap = 1;
        r = LE_FAIL;
        if (box) {
            r = lineedit_read(&line);
            if (r == LE_FAIL) {
                strbuf_free(&line);
                box = 0;
            }
        }
        if (r == LE_FAIL) {
            term_echo(1);
            printf("%s>%s ", term_c(C_BOLD), term_c(C_RESET));
            fflush(stdout);
            r = read_input(&line);
            if (r == READ_OK && !isatty(STDIN_FILENO)) {
                /* Piped: nothing echoed it, and output starts on a new line */
                term_safe(line.data != NULL ? line.data : "", 0);
                printf("\n");
            }
        }
        keys = box && !config->debug;
        woken = 0;
        if (r == LE_WAKE) {             /* a job ended while no key came */
            term_echo(0);
            tool_display_top = 1;       /* a blank line is above */
            woken = job_news(&pending) && !stopped;
            if (!woken) continue;
            r = READ_OK;
        }
        if (r == READ_INTR) {
            util_clear_interrupt();
            if (box && lineedit_typed) ctrl_c = 0;  /* keys since the hint: ask again */
            if (!ctrl_c) {
                ctrl_c = 1;
                if (!box) putchar('\n');        /* (else on the line "> " was on) */
                printf("%sPress Ctrl-C again to exit%s\n", term_c(C_DIM), term_c(C_RESET));
                continue;
            }
        }
        if (r != READ_OK) {             /* EOF, or Ctrl-C twice */
            if (!box) printf("\n");
            break;
        }
        ctrl_c = 0;
        if (line.oom) goto oom;
        if (woken) goto send;
        if (line.len == 0) continue;
        if (line.data[0] == '/') {
            if (handle_command(&ag, line.data, &pending) == CMD_QUIT) break;
            util_clear_interrupt();     /* (Ctrl-C at its question: only that) */
            continue;
        }
        if (line.data[0] == '!' && (!box || lineedit_shell)) {
            if (line.data[strspn(line.data + 1, " \t") + 1] == '\0') {
                say(0, "\nType a command after !, for example !ls");
                continue;
            }
            if (!shell_command(&ag, line.data + 1, &pending)) continue;
            line.data[line.len = 0] = '\0';     /* its output is the message */
            lineedit_take(&line, 0);            /* and what was sent meanwhile */
        }
        job_news(&pending);
        stopped = 0;                /* the end of a job may wake the model again */
send:
        keep = pending.len;
        if (!woken && g_again.len > 0) {
            strbuf_append(&pending, g_again.data, g_again.len);
            strbuf_free(&g_again);
        }
        if (pending.len > 0) {      /* what the user ran, then the message */
            strbuf_appends(&pending, woken ? str_get(S_M_NOT_THE_USER) : line.data);
            strbuf_free(&line);
            line = pending;
            strbuf_init(&pending);
            if (line.oom) goto oom;
        }
        term_echo(0);               /* echo stays off until the next prompt */
        lineedit_turn(keys);        /* (debug notes would land in the prompt) */
        r = agent_run(&ag, line.data);
        lineedit_turn(0);
        report(&ag, r);
        if (ag.forgot && !woken && lineedit_waiting()) {
            strbuf_appendf(&g_again, "%s\n", line.data + keep);
        }
        if (ag.forgot && keep > 0) {            /* the next message takes it along */
            line.data[line.len = keep] = '\0';
            pending = line;
            strbuf_init(&line);
        }
        continue;
oom:
        fprintf(stderr, "Error: out of memory\n");
    }
    strbuf_free(&line);
    term_echo(1);
    strbuf_free(&pending);
    strbuf_free(&g_again);
    agent_cleanup(&ag);
    return 0;
}

int repl_run_once(config_t *config, const char *prompt)
{
    agent_t ag;
    int rc;

    if (apikey_resolve(config, 1) != 0) {
        return 1;
    }
    if (agent_init(&ag, config) != 0) {
        fprintf(stderr, "Error: out of memory\n");
        return 1;
    }
    tool_display_top = !isatty(STDOUT_FILENO);
    rc = agent_run(&ag, prompt);
    report(&ag, rc);
    agent_cleanup(&ag);
    return rc == AGENT_OK ? 0 : (rc == AGENT_INTERRUPTED ? 130 : 1);
}
