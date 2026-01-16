/*
 * test_markdown_simple.c - Standalone markdown rendering test
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/cli.h"

/* Stub functions to avoid linking the full codebase */
void *agent_init(void *a, void *b, void *c) {
    (void)a; (void)b; (void)c;
    return NULL;
}
int agent_run(void *a, const char *b) {
    (void)a; (void)b;
    return 0;
}
void agent_cleanup(void *a) {
    (void)a;
}
const char* agent_get_error(void *a) {
    (void)a;
    return "";
}
int session_create(const char *a) {
    (void)a;
    return -1;
}
int session_save_message(int a, const char *b, const char *c) {
    (void)a; (void)b; (void)c;
    return 0;
}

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
