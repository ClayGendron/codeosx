/* Visual Testing - Diff Engine Implementation
 * Compares two terminal screen states
 * GNU C89 compatible
 */

#include "vt_diff.h"
#include <stdio.h>
#include <string.h>

/* Add a difference to the result */
static void add_diff(vt_diff_result_t *result, vt_diff_type_t type,
                     int row, int col, const char *description) {
    vt_diff_t *diff;

    if (result->num_diffs >= VT_MAX_DIFFS) {
        return;  /* Too many diffs */
    }

    diff = &result->diffs[result->num_diffs++];
    diff->type = type;
    diff->row = row;
    diff->col = col;
    strncpy(diff->description, description, sizeof(diff->description) - 1);
    diff->description[sizeof(diff->description) - 1] = '\0';
}

/* Compare two cells */
static int cells_match(const vt_cell_t *expected,
                       const vt_cell_t *actual,
                       const vt_diff_options_t *options) {
    /* Character must match */
    if (expected->ch != actual->ch) {
        return 0;
    }

    /* Check attributes if requested */
    if (options->check_attributes) {
        if (expected->bold != actual->bold) return 0;
        if (expected->dim != actual->dim) return 0;
        if (expected->underline != actual->underline) return 0;
        if (expected->reverse != actual->reverse) return 0;
    }

    /* Check colors if not ignoring */
    if (!options->ignore_colors) {
        if (expected->fg_color != actual->fg_color) return 0;
        if (expected->bg_color != actual->bg_color) return 0;
    }

    return 1;
}

/* Get effective line length (without trailing spaces if option set) */
static int get_line_length(const vt_screen_state_t *state, int row,
                           int ignore_trailing) {
    int col;
    int last_non_space;

    last_non_space = -1;

    for (col = 0; col < state->width && col < VT_MAX_COLS; col++) {
        if (state->cells[row][col].ch != ' ') {
            last_non_space = col;
        }
    }

    if (ignore_trailing) {
        return last_non_space + 1;
    } else {
        return state->width;
    }
}

/* Compare two screen states */
int vt_diff_compare(const vt_screen_state_t *expected,
                    const vt_screen_state_t *actual,
                    const vt_diff_options_t *options,
                    vt_diff_result_t *result) {
    int row;
    int col;
    int exp_len;
    int act_len;
    const vt_cell_t *exp_cell;
    const vt_cell_t *act_cell;
    char desc[256];

    /* Initialize result */
    memset(result, 0, sizeof(vt_diff_result_t));
    result->identical = 1;

    /* Check dimensions */
    if (expected->width != actual->width || expected->height != actual->height) {
        snprintf(desc, sizeof(desc), "Screen size mismatch: expected %dx%d, got %dx%d",
                expected->width, expected->height, actual->width, actual->height);
        add_diff(result, VT_DIFF_SIZE, 0, 0, desc);
        result->identical = 0;
    }

    /* Check line count */
    if (expected->num_lines != actual->num_lines) {
        snprintf(desc, sizeof(desc), "Line count mismatch: expected %d, got %d",
                expected->num_lines, actual->num_lines);
        add_diff(result, VT_DIFF_LINE_COUNT, 0, 0, desc);
        result->identical = 0;
    }

    /* Compare each line */
    for (row = 0; row < expected->num_lines && row < actual->num_lines; row++) {
        exp_len = get_line_length(expected, row, options->ignore_trailing_spaces);
        act_len = get_line_length(actual, row, options->ignore_trailing_spaces);

        /* Compare cells */
        for (col = 0; col < exp_len || col < act_len; col++) {
            exp_cell = vt_get_cell(expected, row, col);
            act_cell = vt_get_cell(actual, row, col);

            if (!exp_cell || !act_cell) {
                continue;
            }

            if (!cells_match(exp_cell, act_cell, options)) {
                /* Character mismatch */
                if (exp_cell->ch != act_cell->ch) {
                    snprintf(desc, sizeof(desc),
                            "Line %d, Col %d: expected '%c', got '%c'",
                            row + 1, col + 1, exp_cell->ch, act_cell->ch);
                    add_diff(result, VT_DIFF_CHAR, row, col, desc);
                }
                /* Attribute mismatch */
                else {
                    snprintf(desc, sizeof(desc),
                            "Line %d, Col %d: attribute mismatch",
                            row + 1, col + 1);
                    add_diff(result, VT_DIFF_ATTR, row, col, desc);
                }

                result->identical = 0;

                /* Stop if too many diffs */
                if (result->num_diffs >= VT_MAX_DIFFS) {
                    goto done;
                }
            }
        }
    }

done:
    /* Generate summary */
    if (result->identical) {
        snprintf(result->summary, sizeof(result->summary),
                "Screens are identical");
    } else {
        snprintf(result->summary, sizeof(result->summary),
                "Found %d difference%s",
                result->num_diffs,
                result->num_diffs == 1 ? "" : "s");
    }

    return 0;
}

/* Format diff result as human-readable text */
int vt_diff_format(const vt_diff_result_t *result, char *output, size_t output_size) {
    int offset;
    int i;

    offset = 0;

    /* Summary */
    offset += snprintf(output + offset, output_size - offset,
                      "Visual Diff Summary\n");
    offset += snprintf(output + offset, output_size - offset,
                      "===================\n\n");
    offset += snprintf(output + offset, output_size - offset,
                      "%s\n\n", result->summary);

    if (result->identical) {
        return 0;
    }

    /* List differences */
    offset += snprintf(output + offset, output_size - offset,
                      "Differences:\n");

    for (i = 0; i < result->num_diffs && offset < (int)output_size - 100; i++) {
        offset += snprintf(output + offset, output_size - offset,
                          "  %d. %s\n", i + 1, result->diffs[i].description);
    }

    if (result->num_diffs >= VT_MAX_DIFFS) {
        offset += snprintf(output + offset, output_size - offset,
                          "\n(Too many differences, showing first %d)\n",
                          VT_MAX_DIFFS);
    }

    return 0;
}
