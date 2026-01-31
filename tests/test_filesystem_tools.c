/*
 * test_filesystem_tools.c - Unit tests for filesystem tools
 *
 * Tests the enhanced OpenCode-compatible filesystem tools
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/tools/filesystem.h"
#include "../src/cJSON.h"

static int tests_run = 0;
static int tests_passed = 0;

#define TEST(name) do { \
    printf("  Testing %s... ", name); \
    tests_run++; \
} while(0)

#define PASS() do { \
    printf("PASS\n"); \
    tests_passed++; \
} while(0)

#define FAIL(msg) do { \
    printf("FAIL: %s\n", msg); \
} while(0)

/*
 * Test read_file with line numbers
 */
static void test_read_file_line_numbers(void) {
    char *result;
    cJSON *json;
    cJSON *content;
    const char *input = "{\"filePath\":\"/Users/claygendron/Git/Repos/codeosx/Makefile\"}";

    TEST("read_file line numbers");

    result = tool_read_file(input, NULL);
    if (!result) {
        FAIL("No result returned");
        return;
    }

    json = cJSON_Parse(result);
    if (!json) {
        FAIL("Invalid JSON");
        free(result);
        return;
    }

    content = cJSON_GetObjectItem(json, "content");
    if (!content || !content->valuestring) {
        FAIL("No content field");
        cJSON_Delete(json);
        free(result);
        return;
    }

    /* Check for line number format "00001| " */
    if (strstr(content->valuestring, "00001| ") == NULL) {
        FAIL("Missing line number format");
        cJSON_Delete(json);
        free(result);
        return;
    }

    /* Check for <file> wrapper */
    if (strstr(content->valuestring, "<file>") == NULL) {
        FAIL("Missing <file> wrapper");
        cJSON_Delete(json);
        free(result);
        return;
    }

    cJSON_Delete(json);
    free(result);
    PASS();
}

/*
 * Test read_file with offset/limit
 */
static void test_read_file_offset_limit(void) {
    char *result;
    cJSON *json;
    cJSON *lines_read;
    const char *input = "{\"filePath\":\"/Users/claygendron/Git/Repos/codeosx/Makefile\", \"offset\": 5, \"limit\": 10}";

    TEST("read_file offset/limit");

    result = tool_read_file(input, NULL);
    if (!result) {
        FAIL("No result returned");
        return;
    }

    json = cJSON_Parse(result);
    if (!json) {
        FAIL("Invalid JSON");
        free(result);
        return;
    }

    lines_read = cJSON_GetObjectItem(json, "lines_read");
    if (!lines_read || !cJSON_IsNumber(lines_read)) {
        FAIL("No lines_read field");
        cJSON_Delete(json);
        free(result);
        return;
    }

    if (lines_read->valueint != 10) {
        FAIL("Wrong lines_read count");
        cJSON_Delete(json);
        free(result);
        return;
    }

    cJSON_Delete(json);
    free(result);
    PASS();
}

/*
 * Test read_file binary detection
 */
static void test_read_file_binary_detection(void) {
    char *result;
    cJSON *json;
    cJSON *success;
    cJSON *error;
    const char *input = "{\"filePath\":\"/Users/claygendron/Git/Repos/codeosx/build/codeosx\"}";

    TEST("read_file binary detection");

    result = tool_read_file(input, NULL);
    if (!result) {
        FAIL("No result returned");
        return;
    }

    json = cJSON_Parse(result);
    if (!json) {
        FAIL("Invalid JSON");
        free(result);
        return;
    }

    success = cJSON_GetObjectItem(json, "success");
    error = cJSON_GetObjectItem(json, "error");

    /* Should fail with binary error */
    if (cJSON_IsTrue(success)) {
        FAIL("Should have failed for binary file");
        cJSON_Delete(json);
        free(result);
        return;
    }

    if (!error || !error->valuestring || strstr(error->valuestring, "binary") == NULL) {
        FAIL("Should mention binary in error");
        cJSON_Delete(json);
        free(result);
        return;
    }

    cJSON_Delete(json);
    free(result);
    PASS();
}

/*
 * Test edit_file multiple match detection
 */
static void test_edit_file_multiple_matches(void) {
    char *result;
    cJSON *json;
    cJSON *success;
    cJSON *error;
    const char *input;
    FILE *fp;

    TEST("edit_file multiple match detection");

    /* Create test file with duplicates */
    fp = fopen("/tmp/test_edit_multi.txt", "w");
    if (!fp) {
        FAIL("Cannot create test file");
        return;
    }
    fprintf(fp, "hello world\nhello again\nhello there\n");
    fclose(fp);

    /* Try to edit without replaceAll */
    input = "{\"filePath\":\"/tmp/test_edit_multi.txt\", \"oldString\": \"hello\", \"newString\": \"hi\"}";
    result = tool_edit_file(input, NULL);

    if (!result) {
        FAIL("No result returned");
        unlink("/tmp/test_edit_multi.txt");
        return;
    }

    json = cJSON_Parse(result);
    if (!json) {
        FAIL("Invalid JSON");
        free(result);
        unlink("/tmp/test_edit_multi.txt");
        return;
    }

    success = cJSON_GetObjectItem(json, "success");
    error = cJSON_GetObjectItem(json, "error");

    /* Should fail with multiple match error */
    if (cJSON_IsTrue(success)) {
        FAIL("Should have failed for multiple matches");
        cJSON_Delete(json);
        free(result);
        unlink("/tmp/test_edit_multi.txt");
        return;
    }

    if (!error || !error->valuestring || strstr(error->valuestring, "times") == NULL) {
        FAIL("Should mention multiple matches in error");
        cJSON_Delete(json);
        free(result);
        unlink("/tmp/test_edit_multi.txt");
        return;
    }

    cJSON_Delete(json);
    free(result);
    unlink("/tmp/test_edit_multi.txt");
    PASS();
}

/*
 * Test edit_file replaceAll
 */
static void test_edit_file_replace_all(void) {
    char *result;
    cJSON *json;
    cJSON *success;
    cJSON *replacements;
    const char *input;
    FILE *fp;

    TEST("edit_file replaceAll");

    /* Create test file with duplicates */
    fp = fopen("/tmp/test_edit_all.txt", "w");
    if (!fp) {
        FAIL("Cannot create test file");
        return;
    }
    fprintf(fp, "hello world\nhello again\nhello there\n");
    fclose(fp);

    /* Edit with replaceAll */
    input = "{\"filePath\":\"/tmp/test_edit_all.txt\", \"oldString\": \"hello\", \"newString\": \"hi\", \"replaceAll\": true}";
    result = tool_edit_file(input, NULL);

    if (!result) {
        FAIL("No result returned");
        unlink("/tmp/test_edit_all.txt");
        return;
    }

    json = cJSON_Parse(result);
    if (!json) {
        FAIL("Invalid JSON");
        free(result);
        unlink("/tmp/test_edit_all.txt");
        return;
    }

    success = cJSON_GetObjectItem(json, "success");
    replacements = cJSON_GetObjectItem(json, "replacements");

    if (!cJSON_IsTrue(success)) {
        FAIL("Should have succeeded with replaceAll");
        cJSON_Delete(json);
        free(result);
        unlink("/tmp/test_edit_all.txt");
        return;
    }

    if (!replacements || !cJSON_IsNumber(replacements) || replacements->valueint != 3) {
        FAIL("Should have made 3 replacements");
        cJSON_Delete(json);
        free(result);
        unlink("/tmp/test_edit_all.txt");
        return;
    }

    cJSON_Delete(json);
    free(result);
    unlink("/tmp/test_edit_all.txt");
    PASS();
}

/*
 * Test glob tool
 */
static void test_glob_tool(void) {
    char *result;
    cJSON *json;
    cJSON *success;
    cJSON *files;
    cJSON *count;
    const char *input = "{\"pattern\": \"*.c\", \"path\": \"/Users/claygendron/Git/Repos/codeosx/src\"}";

    TEST("glob tool");

    result = tool_glob(input, NULL);
    if (!result) {
        FAIL("No result returned");
        return;
    }

    json = cJSON_Parse(result);
    if (!json) {
        FAIL("Invalid JSON");
        free(result);
        return;
    }

    success = cJSON_GetObjectItem(json, "success");
    files = cJSON_GetObjectItem(json, "files");
    count = cJSON_GetObjectItem(json, "count");

    if (!cJSON_IsTrue(success)) {
        FAIL("Should have succeeded");
        cJSON_Delete(json);
        free(result);
        return;
    }

    if (!files || !cJSON_IsArray(files)) {
        FAIL("files should be array");
        cJSON_Delete(json);
        free(result);
        return;
    }

    if (!count || !cJSON_IsNumber(count) || count->valueint == 0) {
        FAIL("Should have found files");
        cJSON_Delete(json);
        free(result);
        return;
    }

    cJSON_Delete(json);
    free(result);
    PASS();
}

int main(void) {
    printf("\n========================================\n");
    printf("Filesystem Tools Unit Tests\n");
    printf("========================================\n\n");

    test_read_file_line_numbers();
    test_read_file_offset_limit();
    test_read_file_binary_detection();
    test_edit_file_multiple_matches();
    test_edit_file_replace_all();
    test_glob_tool();

    printf("\n========================================\n");
    printf("Results: %d/%d tests passed\n", tests_passed, tests_run);
    printf("========================================\n\n");

    return (tests_passed == tests_run) ? 0 : 1;
}
