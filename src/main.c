/*
 * main.c - Entry point for CodeOSX
 *
 * A Claude CLI implementation for Mac OS X 10.0+
 * Built with pure C89 for maximum compatibility
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "util.h"
#include "cli.h"
#include "http_client.h"
#include "session.h"
#include "tools/registry.h"
#include "tools/schemas.h"
#include "tools/filesystem.h"
#include "tools/shell.h"
#include "tools/search.h"
#include "tools/todos.h"
#include "tools/ask_user.h"
#include "tools/ask_user_ui.h"

#define CODEOSX_VERSION "0.1.0-alpha"
#define BUILD_DATE __DATE__

/*
 * Print version information
 */
void print_version(void) {
    printf("CodeOSX version %s (build date: %s)\n", CODEOSX_VERSION, BUILD_DATE);
    printf("A Claude CLI for Mac OS X 10.0+\n");
    printf("Built with GNU C89 for maximum compatibility\n");
}

/*
 * Print usage information
 */
void print_usage(const char *program_name) {
    printf("Usage: %s [options]\n", program_name);
    printf("\n");
    printf("Options:\n");
    printf("  --version           Show version information\n");
    printf("  --help              Show this help message\n");
    printf("  --debug             Enable debug output to stderr\n");
    printf("  --test-connection   Test API connection (future)\n");
    printf("\n");
}

/*
 * Main entry point
 */
int main(int argc, char *argv[]) {
    int i;
    config_t config;
    tool_registry_t *registry;

    /* Parse command line arguments (first pass - immediate actions) */
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--version") == 0 || strcmp(argv[i], "-v") == 0) {
            print_version();
            return 0;
        }
        else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
        else if (strcmp(argv[i], "--debug") == 0) {
            /* Will be processed after config load */
            continue;
        }
        else {
            fprintf(stderr, "Error: Unknown option: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }

    /* Load configuration */
    if (config_load(&config) != 0) {
        fprintf(stderr, "Error: Failed to load configuration\n");
        return 1;
    }

    /* Parse command line arguments (second pass - config overrides) */
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--debug") == 0) {
            config.debug = 1;
        }
    }

    /* Set debug mode for UI components */
    if (config.debug) {
        ask_user_ui_set_debug(1);
    }

    /* Initialize HTTP client */
    if (http_client_init(&config) != 0) {
        fprintf(stderr, "Error: Failed to initialize HTTP client\n");
        return 1;
    }

    /* Initialize session database */
    if (session_init(config.session_db_path) != 0) {
        fprintf(stderr, "Error: Failed to initialize session database: %s\n",
                session_get_error());
        http_client_cleanup();
        return 1;
    }

    /* Initialize tool registry */
    registry = registry_create();
    if (!registry) {
        fprintf(stderr, "Error: Failed to create tool registry\n");
        http_client_cleanup();
        return 1;
    }

    /* Register all tools with proper JSON schemas */
    registry_register(registry, "read_file",
                     "Read contents of a file from the filesystem",
                     READ_FILE_SCHEMA, tool_read_file);
    registry_register(registry, "write_file",
                     "Write content to a file, creating or overwriting it",
                     WRITE_FILE_SCHEMA, tool_write_file);
    registry_register(registry, "edit_file",
                     "Edit a file by replacing text",
                     EDIT_FILE_SCHEMA, tool_edit_file);
    registry_register(registry, "list_directory",
                     "List files in a directory",
                     LIST_DIR_SCHEMA, tool_list_directory);
    registry_register(registry, "bash",
                     "Execute bash commands",
                     BASH_SCHEMA, tool_bash);
    registry_register(registry, "grep",
                     "Search for patterns in files",
                     GREP_SCHEMA, tool_grep);
    registry_register(registry, "find_files",
                     "Find files matching a pattern",
                     FIND_FILES_SCHEMA, tool_find_files);
    registry_register(registry, "glob",
                     "Fast file pattern matching. Returns files sorted by modification time.",
                     GLOB_SCHEMA, tool_glob);
    registry_register(registry, "todos_read",
                     "Read the todo list",
                     TODOS_READ_SCHEMA, tool_todos_read);
    registry_register(registry, "todos_write",
                     "Write to the todo list",
                     TODOS_WRITE_SCHEMA, tool_todos_write);
    registry_register(registry, "ask_user",
                     "Ask the user questions",
                     ASK_USER_SCHEMA, tool_ask_user);

    /* Run interactive CLI */
    cli_print_banner();
    cli_run_interactive(&config, registry);

    /* Cleanup */
    registry_destroy(registry);
    session_cleanup();
    http_client_cleanup();

    return 0;
}
