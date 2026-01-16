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
 * @param config Pointer to configuration struct
 * @param registry Pointer to tool registry
 * @param command Command string to process
 * @return 0 on success, -1 on error, 1 to exit
 */
int cli_process_command(config_t *config, tool_registry_t *registry, const char *command);

#endif /* CLI_H */
