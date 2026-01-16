/* Tool Display System
 * Shows what tools are doing before/during/after execution
 * ASCII-compatible UI for Mac OS X 10.0+
 * GNU C89 compatible
 */

#ifndef TOOL_DISPLAY_H
#define TOOL_DISPLAY_H

#include <stddef.h>

/* Display a tool call before execution
 * Shows: > tool_name(compact_params)
 */
void tool_display_before(const char *tool_name, const char *input_json);

/* Display tool result after execution
 * Shows: |_ Result info (with timing if provided)
 */
void tool_display_after(const char *tool_name, const char *result_json,
                       int is_error, double elapsed_seconds);

/* Extract compact parameter summary from input JSON */
void tool_display_extract_params(const char *tool_name, const char *input_json,
                                 char *output, size_t output_size);

/* Format result for display */
void tool_display_format_result(const char *tool_name, const char *result_json,
                               int is_error, char *output, size_t output_size);

#endif /* TOOL_DISPLAY_H */
