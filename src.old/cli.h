/*
 * CodeOSX - Claude CLI for Mac OS X
 * cli.h - Command-line interface with colors and spinner
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#ifndef COSX_CLI_H
#define COSX_CLI_H

#include <stddef.h>

/* ANSI escape codes */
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

/* Symbols - Using ASCII-safe versions for C89 compatibility */
#define TOOL_ICON    "*"   /* Could be ⏺ on modern systems */
#define RESULT_ICON  "\\-" /* Could be ⎿ on modern systems */

/* Control modes */
#define CONTROL_AUTO     0
#define CONTROL_APPROVAL 1

/*
 * Print the welcome banner
 */
void cli_print_banner(void);

/*
 * Print help text
 */
void cli_print_help(void);

/*
 * Print version info
 */
void cli_print_version(void);

/*
 * Print user input in gold color (for echo back)
 */
void cli_print_user_input(const char *input);

/*
 * Print tool use in Claude Code style: * tool_name(params)
 */
void cli_print_tool_use(const char *name, const char *params_summary);

/*
 * Print tool result summary
 */
void cli_print_tool_result(const char *summary);

/*
 * Print tool result with content preview (new style)
 */
void cli_print_tool_result_with_preview(const char *tool_name,
                                        const char *summary,
                                        const char *content,
                                        int is_error);

/*
 * Print enhanced write result with content preview
 */
void cli_print_write_result(const char *path, const char *content,
                            int line_count, size_t byte_count);

/*
 * Print enhanced edit result with diff-style output
 */
void cli_print_edit_result(const char *path,
                           const char *old_string, const char *new_string,
                           int line_number, int additions, int removals);

/*
 * Print enhanced read result with line-numbered content preview
 */
void cli_print_read_result(const char *path, const char *content, int line_count);

/*
 * Print enhanced bash result with command and output
 */
void cli_print_bash_result(const char *command, const char *output);

/*
 * Print enhanced list_directory result
 */
void cli_print_list_result(const char *path, const char *content, int entry_count);

/*
 * Print enhanced grep result
 */
void cli_print_grep_result(const char *pattern, const char *content, int match_count);

/*
 * Print enhanced find_files result
 */
void cli_print_find_result(const char *pattern, const char *content, int file_count);

/*
 * Print error message
 */
void cli_print_error(const char *message);

/*
 * Start thinking spinner animation
 */
void cli_spinner_start(void);

/*
 * Stop thinking spinner animation
 */
void cli_spinner_stop(void);

/*
 * Update spinner animation (call periodically)
 */
void cli_spinner_tick(void);

/*
 * Get terminal width (for wrapping)
 */
int cli_get_terminal_width(void);

/*
 * Wrap text to terminal width
 */
void cli_print_wrapped(const char *text);

/*
 * Print text with markdown formatting
 */
void cli_print_markdown(const char *text);

/*
 * Prompt user for tool approval
 * Returns 1 if approved, 0 if denied
 */
int cli_prompt_tool_approval(const char *tool_name, const char *params_summary);

/*
 * Set control mode
 */
void cli_set_control_mode(int mode);

/*
 * Get control mode
 */
int cli_get_control_mode(void);

/*
 * Read a line of input with prompt
 * Returns NULL on EOF or error
 */
char *cli_readline(const char *prompt);

/*
 * Add to command history
 */
void cli_add_history(const char *line);

/*
 * Initialize CLI (load history, etc)
 */
int cli_init(void);

/*
 * Cleanup CLI (save history, etc)
 */
void cli_cleanup(void);

#endif /* COSX_CLI_H */
