/* Visual Testing - Terminal Capture Wrapper Header
 * Uses /usr/bin/script to capture terminal output with ANSI codes
 * GNU C89 compatible
 */

#ifndef VT_CAPTURE_H
#define VT_CAPTURE_H

#include <stddef.h>

/* Maximum input script length */
#define VT_MAX_INPUT_SCRIPT 1024

/* Capture configuration */
typedef struct {
    const char *program_path;      /* Path to program to run */
    const char *program_args;      /* Command line arguments */
    const char *input_script;      /* Input to feed (NULL for none) */
    const char *output_file;       /* File to capture output to */
    int timeout_seconds;           /* Timeout in seconds (0 = no timeout) */
    int terminal_width;            /* Terminal width (0 = default) */
    int terminal_height;           /* Terminal height (0 = default) */
} vt_capture_config_t;

/* Capture result */
typedef struct {
    char *output;                  /* Captured output (caller must free) */
    size_t output_length;          /* Length of output */
    int exit_code;                 /* Program exit code */
    int timed_out;                 /* 1 if timed out, 0 otherwise */
    char error_message[256];       /* Error message if failed */
} vt_capture_result_t;

/* Run program and capture terminal output
 * Returns 0 on success, -1 on error
 */
int vt_capture_run(const vt_capture_config_t *config,
                   vt_capture_result_t *result);

/* Free capture result resources */
void vt_capture_free(vt_capture_result_t *result);

#endif /* VT_CAPTURE_H */
