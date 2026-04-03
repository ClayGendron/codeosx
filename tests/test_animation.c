/* Test script to diagnose animation issues */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    int is_tty;
    char *term;

    printf("=== Animation Diagnostic Test ===\n\n");

    /* Check if stdout is a TTY */
    is_tty = isatty(STDOUT_FILENO);
    printf("isatty(STDOUT_FILENO) = %d\n", is_tty);
    printf("  - 1 means real terminal (animation should play)\n");
    printf("  - 0 means piped/redirected (animation should be skipped)\n\n");

    /* Check TERM environment variable */
    term = getenv("TERM");
    printf("TERM = \"%s\"\n", term ? term : "(null)");
    printf("  - 'dumb' or empty means no animation\n");
    printf("  - 'xterm', 'xterm-256color', etc. means animation OK\n\n");

    /* Check if stdin is a TTY */
    printf("isatty(STDIN_FILENO) = %d\n", isatty(STDIN_FILENO));
    printf("isatty(STDERR_FILENO) = %d\n\n", isatty(STDERR_FILENO));

    /* Test escape sequence output */
    printf("=== Testing Escape Sequences ===\n\n");

    if (is_tty) {
        printf("This is a real terminal. Testing clear screen...\n");
        printf("You should see this line get REPLACED by 'AFTER CLEAR'.\n");
        printf("Press Enter to test...");
        fflush(stdout);
        getchar();

        /* Clear screen */
        fflush(stdout);
        printf("\033[2J\033[H");
        fflush(stdout);

        printf("AFTER CLEAR - If you see this at the TOP of the screen,\n");
        printf("and the previous text is GONE, then escape sequences work.\n\n");
        printf("If you see both this AND the previous text, escape sequences\n");
        printf("are NOT being interpreted correctly.\n\n");
    } else {
        printf("NOT a real terminal - escape sequences won't work.\n");
        printf("Animation should be skipped in this case.\n\n");

        printf("Raw escape sequence (should see gibberish if not interpreted):\n");
        printf(">>>\\033[2J\\033[H<<<\n");
        printf(">>>\033[2J\033[H<<<\n\n");
    }

    /* Show what the animation logic should do */
    printf("=== Animation Decision ===\n\n");
    if (!is_tty) {
        printf("DECISION: Skip animation (stdout is not a TTY)\n");
    } else if (term == NULL || strcmp(term, "dumb") == 0 || term[0] == '\0') {
        printf("DECISION: Skip animation (TERM is dumb or empty)\n");
    } else {
        printf("DECISION: Play animation (TTY detected, TERM=%s)\n", term);
    }

    printf("\n=== End of Diagnostic ===\n");

    return 0;
}
