/*
 * CodeOSX - Claude CLI for Mac OS X
 * cli.c - Command-line interface with colors and spinner
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#include "cli.h"
#include "config.h"
#include "syntax.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <signal.h>

/* Thinking phrases - Mix of classic Mac OS X, Apple, and Claude terms */
static const char *ACTIONS[] = {
    /* Classic Mac OS / Mac OS X */
    "Consulting Finder",
    "Asking Sherlock",
    "Brewing in Aqua",
    "Beachballing",
    "Spotlighting",
    "Querying Rosetta",
    "Indexing",
    "Thinking Different",
    "Asking Siri",
    "Consulting Genie",
    /* Apple Intelligence / Modern */
    "Apple Intelligence",
    /* Claude Code terms */
    "Thinking",
    "Reasoning",
    "Analyzing",
    "Processing",
    "Evaluating",
    "Ultrathinking"
};
#define NUM_ACTIONS 17

/* Spinner frames - ASCII spinner for vintage Mac compatibility */
static const char *SPINNER_FRAMES[] = {
    "|", "/", "-", "\\", "|", "/", "-", "\\"
};
#define NUM_FRAMES 8

/* Spinner state */
static volatile int spinner_running = 0;
static int current_action = 0;
static int spinner_frame = 0;

/* History file path */
static char history_file[512];
static int history_initialized = 0;

/* Control mode (auto or approval) */
static int control_mode = CONTROL_AUTO;

/* Simple random number (using current time) */
static int simple_random(int max)
{
    static unsigned int seed = 0;
    if (seed == 0) {
        seed = (unsigned int)time(NULL);
    }
    seed = seed * 1103515245 + 12345;
    return (int)((seed / 65536) % max);
}

/* Logo animation settings */
#define LOGO_ANIMATION_DURATION_MS 500
#define LOGO_FRAME_DELAY_MS 50
#define LOGO_TOTAL_FRAMES (LOGO_ANIMATION_DURATION_MS / LOGO_FRAME_DELAY_MS)
#define LOGO_HEIGHT 5
#define LOGO_WIDTH 44

/* Characters for scrambling effect */
static const char SCRAMBLE_CHARS[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!@#$%^&*()_+-=[]{}|;':\",./<>?`~";

/* Logo lines */
static const char *LOGO_LINES[] = {
    "   ______          __     ____  ______  __",
    "  / ____/___  ____/ /__  / __ \\/ ___/ |/ /",
    " / /   / __ \\/ __  / _ \\/ / / /\\__ \\|   / ",
    "/ /___/ /_/ / /_/ /  __/ /_/ /___/ /   |  ",
    "\\____/\\____/\\__,_/\\___/\\____//____/_/|_|  "
};

/* Get a random scramble character */
static char get_scramble_char(void)
{
    return SCRAMBLE_CHARS[simple_random(sizeof(SCRAMBLE_CHARS) - 1)];
}

/* Play the logo reveal animation */
static void play_logo_animation(void)
{
    int frame, row, col;
    char display[LOGO_HEIGHT][LOGO_WIDTH + 1];
    int num_chars = LOGO_HEIGHT * LOGO_WIDTH;
    double correct_probability;
    int len;

    /* Hide cursor during animation */
    printf("\033[?25l");

    /* Animation loop */
    for (frame = 0; frame <= LOGO_TOTAL_FRAMES; frame++) {
        /* Calculate probability of showing correct character (0.0 to 1.0) */
        correct_probability = (double)frame / LOGO_TOTAL_FRAMES;

        /* Build the display buffer */
        for (row = 0; row < LOGO_HEIGHT; row++) {
            len = (int)strlen(LOGO_LINES[row]);
            for (col = 0; col < LOGO_WIDTH; col++) {
                /* Random chance to show correct character based on current frame */
                if ((double)simple_random(10000) / 10000.0 < correct_probability) {
                    /* Show the actual character */
                    if (col < len) {
                        display[row][col] = LOGO_LINES[row][col];
                    } else {
                        display[row][col] = ' ';
                    }
                } else {
                    /* Show a random scrambled character */
                    display[row][col] = get_scramble_char();
                }
            }
            display[row][LOGO_WIDTH] = '\0';
        }

        /* Clear screen and print the current frame */
        printf("\033[2J\033[H");
        printf("\n");
        for (row = 0; row < LOGO_HEIGHT; row++) {
            printf("%s\n", display[row]);
        }

        /* Print the static text below the animation */
        printf("\n");
        printf("CodeOSX v%s - Claude CLI for Mac OS X\n", CODEOSX_VERSION);
        printf("Type /help for commands, /quit to exit.\n");
        printf("----------------------------------------\n\n\n");
        printf("> ");

        /* Flush output and wait */
        fflush(stdout);
        usleep(LOGO_FRAME_DELAY_MS * 1000);
    }

    /* Final frame - ensure logo is complete with text */
    printf("\033[2J\033[H");
    printf("\n");
    for (row = 0; row < LOGO_HEIGHT; row++) {
        printf("%s\n", LOGO_LINES[row]);
    }
    printf("\n");
    printf("CodeOSX v%s - Claude CLI for Mac OS X\n", CODEOSX_VERSION);
    printf("Type /help for commands, /quit to exit.\n");
    printf("----------------------------------------\n\n");

    /* Show cursor again */
    printf("\033[?25h");

    (void)num_chars; /* Suppress unused variable warning */
}

void cli_print_banner(void)
{
    /* Play the animated logo reveal (includes all text) */
    play_logo_animation();
}

void cli_print_help(void)
{
    printf("\nAvailable Commands:\n");
    printf("-------------------\n");
    printf("/help              - Show this help message\n");
    printf("/quit, /exit, /q   - Exit the CLI\n");
    printf("/clear             - Clear conversation history\n");
    printf("/clean             - Remove .codeosx directory (all saved conversations)\n");
    printf("/version           - Show version information\n");
    printf("/model             - Select model (haiku, sonnet, opus)\n");
    printf("/control           - Set control mode (auto, approval)\n");
    printf("\n");
    printf("Keyboard Shortcuts:\n");
    printf("-------------------\n");
    printf("Ctrl+C             - Cancel current input\n");
    printf("Ctrl+D             - Exit the CLI\n");
    printf("\n");
    printf("Usage:\n");
    printf("------\n");
    printf("Simply type your message and press Enter to chat with Claude.\n");
    printf("Use slash commands (starting with /) for special actions.\n");
    printf("Conversations are saved to .codeosx/ directory.\n");
    printf("\n");
}

void cli_print_version(void)
{
    printf("CodeOSX version %s\n", CODEOSX_VERSION);
    printf("Built for: ");
#if defined(__arm64__)
    printf("ARM64");
#elif defined(__x86_64__)
    printf("x86_64");
#elif defined(__i386__)
    printf("i386");
#elif defined(__ppc__)
    printf("PowerPC");
#else
    printf("Unknown");
#endif
    printf("\n");
#if defined(__APPLE__)
    printf("Platform: macOS/Mac OS X\n");
#endif
    printf("TLS: BearSSL\n");
}

void cli_print_user_input(const char *input)
{
    int lines_to_clear;
    int i;
    int term_width;
    const char *p;
    const char *line_start;
    int line_len;
    int prompt_len;

    if (input == NULL || input[0] == '\0') {
        return;
    }

    term_width = cli_get_terminal_width();
    prompt_len = 2;  /* "> " */

    /* Calculate visual lines consumed by the input */
    lines_to_clear = 0;
    line_start = input;

    for (p = input; ; p++) {
        if (*p == '\n' || *p == '\0') {
            /* End of a logical line */
            line_len = (int)(p - line_start);

            /* First logical line has the prompt */
            if (line_start == input) {
                line_len += prompt_len;
            }

            /* How many visual lines does this logical line take? */
            if (line_len == 0) {
                lines_to_clear += 1;
            } else {
                lines_to_clear += (line_len + term_width - 1) / term_width;
            }

            if (*p == '\0') {
                break;
            }
            line_start = p + 1;
        }
    }

    /* Move up and clear each line */
    for (i = 0; i < lines_to_clear; i++) {
        printf("%s%s", ANSI_UP, ANSI_CLEAR);
    }

    /* Reprint with prompt in bright black */
    printf("\r> %s%s%s\n", ANSI_BRIGHT_BLACK, input, ANSI_RESET);
    fflush(stdout);
}

void cli_print_tool_use(const char *name, const char *params_summary)
{
    printf("%s %s%s%s(%s)\n", TOOL_ICON, ANSI_CYAN ANSI_BOLD, name, ANSI_RESET,
           params_summary ? params_summary : "");
    fflush(stdout);
}

void cli_print_tool_result(const char *summary)
{
    printf("  %s  %s\n", RESULT_ICON, summary);
    fflush(stdout);
}

/* Helper to count lines in string */
static int count_lines(const char *str)
{
    int count = 0;
    const char *p = str;
    if (str == NULL || str[0] == '\0') return 0;
    count = 1;
    while (*p) {
        if (*p == '\n') count++;
        p++;
    }
    return count;
}

/* Helper to get first N lines from string */
static void get_first_lines(const char *str, int max_lines, char *buf, size_t buf_size)
{
    const char *p = str;
    size_t off = 0;
    int line = 0;

    if (str == NULL || buf == NULL || buf_size == 0) return;

    while (*p && line < max_lines && off < buf_size - 1) {
        if (*p == '\n') {
            line++;
            if (line >= max_lines) break;
        }
        buf[off++] = *p++;
    }
    buf[off] = '\0';
}

/* Helper to extract filename from path */
static const char *get_filename(const char *path)
{
    const char *last_slash = strrchr(path, '/');
    return last_slash ? last_slash + 1 : path;
}

void cli_print_tool_result_with_preview(const char *tool_name,
                                        const char *summary,
                                        const char *content,
                                        int is_error)
{
    int total_lines;
    int preview_lines = 15;
    char preview_buf[4096];
    const char *line_start;
    int i;

    /* Print result summary line */
    printf("  %s  %s\n", RESULT_ICON, summary);

    /* Don't show preview for errors or empty content */
    if (is_error || content == NULL || content[0] == '\0') {
        fflush(stdout);
        return;
    }

    /* Count total lines */
    total_lines = count_lines(content);

    /* For Read tool: show first few lines with line numbers */
    if (tool_name && strcmp(tool_name, "read_file") == 0) {
        get_first_lines(content, preview_lines, preview_buf, sizeof(preview_buf));

        /* Print preview with indentation */
        line_start = preview_buf;
        i = 1;
        while (*line_start && i <= preview_lines) {
            const char *line_end = strchr(line_start, '\n');
            int line_len;

            if (line_end == NULL) {
                line_len = strlen(line_start);
            } else {
                line_len = line_end - line_start;
            }

            /* Print with line number in dim */
            printf("     %s%5d%s  %.*s\n", ANSI_DIM, i, ANSI_RESET, line_len, line_start);

            if (line_end == NULL) break;
            line_start = line_end + 1;
            i++;
        }

        /* Show truncation message if needed */
        if (total_lines > preview_lines) {
            printf("     %s... +%d lines%s\n", ANSI_DIM, total_lines - preview_lines, ANSI_RESET);
        }
    }
    /* For Write tool: show first few lines of written content */
    else if (tool_name && strcmp(tool_name, "write_file") == 0) {
        get_first_lines(content, 10, preview_buf, sizeof(preview_buf));

        line_start = preview_buf;
        while (*line_start) {
            const char *line_end = strchr(line_start, '\n');
            int line_len;

            if (line_end == NULL) {
                line_len = strlen(line_start);
            } else {
                line_len = line_end - line_start;
            }

            printf("     %.*s\n", line_len, line_start);

            if (line_end == NULL) break;
            line_start = line_end + 1;
        }

        if (total_lines > 10) {
            printf("     %s... +%d lines (ctrl+o to expand)%s\n",
                   ANSI_DIM, total_lines - 10, ANSI_RESET);
        }
    }
    /* For Bash tool: show output directly */
    else if (tool_name && strcmp(tool_name, "bash") == 0) {
        get_first_lines(content, preview_lines, preview_buf, sizeof(preview_buf));

        line_start = preview_buf;
        while (*line_start) {
            const char *line_end = strchr(line_start, '\n');
            int line_len;

            if (line_end == NULL) {
                line_len = strlen(line_start);
            } else {
                line_len = line_end - line_start;
            }

            printf("     %.*s\n", line_len, line_start);

            if (line_end == NULL) break;
            line_start = line_end + 1;
        }

        if (total_lines > preview_lines) {
            printf("     %s... +%d lines%s\n", ANSI_DIM, total_lines - preview_lines, ANSI_RESET);
        }
    }
    /* For Edit tool: try to show diff-like format */
    else if (tool_name && strcmp(tool_name, "edit_file") == 0) {
        /* For now, just show summary - full diff would require more context */
        printf("     %sFile edited successfully%s\n", ANSI_DIM, ANSI_RESET);
    }

    fflush(stdout);
}

void cli_print_read_result(const char *path, const char *content, int line_count)
{
    const char *filename;
    const char *line_start;
    int preview_lines = 15;
    int i;

    filename = get_filename(path);

    /* Print header: * Read(filename) */
    printf("%s%s Read%s(%s%s%s)\n",
           ANSI_BOLD, TOOL_ICON, ANSI_RESET,
           ANSI_BOLD, filename, ANSI_RESET);

    /* Print summary line */
    printf("  %s  %sRead %d lines from %s%s\n",
           RESULT_ICON, ANSI_DIM, line_count, filename, ANSI_RESET);

    /* Show content preview if available */
    if (content != NULL && content[0] != '\0') {
        char preview_buf[4096];
        get_first_lines(content, preview_lines, preview_buf, sizeof(preview_buf));

        /* Print preview with line numbers */
        line_start = preview_buf;
        i = 1;
        while (*line_start && i <= preview_lines) {
            const char *line_end = strchr(line_start, '\n');
            int line_len;

            if (line_end == NULL) {
                line_len = strlen(line_start);
            } else {
                line_len = line_end - line_start;
            }

            /* Print with line number in dim */
            printf("     %s%5d%s  %.*s\n", ANSI_DIM, i, ANSI_RESET, line_len, line_start);

            if (line_end == NULL) break;
            line_start = line_end + 1;
            i++;
        }

        /* Show truncation message if needed */
        if (line_count > preview_lines) {
            printf("     %s... +%d lines%s\n", ANSI_DIM, line_count - preview_lines, ANSI_RESET);
        }
    }

    fflush(stdout);
}

void cli_print_bash_result(const char *command, const char *output)
{
    const char *line_start;
    int preview_lines = 15;
    int total_lines;
    char preview_buf[4096];

    /* Print header: * Bash */
    printf("%s%s Bash%s\n", ANSI_BOLD, TOOL_ICON, ANSI_RESET);

    /* Print command in dim */
    printf("  %s  %s$ %s%s\n",
           RESULT_ICON, ANSI_DIM, command, ANSI_RESET);

    /* Show output if available */
    if (output != NULL && output[0] != '\0') {
        total_lines = count_lines(output);
        get_first_lines(output, preview_lines, preview_buf, sizeof(preview_buf));

        line_start = preview_buf;
        while (*line_start) {
            const char *line_end = strchr(line_start, '\n');
            int line_len;

            if (line_end == NULL) {
                line_len = strlen(line_start);
            } else {
                line_len = line_end - line_start;
            }

            printf("     %.*s\n", line_len, line_start);

            if (line_end == NULL) break;
            line_start = line_end + 1;
        }

        if (total_lines > preview_lines) {
            printf("     %s... +%d lines%s\n", ANSI_DIM, total_lines - preview_lines, ANSI_RESET);
        }
    } else {
        printf("     %s(no output)%s\n", ANSI_DIM, ANSI_RESET);
    }

    fflush(stdout);
}

void cli_print_list_result(const char *path, const char *content, int entry_count)
{
    const char *filename;
    const char *line_start;
    int preview_lines = 20;
    int total_lines;
    char preview_buf[4096];

    filename = get_filename(path);

    /* Print header: * List(dirname) */
    printf("%s%s List%s(%s%s%s)\n",
           ANSI_BOLD, TOOL_ICON, ANSI_RESET,
           ANSI_BOLD, filename, ANSI_RESET);

    /* Print summary line */
    printf("  %s  %sFound %d entr%s in %s%s\n",
           RESULT_ICON, ANSI_DIM, entry_count,
           entry_count == 1 ? "y" : "ies", filename, ANSI_RESET);

    /* Show content preview if available */
    if (content != NULL && content[0] != '\0') {
        total_lines = count_lines(content);
        get_first_lines(content, preview_lines, preview_buf, sizeof(preview_buf));

        line_start = preview_buf;
        while (*line_start) {
            const char *line_end = strchr(line_start, '\n');
            int line_len;

            if (line_end == NULL) {
                line_len = strlen(line_start);
            } else {
                line_len = line_end - line_start;
            }

            /* Skip empty lines and the "Directory: " header */
            if (line_len > 0 && strncmp(line_start, "Directory:", 10) != 0) {
                printf("     %.*s\n", line_len, line_start);
            }

            if (line_end == NULL) break;
            line_start = line_end + 1;
        }

        if (total_lines > preview_lines) {
            printf("     %s... +%d more%s\n", ANSI_DIM, total_lines - preview_lines, ANSI_RESET);
        }
    }

    fflush(stdout);
}

void cli_print_grep_result(const char *pattern, const char *content, int match_count)
{
    const char *line_start;
    int preview_lines = 15;
    int total_lines;
    char preview_buf[4096];

    /* Print header: * Grep(pattern) */
    printf("%s%s Grep%s(%s%s%s)\n",
           ANSI_BOLD, TOOL_ICON, ANSI_RESET,
           ANSI_BOLD, pattern, ANSI_RESET);

    /* Print summary line */
    printf("  %s  %sFound %d match%s for \"%s\"%s\n",
           RESULT_ICON, ANSI_DIM, match_count,
           match_count == 1 ? "" : "es", pattern, ANSI_RESET);

    /* Show matches if available */
    if (content != NULL && content[0] != '\0') {
        total_lines = count_lines(content);
        get_first_lines(content, preview_lines, preview_buf, sizeof(preview_buf));

        line_start = preview_buf;
        while (*line_start) {
            const char *line_end = strchr(line_start, '\n');
            int line_len;

            if (line_end == NULL) {
                line_len = strlen(line_start);
            } else {
                line_len = line_end - line_start;
            }

            if (line_len > 0) {
                printf("     %.*s\n", line_len, line_start);
            }

            if (line_end == NULL) break;
            line_start = line_end + 1;
        }

        if (total_lines > preview_lines) {
            printf("     %s... +%d more matches%s\n", ANSI_DIM, total_lines - preview_lines, ANSI_RESET);
        }
    }

    fflush(stdout);
}

void cli_print_find_result(const char *pattern, const char *content, int file_count)
{
    const char *line_start;
    int preview_lines = 20;
    int total_lines;
    char preview_buf[4096];

    /* Print header: * Find(pattern) */
    printf("%s%s Find%s(%s%s%s)\n",
           ANSI_BOLD, TOOL_ICON, ANSI_RESET,
           ANSI_BOLD, pattern, ANSI_RESET);

    /* Print summary line */
    printf("  %s  %sFound %d file%s matching \"%s\"%s\n",
           RESULT_ICON, ANSI_DIM, file_count,
           file_count == 1 ? "" : "s", pattern, ANSI_RESET);

    /* Show files if available */
    if (content != NULL && content[0] != '\0') {
        total_lines = count_lines(content);
        get_first_lines(content, preview_lines, preview_buf, sizeof(preview_buf));

        line_start = preview_buf;
        while (*line_start) {
            const char *line_end = strchr(line_start, '\n');
            int line_len;

            if (line_end == NULL) {
                line_len = strlen(line_start);
            } else {
                line_len = line_end - line_start;
            }

            if (line_len > 0) {
                printf("     %.*s\n", line_len, line_start);
            }

            if (line_end == NULL) break;
            line_start = line_end + 1;
        }

        if (total_lines > preview_lines) {
            printf("     %s... +%d more files%s\n", ANSI_DIM, total_lines - preview_lines, ANSI_RESET);
        }
    }

    fflush(stdout);
}

void cli_print_error(const char *message)
{
    printf("Error: %s\n", message);
    fflush(stdout);
}

void cli_print_write_result(const char *path, const char *content,
                            int line_count, size_t byte_count)
{
    const char *filename;
    const char *line_start;
    int preview_lines = 10;
    int lines_shown = 0;

    (void)byte_count;  /* Unused for now */
    filename = get_filename(path);

    /* Print header: * Write(filename) */
    printf("%s%s Write%s(%s%s%s)\n",
           ANSI_BOLD, TOOL_ICON, ANSI_RESET,
           ANSI_BOLD, filename, ANSI_RESET);

    /* Print summary line */
    printf("  %s  %sWrote %d lines to %s%s\n",
           RESULT_ICON, ANSI_DIM, line_count, filename, ANSI_RESET);

    /* Show content preview if available */
    if (content != NULL && content[0] != '\0') {
        line_start = content;
        while (*line_start && lines_shown < preview_lines) {
            const char *line_end = strchr(line_start, '\n');
            int line_len;

            if (line_end == NULL) {
                line_len = strlen(line_start);
            } else {
                line_len = line_end - line_start;
            }

            /* Truncate long lines */
            if (line_len > 70) line_len = 70;

            printf("     %.*s\n", line_len, line_start);

            if (line_end == NULL) break;
            line_start = line_end + 1;
            lines_shown++;
        }

        /* Show truncation message if more lines */
        if (line_count > preview_lines) {
            printf("     %s... +%d lines (ctrl+o to expand)%s\n",
                   ANSI_DIM, line_count - preview_lines, ANSI_RESET);
        }
    }

    fflush(stdout);
}

/* Helper to extract lines from a string into an array */
static int extract_lines(const char *str, char lines[][256], int max_lines)
{
    int count = 0;
    const char *p = str;

    if (str == NULL) return 0;

    while (*p && count < max_lines) {
        const char *end = strchr(p, '\n');
        int len;

        if (end == NULL) {
            len = strlen(p);
        } else {
            len = end - p;
        }

        if (len > 255) len = 255;
        memcpy(lines[count], p, len);
        lines[count][len] = '\0';
        count++;

        if (end == NULL) break;
        p = end + 1;
    }

    return count;
}

void cli_print_edit_result(const char *path,
                           const char *old_string, const char *new_string,
                           int line_number, int additions, int removals)
{
    const char *filename;
    char old_lines[64][256];
    char new_lines[64][256];
    int old_count, new_count;
    int i;
    int line_num;
    int max_display = 20;
    int displayed = 0;

    filename = get_filename(path);

    /* Print header: * Update(filename) */
    printf("%s%s Update%s(%s%s%s)\n",
           ANSI_BOLD, TOOL_ICON, ANSI_RESET,
           ANSI_BOLD, filename, ANSI_RESET);

    /* Print summary line */
    printf("  %s  %sUpdated %s with %d addition%s and %d removal%s%s\n",
           RESULT_ICON, ANSI_DIM, filename,
           additions, additions == 1 ? "" : "s",
           removals, removals == 1 ? "" : "s",
           ANSI_RESET);

    /* Show diff-style output if we have the strings */
    if (old_string != NULL && new_string != NULL) {
        /* Extract lines from both strings */
        old_count = extract_lines(old_string, old_lines, 64);
        new_count = extract_lines(new_string, new_lines, 64);

        line_num = line_number;

        /* Show all removed lines first (in red) */
        for (i = 0; i < old_count && displayed < max_display; i++) {
            printf("     %s%4d -%s %s%s%s\n",
                   ANSI_DIM, line_num + i, ANSI_RESET,
                   ANSI_RED, old_lines[i], ANSI_RESET);
            displayed++;
        }

        /* Then show all added lines (in green) */
        for (i = 0; i < new_count && displayed < max_display; i++) {
            printf("     %s%4d +%s %s%s%s\n",
                   ANSI_DIM, line_num + i, ANSI_RESET,
                   ANSI_GREEN, new_lines[i], ANSI_RESET);
            displayed++;
        }

        /* Show truncation if needed */
        if (displayed >= max_display && (old_count + new_count > max_display)) {
            int remaining = (old_count + new_count) - displayed;
            printf("     %s... +%d more lines%s\n", ANSI_DIM, remaining, ANSI_RESET);
        }
    }

    fflush(stdout);
}

void cli_spinner_start(void)
{
    /* Pick a random action for this session */
    current_action = simple_random(NUM_ACTIONS);
    spinner_frame = 0;
    spinner_running = 1;

    /* Print initial state with text then spinner on right */
    printf("\n%s %s", ACTIONS[current_action], SPINNER_FRAMES[0]);
    fflush(stdout);
}

void cli_spinner_stop(void)
{
    if (spinner_running) {
        spinner_running = 0;
        /* Clear the spinner line */
        printf("\r%s\r", ANSI_CLEAR);
        fflush(stdout);
    }
}

/* Call this periodically to update spinner (non-blocking) */
void cli_spinner_tick(void)
{
    if (spinner_running) {
        spinner_frame = (spinner_frame + 1) % NUM_FRAMES;
        printf("\r%s %s", ACTIONS[current_action], SPINNER_FRAMES[spinner_frame]);
        fflush(stdout);
    }
}

int cli_get_terminal_width(void)
{
    struct winsize w;

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0) {
        return w.ws_col > 0 ? w.ws_col : 80;
    }

    /* Try COLUMNS environment variable */
    char *cols = getenv("COLUMNS");
    if (cols != NULL) {
        int c = atoi(cols);
        if (c > 0) return c;
    }

    return 80; /* Default */
}

void cli_print_wrapped(const char *text)
{
    int width;
    int col;
    int i;
    int len;
    int word_start;
    int word_len;

    if (text == NULL) return;

    width = cli_get_terminal_width();
    len = (int)strlen(text);
    col = 0;
    i = 0;

    while (i < len) {
        /* Handle newlines */
        if (text[i] == '\n') {
            putchar('\n');
            col = 0;
            i++;
            continue;
        }

        /* Skip leading spaces at line start */
        if (col == 0) {
            while (i < len && text[i] == ' ') i++;
            if (i >= len) break;
        }

        /* Find word end */
        word_start = i;
        while (i < len && text[i] != ' ' && text[i] != '\n') i++;
        word_len = i - word_start;

        /* Check if word fits on current line */
        if (col > 0 && col + 1 + word_len > width) {
            /* Wrap to new line */
            putchar('\n');
            col = 0;
        } else if (col > 0) {
            /* Add space between words */
            putchar(' ');
            col++;
        }

        /* Print word */
        fwrite(text + word_start, 1, word_len, stdout);
        col += word_len;

        /* Skip spaces after word */
        while (i < len && text[i] == ' ') i++;
    }

    if (col > 0) putchar('\n');
    fflush(stdout);
}

char *cli_readline(const char *prompt)
{
    char line_buf[LINE_BUF_SIZE];
    char *result = NULL;
    size_t result_len = 0;
    size_t result_capacity = 0;
    int continuation = 0;
    size_t line_len;
    char *new_result;
    size_t new_capacity;

    if (prompt != NULL) {
        printf("%s", prompt);
        fflush(stdout);
    }

    for (;;) {
        if (continuation) {
            /* Show continuation prompt */
            printf("  ");
            fflush(stdout);
        }

        if (fgets(line_buf, sizeof(line_buf), stdin) == NULL) {
            if (result != NULL) {
                /* Return what we have on EOF */
                return result;
            }
            return NULL;
        }

        /* Remove trailing newline */
        line_len = strlen(line_buf);
        if (line_len > 0 && line_buf[line_len - 1] == '\n') {
            line_buf[line_len - 1] = '\0';
            line_len--;
        }

        /* Check for backslash continuation */
        continuation = (line_len > 0 && line_buf[line_len - 1] == '\\');
        if (continuation) {
            /* Remove the backslash, will add newline instead */
            line_buf[line_len - 1] = '\n';
        }

        /* Grow result buffer if needed */
        if (result_len + line_len + 1 > result_capacity) {
            new_capacity = result_capacity == 0 ? LINE_BUF_SIZE : result_capacity * 2;
            while (new_capacity < result_len + line_len + 1) {
                new_capacity *= 2;
            }
            new_result = (char *)realloc(result, new_capacity);
            if (new_result == NULL) {
                free(result);
                return NULL;
            }
            result = new_result;
            result_capacity = new_capacity;
        }

        /* Append line to result */
        memcpy(result + result_len, line_buf, line_len);
        result_len += line_len;
        result[result_len] = '\0';

        if (!continuation) {
            break;
        }
    }

    return result;
}

void cli_add_history(const char *line)
{
    FILE *f;

    if (!history_initialized || line == NULL || line[0] == '\0') {
        return;
    }

    f = fopen(history_file, "a");
    if (f != NULL) {
        fprintf(f, "%s\n", line);
        fclose(f);
    }
}

int cli_init(void)
{
    char *home;

    /* Set up history file path */
    home = getenv("HOME");
    if (home != NULL) {
        snprintf(history_file, sizeof(history_file), "%s/.codeosx_history", home);
        history_initialized = 1;
    }

    return COSX_OK;
}

void cli_cleanup(void)
{
    /* Nothing to clean up for now */
    history_initialized = 0;
}

void cli_set_control_mode(int mode)
{
    control_mode = mode;
}

int cli_get_control_mode(void)
{
    return control_mode;
}

int cli_prompt_tool_approval(const char *tool_name, const char *params_summary)
{
    char response[16];

    printf("%s%s Run %s%s%s(%s)? [y/n] %s",
           ANSI_YELLOW, TOOL_ICON, ANSI_BOLD, tool_name, ANSI_RESET,
           params_summary ? params_summary : "", ANSI_RESET);
    fflush(stdout);

    if (fgets(response, sizeof(response), stdin) == NULL) {
        return 0;
    }

    return (response[0] == 'y' || response[0] == 'Y');
}

/* Markdown rendering state */
typedef struct {
    int in_code_block;
    int in_inline_code;
    int in_bold;
    int in_italic;
    int line_start;
    int width;
    int col;
    language_id_t code_lang;
} md_state_t;

static void md_putchar(md_state_t *state, char c)
{
    if (c == '\n') {
        putchar('\n');
        state->col = 0;
        state->line_start = 1;
    } else {
        putchar(c);
        state->col++;
        state->line_start = 0;
    }
}

void cli_print_markdown(const char *text)
{
    md_state_t state;
    int i, len;
    int header_level;

    if (text == NULL) return;

    memset(&state, 0, sizeof(state));
    state.width = cli_get_terminal_width();
    state.line_start = 1;

    len = (int)strlen(text);
    i = 0;

    while (i < len) {
        /* Check for code block (```) - must be at line start */
        if (state.line_start && i + 2 < len && text[i] == '`' && text[i+1] == '`' && text[i+2] == '`') {
            int lang_start, lang_end;
            char lang_buf[64];
            char *code_content;
            char *highlighted;
            int code_start, code_end;

            i += 3;
            lang_start = i;

            /* Extract language identifier */
            while (i < len && text[i] != '\n') i++;
            lang_end = i;
            if (i < len) i++; /* Skip newline */

            /* Copy language identifier */
            if (lang_end > lang_start && lang_end - lang_start < 63) {
                memcpy(lang_buf, text + lang_start, lang_end - lang_start);
                lang_buf[lang_end - lang_start] = '\0';
            } else {
                lang_buf[0] = '\0';
            }

            /* Detect language */
            state.code_lang = syntax_detect_language(lang_buf);

            /* Find end of code block */
            code_start = i;
            code_end = code_start;
            while (code_end < len) {
                /* Check for closing ``` at line start */
                if ((code_end == 0 || text[code_end - 1] == '\n') &&
                    code_end + 2 < len &&
                    text[code_end] == '`' && text[code_end + 1] == '`' && text[code_end + 2] == '`') {
                    break;
                }
                code_end++;
            }

            /* Extract code content */
            if (code_end > code_start) {
                int code_len = code_end - code_start;
                code_content = (char *)malloc(code_len + 1);
                if (code_content != NULL) {
                    memcpy(code_content, text + code_start, code_len);
                    code_content[code_len] = '\0';

                    /* Apply syntax highlighting if language detected */
                    highlighted = syntax_highlight(code_content, state.code_lang);
                    if (highlighted != NULL) {
                        printf("%s%s", ANSI_DIM, highlighted);
                        free(highlighted);
                    } else {
                        /* Fallback to dim text if no highlighting */
                        printf("%s%s", ANSI_DIM, code_content);
                    }
                    printf("%s", ANSI_RESET);

                    free(code_content);
                }
            }

            /* Skip to end of closing fence */
            i = code_end;
            if (i < len && text[i] == '`') {
                i += 3; /* Skip closing ``` */
                while (i < len && text[i] != '\n') i++;
                if (i < len) i++; /* Skip newline */
            }

            state.col = 0;
            state.line_start = 1;
            continue;
        }

        /* Check for inline code (`) - but not triple backtick */
        if (text[i] == '`' && !(i + 2 < len && text[i+1] == '`' && text[i+2] == '`')) {
            state.in_inline_code = !state.in_inline_code;
            if (state.in_inline_code) {
                printf("%s", ANSI_CYAN);
            } else {
                printf("%s", ANSI_RESET);
            }
            i++;
            continue;
        }

        /* Inside inline code - print verbatim */
        if (state.in_inline_code) {
            md_putchar(&state, text[i]);
            i++;
            continue;
        }

        /* Check for headers at line start */
        if (state.line_start && text[i] == '#') {
            int header_end;
            header_level = 0;
            while (i < len && text[i] == '#') {
                header_level++;
                i++;
            }
            /* Skip space after # */
            if (i < len && text[i] == ' ') i++;

            /* Find end of header line */
            header_end = i;
            while (header_end < len && text[header_end] != '\n') {
                header_end++;
            }

            /* Print header with formatting */
            printf("%s%s", ANSI_BOLD, header_level <= 2 ? ANSI_UNDERLINE : "");

            /* Process inline markdown in header text */
            while (i < header_end) {
                /* Check for bold (**) */
                if (i + 1 < header_end && text[i] == '*' && text[i+1] == '*') {
                    /* Skip the ** but keep bold already on from header */
                    i += 2;
                    continue;
                }
                /* Check for italic (*) */
                if (text[i] == '*' && (i + 1 >= header_end || text[i+1] != '*')) {
                    /* Skip single * */
                    i++;
                    continue;
                }
                /* Check for inline code (`) */
                if (text[i] == '`') {
                    /* Skip backticks in headers for now */
                    i++;
                    continue;
                }
                /* Regular character */
                putchar(text[i]);
                i++;
            }

            printf("%s\n", ANSI_RESET);
            state.col = 0;
            state.line_start = 1;
            if (i < len) i++; /* Skip newline */
            continue;
        }

        /* Check for horizontal rule (--- or *** or ___) at line start - skip it */
        if (state.line_start && i + 2 < len &&
            ((text[i] == '-' && text[i+1] == '-' && text[i+2] == '-') ||
             (text[i] == '*' && text[i+1] == '*' && text[i+2] == '*') ||
             (text[i] == '_' && text[i+1] == '_' && text[i+2] == '_'))) {
            /* Skip the entire line */
            while (i < len && text[i] != '\n') i++;
            if (i < len) i++; /* Skip newline */
            state.line_start = 1;
            state.col = 0;
            continue;
        }

        /* Check for blockquote at line start */
        if (state.line_start && text[i] == '>' && i + 1 < len && text[i+1] == ' ') {
            printf("%s|%s ", ANSI_DIM, ANSI_RESET);
            i += 2;
            state.line_start = 0;
            state.col = 2;
            continue;
        }

        /* Check for table row (starts with |) */
        if (state.line_start && text[i] == '|') {
            /* Parse entire table to get column widths */
            #define MAX_TABLE_COLS 20
            #define MAX_TABLE_ROWS 100
            #define MAX_CELL_LEN 256

            int col_widths[MAX_TABLE_COLS] = {0};
            int num_cols = 0;
            int num_rows = 0;
            int table_end = i;
            char cells[MAX_TABLE_ROWS][MAX_TABLE_COLS][MAX_CELL_LEN];
            int row_is_sep[MAX_TABLE_ROWS] = {0};

            memset(cells, 0, sizeof(cells));

            /* First pass: parse table and find column widths */
            int ti = i;
            while (ti < len && num_rows < MAX_TABLE_ROWS) {
                /* Check if this line starts with | */
                if (text[ti] != '|') break;

                int is_sep = 1;
                int col = 0;
                int cell_start = ti + 1;
                int ci = ti + 1;

                /* Parse this row */
                while (ci < len && text[ci] != '\n' && col < MAX_TABLE_COLS) {
                    if (text[ci] == '|') {
                        /* Extract cell content */
                        int cell_len = 0;
                        int cs = cell_start;
                        /* Skip leading spaces */
                        while (cs < ci && text[cs] == ' ') cs++;
                        /* Find end (skip trailing spaces) */
                        int ce = ci - 1;
                        while (ce > cs && text[ce] == ' ') ce--;

                        /* Copy cell content */
                        for (int k = cs; k <= ce && cell_len < MAX_CELL_LEN - 1; k++) {
                            char c = text[k];
                            cells[num_rows][col][cell_len++] = c;
                            if (c != '-' && c != ':' && c != ' ') is_sep = 0;
                        }
                        cells[num_rows][col][cell_len] = '\0';

                        /* Track max width */
                        if (cell_len > col_widths[col]) {
                            col_widths[col] = cell_len;
                        }

                        col++;
                        cell_start = ci + 1;
                    }
                    ci++;
                }

                if (col > num_cols) num_cols = col;
                row_is_sep[num_rows] = is_sep;
                num_rows++;

                /* Move to next line */
                while (ti < len && text[ti] != '\n') ti++;
                if (ti < len) ti++;
                table_end = ti;
            }

            /* Ensure minimum column width */
            for (int c = 0; c < num_cols; c++) {
                if (col_widths[c] < 3) col_widths[c] = 3;
            }

            /* Render table with box drawing */
            /* Top border */
            printf("%s", ANSI_DIM);
            putchar('+');
            for (int c = 0; c < num_cols; c++) {
                for (int w = 0; w < col_widths[c] + 2; w++) putchar('-');
                putchar('+');
            }
            printf("%s\n", ANSI_RESET);

            /* Rows */
            for (int r = 0; r < num_rows; r++) {
                if (row_is_sep[r]) {
                    /* Separator row */
                    printf("%s", ANSI_DIM);
                    putchar('+');
                    for (int c = 0; c < num_cols; c++) {
                        for (int w = 0; w < col_widths[c] + 2; w++) putchar('-');
                        putchar('+');
                    }
                    printf("%s\n", ANSI_RESET);
                } else {
                    /* Data row */
                    printf("%s|%s", ANSI_DIM, ANSI_RESET);
                    for (int c = 0; c < num_cols; c++) {
                        int cell_len = (int)strlen(cells[r][c]);
                        int padding = col_widths[c] - cell_len;
                        putchar(' ');
                        printf("%s", cells[r][c]);
                        for (int p = 0; p < padding + 1; p++) putchar(' ');
                        printf("%s|%s", ANSI_DIM, ANSI_RESET);
                    }
                    putchar('\n');
                }
            }

            /* Bottom border */
            printf("%s", ANSI_DIM);
            putchar('+');
            for (int c = 0; c < num_cols; c++) {
                for (int w = 0; w < col_widths[c] + 2; w++) putchar('-');
                putchar('+');
            }
            printf("%s\n", ANSI_RESET);

            i = table_end;
            state.line_start = 1;
            state.col = 0;
            continue;
        }

        /* Check for bullet points at line start - MUST be before bold/italic checks */
        /* Handle indentation for nested lists */
        if (state.line_start && (text[i] == '-' || text[i] == '*' || text[i] == ' ')) {
            int indent = 0;
            int bullet_pos = i;

            /* Count leading spaces */
            while (bullet_pos < len && text[bullet_pos] == ' ') {
                indent++;
                bullet_pos++;
            }

            /* Check for bullet after spaces */
            if (bullet_pos < len && (text[bullet_pos] == '-' || text[bullet_pos] == '*') &&
                bullet_pos + 1 < len && text[bullet_pos + 1] == ' ') {
                /* Print indentation */
                int indent_level = indent / 2;
                for (int j = 0; j < indent_level + 1; j++) {
                    printf("  ");
                }
                printf("%s*%s ", ANSI_BOLD, ANSI_RESET);
                i = bullet_pos + 2;
                state.line_start = 0;
                continue;
            }

            /* Not a nested list, check for regular bullet at start */
            if (i == bullet_pos && (text[i] == '-' || text[i] == '*') &&
                i + 1 < len && text[i+1] == ' ') {
                printf("  %s*%s ", ANSI_BOLD, ANSI_RESET);
                i += 2;
                state.line_start = 0;
                continue;
            }
        }

        /* Check for bold (**) */
        if (i + 1 < len && text[i] == '*' && text[i+1] == '*') {
            state.in_bold = !state.in_bold;
            if (state.in_bold) {
                printf("%s", ANSI_BOLD);
            } else {
                printf("%s", ANSI_RESET);
                /* Restore other active formatting */
                if (state.in_italic) printf("%s", ANSI_ITALIC);
                if (state.in_inline_code) printf("%s", ANSI_CYAN);
            }
            i += 2;
            continue;
        }

        /* Check for italic (*) - single asterisk not followed by another */
        if (text[i] == '*' && (i + 1 >= len || text[i+1] != '*')) {
            state.in_italic = !state.in_italic;
            if (state.in_italic) {
                printf("%s", ANSI_ITALIC);
            } else {
                printf("%s", ANSI_RESET);
                /* Restore other active formatting */
                if (state.in_bold) printf("%s", ANSI_BOLD);
                if (state.in_inline_code) printf("%s", ANSI_CYAN);
            }
            i++;
            continue;
        }

        /* Check for numbered lists at line start */
        if (state.line_start && text[i] >= '1' && text[i] <= '9') {
            int num_start = i;
            while (i < len && text[i] >= '0' && text[i] <= '9') i++;
            if (i < len && text[i] == '.' && i + 1 < len && text[i+1] == ' ') {
                printf("  ");
                /* Print number */
                while (num_start < i) {
                    putchar(text[num_start++]);
                }
                printf(". ");
                i += 2; /* Skip ". " */
                state.line_start = 0;
                continue;
            }
            /* Not a list, restore position */
            i = num_start;
        }

        /* Regular character */
        if (text[i] == '\n') {
            /* Double newline = paragraph break */
            if (i + 1 < len && text[i+1] == '\n') {
                putchar('\n');
                putchar('\n');
                i += 2;
                state.col = 0;
                state.line_start = 1;
                continue;
            }
            /* Single newline - could be paragraph continuation or line break */
            putchar('\n');
            state.col = 0;
            state.line_start = 1;
            i++;
            continue;
        }

        /* Word wrapping */
        if (state.col >= state.width - 1 && text[i] != ' ') {
            putchar('\n');
            state.col = 0;
        }

        md_putchar(&state, text[i]);
        i++;
    }

    /* Reset any lingering formatting */
    printf("%s", ANSI_RESET);
    if (state.col > 0) putchar('\n');
    fflush(stdout);
}
