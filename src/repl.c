/*
 * repl.c - Interactive prompt, slash commands and one-shot mode
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "repl.h"
#include "agent.h"
#include "apikey.h"
#include "tool_display.h"
#include "util.h"
#include "tools/files.h"
#include "ui/ui_caps.h"
#include "ui/ui_logo.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* ------------------------------------------------------------------ */
/* Banner                                                              */
/* ------------------------------------------------------------------ */

static void print_banner(void)
{
    ui_logo_t logo;

    if (ui_caps_is_dumb() || !isatty(STDOUT_FILENO)) {
        ui_logo_render_static();
        return;
    }
    ui_logo_init(&logo);
    ui_logo_start(&logo);
    while (!ui_logo_is_done(&logo) && !util_interrupted()) {
        ui_logo_render(&logo);
        util_sleep_ms(ui_logo_get_delay(&logo));
        ui_logo_tick(&logo);
    }
    ui_logo_finish(&logo);
}

static void print_status_line(const config_t *config)
{
    printf("%scodeosx %s  model %s", display_c(C_DIM), CODEOSX_VERSION, config->model);
    if (config->fallbacks) printf("  (server-side fallback on; CODEOSX_FALLBACKS=0 disables)");
    printf("%s\n", display_c(C_RESET));
    if (config->auto_approve) {
        printf("%sTools run without asking (--yes).%s\n", display_c(C_YELLOW),
               display_c(C_RESET));
    }
    printf("%sType /help for commands. Ctrl-C interrupts; Ctrl-D exits.%s\n",
           display_c(C_DIM), display_c(C_RESET));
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
    char chunk[1024];

    strbuf_init(out);
    for (;;) {
        size_t n;
        if (fgets(chunk, sizeof(chunk), stdin) == NULL) {
            int intr = util_interrupted();
            clearerr(stdin);
            if (intr) return READ_INTR;
            return out->len > 0 ? READ_OK : READ_EOF;
        }
        n = strlen(chunk);
        if (n > 0 && chunk[n - 1] == '\n') {
            chunk[--n] = '\0';
            if (n > 0 && chunk[n - 1] == '\\') {
                strbuf_append(out, chunk, n - 1);
                strbuf_appends(out, "\n");
                printf(". ");
                fflush(stdout);
                continue;
            }
            strbuf_append(out, chunk, n);
            return READ_OK;
        }
        strbuf_append(out, chunk, n);
    }
}

static void print_help(void)
{
    printf("\nCommands:\n"
           "  /help        Show this help\n"
           "  /clear       Start a new conversation\n"
           "  /auto on     Run tools without asking (off: ask again)\n"
           "  /usage       Tokens used so far\n"
           "  /quit        Exit (or Ctrl-D)\n"
           "\nEnd a line with \\ to continue the message on the next line.\n"
           "Ctrl-C interrupts the model or a running command.\n");
}

/* Returns 1 to exit, 0 otherwise. */
static int handle_command(agent_t *ag, const char *cmd)
{
    if (strcmp(cmd, "/quit") == 0 || strcmp(cmd, "/exit") == 0) {
        return 1;
    } else if (strcmp(cmd, "/help") == 0) {
        print_help();
    } else if (strcmp(cmd, "/clear") == 0) {
        agent_reset(ag);
        files_reset_state();    /* files read before do not count as read now */
        printf("Conversation cleared.\n");
    } else if (strcmp(cmd, "/auto on") == 0 || strcmp(cmd, "/control auto") == 0) {
        approval_set_auto(&ag->approval, 1);
        printf("Tools now run without asking.\n");
    } else if (strcmp(cmd, "/auto off") == 0 || strcmp(cmd, "/control ask") == 0) {
        approval_set_auto(&ag->approval, 0);
        approval_reset(&ag->approval);
        printf("Tools that change things will ask first.\n");
    } else if (strcmp(cmd, "/usage") == 0) {
        printf("Tokens: %ld in (%ld from cache), %ld out\n",
               ag->usage_in, ag->usage_cache_read, ag->usage_out);
    } else {
        printf("Unknown command. Type /help.\n");
    }
    return 0;
}

static void report(agent_t *ag, int rc)
{
    if (rc == AGENT_INTERRUPTED) {
        printf("\n%s[interrupted]%s\n", display_c(C_YELLOW), display_c(C_RESET));
    } else if (rc != AGENT_OK) {
        fprintf(stderr, "\n%sError:%s %s\n", display_c(C_RED), display_c(C_RESET),
                agent_error(ag));
        if (strstr(agent_error(ag), "API error 401") != NULL
            && ag->config->api_key_source >= KEY_FROM_SAVED) {
            fprintf(stderr, "The saved API key was rejected. Run codeosx --logout, then "
                            "start codeosx again to enter a new one.\n");
        }
    }
}

int repl_run_interactive(config_t *config, tool_registry_t *registry)
{
    agent_t ag;
    strbuf_t line;
    int r;
    int ctrl_c = 0;

    if (agent_init(&ag, config, registry) != 0) {
        fprintf(stderr, "Error: out of memory\n");
        return 1;
    }
    print_banner();
    util_clear_interrupt();
    if (apikey_resolve(config, 1) != 0) {
        agent_cleanup(&ag);
        return 1;
    }
    print_status_line(config);

    for (;;) {
        printf("\n%s>%s ", display_c(C_BOLD), display_c(C_RESET));
        fflush(stdout);
        r = read_input(&line);
        if (r == READ_EOF) {
            strbuf_free(&line);
            printf("\n");
            break;
        }
        if (r == READ_INTR) {
            strbuf_free(&line);
            util_clear_interrupt();
            if (ctrl_c) {
                printf("\n");
                break;
            }
            ctrl_c = 1;
            printf("\n%s(Ctrl-C again or /quit to exit)%s", display_c(C_DIM),
                   display_c(C_RESET));
            continue;
        }
        ctrl_c = 0;
        if (line.oom) {
            strbuf_free(&line);
            fprintf(stderr, "Error: out of memory\n");
            continue;
        }
        if (line.len == 0) {
            strbuf_free(&line);
            continue;
        }
        if (line.data[0] == '/') {
            int quit = handle_command(&ag, line.data);
            strbuf_free(&line);
            if (quit) break;
            continue;
        }
        report(&ag, agent_run(&ag, line.data));
        strbuf_free(&line);
        util_clear_interrupt();
    }
    agent_cleanup(&ag);
    return 0;
}

int repl_run_once(config_t *config, tool_registry_t *registry, const char *prompt)
{
    agent_t ag;
    int rc;

    if (apikey_resolve(config, 1) != 0) {
        return 1;
    }
    if (agent_init(&ag, config, registry) != 0) {
        fprintf(stderr, "Error: out of memory\n");
        return 1;
    }
    rc = agent_run(&ag, prompt);
    report(&ag, rc);
    agent_cleanup(&ag);
    return rc == AGENT_OK ? 0 : (rc == AGENT_INTERRUPTED ? 130 : 1);
}
