/* Test Tool Approval UI
 * Shows what the approval prompt looks like
 */

#include "../src/tool_approval.h"
#include <stdio.h>

int main(void) {
    const char *bash_json = "{\"command\":\"rm -rf build/\"}";
    const char *write_json = "{\"path\":\"/etc/hosts\", \"content\":\"test\"}";

    printf("Testing Tool Approval UI\n");
    printf("========================\n\n");

    printf("Test 1: bash command approval\n");
    printf("------------------------------\n");
    if (approval_prompt_user("bash", bash_json)) {
        printf("Result: Approved\n\n");
    } else {
        printf("Result: Denied\n\n");
    }

    printf("Test 2: write_file approval\n");
    printf("---------------------------\n");
    if (approval_prompt_user("write_file", write_json)) {
        printf("Result: Approved\n\n");
    } else {
        printf("Result: Denied\n\n");
    }

    printf("All approval UI tests completed!\n");
    return 0;
}
