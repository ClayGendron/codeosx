/*
 * test_markdown.c - Test markdown rendering
 *
 * Reads a markdown file and renders it using cli_print_markdown
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/cli.h"

int main(int argc, char *argv[]) {
    FILE *fp;
    char *content;
    long file_size;
    size_t read_size;
    const char *filename;

    /* Use provided filename or default */
    if (argc > 1) {
        filename = argv[1];
    } else {
        filename = "tests/markdown_test.md";
    }

    /* Open file */
    fp = fopen(filename, "r");
    if (!fp) {
        fprintf(stderr, "Error: Could not open file '%s'\n", filename);
        return 1;
    }

    /* Get file size */
    fseek(fp, 0, SEEK_END);
    file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    /* Allocate buffer */
    content = (char*)malloc(file_size + 1);
    if (!content) {
        fprintf(stderr, "Error: Memory allocation failed\n");
        fclose(fp);
        return 1;
    }

    /* Read file */
    read_size = fread(content, 1, file_size, fp);
    content[read_size] = '\0';
    fclose(fp);

    /* Print header */
    printf("\n");
    printf("========================================\n");
    printf("  Markdown Rendering Test\n");
    printf("  File: %s\n", filename);
    printf("========================================\n");
    printf("\n");

    /* Render markdown */
    cli_print_markdown(content);

    /* Cleanup */
    free(content);

    printf("\n");
    printf("========================================\n");
    printf("  Test Complete\n");
    printf("========================================\n");
    printf("\n");

    return 0;
}
