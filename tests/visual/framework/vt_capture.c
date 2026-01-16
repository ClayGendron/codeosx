/* Visual Testing - Terminal Capture Wrapper Implementation
 * Uses /usr/bin/script to capture terminal output
 * GNU C89 compatible
 */

#include "vt_capture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>

/* Strip script timing and metadata artifacts */
static void strip_script_artifacts(char *output) {
    char *src;
    char *dst;

    /* Remove script timing codes and metadata */
    src = output;
    dst = output;

    while (*src) {
        /* Skip script-specific headers */
        if (strncmp(src, "Script started", 14) == 0) {
            /* Skip to end of line */
            while (*src && *src != '\n') src++;
            if (*src == '\n') src++;
            continue;
        }
        if (strncmp(src, "Script done", 11) == 0) {
            /* Skip to end of line */
            while (*src && *src != '\n') src++;
            if (*src == '\n') src++;
            continue;
        }

        /* Copy character */
        *dst++ = *src++;
    }

    *dst = '\0';
}

/* Read entire file into buffer */
static char* read_file(const char *path, size_t *length) {
    FILE *f;
    char *buffer;
    size_t size;
    size_t read_size;

    f = fopen(path, "r");
    if (!f) {
        return NULL;
    }

    /* Get file size */
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);

    /* Allocate buffer */
    buffer = malloc(size + 1);
    if (!buffer) {
        fclose(f);
        return NULL;
    }

    /* Read file */
    read_size = fread(buffer, 1, size, f);
    buffer[read_size] = '\0';

    fclose(f);

    if (length) {
        *length = read_size;
    }

    return buffer;
}

/* Run program with script capture */
int vt_capture_run(const vt_capture_config_t *config,
                   vt_capture_result_t *result) {
    pid_t pid;
    int status;
    int pipe_fd[2];
    struct timeval start_time;
    struct timeval current_time;
    double elapsed;
    int wait_result;

    /* Initialize result */
    memset(result, 0, sizeof(vt_capture_result_t));

    /* Create pipe for input if needed */
    if (config->input_script && config->input_script[0]) {
        if (pipe(pipe_fd) < 0) {
            snprintf(result->error_message, sizeof(result->error_message),
                    "Failed to create pipe: %s", strerror(errno));
            return -1;
        }
    }

    /* Get start time for timeout */
    gettimeofday(&start_time, NULL);

    /* Fork process */
    pid = fork();
    if (pid < 0) {
        snprintf(result->error_message, sizeof(result->error_message),
                "Failed to fork: %s", strerror(errno));
        if (config->input_script && config->input_script[0]) {
            close(pipe_fd[0]);
            close(pipe_fd[1]);
        }
        return -1;
    }

    if (pid == 0) {
        /* Child process */
        char width_str[16];
        char height_str[16];

        /* Set up stdin from pipe if input script provided */
        if (config->input_script && config->input_script[0]) {
            close(pipe_fd[1]);  /* Close write end */
            dup2(pipe_fd[0], STDIN_FILENO);
            close(pipe_fd[0]);
        }

        /* Set terminal size if specified */
        if (config->terminal_width > 0) {
            snprintf(width_str, sizeof(width_str), "%d", config->terminal_width);
            setenv("COLUMNS", width_str, 1);
        }
        if (config->terminal_height > 0) {
            snprintf(height_str, sizeof(height_str), "%d", config->terminal_height);
            setenv("LINES", height_str, 1);
        }

        /* Execute with script wrapper */
        if (config->program_args && config->program_args[0]) {
            /* Use shell to handle arguments */
            char command[1024];
            snprintf(command, sizeof(command), "%s %s",
                    config->program_path, config->program_args);
            execlp("script", "script", "-q", config->output_file,
                   "/bin/sh", "-c", command, NULL);
        } else {
            /* Direct execution */
            execlp("script", "script", "-q", config->output_file,
                   config->program_path, NULL);
        }

        /* If we get here, exec failed */
        perror("exec failed");
        exit(127);
    }

    /* Parent process */
    if (config->input_script && config->input_script[0]) {
        /* Write input script to pipe */
        close(pipe_fd[0]);  /* Close read end */
        write(pipe_fd[1], config->input_script, strlen(config->input_script));
        close(pipe_fd[1]);
    }

    /* Wait for child with timeout */
    while (1) {
        wait_result = waitpid(pid, &status, WNOHANG);

        if (wait_result > 0) {
            /* Child exited */
            break;
        }
        else if (wait_result < 0) {
            snprintf(result->error_message, sizeof(result->error_message),
                    "waitpid failed: %s", strerror(errno));
            return -1;
        }

        /* Check timeout */
        if (config->timeout_seconds > 0) {
            gettimeofday(&current_time, NULL);
            elapsed = (current_time.tv_sec - start_time.tv_sec) +
                     (current_time.tv_usec - start_time.tv_usec) / 1000000.0;

            if (elapsed > config->timeout_seconds) {
                /* Timeout - kill child */
                kill(pid, SIGTERM);
                usleep(100000);  /* Wait 100ms */
                kill(pid, SIGKILL);
                waitpid(pid, &status, 0);

                result->timed_out = 1;
                snprintf(result->error_message, sizeof(result->error_message),
                        "Timeout after %d seconds", config->timeout_seconds);
                return -1;
            }
        }

        /* Sleep briefly */
        usleep(10000);  /* 10ms */
    }

    /* Get exit code */
    if (WIFEXITED(status)) {
        result->exit_code = WEXITSTATUS(status);
    } else {
        result->exit_code = -1;
    }

    /* Read captured output */
    result->output = read_file(config->output_file, &result->output_length);
    if (!result->output) {
        snprintf(result->error_message, sizeof(result->error_message),
                "Failed to read output file: %s", strerror(errno));
        return -1;
    }

    /* Strip script artifacts */
    strip_script_artifacts(result->output);
    result->output_length = strlen(result->output);

    return 0;
}

/* Free capture result */
void vt_capture_free(vt_capture_result_t *result) {
    if (result && result->output) {
        free(result->output);
        result->output = NULL;
        result->output_length = 0;
    }
}
