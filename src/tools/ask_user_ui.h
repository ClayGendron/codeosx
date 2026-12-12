/*
 * ask_user_ui.h - Rich interactive UI for ask_user tool
 *
 * Provides Claude Code-style question interface with:
 * - Arrow key navigation
 * - Multi-select checkboxes
 * - Tab navigation between questions
 * - Review screen
 * - Custom text input
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef ASK_USER_UI_H
#define ASK_USER_UI_H

#include "../cJSON.h"

/* Maximum limits */
#define ASK_MAX_QUESTIONS 10
#define ASK_MAX_OPTIONS 20

/*
 * Option structure (parsed from JSON)
 */
typedef struct {
    char *label;
    char *description;
    int selected;  /* For multi-select */
} ask_option_t;

/*
 * Question structure (parsed from JSON)
 */
typedef struct {
    char *question;
    char *header;
    int multiSelect;
    ask_option_t options[ASK_MAX_OPTIONS];
    int num_options;
    int has_custom_option;  /* "Type something" option */
    int current_selection;  /* Currently highlighted option */
    char *custom_answer;    /* User's custom text input */
    char *answer;           /* Final answer (for single-select) */
} ask_question_t;

/*
 * UI state
 */
typedef struct {
    ask_question_t questions[ASK_MAX_QUESTIONS];
    int num_questions;
    int current_question;  /* Currently active question */
    int in_review;         /* Show review screen */
    int cancelled;         /* User pressed ESC */
    int submitted;         /* User submitted answers */
} ask_state_t;

/*
 * Parse questions from the tool input object
 * Returns 0 on success, -1 on error
 */
int ask_parse(const cJSON *input, ask_state_t *state);

/*
 * Run interactive UI
 * Returns 0 on success (submitted), -1 on cancel
 */
int ask_run(ask_state_t *state);

/*
 * Build a plain-text summary of the answers for the model
 * (caller must free)
 */
char* ask_answers_text(ask_state_t *state);

/*
 * Free UI state
 */
void ask_free(ask_state_t *state);

#endif /* ASK_USER_UI_H */
