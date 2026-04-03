/* Test clear screen and cursor positioning */

#include <stdio.h>
#include <unistd.h>

int main(void)
{
    printf("Before clear - this should disappear\n");
    printf("Line 2\n");
    printf("Line 3\n");
    fflush(stdout);

    sleep(1);

    /* Clear screen and home - using write() to avoid buffering */
    write(STDOUT_FILENO, "\033[2J", 4);  /* Clear screen */
    write(STDOUT_FILENO, "\033[H", 3);   /* Home cursor */

    /* This should appear at the VERY TOP of the screen */
    printf("THIS SHOULD BE AT LINE 1 (top of screen)\n");
    printf("Line 2\n");
    printf("Line 3\n");
    printf("Line 4\n");
    printf("Line 5\n");
    fflush(stdout);

    printf("\nIf there are blank lines ABOVE 'THIS SHOULD BE AT LINE 1',\n");
    printf("then clear screen or cursor home is not working.\n");

    return 0;
}
