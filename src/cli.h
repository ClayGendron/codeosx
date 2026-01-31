/*
 * cli.h - Command-line interface for CodeOSX
 *
 * Provides interactive REPL and command processing
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef CLI_H
#define CLI_H

#include "config.h"
#include "tools/registry.h"
#include "agent.h"

/* ANSI escape codes - provided for backward compatibility
 * New code should use ui/ui.h for styling instead
 */
#define ANSI_BRIGHT_BLACK "\033[90m"
#define ANSI_CYAN    "\033[36m"
#define ANSI_BOLD    "\033[1m"
#define ANSI_DIM     "\033[2m"
#define ANSI_RESET   "\033[0m"
#define ANSI_UP      "\033[A"
#define ANSI_CLEAR   "\033[2K"
#define ANSI_ITALIC  "\033[3m"
#define ANSI_UNDERLINE "\033[4m"
#define ANSI_RED     "\033[31m"
#define ANSI_GREEN   "\033[32m"
#define ANSI_YELLOW  "\033[33m"
#define ANSI_BLUE    "\033[34m"
#define ANSI_MAGENTA "\033[35m"

/* Include new UI library */
#include "ui/ui.h"

/*
 * Run the CLI in interactive mode
 *
 * @param config Pointer to configuration struct
 * @param registry Pointer to tool registry
 * @return 0 on success, -1 on error
 */
int cli_run_interactive(config_t *config, tool_registry_t *registry);

/*
 * Process a single command
 *
 * @param agent_ctx Pointer to agent context (maintains conversation history)
 * @param command Command string to process
 * @return 0 on success, -1 on error, 1 to exit
 */
int cli_process_command(agent_context_t *agent_ctx, const char *command);

/*
 * Spinner functions (called by TLS/HTTP modules)
 */
void cli_spinner_start(void);
void cli_spinner_stop(void);
void cli_spinner_tick(void);

/*
 * Print animated banner on startup
 */
void cli_print_banner(void);

/*
 * Get terminal width (columns)
 */
int cli_get_terminal_width(void);

/*
 * Print markdown-formatted text to terminal
 */
void cli_print_markdown(const char *text);

#endif /* CLI_H */
