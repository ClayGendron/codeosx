/*
 * repl.h - Interactive prompt, slash commands and one-shot mode
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef REPL_H
#define REPL_H

#include "config.h"
#include "tools/registry.h"

/* Interactive session. Returns the process exit code. */
int repl_run_interactive(config_t *config, tool_registry_t *registry);

/* One prompt, then exit (-p). Returns the process exit code. */
int repl_run_once(config_t *config, tool_registry_t *registry, const char *prompt);

#endif /* REPL_H */
