/* Visual Test - Prompt Area Layout
 * Shows what the bordered prompt area looks like
 */

#include <stdio.h>
#include <string.h>

/* ANSI codes */
#define ANSI_DIM     "\033[2m"
#define ANSI_RESET   "\033[0m"
#define ANSI_CLEAR   "\033[2K"

/* Simulated terminal dimensions */
#define TERM_WIDTH  60
#define TERM_HEIGHT 20

/* Print a border line */
static void print_border(int width)
{
    int i;
    printf("%s", ANSI_DIM);
    for (i = 0; i < width; i++) {
        putchar('-');
    }
    printf("%s", ANSI_RESET);
}

/* Show the layout with line numbers */
static void show_prompt_area_layout(void)
{
    int height = TERM_HEIGHT;
    int width = TERM_WIDTH;
    int i;

    printf("=== Prompt Area Layout (height=%d, width=%d) ===\n\n", height, width);

    /* Show what each line should be */
    printf("Line numbers from bottom of terminal:\n\n");

    for (i = 5; i >= 1; i--) {
        printf("  Line %2d (height-%d): ", height - i + 1, i - 1);
        if (i == 3) {
            printf("[TOP BORDER] ");
            print_border(20);
            printf("...");
        } else if (i == 2) {
            printf("[PROMPT]     > _");
        } else if (i == 1) {
            printf("[BTM BORDER] ");
            print_border(20);
            printf("...");
        } else {
            printf("[scroll region content]");
        }
        printf("\n");
    }

    printf("\n");
    printf("=== Visual Representation ===\n\n");

    /* Simulate several lines of scroll region content */
    printf("  (scroll region - content goes here)\n");
    printf("  * AI response text...\n");
    printf("  \n");
    printf("  > Previous user message (dim)\n");
    printf("  \n");

    /* Show the bordered prompt area */
    printf("  ");
    print_border(width);
    printf("  <- height-2 (top border)\n");

    printf("  > _");
    for (i = 0; i < width - 3; i++) putchar(' ');
    printf("  <- height-1 (prompt line)\n");

    printf("  ");
    print_border(width);
    printf("  <- height (bottom border)\n");

    printf("\n");
}

/* Show scroll region setup */
static void show_scroll_region_setup(void)
{
    int height = TERM_HEIGHT;

    printf("=== Scroll Region Setup ===\n\n");
    printf("  terminal_set_scroll_region(1, %d)\n", height - 3);
    printf("\n");
    printf("  This means:\n");
    printf("    - Lines 1 to %d: Scrollable content area\n", height - 3);
    printf("    - Line %d: Top border (protected)\n", height - 2);
    printf("    - Line %d: Prompt \"> \" (protected)\n", height - 1);
    printf("    - Line %d: Bottom border (protected)\n", height);
    printf("\n");
}

/* Test the actual ANSI sequences */
static void test_actual_output(void)
{
    int width = TERM_WIDTH;
    int i;

    printf("=== Actual ANSI Output Test ===\n");
    printf("(If your terminal supports ANSI, you should see dim borders)\n\n");

    /* Top border */
    printf("%s", ANSI_DIM);
    for (i = 0; i < width; i++) putchar('-');
    printf("%s\n", ANSI_RESET);

    /* Prompt line */
    printf("> (type here)\n");

    /* Bottom border */
    printf("%s", ANSI_DIM);
    for (i = 0; i < width; i++) putchar('-');
    printf("%s\n", ANSI_RESET);

    printf("\n");
}

int main(void)
{
    printf("\n");
    show_scroll_region_setup();
    show_prompt_area_layout();
    test_actual_output();

    printf("=== Summary ===\n\n");
    printf("The bordered prompt area should show:\n");
    printf("  1. TOP border at line (height - 2)\n");
    printf("  2. Prompt \"> \" at line (height - 1)\n");
    printf("  3. BOTTOM border at line (height) - the very last line\n");
    printf("\n");
    printf("The bottom border IS below the input line.\n");
    printf("\n");

    return 0;
}
