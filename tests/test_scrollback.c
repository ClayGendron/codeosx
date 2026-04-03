/*
 * test_scrollback.c - Test scrollback preservation
 */
#include <stdio.h>
#include <unistd.h>
#include <sys/ioctl.h>

int main(void)
{
    struct winsize w;
    int height, i;

    /* Get terminal height */
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0) {
        height = w.ws_row;
    } else {
        height = 24;
    }

    printf("Terminal height: %d\n", height);
    printf("About to push content into scrollback...\n");
    printf("Press Enter to continue.\n");
    getchar();

    /* Method 1: Just newlines + cursor home (no clear) */
    printf("Testing: %d newlines then cursor home\n", height);
    fflush(stdout);

    for (i = 0; i < height; i++) {
        printf("\n");
    }
    fflush(stdout);

    /* Move cursor to home */
    printf("\033[H");
    fflush(stdout);

    /* Draw something at top */
    printf("\033[2K=== LOGO LINE 1 ===\n");
    printf("\033[2K=== LOGO LINE 2 ===\n");
    printf("\033[2K=== LOGO LINE 3 ===\n");
    printf("\033[2K\n");
    printf("\033[2KScroll UP now to check if history is preserved.\n");
    printf("\033[2KPress Enter to exit.\n");
    fflush(stdout);

    getchar();
    return 0;
}
