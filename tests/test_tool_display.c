/* Test Tool Display System
 * Shows what the tool display looks like for all tools
 */

#include "../src/tool_display.h"
#include <stdio.h>

int main(void) {
    printf("Testing Tool Display System\n");
    printf("===========================\n");

    /* Test bash */
    printf("\n--- bash tool ---\n");
    tool_display_before("bash", "{\"command\":\"git status\"}");
    tool_display_after("bash", "\"Command output here\"", 0, 0.15);

    /* Test read_file */
    printf("\n--- read_file tool ---\n");
    tool_display_before("read_file", "{\"path\":\"/Users/test/main.c\"}");
    tool_display_after("read_file", "\"Line 1\\nLine 2\\nLine 3\\n\"", 0, 0.02);

    /* Test write_file */
    printf("\n--- write_file tool ---\n");
    tool_display_before("write_file", "{\"path\":\"/Users/test/output.txt\"}");
    tool_display_after("write_file", "{\"bytes_written\":256}", 0, 0.01);

    /* Test edit_file */
    printf("\n--- edit_file tool ---\n");
    tool_display_before("edit_file", "{\"path\":\"/Users/test/config.json\"}");
    tool_display_after("edit_file", "\"File edited successfully\"", 0, 0.03);

    /* Test list_directory */
    printf("\n--- list_directory tool ---\n");
    tool_display_before("list_directory", "{\"path\":\"src/\"}");
    tool_display_after("list_directory", "[\"main.c\",\"config.c\",\"util.c\"]", 0, 0.01);

    /* Test grep */
    printf("\n--- grep tool ---\n");
    tool_display_before("grep", "{\"pattern\":\"TODO\"}");
    tool_display_after("grep", "[\"file1.c:10\",\"file2.c:25\"]", 0, 0.05);

    /* Test glob */
    printf("\n--- glob tool ---\n");
    tool_display_before("glob", "{\"pattern\":\"*.c\"}");
    tool_display_after("glob", "[\"main.c\",\"config.c\",\"util.c\"]", 0, 0.01);

    /* Test todos_write */
    printf("\n--- todos_write tool ---\n");
    tool_display_before("todos_write", "{\"todos\":[{\"content\":\"Task 1\"},{\"content\":\"Task 2\"}]}");
    tool_display_after("todos_write", "\"Todos updated\"", 0, 0.01);

    /* Test ask_user */
    printf("\n--- ask_user tool ---\n");
    tool_display_before("ask_user", "{\"questions\":[{\"question\":\"Choose one?\"}]}");
    tool_display_after("ask_user", "{\"selected\":\"Option 1\"}", 0, 5.2);

    /* Test error case */
    printf("\n--- Error case ---\n");
    tool_display_before("bash", "{\"command\":\"invalid_command\"}");
    tool_display_after("bash", "\"Command not found\"", 1, 0.01);

    printf("\n\nAll tool display tests completed!\n");
    return 0;
}
