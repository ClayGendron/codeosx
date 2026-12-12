/*
 * tool_approval.c - Ask before a tool changes anything
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "tool_approval.h"
#include "tool_display.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

#define PREVIEW_LINES 40

void approval_init(approval_t *a, int auto_all)
{
    memset(a, 0, sizeof(*a));
    a->auto_all = auto_all;
}

void approval_set_auto(approval_t *a, int on)
{
    a->auto_all = on;
}

void approval_reset(approval_t *a)
{
    a->always_count = 0;
}

static int is_always(const approval_t *a, const char *name)
{
    int i;
    for (i = 0; i < a->always_count; i++) {
        if (strcmp(a->always[i], name) == 0) return 1;
    }
    return 0;
}

static int count_lines(const char *s)
{
    int n = 0;
    if (*s == '\0') return 0;
    for (; *s; s++) {
        if (*s == '\n' && s[1] != '\0') n++;
    }
    return n + 1;
}

/* Print up to max_lines of text, each prefixed (and coloured). */
static void print_lines(const char *text, const char *prefix, const char *color,
                        int max_lines)
{
    int shown = 0;
    int total = count_lines(text);
    const char *p = text;

    while (*p && shown < max_lines) {
        size_t len = strcspn(p, "\n");
        char *line = (char *)malloc(len + 1);
        if (line == NULL) return;
        memcpy(line, p, len);
        line[len] = '\0';
        printf("  %s%s", display_c(color), prefix);
        display_safe(line, 0);
        printf("%s\n", display_c(C_RESET));
        free(line);
        p += len;
        if (*p == '\n') p++;
        shown++;
    }
    if (total > shown) {
        printf("  %s... %d more lines%s\n", display_c(C_DIM), total - shown,
               display_c(C_RESET));
    }
}

static void show_preview(const tool_t *tool, const cJSON *input)
{
    const char *path = tool_arg_str(input, "filePath");

    printf("\n");
    if (strcmp(tool->name, "bash") == 0) {
        const char *cmd = tool_arg_str(input, "command");
        printf("  %sRun command:%s\n", display_c(C_BOLD), display_c(C_RESET));
        /* The whole command, always: approval must show what will run. */
        print_lines(cmd ? cmd : "", "$ ", C_YELLOW, 1 << 30);
        if (cJSON_GetObjectItem(input, "timeout") != NULL) {
            printf("  %s(timeout %ld s)%s\n", display_c(C_DIM),
                   tool_arg_long(input, "timeout", 0), display_c(C_RESET));
        }
    } else if (strcmp(tool->name, "write_file") == 0) {
        const char *content = tool_arg_str(input, "content");
        if (content == NULL) content = "";
        printf("  %s%s file:%s ", display_c(C_BOLD),
               (path && access(path, F_OK) == 0) ? "Overwrite" : "Create",
               display_c(C_RESET));
        display_safe(path ? path : "(none)", 0);
        printf(" %s(%lu bytes, %d lines)%s\n", display_c(C_DIM),
               (unsigned long)strlen(content), count_lines(content), display_c(C_RESET));
        print_lines(content, "+ ", C_GREEN, PREVIEW_LINES);
    } else if (strcmp(tool->name, "edit_file") == 0) {
        const char *o = tool_arg_str(input, "oldString");
        const char *n = tool_arg_str(input, "newString");
        printf("  %sEdit file:%s ", display_c(C_BOLD), display_c(C_RESET));
        display_safe(path ? path : "(none)", 0);
        if (tool_arg_bool(input, "replaceAll", 0)) {
            printf(" %s(all occurrences)%s", display_c(C_DIM), display_c(C_RESET));
        }
        printf("\n");
        print_lines(o ? o : "", "- ", C_RED, PREVIEW_LINES);
        print_lines(n ? n : "", "+ ", C_GREEN, PREVIEW_LINES);
    } else {
        char *json = cJSON_Print(input);
        printf("  %sInput:%s\n", display_c(C_BOLD), display_c(C_RESET));
        print_lines(json ? json : "", "", "", PREVIEW_LINES);
        free(json);
    }
}

int approval_check(approval_t *a, const tool_t *tool, const cJSON *input,
                   const char **why)
{
    char line[64];

    *why = NULL;
    if ((tool->flags & TOOL_READ_ONLY) || a->auto_all || is_always(a, tool->name)) {
        return APPROVE_YES;
    }
    if (!isatty(0)) {
        *why = "Not run: this tool needs approval and there is no terminal to ask. "
               "The user can rerun codeosx with --yes to allow tools.";
        printf("  %sDenied: no terminal to ask (use --yes to allow tools)%s\n",
               display_c(C_RED), display_c(C_RESET));
        return APPROVE_NO;
    }

    show_preview(tool, input);
    for (;;) {
        printf("\n  Allow? %s[y]es [n]o [a]lways for %s this session%s ",
               display_c(C_DIM), tool->name, display_c(C_RESET));
        fflush(stdout);
        if (fgets(line, sizeof(line), stdin) == NULL) {
            clearerr(stdin);
            printf("\n");
            *why = "The user interrupted instead of approving. "
                   "Stop and wait for their instructions.";
            return APPROVE_NO;
        }
        if (strchr(line, '\n') == NULL) {
            int c;
            while ((c = getchar()) != EOF && c != '\n') { /* discard */ }
        }
        if (line[0] == 'y' || line[0] == 'Y') {
            return APPROVE_YES;
        }
        if (line[0] == 'a' || line[0] == 'A') {
            if (a->always_count < APPROVAL_MAX_ALWAYS) {
                a->always[a->always_count++] = tool->name;
            }
            return APPROVE_YES;
        }
        if (line[0] == 'n' || line[0] == 'N') {
            *why = "The user declined this tool call. "
                   "Stop and wait for their instructions.";
            return APPROVE_NO;
        }
    }
}
