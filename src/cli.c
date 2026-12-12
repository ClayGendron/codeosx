/*
 * cli.c - Interactive prompt, one-shot mode, spinner and Markdown output
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "cli.h"
#include "agent.h"
#include "apikey.h"
#include "tool_display.h"
#include "util.h"
#include "syntax.h"
#include "ui/ui_caps.h"
#include "ui/ui_logo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <ctype.h>
#include <sys/ioctl.h>

/* ------------------------------------------------------------------ */
/* Spinner                                                             */
/* ------------------------------------------------------------------ */

static const char *ACTIONS[] = {
    "Consulting Finder", "Asking Sherlock", "Brewing in Aqua", "Beachballing",
    "Spotlighting", "Querying Rosetta", "Indexing", "Thinking Different",
    "Consulting Genie", "Thinking", "Reasoning", "Analyzing", "Pondering"
};
#define NUM_ACTIONS ((int)(sizeof(ACTIONS) / sizeof(ACTIONS[0])))
static const char SPIN_FRAMES[] = "|/-\\";

static int g_spin_on = 0;
static const char *g_spin_label = "";
static double g_spin_t0 = 0;
static double g_spin_last = 0;
static int g_spin_frame = 0;

static void spinner_draw(void)
{
    long secs = (long)((util_now_ms() - g_spin_t0) / 1000.0);
    printf("\r  %s%s %c%s", display_c(C_DIM), g_spin_label,
           SPIN_FRAMES[g_spin_frame & 3], display_c(C_RESET));
    if (secs >= 2) printf(" %s%lds%s", display_c(C_DIM), secs, display_c(C_RESET));
    printf("\033[K");
    fflush(stdout);
}

void cli_spinner_start(const char *label)
{
    if (g_spin_on || !isatty(1) || ui_caps_is_dumb()) return;
    if (label == NULL) {
        label = ACTIONS[(unsigned long)time(NULL) % (unsigned long)NUM_ACTIONS];
    }
    g_spin_label = label;
    g_spin_on = 1;
    g_spin_t0 = g_spin_last = util_now_ms();
    g_spin_frame = 0;
    spinner_draw();
}

void cli_spinner_stop(void)
{
    if (!g_spin_on) return;
    g_spin_on = 0;
    printf("\r\033[K");
    fflush(stdout);
}

void cli_spinner_tick(void)
{
    double now;
    if (!g_spin_on) return;
    now = util_now_ms();
    if (now - g_spin_last < 100.0) return;
    g_spin_last = now;
    g_spin_frame++;
    spinner_draw();
}

/* ------------------------------------------------------------------ */
/* Banner                                                              */
/* ------------------------------------------------------------------ */

void cli_print_banner(void)
{
    ui_logo_t logo;

    if (ui_caps_is_dumb() || !isatty(STDOUT_FILENO)) {
        ui_logo_render_static();
        return;
    }
    ui_logo_init(&logo);
    ui_logo_start(&logo);
    while (!ui_logo_is_done(&logo) && !util_interrupted()) {
        ui_logo_render(&logo);
        util_sleep_ms(ui_logo_get_delay(&logo));
        ui_logo_tick(&logo);
    }
    ui_logo_finish(&logo);
}

static void print_status_line(const config_t *config)
{
    printf("%scodeosx %s  model %s", display_c(C_DIM), CODEOSX_VERSION, config->model);
    if (config->fallbacks) printf("  (server-side fallback on; CODEOSX_FALLBACKS=0 disables)");
    printf("%s\n", display_c(C_RESET));
    if (config->auto_approve) {
        printf("%sTools run without asking (--yes).%s\n", display_c(C_YELLOW),
               display_c(C_RESET));
    }
    printf("%sType /help for commands. Ctrl-C interrupts; Ctrl-D exits.%s\n",
           display_c(C_DIM), display_c(C_RESET));
}

/* ------------------------------------------------------------------ */
/* Input                                                               */
/* ------------------------------------------------------------------ */

#define READ_OK    0
#define READ_EOF   1
#define READ_INTR  2

/*
 * Read one logical line of any length. A trailing backslash continues the
 * input on the next line (for multi-line messages). Returns READ_*.
 */
static int read_input(strbuf_t *out)
{
    char chunk[1024];

    strbuf_init(out);
    for (;;) {
        size_t n;
        if (fgets(chunk, sizeof(chunk), stdin) == NULL) {
            int intr = util_interrupted();
            clearerr(stdin);
            if (intr) return READ_INTR;
            return out->len > 0 ? READ_OK : READ_EOF;
        }
        n = strlen(chunk);
        if (n > 0 && chunk[n - 1] == '\n') {
            chunk[--n] = '\0';
            if (n > 0 && chunk[n - 1] == '\\') {
                strbuf_append(out, chunk, n - 1);
                strbuf_appends(out, "\n");
                printf(". ");
                fflush(stdout);
                continue;
            }
            strbuf_append(out, chunk, n);
            return READ_OK;
        }
        strbuf_append(out, chunk, n);
    }
}

static void print_help(void)
{
    printf("\nCommands:\n"
           "  /help        Show this help\n"
           "  /clear       Start a new conversation\n"
           "  /auto on     Run tools without asking (off: ask again)\n"
           "  /usage       Tokens used so far\n"
           "  /quit        Exit (or Ctrl-D)\n"
           "\nEnd a line with \\ to continue the message on the next line.\n"
           "Ctrl-C interrupts the model or a running command.\n");
}

/* Returns 1 to exit, 0 otherwise. */
static int handle_command(agent_t *ag, const char *cmd)
{
    if (strcmp(cmd, "/quit") == 0 || strcmp(cmd, "/exit") == 0) {
        return 1;
    } else if (strcmp(cmd, "/help") == 0) {
        print_help();
    } else if (strcmp(cmd, "/clear") == 0) {
        agent_reset(ag);
        printf("Conversation cleared.\n");
    } else if (strcmp(cmd, "/auto on") == 0 || strcmp(cmd, "/control auto") == 0) {
        approval_set_auto(&ag->approval, 1);
        printf("Tools now run without asking.\n");
    } else if (strcmp(cmd, "/auto off") == 0 || strcmp(cmd, "/control ask") == 0) {
        approval_set_auto(&ag->approval, 0);
        approval_reset(&ag->approval);
        printf("Tools that change things will ask first.\n");
    } else if (strcmp(cmd, "/usage") == 0) {
        printf("Tokens: %ld in (%ld from cache), %ld out\n",
               ag->usage_in, ag->usage_cache_read, ag->usage_out);
    } else {
        printf("Unknown command. Type /help.\n");
    }
    return 0;
}

static void report(agent_t *ag, int rc)
{
    if (rc == AGENT_INTERRUPTED) {
        printf("\n%s[interrupted]%s\n", display_c(C_YELLOW), display_c(C_RESET));
    } else if (rc != AGENT_OK) {
        fprintf(stderr, "\n%sError:%s %s\n", display_c(C_RED), display_c(C_RESET),
                agent_error(ag));
        if (strstr(agent_error(ag), "API error 401") != NULL
            && ag->config->api_key_source >= KEY_FROM_SAVED) {
            fprintf(stderr, "The saved API key was rejected. Run codeosx --logout, then "
                            "start codeosx again to enter a new one.\n");
        }
    }
}

int cli_run_interactive(config_t *config, tool_registry_t *registry)
{
    agent_t ag;
    strbuf_t line;
    int r;
    int ctrl_c = 0;

    if (agent_init(&ag, config, registry) != 0) {
        fprintf(stderr, "Error: out of memory\n");
        return 1;
    }
    cli_print_banner();
    util_clear_interrupt();
    if (apikey_resolve(config, 1) != 0) {
        agent_cleanup(&ag);
        return 1;
    }
    print_status_line(config);

    for (;;) {
        printf("\n%s>%s ", display_c(C_BOLD), display_c(C_RESET));
        fflush(stdout);
        r = read_input(&line);
        if (r == READ_EOF) {
            strbuf_free(&line);
            printf("\n");
            break;
        }
        if (r == READ_INTR) {
            strbuf_free(&line);
            util_clear_interrupt();
            if (ctrl_c) {
                printf("\n");
                break;
            }
            ctrl_c = 1;
            printf("\n%s(Ctrl-C again or /quit to exit)%s", display_c(C_DIM),
                   display_c(C_RESET));
            continue;
        }
        ctrl_c = 0;
        if (line.oom) {
            strbuf_free(&line);
            fprintf(stderr, "Error: out of memory\n");
            continue;
        }
        if (line.len == 0) {
            strbuf_free(&line);
            continue;
        }
        if (line.data[0] == '/') {
            int quit = handle_command(&ag, line.data);
            strbuf_free(&line);
            if (quit) break;
            continue;
        }
        report(&ag, agent_run(&ag, line.data));
        strbuf_free(&line);
        util_clear_interrupt();
    }
    agent_cleanup(&ag);
    return 0;
}

int cli_run_once(config_t *config, tool_registry_t *registry, const char *prompt)
{
    agent_t ag;
    int rc;

    if (apikey_resolve(config, 1) != 0) {
        return 1;
    }
    if (agent_init(&ag, config, registry) != 0) {
        fprintf(stderr, "Error: out of memory\n");
        return 1;
    }
    rc = agent_run(&ag, prompt);
    report(&ag, rc);
    agent_cleanup(&ag);
    return rc == AGENT_OK ? 0 : (rc == AGENT_INTERRUPTED ? 130 : 1);
}

/* ------------------------------------------------------------------ */
/* Markdown                                                            */
/* ------------------------------------------------------------------ */

int cli_get_terminal_width(void)
{
    struct winsize w;
    const char *cols;

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0 && w.ws_col > 0) {
        return w.ws_col;
    }
    cols = getenv("COLUMNS");
    if (cols != NULL && atoi(cols) > 0) return atoi(cols);
    return 80;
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

static void md_render(const char *text);

/*
 * Model text can echo escape sequences from files it read; strip control
 * characters before they reach the terminal. Without a colour terminal,
 * print the text as-is (it is Markdown already).
 */
void cli_print_markdown(const char *text)
{
    char *clean;
    size_t i, j;

    if (text == NULL) return;
    if (!display_use_color()) {
        display_safe(text, 0);
        printf("\n");
        fflush(stdout);
        return;
    }
    clean = (char *)malloc(strlen(text) + 1);
    if (clean == NULL) return;
    for (i = j = 0; text[i] != '\0'; i++) {
        unsigned char c = (unsigned char)text[i];
        if ((c >= 0x20 && c != 0x7f) || c == '\n' || c == '\t') clean[j++] = (char)c;
    }
    clean[j] = '\0';
    md_render(clean);
    free(clean);
}

static void md_init(md_state_t *st)
{
    memset(st, 0, sizeof(*st));
    st->width = cli_get_terminal_width();
    st->line_start = 1;
    st->first_line = 1;
    st->needs_margin = 1;
}

/* End a rendered text: reset formatting, finish the line. */
static void md_finish(md_state_t *st)
{
    printf("%s", ANSI_RESET);
    if (st->col > 0) putchar('\n');
    fflush(stdout);
}

/*
 * Render text, continuing from *st. Callers that render a text in pieces
 * must cut it where no construct spans the cut (see the stream below).
 */
static void md_render_part(md_state_t *st, const char *text, int len)
{
    int i;
    int header_level;

    i = 0;

    while (i < len) {
        /* Check for code block (```) - must be at line start */
        if (st->line_start && i + 2 < len && text[i] == '`' && text[i+1] == '`' && text[i+2] == '`') {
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
            st->code_lang = syntax_detect_language(lang_buf);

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
                    highlighted = syntax_highlight(code_content, st->code_lang);
                    printf("%s", ANSI_DIM);
                    if (highlighted != NULL) {
                        md_print_with_margin(st, highlighted);
                        free(highlighted);
                    } else {
                        /* Fallback to dim text if no highlighting */
                        md_print_with_margin(st, code_content);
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

            st->col = 0;
            st->line_start = 1;
            st->needs_margin = 1;
            continue;
        }

        /* Check for inline code (`) - but not triple backtick */
        if (text[i] == '`' && !(i + 2 < len && text[i+1] == '`' && text[i+2] == '`')) {
            st->in_inline_code = !st->in_inline_code;
            if (st->in_inline_code) {
                printf("%s", ANSI_CYAN);
            } else {
                printf("%s", ANSI_RESET);
            }
            st->line_start = 0;
            i++;
            continue;
        }

        /* Inside inline code - print verbatim */
        if (st->in_inline_code) {
            md_putchar(st, text[i]);
            i++;
            continue;
        }

        /* Check for headers at line start */
        if (st->line_start && text[i] == '#') {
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
            md_ensure_margin(st);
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
            st->col = 0;
            st->line_start = 1;
            st->needs_margin = 1;
            if (i < len) i++; /* Skip newline */
            continue;
        }

        /* Check for horizontal rule (--- or *** or ___) at line start - skip it */
        if (st->line_start && i + 2 < len &&
            ((text[i] == '-' && text[i+1] == '-' && text[i+2] == '-') ||
             (text[i] == '*' && text[i+1] == '*' && text[i+2] == '*') ||
             (text[i] == '_' && text[i+1] == '_' && text[i+2] == '_'))) {
            /* Skip the entire line */
            while (i < len && text[i] != '\n') i++;
            if (i < len) i++; /* Skip newline */
            st->line_start = 1;
            st->col = 0;
            st->needs_margin = 1;
            continue;
        }

        /* Check for blockquote at line start */
        if (st->line_start && text[i] == '>' && i + 1 < len && text[i+1] == ' ') {
            md_ensure_margin(st);
            printf("%s|%s ", ANSI_DIM, ANSI_RESET);
            i += 2;
            st->line_start = 0;
            st->col += 2;
            continue;
        }

        /* Check for table row (starts with |) */
        if (st->line_start && text[i] == '|') {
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
            md_ensure_margin(st);
            printf("%s", ANSI_DIM);
            putchar('+');
            for (tc = 0; tc < num_cols; tc++) {
                for (tw = 0; tw < col_widths[tc] + 2; tw++) putchar('-');
                putchar('+');
            }
            printf("%s\n", ANSI_RESET);
            st->needs_margin = 1;

            /* Rows */
            for (tr = 0; tr < num_rows; tr++) {
                if (row_is_sep[tr]) {
                    /* Separator row */
                    md_ensure_margin(st);
                    printf("%s", ANSI_DIM);
                    putchar('+');
                    for (tc = 0; tc < num_cols; tc++) {
                        for (tw = 0; tw < col_widths[tc] + 2; tw++) putchar('-');
                        putchar('+');
                    }
                    printf("%s\n", ANSI_RESET);
                    st->needs_margin = 1;
                } else {
                    /* Data row */
                    md_ensure_margin(st);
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
                    st->needs_margin = 1;
                }
            }

            /* Bottom border */
            md_ensure_margin(st);
            printf("%s", ANSI_DIM);
            putchar('+');
            for (tc = 0; tc < num_cols; tc++) {
                for (tw = 0; tw < col_widths[tc] + 2; tw++) putchar('-');
                putchar('+');
            }
            printf("%s\n", ANSI_RESET);

            i = table_end;
            st->line_start = 1;
            st->col = 0;
            st->needs_margin = 1;
            continue;
        }

        /* Check for bullet points at line start - MUST be before bold/italic checks */
        /* Handle indentation for nested lists */
        if (st->line_start && (text[i] == '-' || text[i] == '*' || text[i] == ' ')) {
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
                md_ensure_margin(st);
                indent_level = indent / 2;
                for (j = 0; j < indent_level + 1; j++) {
                    printf("  ");
                }
                printf("%s*%s ", ANSI_BOLD, ANSI_RESET);
                i = bullet_pos + 2;
                st->line_start = 0;
                continue;
            }

            /* Not a nested list, check for regular bullet at start */
            if (i == bullet_pos && (text[i] == '-' || text[i] == '*') &&
                i + 1 < len && text[i+1] == ' ') {
                md_ensure_margin(st);
                printf("  %s*%s ", ANSI_BOLD, ANSI_RESET);
                i += 2;
                st->line_start = 0;
                continue;
            }
        }

        /* Check for bold (**) */
        if (i + 1 < len && text[i] == '*' && text[i+1] == '*') {
            st->in_bold = !st->in_bold;
            if (st->in_bold) {
                printf("%s", ANSI_BOLD);
            } else {
                printf("%s", ANSI_RESET);
                /* Restore other active formatting */
                if (st->in_italic) printf("%s", ANSI_ITALIC);
                if (st->in_inline_code) printf("%s", ANSI_CYAN);
            }
            st->line_start = 0;
            i += 2;
            continue;
        }

        /* Check for italic (*) - single asterisk not followed by another */
        if (text[i] == '*' && (i + 1 >= len || text[i+1] != '*')) {
            st->in_italic = !st->in_italic;
            if (st->in_italic) {
                printf("%s", ANSI_ITALIC);
            } else {
                printf("%s", ANSI_RESET);
                /* Restore other active formatting */
                if (st->in_bold) printf("%s", ANSI_BOLD);
                if (st->in_inline_code) printf("%s", ANSI_CYAN);
            }
            st->line_start = 0;
            i++;
            continue;
        }

        /* Check for numbered lists at line start */
        if (st->line_start && text[i] >= '1' && text[i] <= '9') {
            int num_start = i;
            while (i < len && text[i] >= '0' && text[i] <= '9') i++;
            if (i < len && text[i] == '.' && i + 1 < len && text[i+1] == ' ') {
                md_ensure_margin(st);
                printf("  ");
                /* Print number */
                while (num_start < i) {
                    putchar(text[num_start++]);
                }
                printf(". ");
                i += 2; /* Skip ". " */
                st->line_start = 0;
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
                st->col = 0;
                st->line_start = 1;
                st->needs_margin = 1;
                continue;
            }
            /* Single newline - could be paragraph continuation or line break */
            putchar('\n');
            st->col = 0;
            st->line_start = 1;
            st->needs_margin = 1;
            i++;
            continue;
        }

        /* Word wrapping */
        if (st->col >= st->width - 1 && text[i] != ' ') {
            putchar('\n');
            st->col = 0;
            st->needs_margin = 1;
        }

        md_putchar(st, text[i]);
        i++;
    }

}

static void md_render(const char *text)
{
    md_state_t st;

    md_init(&st);
    md_render_part(&st, text, (int)strlen(text));
    md_finish(&st);
}

/* ------------------------------------------------------------------ */
/* Streaming Markdown                                                  */
/* ------------------------------------------------------------------ */

/*
 * Text arrives in deltas cut anywhere. We render as soon as a piece can be
 * rendered on its own and look the same as in a whole-text render:
 *   - complete lines, except
 *   - a ``` fenced block is held until its closing fence (it is
 *     syntax-highlighted as a whole), and a table (lines starting with '|')
 *     until the first line after it (column widths need every row);
 *   - inside an ordinary line, everything up to the last space, unless the
 *     line starts with a character that may open a construct (#, -, *, 1.,
 *     >, |, `, indentation): those lines wait for their newline.
 * Cutting just after a space is safe: the renderer only looks one character
 * ahead, and never past a space.
 */
static struct {
    md_state_t st;
    strbuf_t pend;          /* received, not yet rendered */
    size_t scan;            /* pend[0..scan) is held (fence or table) */
    int open;
    int color;
    int in_fence;
    int in_table;
    int mid_line;           /* part of the current line is already out */
} g_md;

static void md_stream_render(size_t n)
{
    if (n == 0) return;
    md_render_part(&g_md.st, g_md.pend.data, (int)n);
    g_md.mid_line = g_md.pend.data[n - 1] != '\n';
    memmove(g_md.pend.data, g_md.pend.data + n, g_md.pend.len - n + 1);
    g_md.pend.len -= n;
    g_md.scan = g_md.scan > n ? g_md.scan - n : 0;
}

static int md_is_fence(const char *p, size_t n)
{
    return n >= 3 && p[0] == '`' && p[1] == '`' && p[2] == '`';
}

static void md_stream_pump(void)
{
    char *p;
    char *nl;
    size_t ls;
    size_t k;
    int at_start;

    for (;;) {
        ls = g_md.scan;
        p = g_md.pend.data + ls;
        nl = (char *)memchr(p, '\n', g_md.pend.len - ls);
        if (nl == NULL) break;
        at_start = ls > 0 || !g_md.mid_line;
        g_md.scan = (size_t)(nl - g_md.pend.data) + 1;
        if (g_md.in_fence) {
            if (at_start && md_is_fence(p, (size_t)(nl - p))) {
                g_md.in_fence = 0;
                md_stream_render(g_md.scan);
            }
            continue;
        }
        if (at_start && md_is_fence(p, (size_t)(nl - p))) {
            md_stream_render(ls);
            g_md.in_fence = 1;
            continue;
        }
        if (at_start && *p == '|') {
            g_md.in_table = 1;
            continue;
        }
        g_md.in_table = 0;
        md_stream_render(g_md.scan);
    }
    /* The unfinished last line. */
    if (g_md.in_fence || g_md.in_table || g_md.scan != 0 || g_md.pend.len == 0) {
        return;
    }
    p = g_md.pend.data;
    if (!g_md.mid_line && strchr("#|`>-*_+ \t0123456789", p[0]) != NULL) {
        return;
    }
    for (k = g_md.pend.len; k > 0 && p[k - 1] != ' '; k--) {
    }
    if (k > 0) md_stream_render(k);
}

void cli_md_stream_begin(void)
{
    if (g_md.open) cli_md_stream_end();
    memset(&g_md, 0, sizeof(g_md));
    strbuf_init(&g_md.pend);
    g_md.color = display_use_color();
    g_md.open = 1;
    if (g_md.color) md_init(&g_md.st);
}

void cli_md_stream_feed(const char *text, size_t len)
{
    size_t i;
    unsigned char c;

    if (!g_md.open) cli_md_stream_begin();
    if (!g_md.color) {
        for (i = 0; i < len; i++) {
            c = (unsigned char)text[i];
            if (c == '\n' || c == '\t' || (c >= 0x20 && c != 0x7f)) {
                putchar(c);
            } else {
                putchar('^');
                putchar(c == 0x7f ? '?' : (int)(c + '@'));
            }
        }
        fflush(stdout);
        return;
    }
    /* Same filtering as cli_print_markdown, appended in runs. */
    while (len > 0) {
        for (i = 0; i < len; i++) {
            c = (unsigned char)text[i];
            if (!((c >= 0x20 && c != 0x7f) || c == '\n' || c == '\t')) break;
        }
        strbuf_append(&g_md.pend, text, i);
        if (i < len) i++;           /* drop the control character */
        text += i;
        len -= i;
    }
    md_stream_pump();
    fflush(stdout);
}

void cli_md_stream_end(void)
{
    if (!g_md.open) return;
    if (g_md.color) {
        md_stream_render(g_md.pend.len);
        md_finish(&g_md.st);
    } else {
        printf("\n");
        fflush(stdout);
    }
    strbuf_free(&g_md.pend);
    g_md.open = 0;
}

int cli_md_stream_active(void)
{
    return g_md.open;
}
