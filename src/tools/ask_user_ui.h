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
#define MAX_QUESTIONS 10
#define MAX_OPTIONS 20
#define MAX_CUSTOM_ANSWERS 10

/*
 * Option structure (parsed from JSON)
 */
typedef struct {
    char *label;
    char *description;
    int selected;  /* For multi-select */
} option_t;

/*
 * Question structure (parsed from JSON)
 */
typedef struct {
    char *question;
    char *header;
    int multiSelect;
    option_t options[MAX_OPTIONS];
    int num_options;
    int has_custom_option;  /* "Type something" option */
    int current_selection;  /* Currently highlighted option */
    char *custom_answer;    /* User's custom text input */
    char *answer;           /* Final answer (for single-select) */
} question_t;

/*
 * UI state
 */
typedef struct {
    question_t questions[MAX_QUESTIONS];
    int num_questions;
    int current_question;  /* Currently active question */
    int in_review;         /* Show review screen */
    int cancelled;         /* User pressed ESC */
    int submitted;         /* User submitted answers */
} ui_state_t;

/*
 * Parse questions from the tool input object
 * Returns 0 on success, -1 on error
 */
int parse_questions(const cJSON *input, ui_state_t *state);

/*
 * Run interactive UI
 * Returns 0 on success (submitted), -1 on cancel
 */
int run_interactive_ui(ui_state_t *state);

/*
 * Build a plain-text summary of the answers for the model
 * (caller must free)
 */
char* build_answers_text(ui_state_t *state);

/*
 * Free UI state
 */
void free_ui_state(ui_state_t *state);

/*
 * Enable or disable debug output
 * Call with debug=1 to enable debug logging to stderr
 */
void ask_user_ui_set_debug(int debug);

#endif /* ASK_USER_UI_H */
