/*
 * ask_user_manual_test.c - Manual testing harness for ask_user UI
 *
 * Provides predefined test scenarios that can be easily modified
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "../src/tools/ask_user_ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Test Scenario 1: Single question, single-select */
const char *test_single_select =
"{"
"  \"questions\": ["
"    {"
"      \"question\": \"What is your preferred programming language?\","
"      \"header\": \"Language\","
"      \"multiSelect\": false,"
"      \"options\": ["
"        {\"label\": \"Python\", \"description\": \"Versatile and beginner-friendly\"},"
"        {\"label\": \"JavaScript\", \"description\": \"The language of the web\"},"
"        {\"label\": \"Rust\", \"description\": \"Systems programming with safety\"}"
"      ]"
"    }"
"  ]"
"}";

/* Test Scenario 2: Single question, multi-select */
const char *test_multi_select =
"{"
"  \"questions\": ["
"    {"
"      \"question\": \"Which tools do you use regularly? (Select all)\","
"      \"header\": \"Tools\","
"      \"multiSelect\": true,"
"      \"options\": ["
"        {\"label\": \"Git\", \"description\": \"Version control system\"},"
"        {\"label\": \"Docker\", \"description\": \"Container platform\"},"
"        {\"label\": \"VS Code\", \"description\": \"Code editor\"}"
"      ]"
"    }"
"  ]"
"}";

/* Test Scenario 3: Multiple questions */
const char *test_multiple_questions =
"{"
"  \"questions\": ["
"    {"
"      \"question\": \"What is your experience level?\","
"      \"header\": \"Experience\","
"      \"multiSelect\": false,"
"      \"options\": ["
"        {\"label\": \"Beginner\", \"description\": \"Less than 1 year\"},"
"        {\"label\": \"Intermediate\", \"description\": \"1-3 years\"},"
"        {\"label\": \"Advanced\", \"description\": \"3+ years\"}"
"      ]"
"    },"
"    {"
"      \"question\": \"Which languages do you know? (Select all)\","
"      \"header\": \"Languages\","
"      \"multiSelect\": true,"
"      \"options\": ["
"        {\"label\": \"Python\", \"description\": \"Python programming\"},"
"        {\"label\": \"JavaScript\", \"description\": \"JS programming\"},"
"        {\"label\": \"C\", \"description\": \"C programming\"}"
"      ]"
"    }"
"  ]"
"}";

/* Test Scenario 4: Long descriptions (test wrapping) */
const char *test_long_descriptions =
"{"
"  \"questions\": ["
"    {"
"      \"question\": \"Choose your approach\","
"      \"header\": \"Approach\","
"      \"multiSelect\": false,"
"      \"options\": ["
"        {\"label\": \"Option A\", \"description\": \"This is a very long description that should definitely wrap or be truncated because it exceeds the maximum length allowed for a single line in most terminals\"},"
"        {\"label\": \"Option B\", \"description\": \"Short desc\"},"
"        {\"label\": \"Option C\", \"description\": \"Another extremely long description that goes on and on and on to test how the UI handles text that is much longer than the terminal width\"}"
"      ]"
"    }"
"  ]"
"}";

/* Test Scenario 5: Minimal (no descriptions) */
const char *test_no_descriptions =
"{"
"  \"questions\": ["
"    {"
"      \"question\": \"Pick a color\","
"      \"header\": \"Color\","
"      \"multiSelect\": false,"
"      \"options\": ["
"        {\"label\": \"Red\", \"description\": \"\"},"
"        {\"label\": \"Green\", \"description\": \"\"},"
"        {\"label\": \"Blue\", \"description\": \"\"}"
"      ]"
"    }"
"  ]"
"}";

typedef struct {
    const char *name;
    const char *json;
    const char *description;
} test_scenario_t;

/* Initialize scenarios in main() due to C89 restrictions */
test_scenario_t scenarios[5];
int num_scenarios = 5;

void init_scenarios(void) {
    scenarios[0].name = "Single-select (3 options)";
    scenarios[0].json = test_single_select;
    scenarios[0].description = "Basic single-selection question. Use arrow keys to navigate, Enter to select.";

    scenarios[1].name = "Multi-select (3 options)";
    scenarios[1].json = test_multi_select;
    scenarios[1].description = "Multi-selection question. Use Space to toggle checkboxes, Enter to continue.";

    scenarios[2].name = "Multiple questions (2 questions)";
    scenarios[2].json = test_multiple_questions;
    scenarios[2].description = "Two questions: single-select then multi-select. Use Tab to skip ahead.";

    scenarios[3].name = "Long descriptions";
    scenarios[3].json = test_long_descriptions;
    scenarios[3].description = "Tests truncation of very long description text.";

    scenarios[4].name = "No descriptions";
    scenarios[4].json = test_no_descriptions;
    scenarios[4].description = "Simple options without description text.";
}

void print_menu(void) {
    int i;
    printf("\n");
    printf("=======================================================\n");
    printf("Ask User UI - Manual Test Harness\n");
    printf("=======================================================\n\n");
    printf("Available test scenarios:\n\n");

    for (i = 0; i < num_scenarios; i++) {
        printf("  %d. %s\n", i + 1, scenarios[i].name);
        printf("     %s\n\n", scenarios[i].description);
    }

    printf("  0. Exit\n\n");
    printf("Select a scenario (0-%d): ", num_scenarios);
    fflush(stdout);
}

void run_scenario(int index) {
    ui_state_t state;
    char *answers_json;
    int result;
    int i, j;

    if (index < 0 || index >= num_scenarios) {
        printf("Invalid scenario\n");
        return;
    }

    printf("\n");
    printf("=======================================================\n");
    printf("Running: %s\n", scenarios[index].name);
    printf("=======================================================\n\n");

    /* Show JSON input */
    printf("Input JSON:\n");
    printf("---\n%s\n---\n\n", scenarios[index].json);

    /* Parse questions */
    printf("Parsing questions...\n");
    if (parse_questions(scenarios[index].json, &state) != 0) {
        fprintf(stderr, "ERROR: Failed to parse questions\n");
        return;
    }

    printf("Parsed %d question(s)\n\n", state.num_questions);

    /* Show parsed structure */
    for (i = 0; i < state.num_questions; i++) {
        question_t *q = &state.questions[i];
        printf("Question %d:\n", i + 1);
        printf("  Text: %s\n", q->question);
        printf("  Header: %s\n", q->header ? q->header : "(none)");
        printf("  Multi-select: %s\n", q->multiSelect ? "YES" : "NO");
        printf("  Options: %d\n", q->num_options);
        for (j = 0; j < q->num_options; j++) {
            printf("    %d. %s", j + 1, q->options[j].label);
            if (q->options[j].description && strlen(q->options[j].description) > 0) {
                printf(" (%s)", q->options[j].description);
            }
            printf("\n");
        }
        printf("\n");
    }

    printf("=======================================================\n");
    printf("INSTRUCTIONS:\n");
    printf("  - Arrow keys (↑↓) to navigate options\n");
    printf("  - Space to toggle (multi-select only)\n");
    printf("  - Enter to continue/submit\n");
    printf("  - Tab to skip to next question\n");
    printf("  - Esc to cancel\n");
    printf("=======================================================\n\n");

    printf("Watch for these issues:\n");
    printf("  1. Does header repeat when you navigate?\n");
    printf("  2. Does Space toggle checkboxes (multi-select)?\n");
    printf("  3. Does UI stay within terminal width?\n");
    printf("  4. Are there text artifacts or overlaps?\n\n");

    printf("Debug output will appear on stderr (look above/below UI)\n\n");
    printf("Press Enter to start...");
    getchar();
    printf("\n");

    /* Run interactive UI */
    result = run_interactive_ui(&state);

    printf("\n");
    printf("=======================================================\n");

    if (result == 0) {
        printf("RESULT: Submitted\n");
        printf("=======================================================\n\n");

        /* Build and display answers JSON */
        answers_json = build_answers_json(&state);
        if (answers_json) {
            printf("Answers JSON:\n%s\n\n", answers_json);
            free(answers_json);
        }

        /* Show selected options for each question */
        for (i = 0; i < state.num_questions; i++) {
            question_t *q = &state.questions[i];
            printf("Question %d: %s\n", i + 1, q->question);

            if (q->multiSelect) {
                printf("  Selected:\n");
                for (j = 0; j < q->num_options - q->has_custom_option; j++) {
                    if (q->options[j].selected) {
                        printf("    [✔] %s\n", q->options[j].label);
                    }
                }
                if (q->custom_answer) {
                    printf("    [✔] Custom: %s\n", q->custom_answer);
                }
            } else {
                if (q->custom_answer) {
                    printf("  Answer: %s (custom)\n", q->custom_answer);
                } else if (q->answer) {
                    printf("  Answer: %s\n", q->answer);
                } else {
                    printf("  Answer: (none)\n");
                }
            }
            printf("\n");
        }
    } else {
        printf("RESULT: Cancelled\n");
        printf("=======================================================\n\n");
    }

    /* Cleanup */
    free_ui_state(&state);

    printf("Press Enter to continue...");
    getchar();
}

int main(void) {
    char input[10];
    int choice;

    /* Initialize test scenarios */
    init_scenarios();

    while (1) {
        print_menu();

        if (!fgets(input, sizeof(input), stdin)) {
            break;
        }

        choice = atoi(input);

        if (choice == 0) {
            printf("\nExiting...\n");
            break;
        }

        if (choice >= 1 && choice <= num_scenarios) {
            run_scenario(choice - 1);
        } else {
            printf("\nInvalid choice. Please enter 0-%d\n", num_scenarios);
            printf("Press Enter to continue...");
            getchar();
        }
    }

    return 0;
}
