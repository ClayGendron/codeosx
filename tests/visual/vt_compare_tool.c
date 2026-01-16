/* Visual Testing - Compare Tool
 * Compares two screen state JSON files
 * Usage: vt_compare baseline.json actual.json
 * Exit code: 0 if identical, 1 if different, 2 on error
 */

#include "framework/vt_ansi_parser.h"
#include "framework/vt_diff.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char* read_file(const char *path) {
    FILE *f;
    long size;
    char *buffer;
    size_t read_size;

    f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "Error: Cannot open file %s\n", path);
        return NULL;
    }

    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);

    buffer = malloc(size + 1);
    if (!buffer) {
        fclose(f);
        return NULL;
    }

    read_size = fread(buffer, 1, size, f);
    buffer[read_size] = '\0';

    fclose(f);
    return buffer;
}

int main(int argc, char *argv[]) {
    char *baseline_json;
    char *actual_json;
    vt_screen_state_t baseline_state;
    vt_screen_state_t actual_state;
    vt_diff_options_t options;
    vt_diff_result_t result;
    char formatted_output[8192];

    if (argc < 3) {
        fprintf(stderr, "Usage: %s <baseline.json> <actual.json>\n", argv[0]);
        return 2;
    }

    /* Read baseline */
    baseline_json = read_file(argv[1]);
    if (!baseline_json) {
        return 2;
    }

    /* Read actual */
    actual_json = read_file(argv[2]);
    if (!actual_json) {
        free(baseline_json);
        return 2;
    }

    /* Parse JSON into screen states */
    if (vt_import_json(baseline_json, &baseline_state) != 0) {
        fprintf(stderr, "Error: Failed to parse baseline JSON\n");
        free(baseline_json);
        free(actual_json);
        return 2;
    }

    if (vt_import_json(actual_json, &actual_state) != 0) {
        fprintf(stderr, "Error: Failed to parse actual JSON\n");
        free(baseline_json);
        free(actual_json);
        return 2;
    }

    /* Set comparison options */
    memset(&options, 0, sizeof(options));
    options.ignore_trailing_spaces = 1;
    options.check_attributes = 1;

    /* Compare */
    if (vt_diff_compare(&baseline_state, &actual_state, &options, &result) != 0) {
        fprintf(stderr, "Error: Comparison failed\n");
        free(baseline_json);
        free(actual_json);
        return 2;
    }

    /* Format output */
    vt_diff_format(&result, formatted_output, sizeof(formatted_output));
    printf("%s\n", formatted_output);

    free(baseline_json);
    free(actual_json);

    /* Return 0 if identical, 1 if different */
    return result.identical ? 0 : 1;
}
