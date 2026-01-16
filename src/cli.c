/*
 * cli.c - Command-line interface for CodeOSX
 *
 * Provides interactive REPL and command processing
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "cli.h"
#include "agent.h"
#include "http_client.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Process a single command
 */
int cli_process_command(config_t *config, tool_registry_t *registry, const char *command) {
    agent_context_t agent_ctx;
    int result;

    /* Check for quit command */
    if (strcmp(command, "/quit") == 0 || strcmp(command, "/exit") == 0) {
        return 1;
    }

    /* Check for help command */
    if (strcmp(command, "/help") == 0) {
        printf("\nCodeOSX Commands:\n");
        printf("  /help   - Show this help message\n");
        printf("  /quit   - Exit the program\n");
        printf("  /exit   - Exit the program\n");
        printf("\nOr type any message to send to Claude.\n\n");
        return 0;
    }

    /* Skip empty commands */
    if (strlen(command) == 0) {
        return 0;
    }

    /* Initialize agent */
    if (agent_init(&agent_ctx, config, registry) != 0) {
        fprintf(stderr, "Error: Failed to initialize agent\n");
        return -1;
    }

    /* Run agent with user query */
    printf("\nWorking...\n");
    result = agent_run(&agent_ctx, command);

    if (result != 0) {
        fprintf(stderr, "\nError: %s\n", agent_get_error(&agent_ctx));
        agent_cleanup(&agent_ctx);
        return -1;
    }

    printf("\nTask complete!\n\n");

    /* Cleanup */
    agent_cleanup(&agent_ctx);

    return 0;
}

/*
 * Run the CLI in interactive mode
 */
int cli_run_interactive(config_t *config, tool_registry_t *registry) {
    char input[4096];
    int result;

    printf("CodeOSX Interactive Mode\n");
    printf("Type /help for commands, /quit to exit\n\n");

    while (1) {
        /* Prompt */
        printf("> ");
        fflush(stdout);

        /* Read input */
        if (!fgets(input, sizeof(input), stdin)) {
            break;
        }

        /* Remove trailing newline */
        input[strcspn(input, "\n")] = '\0';

        /* Process command */
        result = cli_process_command(config, registry, input);
        if (result == 1) {
            /* Exit requested */
            printf("Goodbye!\n");
            break;
        } else if (result < 0) {
            /* Error occurred */
            fprintf(stderr, "Command failed, try again\n");
        }
    }

    return 0;
}
