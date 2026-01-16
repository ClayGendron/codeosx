/*
 * test_config.c - Configuration system test
 *
 * Tests configuration loading and validation
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/config.h"

int main(void) {
    config_t config;
    int result;

    printf("Testing configuration system...\n");

    /* Test 1: Load config without API key (should fail) */
    unsetenv("ANTHROPIC_API_KEY");
    printf("\nTest 1: Load config without API key (should fail)\n");
    result = config_load(&config);
    if (result == -1) {
        printf("  PASS: Correctly rejected missing API key\n");
    } else {
        printf("  FAIL: Should have rejected missing API key\n");
        return 1;
    }

    /* Test 2: Load config with invalid API key (should fail) */
    setenv("ANTHROPIC_API_KEY", "invalid-key", 1);
    printf("\nTest 2: Load config with invalid API key (should fail)\n");
    result = config_load(&config);
    if (result == -1) {
        printf("  PASS: Correctly rejected invalid API key\n");
    } else {
        printf("  FAIL: Should have rejected invalid API key\n");
        return 1;
    }

    /* Test 3: Load config with valid API key (should succeed) */
    setenv("ANTHROPIC_API_KEY", "sk-ant-test1234567890", 1);
    printf("\nTest 3: Load config with valid API key (should succeed)\n");
    result = config_load(&config);
    if (result == 0) {
        printf("  PASS: Correctly loaded valid API key\n");
        printf("  API Key: %s\n", config.api_key);
        printf("  API Host: %s\n", config.api_host);
        printf("  API Port: %d\n", config.api_port);
        printf("  Model: %s\n", config.model);
        printf("  Max Tokens: %d\n", config.max_tokens);
    } else {
        printf("  FAIL: Should have accepted valid API key\n");
        return 1;
    }

    /* Test 4: Validate good API key */
    printf("\nTest 4: Validate good API key\n");
    if (config_validate_api_key("sk-ant-test123")) {
        printf("  PASS: Valid key accepted\n");
    } else {
        printf("  FAIL: Valid key rejected\n");
        return 1;
    }

    /* Test 5: Validate bad API key */
    printf("\nTest 5: Validate bad API key\n");
    if (!config_validate_api_key("invalid")) {
        printf("  PASS: Invalid key rejected\n");
    } else {
        printf("  FAIL: Invalid key accepted\n");
        return 1;
    }

    printf("\nAll tests PASSED\n");
    return 0;
}
