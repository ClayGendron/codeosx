/* Visual Testing - Parse Tool
 * Parses ANSI output and generates JSON screen state
 * Usage: vt_parse input.txt > output.json
 */

#include "framework/vt_ansi_parser.h"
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
    char *input;
    vt_screen_state_t state;
    vt_parse_options_t options;
    char output[65536];

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <input_file>\n", argv[0]);
        return 1;
    }

    /* Read input file */
    input = read_file(argv[1]);
    if (!input) {
        return 1;
    }

    /* Initialize screen state */
    vt_screen_init(&state, 80, 24);

    /* Parse ANSI */
    memset(&options, 0, sizeof(options));
    options.strip_trailing_spaces = 1;

    if (vt_parse_ansi(input, &state, &options) != 0) {
        fprintf(stderr, "Error: Failed to parse ANSI\n");
        free(input);
        return 1;
    }

    /* Export to JSON */
    if (vt_export_json(&state, output, sizeof(output)) != 0) {
        fprintf(stderr, "Error: Failed to export JSON\n");
        free(input);
        return 1;
    }

    /* Print JSON to stdout */
    printf("%s\n", output);

    free(input);
    return 0;
}
