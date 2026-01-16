/*
 * shell.c - Shell execution tool for CodeOSX
 *
 * Provides bash command execution with timeout
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "shell.h"
#include "../cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>
#include <fcntl.h>

#define MAX_OUTPUT_SIZE 65536  /* 64KB max output */
#define DEFAULT_TIMEOUT 30

/*
 * Create error response JSON
 */
static char* create_error(const char *message) {
    cJSON *root;
    char *json_str;

    root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "success", 0);
    cJSON_AddStringToObject(root, "error", message);

    json_str = cJSON_Print(root);
    cJSON_Delete(root);

    return json_str;
}

/*
 * Read from file descriptor into buffer
 */
static ssize_t read_all(int fd, char *buffer, size_t max_size) {
    ssize_t total;
    ssize_t n;

    total = 0;
    while (total < (ssize_t)max_size - 1) {
        n = read(fd, buffer + total, max_size - total - 1);
        if (n <= 0) {
            break;
        }
        total += n;
    }
    buffer[total] = '\0';
    return total;
}

/*
 * Bash execution tool handler
 */
char* tool_bash(const char *input_json, void *context) {
    cJSON *input;
    cJSON *command_item;
    cJSON *timeout_item;
    const char *command;
    int timeout;
    int stdout_pipe[2];
    int stderr_pipe[2];
    pid_t pid;
    int status;
    char stdout_buf[MAX_OUTPUT_SIZE];
    char stderr_buf[MAX_OUTPUT_SIZE];
    ssize_t stdout_len;
    ssize_t stderr_len;
    int exit_code;
    cJSON *output;
    char *output_str;

    (void)context;  /* Unused */

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    command_item = cJSON_GetObjectItemCaseSensitive(input, "command");
    if (!cJSON_IsString(command_item)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid 'command' parameter");
    }
    command = command_item->valuestring;

    /* Get timeout (optional) */
    timeout_item = cJSON_GetObjectItemCaseSensitive(input, "timeout");
    if (cJSON_IsNumber(timeout_item)) {
        timeout = (int)timeout_item->valuedouble;
    } else {
        timeout = DEFAULT_TIMEOUT;
    }

    /* Create pipes */
    if (pipe(stdout_pipe) < 0 || pipe(stderr_pipe) < 0) {
        cJSON_Delete(input);
        return create_error("Failed to create pipes");
    }

    /* Fork */
    pid = fork();
    if (pid < 0) {
        close(stdout_pipe[0]);
        close(stdout_pipe[1]);
        close(stderr_pipe[0]);
        close(stderr_pipe[1]);
        cJSON_Delete(input);
        return create_error("Failed to fork process");
    }

    if (pid == 0) {
        /* Child process */
        close(stdout_pipe[0]);
        close(stderr_pipe[0]);

        /* Redirect stdout and stderr */
        dup2(stdout_pipe[1], STDOUT_FILENO);
        dup2(stderr_pipe[1], STDERR_FILENO);

        close(stdout_pipe[1]);
        close(stderr_pipe[1]);

        /* Execute command */
        execl("/bin/sh", "sh", "-c", command, (char*)NULL);
        exit(127);  /* exec failed */
    }

    /* Parent process */
    close(stdout_pipe[1]);
    close(stderr_pipe[1]);

    /* Set alarm for timeout */
    alarm((unsigned int)timeout);

    /* Read outputs */
    stdout_len = read_all(stdout_pipe[0], stdout_buf, sizeof(stdout_buf));
    stderr_len = read_all(stderr_pipe[0], stderr_buf, sizeof(stderr_buf));

    close(stdout_pipe[0]);
    close(stderr_pipe[0]);

    /* Wait for child */
    waitpid(pid, &status, 0);
    alarm(0);  /* Cancel alarm */

    /* Get exit code */
    if (WIFEXITED(status)) {
        exit_code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        exit_code = -1;  /* Killed by signal */
    } else {
        exit_code = -2;  /* Unknown status */
    }

    /* Create output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    cJSON_AddStringToObject(output, "stdout", stdout_buf);
    cJSON_AddStringToObject(output, "stderr", stderr_buf);
    cJSON_AddNumberToObject(output, "exit_code", exit_code);

    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}
