/*
 * test_multiselect.c - Test multi-select functionality specifically
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "../src/tools/ask_user_ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *multiselect_json =
"{"
"  \"questions\": ["
"    {"
"      \"question\": \"Which development tools do you use? (Select all that apply)\","
"      \"header\": \"Dev Tools\","
"      \"multiSelect\": true,"
"      \"options\": ["
"        {"
"          \"label\": \"Git\","
"          \"description\": \"Version control system\""
"        },"
"        {"
"          \"label\": \"Docker\","
"          \"description\": \"Containerization platform\""
"        },"
"        {"
"          \"label\": \"VS Code\","
"          \"description\": \"Code editor\""
"        }"
"      ]"
"    }"
"  ]"
"}";

int main(void) {
    ui_state_t state;
    char *answers_json;
    int result;

    printf("===========================================\n");
    printf("Multi-Select Test\n");
    printf("===========================================\n\n");

    printf("This test has ONE multi-select question.\n");
    printf("You should be able to:\n");
    printf("  1. Navigate with arrow keys (↑↓)\n");
    printf("  2. Toggle selections with SPACE\n");
    printf("  3. See checkboxes: [✔] for selected, [ ] for unselected\n");
    printf("  4. Press Enter to submit\n\n");

    printf("Debug output will appear on stderr (watch for it).\n\n");

    /* Parse questions */
    if (parse_questions(multiselect_json, &state) != 0) {
        fprintf(stderr, "Error: Failed to parse questions\n");
        return 1;
    }

    /* Verify it's multi-select */
    if (!state.questions[0].multiSelect) {
        fprintf(stderr, "Error: Question is not multi-select!\n");
        return 1;
    }

    printf("Parsed question: multiSelect = %s\n",
           state.questions[0].multiSelect ? "true" : "false");
    printf("Number of options: %d\n\n", state.questions[0].num_options);

    printf("Starting interactive UI...\n\n");

    /* Run interactive UI */
    result = run_interactive_ui(&state);

    if (result == 0) {
        printf("\n===========================================\n");
        printf("Test Complete - Answers Submitted\n");
        printf("===========================================\n\n");

        /* Build and display answers JSON */
        answers_json = build_answers_json(&state);
        if (answers_json) {
            printf("Answers JSON:\n%s\n\n", answers_json);
            free(answers_json);
        }

        /* Show what was selected */
        {
            int i;
            printf("Selected options:\n");
            for (i = 0; i < state.questions[0].num_options - state.questions[0].has_custom_option; i++) {
                if (state.questions[0].options[i].selected) {
                    printf("  [✔] %s\n", state.questions[0].options[i].label);
                } else {
                    printf("  [ ] %s\n", state.questions[0].options[i].label);
                }
            }
        }
    } else {
        printf("\n===========================================\n");
        printf("Test Cancelled\n");
        printf("===========================================\n\n");
    }

    /* Cleanup */
    free_ui_state(&state);

    return (result == 0) ? 0 : 1;
}
