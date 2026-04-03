/* Visual Test - Print exact screen representation
 * Shows what each line of the terminal looks like
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>

/* ANSI codes */
#define ANSI_DIM     "\033[2m"
#define ANSI_RESET   "\033[0m"
#define ANSI_BOLD    "\033[1m"

static int get_terminal_height(void)
{
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1) {
        return 24;
    }
    return ws.ws_row;
}

static int get_terminal_width(void)
{
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1) {
        return 80;
    }
    return ws.ws_col;
}

static void print_border(int width)
{
    int i;
    printf("%s", ANSI_DIM);
    for (i = 0; i < width && i < 60; i++) {
        putchar('-');
    }
    if (width > 60) printf("...");
    printf("%s", ANSI_RESET);
}

int main(void)
{
    int height = get_terminal_height();
    int width = get_terminal_width();
    int scroll_bottom;
    int line;

    scroll_bottom = height - 3;

    printf("\n");
    printf("%s=== Terminal Layout ===%s\n", ANSI_BOLD, ANSI_RESET);
    printf("Terminal: %d cols x %d rows\n", width, height);
    printf("Scroll region: lines 1 to %d\n", scroll_bottom);
    printf("\n");

    printf("%s=== Screen Representation ===%s\n", ANSI_BOLD, ANSI_RESET);
    printf("(showing last 8 lines of terminal)\n\n");

    /* Show lines from height-7 to height */
    for (line = height - 7; line <= height; line++) {
        printf("Line %2d: ", line);

        if (line <= scroll_bottom) {
            /* Scroll region content */
            if (line == scroll_bottom) {
                printf("[last line of scroll region - content ends here]");
            } else {
                printf("[scroll region - AI responses, user messages go here]");
            }
        } else if (line == height - 2) {
            /* Top border */
            printf("[TOP BORDER]    ");
            print_border(40);
        } else if (line == height - 1) {
            /* Prompt line */
            printf("[PROMPT LINE]   > _  (cursor here for input)");
        } else if (line == height) {
            /* Bottom border */
            printf("[BOTTOM BORDER] ");
            print_border(40);
        }

        printf("\n");
    }

    printf("\n");
    printf("%s=== Key Points ===%s\n", ANSI_BOLD, ANSI_RESET);
    printf("1. Scroll region: lines 1-%d (all content goes here)\n", scroll_bottom);
    printf("2. Top border: line %d (height - 2)\n", height - 2);
    printf("3. Input prompt: line %d (height - 1) - user types HERE\n", height - 1);
    printf("4. Bottom border: line %d (height) - BELOW the input line\n", height);
    printf("\n");

    printf("%s=== Visual Mockup ===%s\n\n", ANSI_BOLD, ANSI_RESET);

    /* Print visual mockup */
    printf("  ... (earlier content) ...\n");
    printf("  \n");
    printf("  * AI: Here's my response about your question.\n");
    printf("    This is a multi-line response that appears\n");
    printf("    in the scroll region above the prompt.\n");
    printf("  \n");
    printf("  %s> What you typed earlier%s\n", ANSI_DIM, ANSI_RESET);
    printf("  \n");
    print_border(width);
    printf("  <- TOP BORDER (line %d)\n", height - 2);
    printf("> _");
    for (line = 0; line < 50; line++) putchar(' ');
    printf("  <- PROMPT (line %d)\n", height - 1);
    print_border(width);
    printf("  <- BOTTOM BORDER (line %d)\n", height);

    printf("\n");
    printf("The bottom border IS at the very bottom of the terminal,\n");
    printf("BELOW the input line where you type.\n");
    printf("\n");

    return 0;
}
