/*
 * ask_user_ui.c - Rich interactive UI for ask_user tool
 *
 * Implements Claude Code-style question interface (inline, non-invasive)
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ask_user_ui.h"
#include "../term.h"
#include "../cJSON.h"
#include "../util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MIN(a,b) ((a) < (b) ? (a) : (b))
#define MAX(a,b) ((a) > (b) ? (a) : (b))

static int g_debug_enabled = 0;

/* Debug output functions (C89 compliant - no variadic macros) */
static void debug_log(const char *msg) {
    if (g_debug_enabled) fprintf(stderr, "%s", msg);
}

static void debug_log_int(const char *msg, int val) {
    if (g_debug_enabled) fprintf(stderr, msg, val);
}

static void debug_log_int2(const char *msg, int val1, int val2) {
    if (g_debug_enabled) fprintf(stderr, msg, val1, val2);
}

static void debug_log_int3(const char *msg, int val1, int val2, int val3) {
    if (g_debug_enabled) fprintf(stderr, msg, val1, val2, val3);
}

/* Append ", " + text to a fixed buffer without overflowing it. */
static void join_append(char *buf, size_t size, int *first, const char *text) {
    size_t used;
    used = strlen(buf);
    if (!*first && used + 2 < size) {
        memcpy(buf + used, ", ", 3);
        used += 2;
    }
    if (used < size - 1) {
        strncpy(buf + used, text, size - 1 - used);
        buf[size - 1] = '\0';
    }
    *first = 0;
}

/* Forward declarations */
static int parse_option(cJSON *option_json, option_t *opt);
static void render_question_inline(ui_state_t *state);
static void render_confirmation(ui_state_t *state);
static int count_confirmation_lines(ui_state_t *state);
static void clear_ui_lines(int num_lines);

/*
 * Enable or disable debug output
 */
void ask_user_ui_set_debug(int debug) {
    g_debug_enabled = debug;
}

/*
 * Parse a single option from JSON
 */
static int parse_option(cJSON *option_json, option_t *opt) {
    cJSON *label;
    cJSON *description;

    if (!option_json || !opt) return -1;

    label = cJSON_GetObjectItem(option_json, "label");
    if (!label || !cJSON_IsString(label)) return -1;

    opt->label = strdup(label->valuestring);
    if (!opt->label) return -1;

    description = cJSON_GetObjectItem(option_json, "description");
    if (description && cJSON_IsString(description)) {
        opt->description = strdup(description->valuestring);
    } else {
        opt->description = NULL;
    }

    opt->selected = 0;
    return 0;
}

/*
 * Parse questions from JSON input
 */
int parse_questions(const cJSON *root, ui_state_t *state) {
    cJSON *questions_array;
    cJSON *question_obj;
    cJSON *question_text;
    cJSON *header;
    cJSON *multiSelect;
    cJSON *options_array;
    cJSON *option_json;
    int q_idx;
    int opt_idx;
    question_t *q;

    if (!root || !state) return -1;

    memset(state, 0, sizeof(ui_state_t));

    questions_array = cJSON_GetObjectItem(root, "questions");
    if (!cJSON_IsArray(questions_array)) return -1;

    state->num_questions = 0;
    q_idx = 0;

    cJSON_ArrayForEach(question_obj, questions_array) {
        if (q_idx >= MAX_QUESTIONS) break;

        q = &state->questions[q_idx];

        /* Parse question text */
        question_text = cJSON_GetObjectItem(question_obj, "question");
        if (!question_text || !cJSON_IsString(question_text)) continue;
        q->question = strdup(question_text->valuestring);

        /* Parse header */
        header = cJSON_GetObjectItem(question_obj, "header");
        if (header && cJSON_IsString(header)) {
            q->header = strdup(header->valuestring);
        }

        /* Parse multiSelect */
        multiSelect = cJSON_GetObjectItem(question_obj, "multiSelect");
        q->multiSelect = (multiSelect && cJSON_IsBool(multiSelect) && cJSON_IsTrue(multiSelect));

        /* Parse options */
        options_array = cJSON_GetObjectItem(question_obj, "options");
        if (!cJSON_IsArray(options_array)) {
            free(q->question);
            if (q->header) free(q->header);
            continue;
        }

        q->num_options = 0;
        opt_idx = 0;

        cJSON_ArrayForEach(option_json, options_array) {
            if (opt_idx >= MAX_OPTIONS - 1) break;

            if (parse_option(option_json, &q->options[opt_idx]) == 0) {
                opt_idx++;
            }
        }

        q->num_options = opt_idx;

        /* Add "Type something" option */
        q->options[opt_idx].label = strdup("Type something");
        q->options[opt_idx].description = NULL;
        q->options[opt_idx].selected = 0;
        q->num_options++;
        q->has_custom_option = 1;

        q->current_selection = 0;
        q->answer = NULL;
        q->custom_answer = NULL;

        q_idx++;
        state->num_questions++;
    }

    return (state->num_questions > 0) ? 0 : -1;
}

/*
 * Clear N lines upward (for re-rendering)
 * Strategy: Move up N lines, then clear each line going down
 */
static void clear_ui_lines(int num_lines) {
    int i;
    debug_log_int("[DEBUG] Clearing %d lines (starting clear)\n", num_lines);

    /* Move up to the top of what we want to clear */
    for (i = 0; i < num_lines; i++) {
        printf("\033[A");  /* Move up one line */
    }
    debug_log_int("[DEBUG] Moved up %d lines\n", num_lines);

    /* Now clear each line, moving down as we go */
    for (i = 0; i < num_lines; i++) {
        printf("\r\033[2K");   /* Clear entire line */
        if (i < num_lines - 1) {
            printf("\n");      /* Move to next line (except on last line) */
        }
    }
    debug_log_int("[DEBUG] Cleared %d lines, cursor at bottom\n", num_lines);

    /* Move back up to the top to start rendering */
    /* We cleared N lines, cursor is at the last cleared line */
    /* Need to move up (N-1) lines to get to the first cleared line */
    for (i = 0; i < num_lines - 1; i++) {
        printf("\033[A");  /* Move up one line */
    }
    printf("\r");  /* Move to column 0 */
    debug_log_int("[DEBUG] Moved back to top (moved up %d lines), ready to render\n", num_lines - 1);

    fflush(stdout);
}

/*
 * Glyphs: Unicode where the terminal can show it (UTF-8 locale, not
 * TERM=dumb), plain ASCII otherwise.
 */
typedef struct {
    const char *cursor;     /* before the highlighted option */
    const char *check;      /* in a ticked [ ] box */
    const char *marker;     /* after the highlighted option */
    const char *answer;     /* before an answer on the review screen */
    const char *updown;
    const char *left;
    const char *sep;
} glyphs_t;

static const glyphs_t GLYPHS_UTF8 = {
    "\xe2\x9d\xaf", "\xe2\x9c\x94", "\xe2\x86\x90", "\xe2\x86\x92",   /* ❯ ✔ ← → */
    "\xe2\x86\x91\xe2\x86\x93", "\xe2\x86\x90", "\xc2\xb7"             /* ↑↓ ← · */
};
static const glyphs_t GLYPHS_ASCII = { ">", "x", "<", "->", "Up/Down", "Left", "-" };

static const glyphs_t *glyphs(void) {
    return term_utf8() ? &GLYPHS_UTF8 : &GLYPHS_ASCII;
}

/*
 * Render question inline (simplified, no full-screen takeover)
 */
static void render_question_inline(ui_state_t *state) {
    question_t *q;
    int i;
    option_t *opt;
    int width;
    int max_desc_len;
    const glyphs_t *g = glyphs();

    q = &state->questions[state->current_question];
    width = term_width();

    /* Reserve space for description indentation and formatting */
    max_desc_len = (width > 70) ? (width - 10) : 60;

    /* Question header with progress */
    printf("\r%s[Question %d/%d", term_c(C_BOLD), state->current_question + 1,
           state->num_questions);
    if (q->header) {
        printf(" - ");
        term_safe(q->header, 0);
    }
    printf("]%s\n", term_c(C_RESET));

    /* Question text */
    printf("\n");
    term_safe(q->question, 0);
    printf("\n\n");

    /* Options */
    for (i = 0; i < q->num_options; i++) {
        opt = &q->options[i];

        /* Cursor (the highlighted line is bold up to the marker) */
        if (i == q->current_selection) {
            printf("\r%s%s ", term_c(C_BOLD), g->cursor);
        } else {
            printf("\r  ");
        }

        /* Checkbox or number */
        if (q->multiSelect) {
            printf("[%s] ", opt->selected ? g->check : " ");
        } else {
            printf("%d. ", i + 1);
        }

        /* Label */
        term_safe(opt->label, 0);

        /* Selection marker */
        if (i == q->current_selection) {
            printf(" %s%s%s", term_c(C_DIM), g->marker, term_c(C_RESET));
        }

        printf("\n");

        /* Description, truncated to fit */
        if (opt->description) {
            int desc_len = (int)strlen(opt->description);
            printf("\r     %s", term_c(C_DIM));
            term_safe(opt->description,
                      desc_len < max_desc_len ? 0 : (size_t)(max_desc_len - 3));
            printf("%s\n", term_c(C_RESET));
        }
    }

    /* Instructions */
    printf("\n\r%s%s: Navigate %s ", term_c(C_DIM), g->updown, g->sep);
    if (q->multiSelect) {
        printf("Enter: Toggle %s Tab: Next question", g->sep);
    } else {
        printf("Enter/Tab: Next question");
    }
    printf(" %s Esc: Cancel%s\n", g->sep, term_c(C_RESET));
    fflush(stdout);
}

/*
 * Render confirmation screen showing all answers
 */
static void render_confirmation(ui_state_t *state) {
    int i;
    int j;
    question_t *q;
    char answer_buffer[4096];
    int first;
    const glyphs_t *g = glyphs();

    /* Header */
    printf("\r%s[Review Your Answers]%s\n\n", term_c(C_BOLD), term_c(C_RESET));

    /* Show each question and its answer */
    for (i = 0; i < state->num_questions; i++) {
        q = &state->questions[i];

        /* Question */
        printf("\r%s%d. ", term_c(C_BOLD), i + 1);
        term_safe(q->question, 0);
        printf("%s\n", term_c(C_RESET));

        /* Answer */
        printf("\r   %s%s%s ", term_c(C_GREEN), g->answer, term_c(C_RESET));

        if (q->multiSelect) {
            /* Build comma-separated list of selected options */
            answer_buffer[0] = '\0';
            first = 1;
            for (j = 0; j < q->num_options; j++) {
                if (q->options[j].selected) {
                    join_append(answer_buffer, sizeof(answer_buffer), &first,
                                q->options[j].label);
                }
            }
            if (answer_buffer[0] == '\0') {
                printf("%s(none selected)%s", term_c(C_DIM), term_c(C_RESET));
            } else {
                term_safe(answer_buffer, 0);
            }
        } else {
            /* Single select or custom answer */
            if (q->answer) {
                term_safe(q->answer, 0);
            } else if (q->custom_answer) {
                term_safe(q->custom_answer, 0);
            } else {
                printf("%s(no answer)%s", term_c(C_DIM), term_c(C_RESET));
            }
        }
        printf("\n\n");
    }

    /* Instructions */
    printf("\r%sEnter: Submit %s %s: Go back and edit %s Esc: Cancel%s\n", term_c(C_DIM),
           g->sep, g->left, g->sep, term_c(C_RESET));
    fflush(stdout);
}

/*
 * Count lines for confirmation screen
 * MUST match render_confirmation() exactly!
 */
static int count_confirmation_lines(ui_state_t *state) {
    int lines;
    int i;

    lines = 0;

    /* Header line + blank line */
    lines += 2;

    /* Each question: question line + answer line + blank line */
    for (i = 0; i < state->num_questions; i++) {
        lines += 3;
    }

    /* Instructions line */
    lines += 1;

    debug_log_int("[DEBUG] count_confirmation_lines: total=%d\n", lines);
    return lines;
}

/*
 * Count lines that will be rendered
 * MUST match render_question_inline() exactly!
 */
static int count_render_lines(ui_state_t *state) {
    question_t *q;
    int lines;
    int i;
    int width;
    int max_desc_len;
    int total;

    q = &state->questions[state->current_question];
    width = term_width();

    /* Use same logic as render function */
    max_desc_len = (width > 70) ? (width - 10) : 60;

    /* Header section: header + blank + question + blank = 4 lines */
    lines = 4;

    /* Options */
    for (i = 0; i < q->num_options; i++) {
        lines++;  /* Option line */
        /* Description line - use same check as render! */
        if (q->options[i].description) {
            lines++;  /* Always count description if it exists (we truncate if needed) */
        }
    }

    /* Blank line + instructions line = 2 lines */
    total = lines + 2;
    debug_log_int3("[DEBUG] count_render_lines: term_width=%d, max_desc_len=%d, total=%d\n",
            width, max_desc_len, total);
    return total;
}

/*
 * Handle custom text input (restores line buffering temporarily)
 */
static int handle_custom_input(question_t *q) {
    char buffer[1024];

    /* Restore normal mode for text input */
    term_raw_off();

    printf("\nEnter your answer: ");
    fflush(stdout);

    if (fgets(buffer, sizeof(buffer), stdin)) {
        buffer[strcspn(buffer, "\n")] = '\0';
        if (strlen(buffer) > 0) {
            q->custom_answer = strdup(buffer);

            /* Re-enable raw mode */
            term_raw_on();
            return 0;
        }
    }

    /* Re-enable raw mode */
    term_raw_on();
    return -1;
}

/*
 * Run interactive UI (inline, non-invasive)
 */
int run_interactive_ui(ui_state_t *state) {
    int key;
    question_t *q;
    int done;
    int lines_rendered;

    if (!state || state->num_questions == 0) return -1;

    /* Enable raw mode */
    if (term_raw_on() != 0) {
        return -1;
    }

    done = 0;
    state->in_review = 0;
    state->current_question = 0;

    /* Initial render - no leading blank, UI manages its own spacing */
    fflush(stdout);
    render_question_inline(state);
    lines_rendered = count_render_lines(state);

    while (!done) {
        key = term_read_key();

        /* Handle confirmation screen separately */
        if (state->in_review) {
            switch (key) {
                case KEY_ENTER:
                case KEY_TAB:
                    /* Submit answers */
                    state->submitted = 1;
                    done = 1;
                    break;

                case KEY_ARROW_LEFT:
                    /* Go back to edit last question */
                    clear_ui_lines(lines_rendered);
                    state->in_review = 0;
                    state->current_question = state->num_questions - 1;
                    render_question_inline(state);
                    lines_rendered = count_render_lines(state);
                    break;

                case KEY_ESC:
                    state->cancelled = 1;
                    done = 1;
                    break;

                default:
                    /* Ignore other keys in review mode */
                    break;
            }
            continue;
        }

        /* Normal question handling */
        q = &state->questions[state->current_question];

        /* Handle input */
        switch (key) {
            case KEY_ARROW_UP:
                if (q->current_selection > 0) {
                    q->current_selection--;
                    clear_ui_lines(lines_rendered);
                    render_question_inline(state);
                    lines_rendered = count_render_lines(state);
                }
                break;

            case KEY_ARROW_DOWN:
                if (q->current_selection < q->num_options - 1) {
                    q->current_selection++;
                    clear_ui_lines(lines_rendered);
                    render_question_inline(state);
                    lines_rendered = count_render_lines(state);
                }
                break;

            case KEY_SPACE:
                /* Space key disabled - use Enter to toggle in multi-select */
                debug_log("[DEBUG] Space pressed (ignored - use Enter to toggle)\n");
                break;

            case KEY_ENTER:
                /* Handle custom text input first */
                if (q->has_custom_option && q->current_selection == q->num_options - 1) {
                    if (handle_custom_input(q) != 0) {
                        break;
                    }
                    /* After custom input, advance to next question */
                    if (state->current_question < state->num_questions - 1) {
                        clear_ui_lines(lines_rendered);
                        state->current_question++;
                        render_question_inline(state);
                        lines_rendered = count_render_lines(state);
                    } else {
                        /* Last question answered - show confirmation */
                        clear_ui_lines(lines_rendered);
                        state->in_review = 1;
                        render_confirmation(state);
                        lines_rendered = count_confirmation_lines(state);
                    }
                } else if (q->multiSelect) {
                    /* Multi-select: toggle checkbox, DON'T advance */
                    q->options[q->current_selection].selected = !q->options[q->current_selection].selected;
                    debug_log_int2("[DEBUG] Enter toggled option %d to selected=%d\n",
                            q->current_selection, q->options[q->current_selection].selected);
                    clear_ui_lines(lines_rendered);
                    render_question_inline(state);
                    lines_rendered = count_render_lines(state);
                } else {
                    /* Single-select: Enter does same as Tab (advance) */
                    /* Record answer and advance */
                    q->answer = strdup(q->options[q->current_selection].label);
                    if (state->current_question < state->num_questions - 1) {
                        clear_ui_lines(lines_rendered);
                        state->current_question++;
                        render_question_inline(state);
                        lines_rendered = count_render_lines(state);
                    } else {
                        /* Last question answered - show confirmation */
                        clear_ui_lines(lines_rendered);
                        state->in_review = 1;
                        render_confirmation(state);
                        lines_rendered = count_confirmation_lines(state);
                    }
                }
                break;

            case KEY_TAB:
            case KEY_ARROW_RIGHT:
                /* Tab: record selection and advance to next question */
                if (!q->multiSelect) {
                    /* Single-select: record current selection */
                    if (q->has_custom_option && q->current_selection == q->num_options - 1) {
                        /* Don't auto-advance for custom input, user must type */
                        debug_log("[DEBUG] Tab on custom option - ignored\n");
                        break;
                    }
                    q->answer = strdup(q->options[q->current_selection].label);
                }
                /* Multi-select: checkboxes already set, just advance */

                /* Move to next question or finish */
                if (state->current_question < state->num_questions - 1) {
                    clear_ui_lines(lines_rendered);
                    state->current_question++;
                    render_question_inline(state);
                    lines_rendered = count_render_lines(state);
                } else {
                    /* Last question - show confirmation */
                    clear_ui_lines(lines_rendered);
                    state->in_review = 1;
                    render_confirmation(state);
                    lines_rendered = count_confirmation_lines(state);
                }
                break;

            case KEY_ARROW_LEFT:
                /* Jump to previous question */
                if (state->current_question > 0) {
                    clear_ui_lines(lines_rendered);
                    state->current_question--;
                    render_question_inline(state);
                    lines_rendered = count_render_lines(state);
                }
                break;

            case KEY_ESC:
                state->cancelled = 1;
                done = 1;
                break;
        }
    }

    /* Clear UI before exiting */
    if (state->submitted || state->cancelled) {
        clear_ui_lines(lines_rendered);
    }

    term_raw_off();

    return state->submitted ? 0 : -1;
}

/*
 * Build answers JSON from state
 */
char* build_answers_text(ui_state_t *state) {
    strbuf_t sb;
    int i;
    int j;
    int first;
    question_t *q;

    if (!state) return NULL;
    strbuf_init(&sb);
    strbuf_appends(&sb, "The user answered:\n");
    for (i = 0; i < state->num_questions; i++) {
        q = &state->questions[i];
        strbuf_appendf(&sb, "%d. ", i + 1);
        strbuf_appends(&sb, q->question);
        strbuf_appends(&sb, "\n   -> ");
        first = 1;
        if (q->multiSelect) {
            for (j = 0; j < q->num_options - q->has_custom_option; j++) {
                if (q->options[j].selected) {
                    if (!first) strbuf_appends(&sb, ", ");
                    strbuf_appends(&sb, q->options[j].label);
                    first = 0;
                }
            }
            if (q->custom_answer) {
                if (!first) strbuf_appends(&sb, ", ");
                strbuf_appends(&sb, q->custom_answer);
                first = 0;
            }
        } else if (q->custom_answer) {
            strbuf_appends(&sb, q->custom_answer);
            first = 0;
        } else if (q->answer) {
            strbuf_appends(&sb, q->answer);
            first = 0;
        }
        if (first) strbuf_appends(&sb, "(no answer)");
        strbuf_appends(&sb, "\n");
    }
    return strbuf_detach(&sb);
}

/*
 * Free UI state
 */
void free_ui_state(ui_state_t *state) {
    int i;
    int j;
    question_t *q;

    if (!state) return;

    for (i = 0; i < state->num_questions; i++) {
        q = &state->questions[i];

        if (q->question) free(q->question);
        if (q->header) free(q->header);
        if (q->answer) free(q->answer);
        if (q->custom_answer) free(q->custom_answer);

        for (j = 0; j < q->num_options; j++) {
            if (q->options[j].label) free(q->options[j].label);
            if (q->options[j].description) free(q->options[j].description);
        }
    }

    memset(state, 0, sizeof(ui_state_t));
}
