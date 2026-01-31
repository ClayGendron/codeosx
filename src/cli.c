/*
 * cli.c - Command-line interface for CodeOSX
 *
 * Provides interactive REPL and command processing
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "cli.h"
#include "agent.h"
#include "session.h"
#include "http_client.h"
#include "cJSON.h"
#include "terminal.h"
#include "ui/ui_caps.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <ctype.h>
#include "syntax.h"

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

/* Global spinner instance using new UI library */
static ui_spinner_t g_spinner;
static int g_spinner_initialized = 0;
static int current_action = 0;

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
    " / /   / __ \\/ __  / _ \\/ / / /\\__ \\|   /",
    "/ /___/ /_/ / /_/ /  __/ /_/ /___/ /   |",
    "\\____/\\____/\\__,_/\\___/\\____//____/_/|_|"
};

/* Simple random number (using current time) */
static int simple_random(int max)
{
    static unsigned int seed = 0;
    if (seed == 0) {
        seed = (unsigned int)time(NULL);
    }
    seed = seed * 1103515245 + 12345;
    return (seed / 65536) % max;
}

/* Get a random scramble character */
static char get_scramble_char(void)
{
    return SCRAMBLE_CHARS[simple_random(sizeof(SCRAMBLE_CHARS) - 1)];
}

/* Render full-screen logo (clears screen, positions at top) */
static void render_full_screen_logo(char display[LOGO_HEIGHT][LOGO_WIDTH + 1], int is_final)
{
    int row;

    /* Clear screen and move cursor to top-left */
    terminal_clear_screen();

    printf("\n");  /* Top blank line */
    for (row = 0; row < LOGO_HEIGHT; row++) {
        printf("%s\n", is_final ? LOGO_LINES[row] : display[row]);
    }
    printf("\n");
    printf("CodeOSX v0.1.0-alpha - Claude CLI for Mac OS X\n");
    printf("Type /help for commands, /quit to exit.\n");
    printf("----------------------------------------\n");
    /* One blank line before prompt (prompt added by REPL) */

    fflush(stdout);
}

/* Play the logo reveal animation */
static void play_logo_animation(void)
{
    int frame, row, col;
    char display[LOGO_HEIGHT][LOGO_WIDTH + 1];
    double correct_probability;
    int len;

    /* Hide cursor during animation */
    printf("\033[?25l");

    /* Animation loop */
    for (frame = 0; frame <= LOGO_TOTAL_FRAMES; frame++) {
        /* Calculate probability of showing correct character (0.0 to 1.0) */
        correct_probability = (double)frame / (double)LOGO_TOTAL_FRAMES;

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

        /* Render full-screen frame (clears screen each time) */
        render_full_screen_logo(display, 0);

        /* Wait between frames */
        usleep(LOGO_FRAME_DELAY_MS * 1000);
    }

    /* Final frame with clean logo */
    render_full_screen_logo(display, 1);

    /* Show cursor again */
    printf("\033[?25h");
    fflush(stdout);
}

/*
 * Print banner with logo animation
 */
void cli_print_banner(void)
{
    int row;

    /* Skip animation for dumb terminals */
    if (ui_caps_is_dumb()) {
        printf("\n");
        for (row = 0; row < LOGO_HEIGHT; row++) {
            printf("%s\n", LOGO_LINES[row]);
        }
        printf("\n");
        printf("CodeOSX v0.1.0-alpha - Claude CLI for Mac OS X\n");
        printf("Type /help for commands, /quit to exit.\n");
        printf("----------------------------------------\n");
        return;
    }

    /* Play the animated logo reveal (includes all text) */
    play_logo_animation();
}

/*
 * Process a single command
 */
int cli_process_command(agent_context_t *agent_ctx, const char *command) {
    int result;

    /* Check for quit command */
    if (strcmp(command, "/quit") == 0 || strcmp(command, "/exit") == 0) {
        return 1;
    }

    /* Check for help command */
    if (strcmp(command, "/help") == 0) {
        printf("\nCodeOSX Commands:\n");
        printf("  /help         - Show this help message\n");
        printf("  /quit         - Exit the program\n");
        printf("  /exit         - Exit the program\n");
        printf("  /control auto - Auto-approve all tool operations\n");
        printf("  /control ask  - Prompt for approval (default)\n");
        printf("\nOr type any message to send to Claude.\n\n");
        return 0;
    }

    /* Check for control command */
    if (strncmp(command, "/control ", 9) == 0) {
        const char *mode = command + 9;
        if (strcmp(mode, "auto") == 0) {
            approval_set_mode(&agent_ctx->approval_ctx, APPROVAL_MODE_AUTO);
            printf("\nControl mode: AUTO (all operations auto-approved)\n\n");
        } else if (strcmp(mode, "ask") == 0) {
            approval_set_mode(&agent_ctx->approval_ctx, APPROVAL_MODE_NORMAL);
            printf("\nControl mode: ASK (prompt for approval)\n\n");
        } else {
            printf("\nUnknown control mode. Use: /control auto or /control ask\n\n");
        }
        return 0;
    }

    /* Skip empty commands */
    if (strlen(command) == 0) {
        return 0;
    }

    /* Run agent with user query - reuses existing context, history persists! */
    result = agent_run(agent_ctx, command);

    if (result != 0) {
        fprintf(stderr, "\nError: %s\n", agent_get_error(agent_ctx));
        return -1;
    }

    return 0;
}

/*
 * Run the CLI in interactive mode
 */
int cli_run_interactive(config_t *config, tool_registry_t *registry) {
    agent_context_t agent_ctx;
    char input[4096];
    char session_name[256];
    int session_id;
    int result;
    time_t now;
    struct tm *tm_info;

    /* Initialize agent ONCE for this session */
    if (agent_init(&agent_ctx, config, registry) != 0) {
        fprintf(stderr, "Error: Failed to initialize agent\n");
        return -1;
    }

    /* Create a new session with timestamp */
    now = time(NULL);
    tm_info = localtime(&now);
    snprintf(session_name, sizeof(session_name), "Session %04d-%02d-%02d %02d:%02d",
             tm_info->tm_year + 1900, tm_info->tm_mon + 1, tm_info->tm_mday,
             tm_info->tm_hour, tm_info->tm_min);

    session_id = session_create(session_name);
    if (session_id < 0) {
        session_id = -1;  /* Continue without sessions */
    }

    while (1) {
        /* Prompt with blank line separator - normal while typing */
        printf("\n> ");
        fflush(stdout);

        /* Read input */
        if (!fgets(input, sizeof(input), stdin)) {
            break;
        }

        /* Remove trailing newline */
        input[strcspn(input, "\n")] = '\0';

        /* Redraw user message in dim after send */
        if (strlen(input) > 0) {
            printf("%s%s> %s%s\n", ANSI_UP, ANSI_DIM, input, ANSI_RESET);
            fflush(stdout);
        }

        /* Save user message to session */
        if (session_id >= 0 && strlen(input) > 0) {
            session_save_message(session_id, "user", input);
        }

        /* Process command with persistent context - history accumulates! */
        result = cli_process_command(&agent_ctx, input);
        if (result == 1) {
            /* Exit requested */
            printf("Goodbye!\n");
            break;
        } else if (result < 0) {
            /* Error occurred - context preserved, allow recovery */
            fprintf(stderr, "Command failed, try again\n");
        }

        /* Note: Assistant response would be saved by the agent system */
    }

    /* Cleanup agent ONCE at end of session */
    agent_cleanup(&agent_ctx);

    return 0;
}

/*
 * Start spinner animation
 */
void cli_spinner_start(void)
{
    /* Pick a random action for this session */
    current_action = simple_random(NUM_ACTIONS);

    /* Initialize spinner with LINE type (ASCII compatible) */
    ui_spinner_init(&g_spinner, UI_SPINNER_LINE);
    ui_spinner_set_label(&g_spinner, ACTIONS[current_action]);
    ui_spinner_set_label_position(&g_spinner, 1);  /* Label before spinner */
    ui_spinner_start(&g_spinner);
    g_spinner_initialized = 1;

    /* Print initial state with label then spinner */
    printf("\n  %s %s", g_spinner.label, ui_spinner_get_frame(&g_spinner));
    fflush(stdout);
}

/*
 * Stop spinner animation
 */
void cli_spinner_stop(void)
{
    if (g_spinner_initialized && ui_spinner_is_running(&g_spinner)) {
        ui_spinner_stop(&g_spinner);
        /* Clear the spinner line */
        printf("\r%s\r", ANSI_CLEAR);
        fflush(stdout);
    }
}

/*
 * Update spinner frame (call periodically)
 */
void cli_spinner_tick(void)
{
    if (g_spinner_initialized && ui_spinner_is_running(&g_spinner)) {
        ui_spinner_tick(&g_spinner);
        printf("\r  %s %s", g_spinner.label, ui_spinner_get_frame(&g_spinner));
        fflush(stdout);
    }
}

/*
 * Get terminal width for text wrapping
 */
int cli_get_terminal_width(void) {
    struct winsize w;

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0) {
        return w.ws_col > 0 ? w.ws_col : 80;
    }

    /* Try COLUMNS environment variable */
    {
        char *cols = getenv("COLUMNS");
        if (cols != NULL) {
            int c = atoi(cols);
            if (c > 0) return c;
        }
    }

    return 80; /* Default */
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
    int first_line;     /* First line of output (for AI prefix) */
    int needs_margin;   /* Whether to print margin before next char */
} md_state_t;

/* AI message prefix and continuation margin */
#define AI_PREFIX    "* "
#define AI_MARGIN    "  "

/*
 * Calculate visible width of string (excluding ANSI escape codes)
 */
static int get_visible_width(const char *str) {
    int width = 0;
    int i = 0;
    int len = (int)strlen(str);

    while (i < len) {
        /* Skip ANSI escape sequences */
        if (str[i] == '\033' && i + 1 < len && str[i+1] == '[') {
            /* Find the end of the escape sequence (ends with a letter) */
            i += 2;
            while (i < len && !((str[i] >= 'A' && str[i] <= 'Z') ||
                               (str[i] >= 'a' && str[i] <= 'z'))) {
                i++;
            }
            if (i < len) i++; /* Skip the terminating letter */
        } else {
            /* Regular character */
            width++;
            i++;
        }
    }

    return width;
}

/*
 * Process inline markdown formatting (bold, italic, code) in a string
 * Returns a newly allocated string with ANSI formatting codes
 * Caller must free the returned string
 */
static char* process_inline_markdown(const char *text) {
    char *result;
    int result_size = 0;
    int result_capacity = 256;
    int i, len;
    int in_bold = 0;
    int in_italic = 0;
    int in_code = 0;

    if (text == NULL) return NULL;

    result = (char*)malloc(result_capacity);
    if (!result) return NULL;

    len = (int)strlen(text);
    i = 0;

    while (i < len) {
        /* Ensure we have space for ANSI codes + char */
        if (result_size + 20 >= result_capacity) {
            char *new_result;
            result_capacity *= 2;
            new_result = (char*)realloc(result, result_capacity);
            if (!new_result) {
                free(result);
                return NULL;
            }
            result = new_result;
        }

        /* Check for inline code (`) */
        if (text[i] == '`') {
            in_code = !in_code;
            if (in_code) {
                strcpy(result + result_size, ANSI_CYAN);
                result_size += strlen(ANSI_CYAN);
            } else {
                strcpy(result + result_size, ANSI_RESET);
                result_size += strlen(ANSI_RESET);
            }
            i++;
            continue;
        }

        /* Inside code - print verbatim */
        if (in_code) {
            result[result_size++] = text[i++];
            continue;
        }

        /* Check for bold (**) */
        if (i + 1 < len && text[i] == '*' && text[i+1] == '*') {
            in_bold = !in_bold;
            if (in_bold) {
                strcpy(result + result_size, ANSI_BOLD);
                result_size += strlen(ANSI_BOLD);
            } else {
                strcpy(result + result_size, ANSI_RESET);
                result_size += strlen(ANSI_RESET);
                /* Restore other formatting */
                if (in_italic) {
                    strcpy(result + result_size, ANSI_ITALIC);
                    result_size += strlen(ANSI_ITALIC);
                }
            }
            i += 2;
            continue;
        }

        /* Check for italic (*) */
        if (text[i] == '*' && (i + 1 >= len || text[i+1] != '*')) {
            in_italic = !in_italic;
            if (in_italic) {
                strcpy(result + result_size, ANSI_ITALIC);
                result_size += strlen(ANSI_ITALIC);
            } else {
                strcpy(result + result_size, ANSI_RESET);
                result_size += strlen(ANSI_RESET);
                /* Restore other formatting */
                if (in_bold) {
                    strcpy(result + result_size, ANSI_BOLD);
                    result_size += strlen(ANSI_BOLD);
                }
            }
            i++;
            continue;
        }

        /* Regular character */
        result[result_size++] = text[i++];
    }

    result[result_size] = '\0';
    return result;
}

/* Print margin/prefix if needed at start of line */
static void md_ensure_margin(md_state_t *state) {
    if (state->needs_margin) {
        if (state->first_line) {
            printf("%s", AI_PREFIX);
            state->first_line = 0;
        } else {
            printf("%s", AI_MARGIN);
        }
        state->needs_margin = 0;
        state->col = 2;  /* Margin is 2 chars wide */
    }
}

/* Print multi-line content with margins (for code blocks, etc.) */
static void md_print_with_margin(md_state_t *state, const char *content) {
    const char *p = content;

    while (*p) {
        if (*p == '\n') {
            putchar('\n');
            state->needs_margin = 1;
            state->line_start = 1;
            state->col = 0;
        } else {
            md_ensure_margin(state);
            putchar(*p);
            state->col++;
            state->line_start = 0;
        }
        p++;
    }
}

static void md_putchar(md_state_t *state, char c) {
    if (c == '\n') {
        putchar('\n');
        state->col = 0;
        state->line_start = 1;
        state->needs_margin = 1;
    } else {
        md_ensure_margin(state);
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
    state.first_line = 1;
    state.needs_margin = 1;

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
                    printf("%s", ANSI_DIM);
                    if (highlighted != NULL) {
                        md_print_with_margin(&state, highlighted);
                        free(highlighted);
                    } else {
                        /* Fallback to dim text if no highlighting */
                        md_print_with_margin(&state, code_content);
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
            state.needs_margin = 1;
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
            md_ensure_margin(&state);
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
            state.needs_margin = 1;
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
            state.needs_margin = 1;
            continue;
        }

        /* Check for blockquote at line start */
        if (state.line_start && text[i] == '>' && i + 1 < len && text[i+1] == ' ') {
            md_ensure_margin(&state);
            printf("%s|%s ", ANSI_DIM, ANSI_RESET);
            i += 2;
            state.line_start = 0;
            state.col += 2;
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
            int ti, is_sep, col, cell_start, ci;
            int cell_len, cs, ce, k;
            char ch;
            int tc, tw, tr, tp;
            int this_cell_len, padding;

            memset(cells, 0, sizeof(cells));

            /* First pass: parse table and find column widths */
            ti = i;
            while (ti < len && num_rows < MAX_TABLE_ROWS) {
                /* Check if this line starts with | */
                if (text[ti] != '|') break;

                is_sep = 1;
                col = 0;
                cell_start = ti + 1;
                ci = ti + 1;

                /* Parse this row */
                while (ci < len && text[ci] != '\n' && col < MAX_TABLE_COLS) {
                    if (text[ci] == '|') {
                        /* Extract cell content */
                        cell_len = 0;
                        cs = cell_start;
                        /* Skip leading spaces */
                        while (cs < ci && text[cs] == ' ') cs++;
                        /* Find end (skip trailing spaces) */
                        ce = ci - 1;
                        while (ce > cs && text[ce] == ' ') ce--;

                        /* Copy cell content */
                        for (k = cs; k <= ce && cell_len < MAX_CELL_LEN - 1; k++) {
                            ch = text[k];
                            cells[num_rows][col][cell_len++] = ch;
                            if (ch != '-' && ch != ':' && ch != ' ') is_sep = 0;
                        }
                        cells[num_rows][col][cell_len] = '\0';

                        /* Track max width - use visible width for formatted cells */
                        {
                            int visible_width;
                            char *formatted = process_inline_markdown(cells[num_rows][col]);
                            if (formatted) {
                                visible_width = get_visible_width(formatted);
                                free(formatted);
                            } else {
                                visible_width = cell_len;
                            }
                            if (visible_width > col_widths[col]) {
                                col_widths[col] = visible_width;
                            }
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
            for (tc = 0; tc < num_cols; tc++) {
                if (col_widths[tc] < 3) col_widths[tc] = 3;
            }

            /* Render table with box drawing */
            /* Top border */
            md_ensure_margin(&state);
            printf("%s", ANSI_DIM);
            putchar('+');
            for (tc = 0; tc < num_cols; tc++) {
                for (tw = 0; tw < col_widths[tc] + 2; tw++) putchar('-');
                putchar('+');
            }
            printf("%s\n", ANSI_RESET);
            state.needs_margin = 1;

            /* Rows */
            for (tr = 0; tr < num_rows; tr++) {
                if (row_is_sep[tr]) {
                    /* Separator row */
                    md_ensure_margin(&state);
                    printf("%s", ANSI_DIM);
                    putchar('+');
                    for (tc = 0; tc < num_cols; tc++) {
                        for (tw = 0; tw < col_widths[tc] + 2; tw++) putchar('-');
                        putchar('+');
                    }
                    printf("%s\n", ANSI_RESET);
                    state.needs_margin = 1;
                } else {
                    /* Data row */
                    md_ensure_margin(&state);
                    printf("%s|%s", ANSI_DIM, ANSI_RESET);
                    for (tc = 0; tc < num_cols; tc++) {
                        char *formatted = process_inline_markdown(cells[tr][tc]);
                        if (formatted) {
                            int visible_width = get_visible_width(formatted);
                            padding = col_widths[tc] - visible_width;
                            putchar(' ');
                            printf("%s", formatted);
                            for (tp = 0; tp < padding + 1; tp++) putchar(' ');
                            printf("%s", ANSI_RESET); /* Reset any formatting from cell */
                            free(formatted);
                        } else {
                            this_cell_len = (int)strlen(cells[tr][tc]);
                            padding = col_widths[tc] - this_cell_len;
                            putchar(' ');
                            printf("%s", cells[tr][tc]);
                            for (tp = 0; tp < padding + 1; tp++) putchar(' ');
                        }
                        printf("%s|%s", ANSI_DIM, ANSI_RESET);
                    }
                    putchar('\n');
                    state.needs_margin = 1;
                }
            }

            /* Bottom border */
            md_ensure_margin(&state);
            printf("%s", ANSI_DIM);
            putchar('+');
            for (tc = 0; tc < num_cols; tc++) {
                for (tw = 0; tw < col_widths[tc] + 2; tw++) putchar('-');
                putchar('+');
            }
            printf("%s\n", ANSI_RESET);

            i = table_end;
            state.line_start = 1;
            state.col = 0;
            state.needs_margin = 1;
            continue;
        }

        /* Check for bullet points at line start - MUST be before bold/italic checks */
        /* Handle indentation for nested lists */
        if (state.line_start && (text[i] == '-' || text[i] == '*' || text[i] == ' ')) {
            int indent = 0;
            int bullet_pos = i;
            int indent_level;
            int j;

            /* Count leading spaces */
            while (bullet_pos < len && text[bullet_pos] == ' ') {
                indent++;
                bullet_pos++;
            }

            /* Check for bullet after spaces */
            if (bullet_pos < len && (text[bullet_pos] == '-' || text[bullet_pos] == '*') &&
                bullet_pos + 1 < len && text[bullet_pos + 1] == ' ') {
                /* Print margin then indentation */
                md_ensure_margin(&state);
                indent_level = indent / 2;
                for (j = 0; j < indent_level + 1; j++) {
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
                md_ensure_margin(&state);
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
                md_ensure_margin(&state);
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
                state.needs_margin = 1;
                continue;
            }
            /* Single newline - could be paragraph continuation or line break */
            putchar('\n');
            state.col = 0;
            state.line_start = 1;
            state.needs_margin = 1;
            i++;
            continue;
        }

        /* Word wrapping */
        if (state.col >= state.width - 1 && text[i] != ' ') {
            putchar('\n');
            state.col = 0;
            state.needs_margin = 1;
        }

        md_putchar(&state, text[i]);
        i++;
    }

    /* Reset any lingering formatting */
    printf("%s", ANSI_RESET);
    if (state.col > 0) putchar('\n');
    fflush(stdout);
}
