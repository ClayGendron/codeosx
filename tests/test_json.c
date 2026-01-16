/*
 * test_json.c - cJSON library test
 *
 * Tests JSON parsing and generation
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/cJSON.h"

int main(void) {
    cJSON *root;
    cJSON *type_item;
    cJSON *text_item;
    char *rendered;

    printf("Testing cJSON library...\n");

    /* Test 1: Parse JSON */
    printf("\nTest 1: Parse JSON\n");
    root = cJSON_Parse("{\"type\":\"text\",\"text\":\"Hello world\"}");
    if (root == NULL) {
        printf("  FAIL: Could not parse JSON\n");
        return 1;
    }
    printf("  PASS: JSON parsed successfully\n");

    /* Test 2: Extract values */
    printf("\nTest 2: Extract values from JSON\n");
    type_item = cJSON_GetObjectItemCaseSensitive(root, "type");
    text_item = cJSON_GetObjectItemCaseSensitive(root, "text");

    if (!cJSON_IsString(type_item) || !cJSON_IsString(text_item)) {
        printf("  FAIL: Could not extract string values\n");
        cJSON_Delete(root);
        return 1;
    }

    printf("  Type: %s\n", type_item->valuestring);
    printf("  Text: %s\n", text_item->valuestring);

    if (strcmp(type_item->valuestring, "text") == 0 &&
        strcmp(text_item->valuestring, "Hello world") == 0) {
        printf("  PASS: Values extracted correctly\n");
    } else {
        printf("  FAIL: Values incorrect\n");
        cJSON_Delete(root);
        return 1;
    }

    cJSON_Delete(root);

    /* Test 3: Create JSON */
    printf("\nTest 3: Create JSON\n");
    root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "model", "claude-sonnet-4-5-20250929");
    cJSON_AddNumberToObject(root, "max_tokens", 1024);

    rendered = cJSON_Print(root);
    printf("  Generated JSON: %s\n", rendered);

    if (rendered != NULL) {
        printf("  PASS: JSON created successfully\n");
        free(rendered);
    } else {
        printf("  FAIL: Could not create JSON\n");
        cJSON_Delete(root);
        return 1;
    }

    cJSON_Delete(root);

    printf("\nAll tests PASSED\n");
    return 0;
}
