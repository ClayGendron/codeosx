/* Visual Testing - Report Generator Implementation
 * Generates JSON and Markdown reports
 * GNU C89 compatible
 */

#include "vt_report.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

/* Generate ISO 8601 timestamp */
int vt_report_timestamp(char *buffer, size_t buffer_size) {
    time_t now;
    struct tm *tm_info;

    time(&now);
    tm_info = gmtime(&now);

    strftime(buffer, buffer_size, "%Y-%m-%dT%H:%M:%SZ", tm_info);
    return 0;
}

/* Escape JSON string */
static void json_escape_string(const char *input, char *output, size_t output_size) {
    const char *p;
    char *out;
    size_t remaining;

    p = input;
    out = output;
    remaining = output_size - 1;

    while (*p && remaining > 2) {
        if (*p == '"' || *p == '\\') {
            *out++ = '\\';
            remaining--;
        }
        else if (*p == '\n') {
            *out++ = '\\';
            *out++ = 'n';
            p++;
            remaining -= 2;
            continue;
        }
        else if (*p == '\r') {
            *out++ = '\\';
            *out++ = 'r';
            p++;
            remaining -= 2;
            continue;
        }
        else if (*p == '\t') {
            *out++ = '\\';
            *out++ = 't';
            p++;
            remaining -= 2;
            continue;
        }

        *out++ = *p++;
        remaining--;
    }

    *out = '\0';
}

/* Generate JSON grid representation */
static int generate_json_grid(const vt_screen_state_t *state,
                              char *output, size_t output_size) {
    int row;
    int col;
    int offset;

    offset = 0;
    offset += snprintf(output + offset, output_size - offset, "[");

    for (row = 0; row < state->num_lines && offset < (int)output_size - 100; row++) {
        if (row > 0) {
            offset += snprintf(output + offset, output_size - offset, ",");
        }

        offset += snprintf(output + offset, output_size - offset, "[");

        for (col = 0; col < state->width && col < VT_MAX_COLS; col++) {
            if (col > 0) {
                offset += snprintf(output + offset, output_size - offset, ",");
            }

            /* Output character as JSON string */
            if (state->cells[row][col].ch == ' ') {
                offset += snprintf(output + offset, output_size - offset, "\" \"");
            }
            else if (state->cells[row][col].ch == '"') {
                offset += snprintf(output + offset, output_size - offset, "\"\\\"\"");
            }
            else if (state->cells[row][col].ch == '\\') {
                offset += snprintf(output + offset, output_size - offset, "\"\\\\\"");
            }
            else {
                offset += snprintf(output + offset, output_size - offset,
                                 "\"%c\"", state->cells[row][col].ch);
            }
        }

        offset += snprintf(output + offset, output_size - offset, "]");
    }

    offset += snprintf(output + offset, output_size - offset, "]");
    return offset;
}

/* Generate JSON report */
static int generate_json_report(const vt_test_result_t *test_result,
                               char *output, size_t output_size) {
    int offset;
    char timestamp[64];
    char escaped_summary[1024];
    int i;
    char grid_buffer[10000];

    offset = 0;

    /* Get timestamp */
    if (test_result->timestamp) {
        strncpy(timestamp, test_result->timestamp, sizeof(timestamp) - 1);
    } else {
        vt_report_timestamp(timestamp, sizeof(timestamp));
    }

    /* Start JSON */
    offset += snprintf(output + offset, output_size - offset, "{\n");
    offset += snprintf(output + offset, output_size - offset,
                      "  \"test\": \"%s\",\n", test_result->test_name);
    offset += snprintf(output + offset, output_size - offset,
                      "  \"status\": \"%s\",\n", test_result->status);
    offset += snprintf(output + offset, output_size - offset,
                      "  \"timestamp\": \"%s\",\n", timestamp);

    /* Terminal size */
    if (test_result->expected) {
        offset += snprintf(output + offset, output_size - offset,
                          "  \"terminal_size\": {\"width\": %d, \"height\": %d},\n",
                          test_result->expected->width,
                          test_result->expected->height);
    }

    /* Diff results */
    if (test_result->diff) {
        json_escape_string(test_result->diff->summary, escaped_summary,
                          sizeof(escaped_summary));

        offset += snprintf(output + offset, output_size - offset,
                          "  \"result\": {\n");
        offset += snprintf(output + offset, output_size - offset,
                          "    \"identical\": %s,\n",
                          test_result->diff->identical ? "true" : "false");
        offset += snprintf(output + offset, output_size - offset,
                          "    \"summary\": \"%s\",\n", escaped_summary);
        offset += snprintf(output + offset, output_size - offset,
                          "    \"num_differences\": %d,\n",
                          test_result->diff->num_diffs);

        /* List differences */
        offset += snprintf(output + offset, output_size - offset,
                          "    \"differences\": [\n");

        for (i = 0; i < test_result->diff->num_diffs && i < 50; i++) {
            char escaped_desc[512];
            json_escape_string(test_result->diff->diffs[i].description,
                             escaped_desc, sizeof(escaped_desc));

            if (i > 0) {
                offset += snprintf(output + offset, output_size - offset, ",\n");
            }

            offset += snprintf(output + offset, output_size - offset,
                              "      {\"row\": %d, \"col\": %d, \"description\": \"%s\"}",
                              test_result->diff->diffs[i].row,
                              test_result->diff->diffs[i].col,
                              escaped_desc);
        }

        offset += snprintf(output + offset, output_size - offset, "\n    ]\n");
        offset += snprintf(output + offset, output_size - offset, "  },\n");
    }

    /* Screenshots (grids) - only for small screens */
    if (test_result->expected &&
        test_result->expected->num_lines < 50 &&
        test_result->expected->width < 120) {

        offset += snprintf(output + offset, output_size - offset,
                          "  \"screenshots\": {\n");

        /* Expected grid */
        generate_json_grid(test_result->expected, grid_buffer, sizeof(grid_buffer));
        offset += snprintf(output + offset, output_size - offset,
                          "    \"expected_grid\": %s", grid_buffer);

        /* Actual grid */
        if (test_result->actual) {
            offset += snprintf(output + offset, output_size - offset, ",\n");
            generate_json_grid(test_result->actual, grid_buffer, sizeof(grid_buffer));
            offset += snprintf(output + offset, output_size - offset,
                              "    \"actual_grid\": %s", grid_buffer);
        }

        offset += snprintf(output + offset, output_size - offset, "\n  },\n");
    }

    /* AI visibility metadata */
    offset += snprintf(output + offset, output_size - offset,
                      "  \"ai_visibility\": {\n");
    offset += snprintf(output + offset, output_size - offset,
                      "    \"can_parse\": true,\n");
    offset += snprintf(output + offset, output_size - offset,
                      "    \"format_version\": \"1.0\"\n");
    offset += snprintf(output + offset, output_size - offset, "  }\n");

    /* Close JSON */
    offset += snprintf(output + offset, output_size - offset, "}\n");

    return 0;
}

/* Generate Markdown report */
static int generate_markdown_report(const vt_test_result_t *test_result,
                                   char *output, size_t output_size) {
    int offset;
    char timestamp[64];
    int i;

    offset = 0;

    /* Get timestamp */
    if (test_result->timestamp) {
        strncpy(timestamp, test_result->timestamp, sizeof(timestamp) - 1);
    } else {
        vt_report_timestamp(timestamp, sizeof(timestamp));
    }

    /* Header */
    offset += snprintf(output + offset, output_size - offset,
                      "# Visual Test Report: %s\n\n", test_result->test_name);

    /* Status */
    if (strcmp(test_result->status, "PASS") == 0) {
        offset += snprintf(output + offset, output_size - offset,
                          "**Status**: ✅ PASS\n\n");
    } else {
        offset += snprintf(output + offset, output_size - offset,
                          "**Status**: ❌ FAIL\n\n");
    }

    offset += snprintf(output + offset, output_size - offset,
                      "**Timestamp**: %s\n\n", timestamp);

    /* Terminal info */
    if (test_result->expected) {
        offset += snprintf(output + offset, output_size - offset,
                          "**Terminal Size**: %dx%d\n\n",
                          test_result->expected->width,
                          test_result->expected->height);
    }

    /* Diff summary */
    if (test_result->diff) {
        offset += snprintf(output + offset, output_size - offset,
                          "## Comparison Results\n\n");
        offset += snprintf(output + offset, output_size - offset,
                          "%s\n\n", test_result->diff->summary);

        /* List differences */
        if (!test_result->diff->identical && test_result->diff->num_diffs > 0) {
            offset += snprintf(output + offset, output_size - offset,
                              "### Differences\n\n");

            for (i = 0; i < test_result->diff->num_diffs && i < 50; i++) {
                offset += snprintf(output + offset, output_size - offset,
                                  "%d. %s\n", i + 1,
                                  test_result->diff->diffs[i].description);
            }

            offset += snprintf(output + offset, output_size - offset, "\n");
        }
    }

    return 0;
}

/* Main report generation function */
int vt_report_generate(const vt_test_result_t *test_result,
                       vt_report_format_t format,
                       char *output,
                       size_t output_size) {
    if (format == VT_REPORT_JSON) {
        return generate_json_report(test_result, output, output_size);
    } else {
        return generate_markdown_report(test_result, output, output_size);
    }
}
