/*
 * main.c - CodeOSX entry point
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "apikey.h"
#include "util.h"
#include "api.h"
#include "cli.h"
#include "syntax.h"
#include "tools/registry.h"
#include "tools/files.h"
#include "tools/shell.h"
#include "tools/ask_user.h"
#include "tools/ask_user_ui.h"

static void print_usage(const char *prog)
{
    printf("Usage: %s [options]\n"
           "\n"
           "  -p, --print PROMPT  Run one prompt and exit\n"
           "  -y, --yes           Run tools without asking for approval\n"
           "      --logout        Remove the saved API key and exit\n"
           "      --debug         Debug output to stderr\n"
           "  -v, --version       Show the version\n"
           "  -h, --help          Show this help\n"
           "\n"
           "Environment:\n"
           "  ANTHROPIC_API_KEY (else a saved key, else you are asked once),\n"
           "  CODEOSX_MODEL, CODEOSX_MAX_TOKENS, CODEOSX_MAX_ITERATIONS,\n"
           "  CODEOSX_TIMEOUT, CODEOSX_BASH_TIMEOUT, CODEOSX_CA_FILE, CODEOSX_STREAM,\n"
           "  CODEOSX_FSYNC, CODEOSX_FALLBACKS, CODEOSX_COMPACT_AT, CODEOSX_KEY_FILE\n",
           prog);
}

static void register_tools(tool_registry_t *reg)
{
    registry_init(reg);
    registry_register(reg, "read_file", READ_FILE_DESC, READ_FILE_SCHEMA,
                      TOOL_READ_ONLY, tool_read_file);
    registry_register(reg, "write_file", WRITE_FILE_DESC, WRITE_FILE_SCHEMA,
                      0, tool_write_file);
    registry_register(reg, "edit_file", EDIT_FILE_DESC, EDIT_FILE_SCHEMA,
                      0, tool_edit_file);
    registry_register(reg, "bash", BASH_DESC, BASH_SCHEMA,
                      0, tool_bash);
    registry_register(reg, "ask_user", ASK_USER_DESC, ASK_USER_SCHEMA,
                      TOOL_READ_ONLY | TOOL_INTERACTIVE, tool_ask_user);
}

int main(int argc, char *argv[])
{
    config_t config;
    tool_registry_t registry;
    const char *prompt = NULL;
    int yes = 0;
    int debug = 0;
    int i;
    int rc;

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "--version") == 0 || strcmp(a, "-v") == 0) {
            printf("codeosx %s\n", CODEOSX_VERSION);
            return 0;
        } else if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (strcmp(a, "--yes") == 0 || strcmp(a, "-y") == 0) {
            yes = 1;
        } else if (strcmp(a, "--logout") == 0) {
            return apikey_forget() == 0 ? 0 : 1;
        } else if (strcmp(a, "--debug") == 0) {
            debug = 1;
        } else if ((strcmp(a, "-p") == 0 || strcmp(a, "--print") == 0) && i + 1 < argc) {
            prompt = argv[++i];
        } else {
            fprintf(stderr, "Unknown option: %s\n\n", a);
            print_usage(argv[0]);
            return 2;
        }
    }

    if (config_load(&config) != 0) {
        return 1;
    }
    config.auto_approve = yes;
    config.debug = debug;
    if (debug) ask_user_ui_set_debug(1);

    util_install_signals();
    if (api_init(&config) != 0) {
        return 1;
    }
    syntax_init();
    shell_set_tick(cli_spinner_tick);
    files_set_sync_mode(config.fsync_mode);
    register_tools(&registry);

    if (prompt != NULL) {
        rc = cli_run_once(&config, &registry, prompt);
    } else {
        rc = cli_run_interactive(&config, &registry);
    }

    syntax_cleanup();
    api_cleanup();
    return rc;
}
