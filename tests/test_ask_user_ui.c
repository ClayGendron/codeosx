/*
 * test_ask_user_ui.c - Manual test for ask_user UI
 *
 * Tests the interactive question UI with sample JSON input
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "../src/tools/ask_user_ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Sample JSON matching Claude's AskUserQuestion format
 */
const char *sample_json =
"{"
"  \"questions\": ["
"    {"
"      \"question\": \"What authentication method should we use?\","
"      \"header\": \"Auth method\","
"      \"multiSelect\": false,"
"      \"options\": ["
"        {"
"          \"label\": \"JWT tokens\","
"          \"description\": \"JSON Web Tokens for stateless auth\""
"        },"
"        {"
"          \"label\": \"Session cookies\","
"          \"description\": \"Server-side session management\""
"        },"
"        {"
"          \"label\": \"OAuth 2.0\","
"          \"description\": \"Delegated authentication\""
"        }"
"      ]"
"    },"
"    {"
"      \"question\": \"Which features should we enable?\","
"      \"header\": \"Features\","
"      \"multiSelect\": true,"
"      \"options\": ["
"        {"
"          \"label\": \"Email notifications\","
"          \"description\": \"Send email alerts to users\""
"        },"
"        {"
"          \"label\": \"Push notifications\","
"          \"description\": \"Browser push notifications\""
"        },"
"        {"
"          \"label\": \"Dark mode\","
"          \"description\": \"Dark theme support\""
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
    printf("CodeOSX Ask User UI Test\n");
    printf("===========================================\n\n");

    printf("Testing UI with sample questions...\n\n");
    printf("Input JSON:\n%s\n\n", sample_json);

    /* Parse questions */
    printf("Parsing questions...\n");
    if (parse_questions(sample_json, &state) != 0) {
        fprintf(stderr, "Error: Failed to parse questions\n");
        return 1;
    }
    printf("Parsed %d questions successfully\n\n", state.num_questions);

    /* Show what was parsed */
    {
        int i, j;
        for (i = 0; i < state.num_questions; i++) {
            question_t *q = &state.questions[i];
            printf("Question %d:\n", i + 1);
            printf("  Text: %s\n", q->question);
            printf("  Header: %s\n", q->header ? q->header : "(none)");
            printf("  Multi-select: %s\n", q->multiSelect ? "yes" : "no");
            printf("  Options:\n");
            for (j = 0; j < q->num_options; j++) {
                printf("    %d. %s\n", j + 1, q->options[j].label);
                if (q->options[j].description) {
                    printf("       %s\n", q->options[j].description);
                }
            }
            printf("\n");
        }
    }

    printf("Starting interactive UI...\n");
    printf("Use arrow keys to navigate, Space to toggle (multi-select), Enter to continue\n");
    printf("Press Tab to jump questions, Esc to cancel\n\n");

    /* Run interactive UI */
    result = run_interactive_ui(&state);

    if (result == 0) {
        printf("\n===========================================\n");
        printf("Answers submitted!\n");
        printf("===========================================\n\n");

        /* Build and display answers JSON */
        answers_json = build_answers_json(&state);
        if (answers_json) {
            printf("Answers JSON:\n%s\n\n", answers_json);
            free(answers_json);
        } else {
            fprintf(stderr, "Error: Failed to build answers JSON\n");
        }
    } else {
        printf("\n===========================================\n");
        printf("User cancelled\n");
        printf("===========================================\n\n");
    }

    /* Cleanup */
    free_ui_state(&state);

    return (result == 0) ? 0 : 1;
}
