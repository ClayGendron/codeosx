/* Visual Testing - Diff Engine Header
 * Compares two terminal screen states and reports differences
 * GNU C89 compatible
 */

#ifndef VT_DIFF_H
#define VT_DIFF_H

#include "vt_ansi_parser.h"

/* Maximum number of differences to track */
#define VT_MAX_DIFFS 1000

/* Difference type */
typedef enum {
    VT_DIFF_CHAR,          /* Character mismatch */
    VT_DIFF_ATTR,          /* Attribute mismatch (color, bold, etc.) */
    VT_DIFF_SIZE,          /* Screen size mismatch */
    VT_DIFF_LINE_COUNT     /* Line count mismatch */
} vt_diff_type_t;

/* Individual difference */
typedef struct {
    vt_diff_type_t type;
    int row;
    int col;
    char expected_char;
    char actual_char;
    char description[256];  /* Human-readable description */
} vt_diff_t;

/* Diff result */
typedef struct {
    int identical;          /* 1 if screens are identical, 0 otherwise */
    vt_diff_t diffs[VT_MAX_DIFFS];
    int num_diffs;
    char summary[512];      /* Summary message */
} vt_diff_result_t;

/* Comparison options */
typedef struct {
    int ignore_colors;      /* Ignore color differences */
    int ignore_trailing_spaces;  /* Ignore trailing spaces */
    int check_attributes;   /* Check bold, dim, underline attributes */
} vt_diff_options_t;

/* Compare two screen states
 * Returns 0 on success, -1 on error
 */
int vt_diff_compare(const vt_screen_state_t *expected,
                    const vt_screen_state_t *actual,
                    const vt_diff_options_t *options,
                    vt_diff_result_t *result);

/* Export diff result to human-readable format */
int vt_diff_format(const vt_diff_result_t *result, char *output, size_t output_size);

#endif /* VT_DIFF_H */
