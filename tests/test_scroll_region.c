/* Visual Test - Scroll Region Prompt Area
 * Tests the actual scroll region behavior
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>

/* ANSI codes */
#define ANSI_DIM     "\033[2m"
#define ANSI_RESET   "\033[0m"

/* Terminal functions */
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

static void move_cursor(int row, int col)
{
    printf("\033[%d;%dH", row, col);
}

static void clear_line(void)
{
    printf("\033[2K");
}

static void set_scroll_region(int top, int bottom)
{
    printf("\033[%d;%dr", top, bottom);
}

static void reset_scroll_region(void)
{
    printf("\033[r");
}

static void clear_screen(void)
{
    printf("\033[2J\033[H");
}

/* Draw bordered prompt area */
static void draw_prompt_area(void)
{
    int height = get_terminal_height();
    int width = get_terminal_width();
    int i;

    /* Clear all 3 lines of the prompt area first */
    move_cursor(height - 2, 1);
    clear_line();
    move_cursor(height - 1, 1);
    clear_line();
    move_cursor(height, 1);
    clear_line();

    /* Top border */
    move_cursor(height - 2, 1);
    printf("%s", ANSI_DIM);
    for (i = 0; i < width; i++) putchar('-');
    printf("%s", ANSI_RESET);

    /* Prompt line */
    move_cursor(height - 1, 1);
    printf("> ");

    /* Bottom border */
    move_cursor(height, 1);
    printf("%s", ANSI_DIM);
    for (i = 0; i < width; i++) putchar('-');
    printf("%s", ANSI_RESET);

    /* Position cursor after "> " on prompt line */
    move_cursor(height - 1, 3);
    fflush(stdout);
}

int main(void)
{
    int height = get_terminal_height();
    int width = get_terminal_width();
    int i;

    printf("Terminal size: %d x %d\n", width, height);
    printf("Press Enter to see the bordered prompt area...\n");
    getchar();

    /* Clear and set up */
    clear_screen();

    /* Print some content at the top */
    printf("=== CodeOSX Visual Test ===\n\n");
    printf("This text is in the scroll region.\n");
    printf("The bordered prompt should appear at the bottom.\n");
    printf("\n");
    printf("Scroll region: lines 1-%d\n", height - 3);
    printf("Top border: line %d\n", height - 2);
    printf("Prompt: line %d\n", height - 1);
    printf("Bottom border: line %d\n", height);
    printf("\n");

    /* Set up scroll region */
    set_scroll_region(1, height - 3);

    /* Draw bordered prompt */
    draw_prompt_area();

    /* Wait for user to see it */
    /* Note: Can't use fgets here because cursor is positioned for prompt */
    /* Just wait a bit */
    printf("(visible for 3 seconds...)");
    fflush(stdout);
    sleep(3);

    /* Clean up */
    reset_scroll_region();
    move_cursor(height, 1);
    printf("\n");

    printf("Test complete. Did you see:\n");
    printf("  1. Top border (dim dashes) at the bottom area?\n");
    printf("  2. \"> \" prompt below the top border?\n");
    printf("  3. Bottom border (dim dashes) at the very bottom?\n");
    printf("\n");

    return 0;
}
