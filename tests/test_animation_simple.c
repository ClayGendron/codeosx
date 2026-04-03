/* Simple animation test - see if frames overwrite or accumulate */

#include <stdio.h>
#include <unistd.h>

int main(void)
{
    int frame;

    printf("Testing animation overwrite...\n");
    printf("You should see a counter that updates IN PLACE.\n");
    printf("If you see multiple lines, animation is broken.\n");
    printf("\nStarting in 2 seconds...\n");
    fflush(stdout);
    sleep(2);

    /* Clear screen once */
    printf("\033[2J\033[H");
    fflush(stdout);

    for (frame = 0; frame < 10; frame++) {
        /* Move to home position */
        printf("\033[H");

        /* Clear line and print frame */
        printf("\033[2KFrame: %d\n", frame);
        printf("\033[2K==========\n");
        printf("\033[2K\n");
        printf("\033[2KThis text should stay in place.\n");
        printf("\033[2KNot scroll down.\n");

        fflush(stdout);
        usleep(300000);  /* 300ms */
    }

    printf("\n\nDone! Did the counter update in place?\n");
    printf("Or did you see 10 separate counters?\n");

    return 0;
}
