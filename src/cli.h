/*
 * cli.h - Interactive prompt, one-shot mode, spinner and Markdown output
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef CLI_H
#define CLI_H

#include "config.h"
#include "tools/registry.h"

/* ANSI codes used by the Markdown renderer (only on colour terminals). */
#define ANSI_CYAN      "\033[36m"
#define ANSI_BOLD      "\033[1m"
#define ANSI_DIM       "\033[2m"
#define ANSI_RESET     "\033[0m"
#define ANSI_ITALIC    "\033[3m"
#define ANSI_UNDERLINE "\033[4m"

/* Interactive session. Returns the process exit code. */
int cli_run_interactive(config_t *config, tool_registry_t *registry);

/* One prompt, then exit (-p). Returns the process exit code. */
int cli_run_once(config_t *config, tool_registry_t *registry, const char *prompt);

/* Spinner on the current line (no-op when stdout is not a terminal). */
void cli_spinner_start(const char *label);   /* NULL: a random phrase */
void cli_spinner_stop(void);
void cli_spinner_tick(void);                 /* safe to call often */

void cli_print_banner(void);
int cli_get_terminal_width(void);
void cli_print_markdown(const char *text);

#endif /* CLI_H */
