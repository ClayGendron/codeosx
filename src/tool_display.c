/*
 * tool_display.c - How tool calls look in the terminal
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "tool_display.h"
#include "ui/ui_caps.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int display_use_color(void)
{
    static int cached = -1;
    if (cached < 0) {
        const char *nc = getenv("NO_COLOR");
        cached = isatty(1) && !ui_caps_is_dumb() && (nc == NULL || *nc == '\0');
    }
    return cached;
}

const char *display_c(const char *code)
{
    return display_use_color() ? code : "";
}

void display_safe(const char *s, size_t max_bytes)
{
    size_t i;
    unsigned char c;

    if (s == NULL) {
        return;
    }
    for (i = 0; s[i] != '\0'; i++) {
        if (max_bytes > 0 && i >= max_bytes) {
            fputs("...", stdout);
            break;
        }
        c = (unsigned char)s[i];
        if (c == '\n' || c == '\t' || (c >= 0x20 && c != 0x7f)) {
            putchar(c);
        } else {
            putchar('^');
            putchar(c == 0x7f ? '?' : (int)(c + '@'));
        }
    }
}

const char *display_tool_arg(const char *tool_name, const cJSON *input)
{
    const char *v;

    (void)tool_name;
    v = tool_arg_str(input, "filePath");
    if (v == NULL) v = tool_arg_str(input, "command");
    if (v == NULL) {
        const cJSON *q = cJSON_GetObjectItem(input, "questions");
        if (cJSON_IsArray(q) && cJSON_GetArraySize(q) > 0) {
            const cJSON *first = cJSON_GetArrayItem(q, 0);
            v = tool_arg_str(first, "question");
        }
    }
    return v ? v : "";
}

void tool_display_before(const char *tool_name, const cJSON *input)
{
    const char *arg;
    size_t n;

    arg = display_tool_arg(tool_name, input);
    n = strcspn(arg, "\n");
    printf("\n%s>%s %s%s%s(", display_c(C_CYAN), display_c(C_RESET),
           display_c(C_BOLD), tool_name, display_c(C_RESET));
    {
        char line[100];
        size_t len = n < sizeof(line) - 1 ? n : sizeof(line) - 1;
        memcpy(line, arg, len);
        line[len] = '\0';
        display_safe(line, 0);
        if (n > len || arg[n] == '\n') fputs("...", stdout);
    }
    printf(")\n");
    fflush(stdout);
}

void tool_display_after(const tool_result_t *res, double elapsed_s)
{
    printf("  %s|_%s %s", display_c(C_DIM), display_c(C_RESET),
           display_c(res->is_error ? C_RED : ""));
    display_safe(res->summary, 0);
    printf("%s", display_c(res->is_error ? C_RESET : ""));
    if (elapsed_s >= 0.1) {
        printf("  %s%.1fs%s", display_c(C_DIM), elapsed_s, display_c(C_RESET));
    }
    printf("\n");
    fflush(stdout);
}
