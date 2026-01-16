/*
 * test_ui_static.c - Static rendering test for ask_user UI
 *
 * Renders the UI once without interaction to check layout
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "../src/tools/ask_user_ui.h"
#include "../src/terminal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *simple_json =
"{"
"  \"questions\": ["
"    {"
"      \"question\": \"What is your preferred programming language?\","
"      \"header\": \"Language\","
"      \"multiSelect\": false,"
"      \"options\": ["
"        {"
"          \"label\": \"Python\","
"          \"description\": \"A versatile language\""
"        },"
"        {"
"          \"label\": \"JavaScript\","
"          \"description\": \"The language of the web\""
"        },"
"        {"
"          \"label\": \"Rust\","
"          \"description\": \"Systems programming language\""
"        }"
"      ]"
"    }"
"  ]"
"}";

int main(void) {
    ui_state_t state;
    int term_width;
    int term_height;

    printf("===========================================\n");
    printf("Static UI Rendering Test\n");
    printf("===========================================\n\n");

    /* Get terminal size */
    term_width = terminal_get_width();
    term_height = terminal_get_height();
    printf("Terminal size: %dx%d\n\n", term_width, term_height);

    /* Parse questions */
    if (parse_questions(simple_json, &state) != 0) {
        fprintf(stderr, "Error: Failed to parse questions\n");
        return 1;
    }

    printf("Parsed %d question(s)\n\n", state.num_questions);
    printf("Rendering UI (static, no interaction)...\n");
    printf("-------------------------------------------\n\n");

    /* Render once */
    {
        question_t *q = &state.questions[0];
        int i;

        /* Question header */
        printf("\033[1m[Question 1/%d", state.num_questions);
        if (q->header) {
            printf(" - %s", q->header);
        }
        printf("]\033[0m\n");

        /* Question text */
        printf("\n%s\n\n", q->question);

        /* Options */
        for (i = 0; i < q->num_options; i++) {
            option_t *opt = &q->options[i];

            /* Cursor (first option) */
            if (i == 0) {
                printf("\033[1m❯ ");
            } else {
                printf("  ");
            }

            /* Number/checkbox */
            if (q->multiSelect) {
                printf("[%s] ", opt->selected ? "✔" : " ");
            } else {
                printf("%d. ", i + 1);
            }

            /* Label */
            printf("%s", opt->label);

            /* Selection marker (first option) */
            if (i == 0) {
                printf(" \033[2m←\033[0m");
            }

            printf("\n");

            /* Description */
            if (opt->description && strlen(opt->description) < 60) {
                printf("     \033[2m%s\033[0m\n", opt->description);
            }
        }

        /* Instructions */
        printf("\n\033[2m");
        if (q->multiSelect) {
            printf("↑↓: Navigate · Space: Toggle · Enter: Next · Tab: Jump · Esc: Cancel");
        } else {
            printf("↑↓: Navigate · Enter: Select · Tab: Next question · Esc: Cancel");
        }
        printf("\033[0m\n");
    }

    printf("\n-------------------------------------------\n");
    printf("Rendering complete\n\n");

    /* Check for rendering issues */
    printf("Verification checklist:\n");
    printf("  [ ] Question header appears ONCE at the top\n");
    printf("  [ ] Options are vertically aligned\n");
    printf("  [ ] No overlapping text\n");
    printf("  [ ] Cursor (❯) is on the left of first option\n");
    printf("  [ ] Selection indicator (←) is on the right\n");
    printf("  [ ] Instructions appear at the bottom\n");
    printf("  [ ] Total width fits within %d columns\n", term_width);

    /* Cleanup */
    free_ui_state(&state);

    return 0;
}
