/*
 * tool_display.c - How tool calls look in the terminal
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "tool_display.h"
#include "term.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

/* The text shown in parentheses after the tool name. */
static const char *display_tool_arg(const cJSON *input)
{
    const char *v;

    v = json_str(input, "filePath");
    if (v == NULL) v = json_str(input, "command");
    if (v == NULL) {
        const cJSON *q = cJSON_GetObjectItem(input, "questions");
        if (cJSON_IsArray(q) && cJSON_GetArraySize(q) > 0) {
            const cJSON *first = cJSON_GetArrayItem(q, 0);
            v = json_str(first, "question");
        }
    }
    return v ? v : "";
}

void tool_display_before(const char *tool_name, const cJSON *input)
{
    const char *arg;
    size_t n;

    arg = display_tool_arg(input);
    n = strcspn(arg, "\n");
    printf("\n%s>%s %s%s%s(", term_c(C_CYAN), term_c(C_RESET),
           term_c(C_BOLD), tool_name, term_c(C_RESET));
    {
        char line[100];
        size_t len = n < sizeof(line) - 1 ? n : sizeof(line) - 1;
        memcpy(line, arg, len);
        line[len] = '\0';
        term_safe(line, 0);
        if (n > len || arg[n] == '\n') fputs("...", stdout);
    }
    printf(")\n");
    fflush(stdout);
}

void tool_display_after(const tool_result_t *res, double elapsed_s)
{
    printf("  %s|_%s %s", term_c(C_DIM), term_c(C_RESET),
           term_c(res->is_error ? C_RED : ""));
    term_safe(res->summary, 0);
    printf("%s", term_c(res->is_error ? C_RESET : ""));
    if (elapsed_s >= 0.1) {
        printf("  %s%.1fs%s", term_c(C_DIM), elapsed_s, term_c(C_RESET));
    }
    printf("\n");
    fflush(stdout);
}
