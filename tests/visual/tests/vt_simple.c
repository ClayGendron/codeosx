/* Visual Test - Simple ANSI Output
 * Tests basic ANSI color and formatting
 */

#include <stdio.h>

int main(void) {
    /* Test basic colors and formatting */
    printf("\033[1mBold Text\033[0m\n");
    printf("\033[32mGreen Text\033[0m\n");
    printf("\033[31mRed Text\033[0m\n");
    printf("\033[1;33mBold Yellow\033[0m\n");

    /* Test simple box drawing with ASCII */
    printf("\n");
    printf("+--- Test Box ---+\n");
    printf("|                |\n");
    printf("|  Hello World!  |\n");
    printf("|                |\n");
    printf("+----------------+\n");

    return 0;
}
