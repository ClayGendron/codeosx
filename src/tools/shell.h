/*
 * shell.h - Shell execution tool for CodeOSX
 *
 * Provides bash command execution with timeout
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef SHELL_H
#define SHELL_H

/*
 * Bash execution tool handler
 * Input: {"command": "ls -la", "timeout": 30}
 * Output: {"success": true, "stdout": "...", "stderr": "...", "exit_code": 0}
 */
char* tool_bash(const char *input_json, void *context);

#endif /* SHELL_H */
