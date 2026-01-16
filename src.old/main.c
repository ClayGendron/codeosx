/*
 * CodeOSX - Claude CLI for Mac OS X
 * main.c - Entry point and REPL
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#include "config.h"
#include "cli.h"
#include "anthropic.h"
#include "agent.h"
#include "tools.h"
#include "tls.h"
#include "conversation.h"
#include "pricing.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>

/* Global state for signal handling */
static volatile int interrupted = 0;

/* Debug mode flag (global for access from agent.c) */
int g_debug_mode = 0;

/* Model names for Claude 4.5 variants */
#define MODEL_HAIKU  "claude-haiku-4-5"
#define MODEL_SONNET "claude-sonnet-4-5"
#define MODEL_OPUS   "claude-opus-4-5"

/* Signal handler for Ctrl+C */
static void sigint_handler(int sig)
{
    (void)sig;
    interrupted = 1;
    cli_spinner_stop();
    printf("\n");
}

/* Test API connection */
static int test_connection(anthropic_config_t *config)
{
    int ret;

    printf("Testing connection to %s:%d...\n", config->host, config->port);

    ret = anthropic_test_connection(config);

    if (ret == COSX_OK) {
        printf("Connection successful!\n");
    } else {
        printf("Connection failed: %s\n", anthropic_error_string());
    }

    return ret;
}

/* Main REPL loop */
static int run_repl(agent_t *agent)
{
    char *line;
    char *response;
    struct sigaction sa;

    /* Set up signal handler */
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sigint_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);

    /* Print welcome banner */
    cli_print_banner();

    /* Main loop */
    for (;;) {
        interrupted = 0;

        /* Get input */
        line = cli_readline("\n> ");

        if (line == NULL) {
            /* EOF (Ctrl+D) */
            printf("\n\nGoodbye!\n");
            break;
        }

        /* Skip empty input */
        if (line[0] == '\0') {
            free(line);
            continue;
        }

        /* Handle slash commands */
        if (line[0] == '/') {
            if (strcmp(line, "/quit") == 0 ||
                strcmp(line, "/exit") == 0 ||
                strcmp(line, "/q") == 0) {
                free(line);
                printf("\nGoodbye!\n");
                break;
            }

            if (strcmp(line, "/help") == 0 || strcmp(line, "/h") == 0) {
                free(line);
                cli_print_help();
                continue;
            }

            if (strcmp(line, "/version") == 0 || strcmp(line, "/v") == 0) {
                free(line);
                cli_print_version();
                continue;
            }

            if (strcmp(line, "/clear") == 0) {
                free(line);
                agent_clear_history(agent);
                printf("\nConversation cleared.\n");
                continue;
            }

            if (strcmp(line, "/clean") == 0) {
                char *confirm;
                free(line);
                printf("\nThis will remove the .codeosx directory and all saved conversations.\n");
                printf("Are you sure? (y/N): ");
                fflush(stdout);
                confirm = cli_readline(NULL);
                if (confirm != NULL && (confirm[0] == 'y' || confirm[0] == 'Y')) {
                    if (conversation_clean() == COSX_OK) {
                        printf("Cleaned .codeosx directory.\n");
                    } else {
                        printf("Failed to clean .codeosx directory.\n");
                    }
                } else {
                    printf("Cancelled.\n");
                }
                free(confirm);
                continue;
            }

            if (strcmp(line, "/model") == 0) {
                char *choice;
                free(line);
                printf("\nSelect model:\n");
                printf("  1. haiku  (fast, efficient)\n");
                printf("  2. sonnet (balanced)\n");
                printf("  3. opus   (most capable)\n");
                printf("  4. custom (enter model ID)\n");
                printf("\nChoice [1-4]: ");
                fflush(stdout);

                choice = cli_readline(NULL);
                if (choice != NULL) {
                    if (strcmp(choice, "1") == 0 || strcmp(choice, "haiku") == 0) {
                        strncpy(agent->config->model, MODEL_HAIKU, sizeof(agent->config->model) - 1);
                        printf("Model set to: haiku\n");
                    } else if (strcmp(choice, "2") == 0 || strcmp(choice, "sonnet") == 0) {
                        strncpy(agent->config->model, MODEL_SONNET, sizeof(agent->config->model) - 1);
                        printf("Model set to: sonnet\n");
                    } else if (strcmp(choice, "3") == 0 || strcmp(choice, "opus") == 0) {
                        strncpy(agent->config->model, MODEL_OPUS, sizeof(agent->config->model) - 1);
                        printf("Model set to: opus\n");
                    } else if (strcmp(choice, "4") == 0 || strcmp(choice, "custom") == 0) {
                        char *model_id;
                        free(choice);
                        printf("Enter model ID: ");
                        fflush(stdout);
                        model_id = cli_readline(NULL);
                        if (model_id != NULL && model_id[0] != '\0') {
                            strncpy(agent->config->model, model_id, sizeof(agent->config->model) - 1);
                            printf("Model set to: %s\n", agent->config->model);
                        }
                        free(model_id);
                        continue;
                    } else {
                        printf("Invalid choice.\n");
                    }
                    free(choice);
                }
                continue;
            }

            if (strcmp(line, "/control") == 0) {
                char *choice;
                free(line);
                printf("\nSelect control mode:\n");
                printf("  1. auto     (tools run automatically)\n");
                printf("  2. approval (prompt before each tool)\n");
                printf("\nCurrent: %s\n", cli_get_control_mode() == CONTROL_AUTO ? "auto" : "approval");
                printf("Choice [1-2]: ");
                fflush(stdout);

                choice = cli_readline(NULL);
                if (choice != NULL) {
                    if (strcmp(choice, "1") == 0 || strcmp(choice, "auto") == 0) {
                        cli_set_control_mode(CONTROL_AUTO);
                        printf("Control mode set to: auto\n");
                    } else if (strcmp(choice, "2") == 0 || strcmp(choice, "approval") == 0) {
                        cli_set_control_mode(CONTROL_APPROVAL);
                        printf("Control mode set to: approval\n");
                    } else {
                        printf("Invalid choice.\n");
                    }
                    free(choice);
                }
                continue;
            }

            if (strcmp(line, "/cost") == 0) {
                int tier;
                free(line);
                printf("\nSession Usage:\n");
                printf("  Model:        %s\n", agent->config->model);
                printf("  Input:        %d tokens\n", agent->usage.input_tokens);
                printf("  Output:       %d tokens\n", agent->usage.output_tokens);
                printf("  Cache write:  %d tokens\n", agent->usage.cache_creation_input_tokens);
                printf("  Cache read:   %d tokens\n", agent->usage.cache_read_input_tokens);
                tier = pricing_get_model_tier(agent->config->model);
                if (tier >= 0) {
                    printf("  Cost:         $%.4f USD\n", agent->usage.cost_usd);
                } else {
                    printf("  Cost:         (unknown model)\n");
                }
                continue;
            }

            printf("\nUnknown command: %s\n", line);
            printf("Type /help for available commands.\n");
            free(line);
            continue;
        }

        /* Add to history file */
        cli_add_history(line);

        /* Reprint input in gold */
        cli_print_user_input(line);

        /* Send to agent */
        response = agent_chat(agent, line, cli_spinner_start, cli_spinner_stop);

        /* Done with line */
        free(line);

        if (interrupted) {
            printf("(interrupted)\n");
            free(response);
            continue;
        }

        /* Print response with markdown formatting */
        if (response != NULL) {
            printf("\n");
            cli_print_markdown(response);
            printf("\n");
            free(response);

            /* Save conversation after each pass */
            conversation_save(agent);
        }
    }

    return COSX_OK;
}

/* Print usage */
static void print_usage(const char *prog)
{
    printf("Usage: %s [options]\n", prog);
    printf("\nOptions:\n");
    printf("  --help, -h         Show this help\n");
    printf("  --version, -v      Show version\n");
    printf("  --test             Test API connection\n");
    printf("  --debug            Show raw API request/response JSON\n");
    printf("\n");
    printf("Environment Variables:\n");
    printf("  ANTHROPIC_API_KEY  Your Anthropic API key (required)\n");
    printf("  CODEOSX_MODEL      Model to use (default: %s)\n", DEFAULT_MODEL);
    printf("  CODEOSX_MAX_TOKENS Max response tokens (default: %d)\n", DEFAULT_MAX_TOKENS);
    printf("\n");
}

int main(int argc, char *argv[])
{
    anthropic_config_t config;
    tool_registry_t tools;
    agent_t agent;
    int ret;
    int i;
    int do_test = 0;

    /* Parse arguments */
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
        if (strcmp(argv[i], "--version") == 0 || strcmp(argv[i], "-v") == 0) {
            cli_print_version();
            return 0;
        }
        if (strcmp(argv[i], "--test") == 0) {
            do_test = 1;
        }
        if (strcmp(argv[i], "--debug") == 0) {
            g_debug_mode = 1;
        }
    }

    /* Initialize CLI */
    cli_init();

    /* Initialize Anthropic client */
    ret = anthropic_init(&config);
    if (ret != COSX_OK) {
        fprintf(stderr, "Initialization failed: %s\n", anthropic_error_string());
        return 1;
    }

    /* Test mode */
    if (do_test) {
        ret = test_connection(&config);
        tls_cleanup();
        cli_cleanup();
        return ret == COSX_OK ? 0 : 1;
    }

    /* Initialize tools */
    ret = tools_init(&tools);
    if (ret != COSX_OK) {
        fprintf(stderr, "Failed to initialize tools\n");
        tls_cleanup();
        cli_cleanup();
        return 1;
    }

    /* Initialize agent */
    ret = agent_init(&agent, &config, &tools, NULL);
    if (ret != COSX_OK) {
        fprintf(stderr, "Failed to initialize agent\n");
        tools_cleanup(&tools);
        tls_cleanup();
        cli_cleanup();
        return 1;
    }

    /* Initialize conversation persistence */
    ret = conversation_init();
    if (ret != COSX_OK) {
        fprintf(stderr, "Warning: Failed to initialize conversation storage\n");
        /* Continue anyway - this is not fatal */
    }

    /* Run REPL */
    ret = run_repl(&agent);

    /* Cleanup */
    conversation_cleanup();
    agent_cleanup(&agent);
    tools_cleanup(&tools);
    tls_cleanup();
    cli_cleanup();

    return ret == COSX_OK ? 0 : 1;
}
