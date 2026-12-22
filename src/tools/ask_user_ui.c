/*
 * ask_user_ui.c - Questions for the ask tool, in plain lines
 *
 * Append-only: numbered choices and a typed answer, nothing redrawn.
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ask_user_ui.h"
#include "../lineedit.h"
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
 * any terminal: only ASCII and Mac Roman characters (› …). Text wraps where
 * replies do, its later rows under the first.
 */

/* Columns of s, as put() shows it. */
static int cols(const char *s, size_t n)
{
    int w = 0;
    int k;

    for (; n > 0; s += k, n -= (size_t)k) {
        unsigned long cp = term_utf8_next(s, n, &k);
        w += cp < 0x20 || cp == 0x7f ? 2 : term_cp_width(cp);
    }
    return w;
}

/*
 * Print untrusted text from column col, wrapped on spaces; later rows start
 * with cont. A word longer than a row is broken. Returns the column after it.
 */
static int put(const char *s, int col, const char *cont)
{
    int max = term_text_width();
    int hang = (int)strlen(cont);
    int sp;
    int k;
    int w;
    size_t n;

    while (*s != '\0') {
        sp = (int)strspn(s, " \t");
        n = strcspn(s + sp, " \t\n");
        if (s[sp] == '\n' || (n > 0 && col > hang && col + sp + cols(s + sp, n) > max)) {
            printf("\n%s", cont);
            col = hang;
            if (s[sp] == '\n') sp++;
        } else {
            printf("%*s", sp, "");
            col += sp;
        }
        for (s += sp; n > 0; s += k, n -= (size_t)k) {
            term_utf8_next(s, n, &k);
            w = cols(s, (size_t)k);
            if (col + w > max && col > hang) {
                printf("\n%s", cont);
                col = hang;
            }
            term_safe_n(s, (size_t)k);
            col += w;
        }
    }
    return col;
}

/* The answer to "  WHAT > "; -1 at EOF, Esc or Ctrl-C (nothing kept). */
static int read_answer(const char *what, strbuf_t *out)
{
    strbuf_t lead;
    int w = 2 + cols(what, strlen(what));
    int rc = LE_FAIL;
    int echo_was_off;
    int c;
    char ch;

    if (w + 3 > term_text_width()) {        /* on its own rows */
        printf("  ");
        put(what, 2, "  ");
        printf("\n");
        what = "";
        w = 1;
    }
    strbuf_init(&lead);
    strbuf_appendf(&lead, "%*s%s %s%s%s", w == 1 ? 1 : 2, "", what, term_c(C_DIM),
                   term_utf8() ? "\xe2\x80\xba" : ">", term_c(C_RESET));
    if (lead.data != NULL && lineedit_usable()) {
        fflush(stdout);
        rc = lineedit_answer(lead.data, w + 3, out);
    }
    if (rc == LE_FAIL) {                    /* a plain line */
        echo_was_off = term_echo(1) == 1;
        printf("%s ", lead.data != NULL ? lead.data : "");
        fflush(stdout);
        strbuf_init(out);
        strbuf_appends(out, "");
        while ((c = getchar()) != EOF && c != '\n' && !util_interrupted()) {
            ch = (char)c;
            if (c != '\r') strbuf_append(out, &ch, 1);
        }
        rc = LE_OK;
        if (c == EOF || util_interrupted()) {
            clearerr(stdin);
            printf("\n");
            rc = LE_EOF;
        }
        if (echo_was_off) term_echo(0);
    }
    strbuf_free(&lead);
    if (rc == LE_OK && !out->oom) return 0;
    strbuf_free(out);
    return -1;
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

#define UNDER "       "     /* where the labels start, after "    1. " */

static int ask_one(ask_question_t *q, int index, int total)
{
    char num[16];
    int below = 0;
    int picks[ASK_MAX_OPTIONS];
    int n;
    int k;
    int i;
    strbuf_t line;
    ask_option_t *o;

    /* "Pick (1/2): Which one?" */
    printf("\n  %s", term_c(C_BOLD));
    k = 2;
    if (q->header && q->header[0]) {
        k = put(q->header, k, "  ");
        if (total > 1) k += printf(" (%d/%d)", index + 1, total);
        printf(":%s ", term_c(C_RESET));
        k += 2;
    } else {
        printf("%s", term_c(C_RESET));
    }
    put(q->question, k, "  ");
    printf("\n");
    /* Descriptions go beside the labels, or below them if one does not fit */
    for (k = 0; k < q->num_options; k++) {
        o = &q->options[k];
        if (o->description != NULL && 9 + cols(o->label, strlen(o->label))
            + cols(o->description, strlen(o->description)) > term_text_width()) below = 1;
    }
    for (k = 0; k < q->num_options; k++) {
        o = &q->options[k];
        printf("    %-3s", (sprintf(num, "%d.", k + 1), num));
        i = put(o->label, 7, UNDER);
        if (o->description != NULL && o->description[0] != '\0') {
            printf("%s%s", below ? "\n" UNDER : "  ", term_c(C_DIM));
            put(o->description, below ? 7 : i + 2, UNDER);
            printf("%s", term_c(C_RESET));
        }
        printf("\n");
    }

    for (;;) {
        if (read_answer(q->multiSelect ? "Choose one or more (e.g. 1 3)" : "Choose",
                        &line) != 0) return -1;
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
                if (read_answer("Your answer", &q->custom_buf) != 0) {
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
    printf("  %s| ", term_c(C_DIM));
    put(line.data, 4, "  | ");
    printf("%s\n", term_c(C_RESET));
    strbuf_free(&line);
    return 0;
}

/*
 * Run the questions in order. Returns 0 when all were answered, -1 when
 * the user gave up (Ctrl-D at a prompt) or stopped the turn (Esc, Ctrl-C).
 */
int ask_run(ask_state_t *state)
{
    int i;
    int turn = lineedit_turn(0);            /* what is typed there comes back after */
    int rc = 0;

    for (i = 0; i < state->num_questions && rc == 0; i++) {
        rc = ask_one(&state->questions[i], i, state->num_questions);
    }
    lineedit_turn(turn);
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
