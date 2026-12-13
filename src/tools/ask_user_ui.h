/*
 * ask_user_ui.h - Questions for the ask_user tool, in plain lines
 *
 * Each question with its numbered choices, then a prompt where the answer
 * is typed as a normal line ("2", or "1 3" when several may be chosen);
 * the last choice is always "Type something". Append-only: nothing is
 * redrawn.
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef ASK_USER_UI_H
#define ASK_USER_UI_H

#include "../cJSON.h"
#include "../util.h"

#define ASK_MAX_QUESTIONS 10
#define ASK_MAX_OPTIONS 20

/* Strings point into the tool input, which outlives the state. */
typedef struct {
    const char *label;
    const char *description;
    int selected;           /* multi-select: picked */
} ask_option_t;

typedef struct {
    const char *question;
    const char *header;
    int multiSelect;
    ask_option_t options[ASK_MAX_OPTIONS];  /* the last is "Type something" */
    int num_options;
    strbuf_t custom_buf;    /* the typed answer ("" if none) */
    const char *answer;     /* single-select: the label picked */
} ask_question_t;

typedef struct {
    ask_question_t questions[ASK_MAX_QUESTIONS];
    int num_questions;
} ask_state_t;

/*
 * Parse questions from the tool input object
 * Returns 0 on success, -1 on error
 */
int ask_parse(const cJSON *input, ask_state_t *state);

/*
 * Ask the questions in order
 * Returns 0 when all were answered, -1 when the user gave up
 */
int ask_run(ask_state_t *state);

/* A plain-text summary of the answers for the model (caller frees). */
char *ask_answers_text(ask_state_t *state);

/* Free UI state */
void ask_free(ask_state_t *state);

#endif /* ASK_USER_UI_H */
