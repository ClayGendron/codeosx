/*
 * cli.c - Command-line interface for CodeOSX
 *
 * Provides interactive REPL and command processing
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "cli.h"
#include "agent.h"
#include "http_client.h"
#include "cJSON.h"
#include "terminal.h"
#include "ui/ui_caps.h"
#include "ui/ui_logo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/select.h>   /* fd_set, select() */
#include <sys/types.h>    /* fd_set on some systems */
#include <errno.h>        /* errno, EINTR */
#include <signal.h>       /* sig_atomic_t, signal, raise */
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

/* Track whether TUI mode (alternate screen) is active for signal-safe cleanup */
static volatile sig_atomic_t g_tui_active = 0;

/*
 * Signal-safe terminal restore - uses only write() (async-signal-safe)
 * Called from signal handlers AND atexit. Idempotent.
 */
static void tui_emergency_restore(void)
{
    if (!g_tui_active) return;
    g_tui_active = 0;

    write(STDOUT_FILENO, "\033[r", 3);        /* Reset scroll region */
    write(STDOUT_FILENO, "\033[?25h", 6);     /* Show cursor */
    write(STDOUT_FILENO, "\033[?1049l", 8);   /* Exit alternate screen */
    write(STDOUT_FILENO, "\033[0m", 4);       /* Reset attributes */
}

/*
 * SIGINT/SIGTERM handler: restore terminal, then re-raise for default behavior
 */
static void tui_signal_handler(int sig)
{
    tui_emergency_restore();
    signal(sig, SIG_DFL);
    raise(sig);
}

/* Prompt area border - ASCII for Mac OS X 10.0+ compatibility */
#define PROMPT_BORDER_CHAR  '-'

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

/* Draw the fixed prompt area at the bottom of the screen */
static void draw_prompt_area(void)
{
    int height = terminal_get_height();
    int width = cli_get_terminal_width();
    int i;

    /* Flush before any cursor operations to sync stdio with terminal */
    fflush(stdout);

    /* Save cursor position (where content should continue later) */
    terminal_save_cursor();

    /* Clear all 3 lines of the prompt area first */
    terminal_move_cursor(height - 2, 1);
    terminal_clear_line();
    terminal_move_cursor(height - 1, 1);
    terminal_clear_line();
    terminal_move_cursor(height, 1);
    terminal_clear_line();

    /* Top border */
    terminal_move_cursor(height - 2, 1);
    printf("%s", ANSI_DIM);
    for (i = 0; i < width; i++) {
        putchar(PROMPT_BORDER_CHAR);
    }
    printf("%s", ANSI_RESET);
    fflush(stdout);

    /* Prompt line */
    terminal_move_cursor(height - 1, 1);
    printf("> ");
    fflush(stdout);

    /* Bottom border */
    terminal_move_cursor(height, 1);
    printf("%s", ANSI_DIM);
    for (i = 0; i < width; i++) {
        putchar(PROMPT_BORDER_CHAR);
    }
    printf("%s", ANSI_RESET);
    fflush(stdout);

    /* Position cursor after "> " on prompt line */
    terminal_move_cursor(height - 1, 3);
}

/* Set up scroll region to exclude bottom 3 lines */
static void setup_scroll_region(void)
{
    int height = terminal_get_height();
    terminal_set_scroll_region(1, height - 3);
    /* Position cursor right after logo so content flows from there */
    terminal_move_cursor(UI_LOGO_TOTAL_LINES + 2, 1);
}

/* Terminal resize handler - called from main loop (signal-safe) */
static void on_terminal_resize(int width, int height)
{
    (void)width;

    /* Update cached size first */
    ui_caps_update_size();

    /* Reset scroll region to full screen before making changes */
    terminal_reset_scroll_region();

    /* Clear the old prompt area (may be at wrong position now) */
    /* We clear from line (height-2) to end of screen */
    terminal_move_cursor(height - 2, 1);
    printf("\033[J");  /* Clear from cursor to end of screen */
    fflush(stdout);

    /* Set up new scroll region */
    terminal_set_scroll_region(1, height - 3);

    /* Redraw prompt area at new position */
    draw_prompt_area();
}

/*
 * Enter TUI mode: alt screen, clear, banner, scroll region, prompt
 * Called once at start of interactive session for smart terminals.
 */
static int tui_session_enter(void)
{
    /* Install signal handlers + atexit BEFORE modifying terminal */
    signal(SIGINT, tui_signal_handler);
    signal(SIGTERM, tui_signal_handler);
    atexit(tui_emergency_restore);

    /* Enable alternate screen */
    ui_caps_enable_alternate_screen();
    g_tui_active = 1;

    /* Clear for clean canvas (fallback if alt screen unsupported) */
    terminal_clear_screen();

    /* Print banner on clean canvas */
    cli_print_banner();

    /* Set up resize handling */
    if (terminal_init_resize_pipe() < 0) {
        fprintf(stderr, "Warning: resize pipe init failed, "
                "resize events will be delayed until next input\n");
    }
    terminal_install_resize_handler(on_terminal_resize);

    /* Set up scroll region and draw prompt */
    setup_scroll_region();
    draw_prompt_area();

    return 0;
}

/*
 * Leave TUI mode: reverse of enter, then print goodbye on normal screen.
 * Called once at end of interactive session.
 */
static void tui_session_leave(void)
{
    terminal_reset_scroll_region();
    terminal_show_cursor();
    terminal_remove_resize_handler();
    terminal_cleanup_resize_pipe();
    ui_caps_disable_alternate_screen();
    g_tui_active = 0;
}

/*
 * Print banner with logo animation
 *
 * Uses the ui_logo component which provides an inline viewport
 * that preserves terminal scrollback history.
 */
void cli_print_banner(void)
{
    ui_logo_t logo;

    /* Skip animation for dumb terminals or non-TTY output (pipes, logging) */
    if (ui_caps_is_dumb() || !isatty(STDOUT_FILENO)) {
        ui_logo_render_static();
        return;
    }

    /* Initialize and run animated logo */
    ui_logo_init(&logo);
    terminal_hide_cursor();
    ui_logo_start(&logo);

    while (!ui_logo_is_done(&logo)) {
        ui_logo_render(&logo);
        usleep(ui_logo_get_delay(&logo) * 1000);
        ui_logo_tick(&logo);
    }

    ui_logo_finish(&logo);
    terminal_show_cursor();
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
 * Read a line with resize event handling
 * Returns: 1 on success, 0 on EOF, -1 on error
 */
static int read_input_with_resize(char *buf, int bufsize) {
    fd_set readfds;
    int resize_fd;
    int max_fd;
    int pos;
    char c;
    int n;

    pos = 0;
    resize_fd = terminal_get_resize_fd();

    /* Correct max_fd: start with STDIN, then check resize_fd */
    max_fd = STDIN_FILENO;
    if (resize_fd > max_fd) {
        max_fd = resize_fd;
    }

    while (pos < bufsize - 1) {
        FD_ZERO(&readfds);
        FD_SET(STDIN_FILENO, &readfds);
        if (resize_fd >= 0) {
            FD_SET(resize_fd, &readfds);
        }

        if (select(max_fd + 1, &readfds, NULL, NULL, NULL) < 0) {
            if (errno == EINTR) {
                /* Fallback: check flag on EINTR (pipe may not exist) */
                if (terminal_resize_pending()) {
                    terminal_handle_resize();
                }
                continue;
            }
            return -1;
        }

        /* Handle resize event - primary path when pipe exists */
        if (resize_fd >= 0 && FD_ISSET(resize_fd, &readfds)) {
            terminal_handle_resize();
            /* Continue waiting for input */
            continue;
        }

        /* Handle stdin input */
        if (FD_ISSET(STDIN_FILENO, &readfds)) {
            n = read(STDIN_FILENO, &c, 1);
            if (n < 0) {
                if (errno == EINTR) continue;
                return -1;
            }
            if (n == 0) {
                buf[pos] = '\0';
                return 0; /* EOF */
            }
            if (c == '\n' || c == '\r') {
                buf[pos] = '\0';
                return 1;
            }
            buf[pos++] = c;
        }
    }

    buf[pos] = '\0';
    return 1;
}

/*
 * Run the CLI in interactive mode
 */
int cli_run_interactive(config_t *config, tool_registry_t *registry) {
    agent_context_t agent_ctx;
    char input[4096];
    int result;
    int input_result;

    /* Initialize agent ONCE for this session */
    if (agent_init(&agent_ctx, config, registry) != 0) {
        fprintf(stderr, "Error: Failed to initialize agent\n");
        return -1;
    }

    /* Enter TUI mode (or use simple prompt for dumb terminals) */
    if (!ui_caps_is_dumb()) {
        tui_session_enter();
    } else {
        cli_print_banner();
    }

    while (1) {
        /* For dumb terminals, use simple prompt */
        if (ui_caps_is_dumb()) {
            printf("\n> ");
            fflush(stdout);
        }

        /* Read input - cursor is already positioned after "> " */
        if (ui_caps_is_dumb()) {
            if (!fgets(input, sizeof(input), stdin)) {
                break;
            }
            /* Remove trailing newline */
            input[strcspn(input, "\n")] = '\0';
        } else {
            input_result = read_input_with_resize(input, sizeof(input));
            if (input_result <= 0) {
                break;
            }
        }

        if (!ui_caps_is_dumb()) {
            /* Clear the typed text from prompt area */
            {
                int height = terminal_get_height();
                terminal_move_cursor(height - 1, 1);
                printf("> \033[K");  /* Redraw prompt and clear to end of line */
                fflush(stdout);
            }

            /* Restore cursor to where content should continue */
            terminal_restore_cursor();
        }

        /* Print user message to conversation history (if not empty) */
        if (strlen(input) > 0) {
            printf("\n%s> %s%s\n", ANSI_DIM, input, ANSI_RESET);
            fflush(stdout);
        }

        /* Process command with persistent context - history accumulates! */
        result = cli_process_command(&agent_ctx, input);
        if (result == 1) {
            break;
        } else if (result < 0) {
            /* Error occurred - context preserved, allow recovery */
            fprintf(stderr, "Command failed, try again\n");
        }

        /* Redraw prompt area and reposition cursor (skip for dumb terminals) */
        if (!ui_caps_is_dumb()) {
            draw_prompt_area();
        }

        /* Note: Assistant response would be saved by the agent system */
    }

    /* Leave TUI mode */
    if (!ui_caps_is_dumb()) {
        tui_session_leave();
    }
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

    /* Hide cursor during spinner animation */
    terminal_hide_cursor();

    /* Print initial state with label then spinner */
    printf("\n  %s %s\n", g_spinner.label, ui_spinner_get_frame(&g_spinner));
    fflush(stdout);
}

/*
 * Stop spinner animation
 */
void cli_spinner_stop(void)
{
    if (g_spinner_initialized && ui_spinner_is_running(&g_spinner)) {
        ui_spinner_stop(&g_spinner);
        /* Move up to spinner line, clear it, stay there for output */
        printf("\033[A\r\033[K");
        fflush(stdout);

        /* Show cursor again */
        terminal_show_cursor();
    }
}

/*
 * Update spinner frame (call periodically)
 */
void cli_spinner_tick(void)
{
    if (g_spinner_initialized && ui_spinner_is_running(&g_spinner)) {
        ui_spinner_tick(&g_spinner);
        /* Move up one line, update spinner, move back down */
        printf("\033[A\r  %s %s\n", g_spinner.label, ui_spinner_get_frame(&g_spinner));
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
