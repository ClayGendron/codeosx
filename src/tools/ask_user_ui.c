/*
 * ask_user_ui.c - Questions for the ask_user tool, in plain lines
 *
 * Append-only: numbered choices and a typed answer, nothing redrawn.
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

/* A string member (any case, as cJSON_GetObjectItem), or NULL. */
static const char *str(const cJSON *o, const char *name)
{
    const cJSON *v = cJSON_GetObjectItem(o, name);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

/*
 * Parse questions from JSON input. The strings stay in the input, which
 * outlives the state.
 */
int ask_parse(const cJSON *root, ask_state_t *state)
{
    const cJSON *qj;
    const cJSON *o;
    const cJSON *opts;
    ask_question_t *q;
    int n;

    memset(state, 0, sizeof(*state));
    opts = cJSON_GetObjectItem(root, "questions");
    if (!cJSON_IsArray(opts)) return -1;
    cJSON_ArrayForEach(qj, opts) {
        if (state->num_questions >= ASK_MAX_QUESTIONS) break;
        q = &state->questions[state->num_questions];
        if ((q->question = str(qj, "question")) == NULL) continue;
        q->header = str(qj, "header");
        q->multiSelect = cJSON_IsTrue(cJSON_GetObjectItem(qj, "multiSelect"));
        o = cJSON_GetObjectItem(qj, "options");
        if (!cJSON_IsArray(o)) continue;
        n = 0;
        for (o = o->child; o != NULL && n < ASK_MAX_OPTIONS - 1; o = o->next) {
            if ((q->options[n].label = str(o, "label")) != NULL) {
                q->options[n++].description = str(o, "description");
            }
        }
        q->options[n].label = "Type something";     /* always the last choice */
        q->options[n].description = NULL;
        q->num_options = n + 1;
        state->num_questions++;
    }
    return state->num_questions > 0 ? 0 : -1;
}

/* ------------------------------------------------------------------ */
/* Asking, in plain lines                                              */
/* ------------------------------------------------------------------ */

/*
 * Everything is printed once, below what came before: the question, its
 * numbered choices, a prompt where the answer is typed as an ordinary line
 * (the terminal's own editing and echo), and the answer it took. Nothing
 * is redrawn, so it reads the same in scrollback, and looks the same on
 * any terminal: only ASCII and Mac Roman characters (› …).
 */

/* One line from the terminal; -1 at EOF or Ctrl-C (nothing kept). */
static int read_answer(strbuf_t *out)
{
    int c;
    char ch;

    strbuf_init(out);
    strbuf_appends(out, "");
    for (;;) {
        c = getchar();
        if (c == EOF || util_interrupted()) {
            clearerr(stdin);
            out->oom = 1;
            break;
        }
        if (c == '\n') break;
        ch = (char)c;
        if (c != '\r') strbuf_append(out, &ch, 1);
    }
    if (out->oom) {
        strbuf_free(out);
        return -1;
    }
    return 0;
}

static void prompt(const char *what)
{
    printf("  %s %s%s %s", what, term_c(C_DIM), term_utf8() ? "\xe2\x80\xba" : ">",
           term_c(C_RESET));
    fflush(stdout);
}

/* "  " lead text tail, the lead and text dim. */
static void dim(const char *lead, const char *text, const char *tail)
{
    printf("  %s%s", term_c(C_DIM), lead);
    term_safe(text, 0);
    printf("%s%s", term_c(C_RESET), tail);
}

/* Append s to sb, after ", " unless sb is still at start. */
static void join(strbuf_t *sb, size_t start, const char *s)
{
    if (sb->len > start) strbuf_appends(sb, ", ");
    strbuf_appends(sb, s);
}

/*
 * Parse "2" or "1 3" (commas too) into picks[]; returns how many, or -1
 * if a part is not a choice number.
 */
static int parse_picks(const char *s, int n, int multi, int *picks)
{
    int count = 0;
    long v;
    char *end;
    int k;

    while (*s) {
        if (*s == ' ' || *s == ',' || *s == '\t') {
            s++;
            continue;
        }
        v = strtol(s, &end, 10);
        if (end == s || v < 1 || v > n) return -1;
        s = end;
        for (k = 0; k < count && picks[k] != (int)v - 1; k++) {
            /* already picked */
        }
        if (k == count) {
            if (count >= ASK_MAX_OPTIONS) return -1;
            picks[count++] = (int)v - 1;
        }
    }
    return !multi && count > 1 ? -1 : count;
}

static int ask_one(ask_question_t *q, int index, int total)
{
    int picks[ASK_MAX_OPTIONS];
    int n;
    int k;
    int i;
    strbuf_t line;
    ask_option_t *o;

    /* "Pick (1/2): Which one?" */
    printf("\n  %s", term_c(C_BOLD));
    if (q->header && q->header[0]) {
        term_safe(q->header, 40);
        if (total > 1) printf(" (%d/%d)", index + 1, total);
        printf(":%s ", term_c(C_RESET));
    } else {
        printf("%s", term_c(C_RESET));
    }
    term_safe(q->question, 0);
    printf("\n");
    for (k = 0; k < q->num_options; k++) {
        o = &q->options[k];
        printf("    %*d. ", q->num_options >= 10 ? 2 : 1, k + 1);
        term_safe(o->label, 0);
        if (o->description && o->description[0]) dim("", o->description, "");
        printf("\n");
    }

    for (;;) {
        prompt(q->multiSelect ? "Choose one or more (e.g. 1 3)" : "Choose");
        if (read_answer(&line) != 0) return -1;
        n = parse_picks(line.data, q->num_options, q->multiSelect, picks);
        strbuf_free(&line);
        if (n > 0) break;
        printf("  %sType %s from 1 to %d.%s\n", term_c(C_DIM),
               q->multiSelect ? "numbers" : "a number", q->num_options, term_c(C_RESET));
    }

    /* line: what was taken, shown under the prompt */
    strbuf_init(&line);
    strbuf_appends(&line, "");
    for (k = 0; k < n; k++) {
        i = picks[k];
        if (i == q->num_options - 1) {          /* "Type something" */
            do {
                strbuf_free(&q->custom_buf);
                prompt("Your answer");
                if (read_answer(&q->custom_buf) != 0) {
                    strbuf_free(&line);
                    return -1;
                }
            } while (q->custom_buf.len == 0);
            continue;
        }
        if (q->multiSelect) q->options[i].selected = 1;
        else q->answer = q->options[i].label;
        join(&line, 0, q->options[i].label);
    }
    if (q->custom_buf.len > 0) join(&line, 0, q->custom_buf.data);
    dim("| ", line.data, "\n");
    strbuf_free(&line);
    return 0;
}

/*
 * Run the questions in order. Returns 0 when all were answered, -1 when
 * the user gave up (Ctrl-C or Ctrl-D at a prompt).
 */
int ask_run(ask_state_t *state)
{
    int i;
    int echo_was_off = term_echo(1) == 1;   /* answers are typed and seen */
    int rc = 0;

    for (i = 0; i < state->num_questions; i++) {
        if (ask_one(&state->questions[i], i, state->num_questions) != 0) {
            printf("\n");
            rc = -1;
            break;
        }
    }
    if (echo_was_off) term_echo(0);
    return rc;
}

/* The answers, as text for the model (caller frees). */
char *ask_answers_text(ask_state_t *state)
{
    strbuf_t sb;
    size_t start;
    int i;
    int j;
    ask_question_t *q;

    strbuf_init(&sb);
    strbuf_appends(&sb, "The user answered:\n");
    for (i = 0; i < state->num_questions; i++) {
        q = &state->questions[i];
        strbuf_appendf(&sb, "%d. ", i + 1);
        strbuf_appends(&sb, q->question);
        strbuf_appends(&sb, "\n   -> ");
        start = sb.len;
        for (j = 0; j < q->num_options - 1; j++) {
            if (q->options[j].selected) join(&sb, start, q->options[j].label);
        }
        if (q->answer) join(&sb, start, q->answer);
        if (q->custom_buf.len > 0) join(&sb, start, q->custom_buf.data);
        if (sb.len == start) strbuf_appends(&sb, "(no answer)");
        strbuf_appends(&sb, "\n");
    }
    return strbuf_detach(&sb);
}

void ask_free(ask_state_t *state)
{
    int i;

    for (i = 0; i < state->num_questions; i++) strbuf_free(&state->questions[i].custom_buf);
}
