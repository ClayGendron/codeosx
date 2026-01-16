/* Visual Testing - Report Generator Header
 * Generates AI-readable JSON and human-readable Markdown reports
 * GNU C89 compatible
 */

#ifndef VT_REPORT_H
#define VT_REPORT_H

#include "vt_ansi_parser.h"
#include "vt_diff.h"
#include <stddef.h>

/* Report format */
typedef enum {
    VT_REPORT_JSON,     /* JSON format for AI consumption */
    VT_REPORT_MARKDOWN  /* Markdown format for humans */
} vt_report_format_t;

/* Test result */
typedef struct {
    const char *test_name;
    const char *status;             /* "PASS" or "FAIL" */
    const vt_screen_state_t *expected;
    const vt_screen_state_t *actual;
    const vt_diff_result_t *diff;
    const char *timestamp;          /* ISO 8601 format */
} vt_test_result_t;

/* Generate test report
 * Returns 0 on success, -1 on error
 */
int vt_report_generate(const vt_test_result_t *test_result,
                       vt_report_format_t format,
                       char *output,
                       size_t output_size);

/* Get current timestamp in ISO 8601 format */
int vt_report_timestamp(char *buffer, size_t buffer_size);

#endif /* VT_REPORT_H */
