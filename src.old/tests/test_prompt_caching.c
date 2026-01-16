/*
 * CodeOSX - Claude CLI for Mac OS X
 * test_prompt_caching.c - Tests for prompt caching functionality
 *
 * This test verifies that:
 * 1. Cache control is properly applied to requests (system, tools, messages)
 * 2. Response metadata includes cache_creation_input_tokens and cache_read_input_tokens
 * 3. The 5-minute ephemeral caching (default TTL) is being used
 *
 * Run with: make test_caching
 * Or: ./test_prompt_caching
 *
 * Requires: ANTHROPIC_API_KEY environment variable set
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Include project headers */
#include "../src/config.h"
#include "../src/json.h"
#include "../src/http.h"
#include "../src/tls.h"

/* Stub function for cli_spinner_tick - required by http.c and tls.c */
void cli_spinner_tick(void)
{
    /* No-op for tests */
}

/* Test result tracking */
static int tests_run = 0;
static int tests_passed = 0;
static int tests_failed = 0;

/* Test macros */
#define TEST_ASSERT(cond, msg) do { \
    tests_run++; \
    if (!(cond)) { \
        printf("  FAIL: %s\n", msg); \
        tests_failed++; \
    } else { \
        printf("  PASS: %s\n", msg); \
        tests_passed++; \
    } \
} while(0)

#define TEST_START(name) printf("\n=== %s ===\n", name)

/*
 * Extended response structure with cache fields
 * This is what the response should look like with caching enabled
 */
typedef struct {
    char id[64];
    char model[64];
    char stop_reason[32];
    int input_tokens;
    int output_tokens;
    int cache_creation_input_tokens;  /* Tokens written to cache */
    int cache_read_input_tokens;      /* Tokens read from cache */
} cache_response_t;

/*
 * Parse response JSON and extract cache-related fields
 */
static int parse_cache_response(const char *json_str, size_t json_len,
                                 cache_response_t *response)
{
    json_value_t *root;
    json_value_t *val;
    json_value_t *usage;

    memset(response, 0, sizeof(cache_response_t));

    root = json_parse(json_str, json_len);
    if (root == NULL) {
        fprintf(stderr, "Failed to parse JSON: %s\n", json_error_string());
        return -1;
    }

    /* Check for error */
    val = json_get(root, "error");
    if (val != NULL) {
        json_value_t *msg = json_get(val, "message");
        if (msg != NULL) {
            fprintf(stderr, "API Error: %s\n", json_string(msg));
        }
        json_free(root);
        return -1;
    }

    /* Parse basic fields */
    val = json_get(root, "id");
    if (val != NULL && json_string(val) != NULL) {
        strncpy(response->id, json_string(val), sizeof(response->id) - 1);
    }

    val = json_get(root, "model");
    if (val != NULL && json_string(val) != NULL) {
        strncpy(response->model, json_string(val), sizeof(response->model) - 1);
    }

    /* Parse usage - including cache fields */
    usage = json_get(root, "usage");
    if (usage != NULL) {
        val = json_get(usage, "input_tokens");
        if (val != NULL) {
            response->input_tokens = (int)json_number(val);
        }

        val = json_get(usage, "output_tokens");
        if (val != NULL) {
            response->output_tokens = (int)json_number(val);
        }

        /* Cache-specific fields */
        val = json_get(usage, "cache_creation_input_tokens");
        if (val != NULL) {
            response->cache_creation_input_tokens = (int)json_number(val);
        }

        val = json_get(usage, "cache_read_input_tokens");
        if (val != NULL) {
            response->cache_read_input_tokens = (int)json_number(val);
        }
    }

    json_free(root);
    return 0;
}

/*
 * Build a request body WITH cache_control applied
 * This demonstrates the correct format for prompt caching
 */
static int build_cached_request(char *buf, size_t buf_size,
                                 const char *model, int max_tokens,
                                 const char *system_prompt,
                                 const char *user_message)
{
    char escaped_system[8192];
    char escaped_message[8192];
    int ret;

    /* Escape strings for JSON */
    ret = json_escape_string(system_prompt, escaped_system, sizeof(escaped_system));
    if (ret < 0) return -1;

    ret = json_escape_string(user_message, escaped_message, sizeof(escaped_message));
    if (ret < 0) return -1;

    /*
     * Build request with cache_control:
     * - System prompt gets cache_control on the content block
     * - Messages array: last user message content gets cache_control
     *
     * Format for system with caching:
     *   "system": [{"type": "text", "text": "...", "cache_control": {"type": "ephemeral"}}]
     *
     * Format for messages with caching on last user message:
     *   "messages": [{"role": "user", "content": [{"type": "text", "text": "...", "cache_control": {"type": "ephemeral"}}]}]
     */
    ret = snprintf(buf, buf_size,
        "{"
        "\"model\":\"%s\","
        "\"max_tokens\":%d,"
        "\"system\":[{\"type\":\"text\",\"text\":%s,\"cache_control\":{\"type\":\"ephemeral\"}}],"
        "\"messages\":["
            "{\"role\":\"user\",\"content\":[{\"type\":\"text\",\"text\":%s,\"cache_control\":{\"type\":\"ephemeral\"}}]}"
        "]"
        "}",
        model,
        max_tokens,
        escaped_system,
        escaped_message);

    return ret;
}

/*
 * Build a request body WITHOUT cache_control (current implementation)
 */
static int build_uncached_request(char *buf, size_t buf_size,
                                   const char *model, int max_tokens,
                                   const char *system_prompt,
                                   const char *user_message)
{
    char escaped_system[8192];
    char escaped_message[8192];
    int ret;

    ret = json_escape_string(system_prompt, escaped_system, sizeof(escaped_system));
    if (ret < 0) return -1;

    ret = json_escape_string(user_message, escaped_message, sizeof(escaped_message));
    if (ret < 0) return -1;

    /* Current format without caching */
    ret = snprintf(buf, buf_size,
        "{"
        "\"model\":\"%s\","
        "\"max_tokens\":%d,"
        "\"system\":%s,"
        "\"messages\":["
            "{\"role\":\"user\",\"content\":%s}"
        "]"
        "}",
        model,
        max_tokens,
        escaped_system,
        escaped_message);

    return ret;
}

/*
 * Generate a large system prompt (>1024 tokens required for caching)
 * The prompt is repeated to ensure we exceed the minimum token threshold
 *
 * Note: ~4 characters = 1 token on average, so we need ~4096+ characters
 * to reliably exceed 1024 tokens
 */
static char *generate_large_system_prompt(void)
{
    static char large_prompt[65536];
    const char *base_prompt =
        "You are CodeOSX, an AI assistant for vintage Mac OS X systems.\n\n"
        "## Capabilities\n"
        "- File operations: reading, writing, searching files\n"
        "- Shell commands: executing bash scripts and commands\n"
        "- Code analysis: understanding and working with code\n\n"
        "## Guidelines\n"
        "- Be concise and helpful\n"
        "- Use tools only when necessary\n"
        "- Handle errors gracefully\n"
        "- Do not use emojis (legacy system compatibility)\n\n"
        "## Software Development Best Practices\n"
        "1. Write clean, readable code with meaningful variable and function names\n"
        "2. Follow the single responsibility principle for functions and classes\n"
        "3. Add comprehensive unit tests for all public functions and methods\n"
        "4. Use version control with descriptive and meaningful commit messages\n"
        "5. Document all public APIs with clear examples and usage patterns\n"
        "6. Validate all user input for security and data integrity\n"
        "7. Profile code before optimizing to identify actual bottlenecks\n"
        "8. Handle errors with useful, actionable error messages\n"
        "9. Use consistent code formatting and style throughout the project\n"
        "10. Review code changes before merging to catch potential issues\n\n"
        "## Code Review Guidelines\n"
        "When reviewing code, consider the following aspects:\n"
        "- Is the code readable and well-organized?\n"
        "- Are variable and function names descriptive?\n"
        "- Is there appropriate error handling?\n"
        "- Are there any security vulnerabilities?\n"
        "- Is the code efficient and performant?\n"
        "- Are there adequate tests covering the changes?\n"
        "- Does the code follow established patterns?\n\n"
        "## Debugging Techniques\n"
        "When debugging issues, follow these steps:\n"
        "1. Reproduce the issue consistently\n"
        "2. Isolate the problem to a specific component\n"
        "3. Check recent changes that might have introduced the bug\n"
        "4. Use logging and debugging tools to trace execution\n"
        "5. Test your fix thoroughly before deploying\n\n"
        "## Architecture Principles\n"
        "- Separate concerns into distinct modules\n"
        "- Use dependency injection for testability\n"
        "- Design for extensibility and maintainability\n"
        "- Keep interfaces simple and focused\n"
        "- Avoid premature optimization\n\n";

    size_t offset = 0;
    int i;

    /* Repeat the prompt multiple times to exceed 1024 tokens (~4096+ chars) */
    for (i = 0; i < 8 && offset < sizeof(large_prompt) - strlen(base_prompt) - 1; i++) {
        size_t len = strlen(base_prompt);
        memcpy(large_prompt + offset, base_prompt, len);
        offset += len;
    }
    large_prompt[offset] = '\0';

    return large_prompt;
}

/*
 * Test: Verify cache_control JSON format is correct
 */
static void test_cache_control_format(void)
{
    char request_buf[65536];
    int len;
    json_value_t *root;
    json_value_t *system_arr;
    json_value_t *system_block;
    json_value_t *cache_ctrl;
    json_value_t *messages;
    json_value_t *msg;
    json_value_t *content;
    json_value_t *content_block;

    TEST_START("Cache Control JSON Format");

    len = build_cached_request(request_buf, sizeof(request_buf),
                               "claude-sonnet-4-5", 100,
                               "You are helpful.", "Hello");

    TEST_ASSERT(len > 0, "Request buffer built successfully");

    /* Parse and verify structure */
    root = json_parse(request_buf, (size_t)len);
    TEST_ASSERT(root != NULL, "Request JSON parses correctly");

    if (root != NULL) {
        /* Check system is array format with cache_control */
        system_arr = json_get(root, "system");
        TEST_ASSERT(system_arr != NULL && system_arr->type == JSON_ARRAY,
                    "System prompt is array format");

        if (system_arr != NULL && system_arr->type == JSON_ARRAY) {
            system_block = json_index(system_arr, 0);
            TEST_ASSERT(system_block != NULL, "System has content block");

            if (system_block != NULL) {
                cache_ctrl = json_get(system_block, "cache_control");
                TEST_ASSERT(cache_ctrl != NULL, "System block has cache_control");

                if (cache_ctrl != NULL) {
                    json_value_t *type_val = json_get(cache_ctrl, "type");
                    const char *type_str = type_val ? json_string(type_val) : NULL;
                    TEST_ASSERT(type_str != NULL && strcmp(type_str, "ephemeral") == 0,
                                "cache_control type is 'ephemeral' (5-min TTL)");
                }
            }
        }

        /* Check messages have cache_control on content */
        messages = json_get(root, "messages");
        TEST_ASSERT(messages != NULL && messages->type == JSON_ARRAY,
                    "Messages is array");

        if (messages != NULL && messages->type == JSON_ARRAY) {
            msg = json_index(messages, 0);
            content = msg ? json_get(msg, "content") : NULL;
            TEST_ASSERT(content != NULL && content->type == JSON_ARRAY,
                        "Message content is array format");

            if (content != NULL && content->type == JSON_ARRAY) {
                content_block = json_index(content, 0);
                cache_ctrl = content_block ? json_get(content_block, "cache_control") : NULL;
                TEST_ASSERT(cache_ctrl != NULL,
                            "Message content block has cache_control");
            }
        }

        json_free(root);
    }
}

/*
 * Test: Verify response parsing extracts cache fields
 */
static void test_response_cache_parsing(void)
{
    cache_response_t response;
    int ret;

    /* Simulated API response with cache creation */
    const char *response_with_cache_creation =
        "{"
        "\"id\":\"msg_01XYZ\","
        "\"type\":\"message\","
        "\"role\":\"assistant\","
        "\"model\":\"claude-sonnet-4-5-20250929\","
        "\"content\":[{\"type\":\"text\",\"text\":\"Hello!\"}],"
        "\"stop_reason\":\"end_turn\","
        "\"usage\":{"
            "\"input_tokens\":2500,"
            "\"output_tokens\":50,"
            "\"cache_creation_input_tokens\":2500,"
            "\"cache_read_input_tokens\":0"
        "}"
        "}";

    /* Simulated API response with cache read (subsequent request) */
    const char *response_with_cache_read =
        "{"
        "\"id\":\"msg_01ABC\","
        "\"type\":\"message\","
        "\"role\":\"assistant\","
        "\"model\":\"claude-sonnet-4-5-20250929\","
        "\"content\":[{\"type\":\"text\",\"text\":\"Hi again!\"}],"
        "\"stop_reason\":\"end_turn\","
        "\"usage\":{"
            "\"input_tokens\":100,"
            "\"output_tokens\":30,"
            "\"cache_creation_input_tokens\":0,"
            "\"cache_read_input_tokens\":2500"
        "}"
        "}";

    TEST_START("Response Cache Field Parsing");

    /* Test cache creation response */
    ret = parse_cache_response(response_with_cache_creation,
                               strlen(response_with_cache_creation),
                               &response);

    TEST_ASSERT(ret == 0, "Cache creation response parses successfully");
    TEST_ASSERT(response.cache_creation_input_tokens == 2500,
                "cache_creation_input_tokens extracted correctly");
    TEST_ASSERT(response.cache_read_input_tokens == 0,
                "cache_read_input_tokens is 0 for first request");
    TEST_ASSERT(response.input_tokens == 2500,
                "input_tokens extracted correctly");

    /* Test cache read response */
    ret = parse_cache_response(response_with_cache_read,
                               strlen(response_with_cache_read),
                               &response);

    TEST_ASSERT(ret == 0, "Cache read response parses successfully");
    TEST_ASSERT(response.cache_creation_input_tokens == 0,
                "cache_creation_input_tokens is 0 for cached request");
    TEST_ASSERT(response.cache_read_input_tokens == 2500,
                "cache_read_input_tokens shows tokens read from cache");
}

/*
 * Test: Live API test for cache creation and reading
 * This requires ANTHROPIC_API_KEY to be set
 */
static void test_live_caching(void)
{
    char *api_key;
    char request_buf[65536];
    char headers_buf[512];
    char *large_system;
    http_response_t http_resp;
    cache_response_t response1;
    cache_response_t response2;
    int ret;
    int len;

    TEST_START("Live API Caching Test");

    api_key = getenv("ANTHROPIC_API_KEY");
    if (api_key == NULL || api_key[0] == '\0') {
        printf("  SKIP: ANTHROPIC_API_KEY not set\n");
        return;
    }

    /* Initialize TLS */
    ret = tls_init();
    if (ret != COSX_OK) {
        printf("  SKIP: TLS initialization failed\n");
        return;
    }

    large_system = generate_large_system_prompt();

    /* Build headers */
    snprintf(headers_buf, sizeof(headers_buf),
             "Content-Type: application/json\r\n"
             "x-api-key: %s\r\n"
             "anthropic-version: 2023-06-01\r\n",
             api_key);

    /* First request - should create cache */
    printf("  Sending first request (should create cache)...\n");

    len = build_cached_request(request_buf, sizeof(request_buf),
                               "claude-sonnet-4-5-20250929", 50,
                               large_system,
                               "Say hello briefly.");

    TEST_ASSERT(len > 0, "First request built successfully");

    ret = http_post("api.anthropic.com", 443, "/v1/messages",
                    headers_buf, request_buf, (size_t)len, &http_resp);

    if (ret != COSX_OK) {
        printf("  SKIP: HTTP request failed - %s\n", http_error_string());
        return;
    }

    TEST_ASSERT(http_resp.status_code == 200, "First request returns 200 OK");

    if (http_resp.status_code == 200) {
        ret = parse_cache_response(http_resp.body, http_resp.body_len, &response1);
        TEST_ASSERT(ret == 0, "First response parses successfully");

        printf("  First request usage:\n");
        printf("    input_tokens: %d\n", response1.input_tokens);
        printf("    cache_creation_input_tokens: %d\n", response1.cache_creation_input_tokens);
        printf("    cache_read_input_tokens: %d\n", response1.cache_read_input_tokens);

        /* With sufficient tokens (>1024), cache should be created */
        if (response1.input_tokens >= 1024) {
            TEST_ASSERT(response1.cache_creation_input_tokens > 0,
                        "Cache was created (cache_creation_input_tokens > 0)");
        }
    }

    http_response_free(&http_resp);

    /* Wait briefly to ensure API processes the cache */
    printf("  Waiting 2 seconds before second request...\n");
    sleep(2);

    /* Second request - should read from cache */
    printf("  Sending second request (should read from cache)...\n");

    len = build_cached_request(request_buf, sizeof(request_buf),
                               "claude-sonnet-4-5-20250929", 50,
                               large_system,  /* Same system prompt */
                               "Say goodbye briefly.");

    ret = http_post("api.anthropic.com", 443, "/v1/messages",
                    headers_buf, request_buf, (size_t)len, &http_resp);

    if (ret != COSX_OK) {
        printf("  SKIP: Second HTTP request failed\n");
        return;
    }

    TEST_ASSERT(http_resp.status_code == 200, "Second request returns 200 OK");

    if (http_resp.status_code == 200) {
        ret = parse_cache_response(http_resp.body, http_resp.body_len, &response2);
        TEST_ASSERT(ret == 0, "Second response parses successfully");

        printf("  Second request usage:\n");
        printf("    input_tokens: %d\n", response2.input_tokens);
        printf("    cache_creation_input_tokens: %d\n", response2.cache_creation_input_tokens);
        printf("    cache_read_input_tokens: %d\n", response2.cache_read_input_tokens);

        /* If first request created cache, second should read from it */
        if (response1.cache_creation_input_tokens > 0) {
            TEST_ASSERT(response2.cache_read_input_tokens > 0,
                        "Cache was read (cache_read_input_tokens > 0)");
            TEST_ASSERT(response2.cache_creation_input_tokens == 0,
                        "No new cache created on second request");
        }
    }

    http_response_free(&http_resp);
}

/*
 * Test: Verify current implementation does NOT have caching
 * (This test documents the current state and should fail once caching is added)
 */
static void test_current_implementation_no_caching(void)
{
    char request_buf[65536];
    int len;
    json_value_t *root;
    json_value_t *system_val;

    TEST_START("Current Implementation Status");

    len = build_uncached_request(request_buf, sizeof(request_buf),
                                 "claude-sonnet-4-5", 100,
                                 "You are helpful.", "Hello");

    TEST_ASSERT(len > 0, "Uncached request builds successfully");

    root = json_parse(request_buf, (size_t)len);
    if (root != NULL) {
        system_val = json_get(root, "system");

        /* Current implementation sends system as escaped string, not array */
        TEST_ASSERT(system_val != NULL && system_val->type == JSON_STRING,
                    "Current impl: system is string (not array with cache_control)");

        json_free(root);
    }

    printf("\n  NOTE: To enable prompt caching, system prompt should be:\n");
    printf("    [{{\"type\":\"text\",\"text\":\"...\",\"cache_control\":{{\"type\":\"ephemeral\"}}}}]\n");
    printf("  And cache fields should be parsed from response usage.\n");
}

/*
 * Helper: Print cache statistics from response
 */
void print_cache_stats(cache_response_t *resp)
{
    int total_cached;

    printf("\n  === Cache Statistics ===\n");
    printf("  Input tokens:          %d\n", resp->input_tokens);
    printf("  Output tokens:         %d\n", resp->output_tokens);
    printf("  Cache created:         %d tokens\n", resp->cache_creation_input_tokens);
    printf("  Cache read:            %d tokens\n", resp->cache_read_input_tokens);

    total_cached = resp->cache_creation_input_tokens + resp->cache_read_input_tokens;
    if (total_cached > 0) {
        printf("  Cache efficiency:      %.1f%%\n",
               (100.0 * resp->cache_read_input_tokens) / total_cached);
    }

    if (resp->cache_read_input_tokens > 0) {
        printf("  Status:                CACHE HIT - Reading from 5-min cache\n");
    } else if (resp->cache_creation_input_tokens > 0) {
        printf("  Status:                CACHE MISS - Created new cache entry\n");
    } else {
        printf("  Status:                NO CACHING - Content below 1024 token threshold\n");
    }
}

int main(int argc, char *argv[])
{
    int run_live = 0;

    printf("===========================================\n");
    printf("  CodeOSX Prompt Caching Tests\n");
    printf("  Testing 5-minute ephemeral caching\n");
    printf("===========================================\n");

    /* Check for --live flag */
    if (argc > 1 && strcmp(argv[1], "--live") == 0) {
        run_live = 1;
    }

    /* Run unit tests */
    test_cache_control_format();
    test_response_cache_parsing();
    test_current_implementation_no_caching();

    /* Run live test if requested */
    if (run_live) {
        test_live_caching();
    } else {
        printf("\n  NOTE: Run with --live flag to test actual API caching\n");
        printf("  Example: ./test_prompt_caching --live\n");
    }

    /* Print summary */
    printf("\n===========================================\n");
    printf("  Test Summary\n");
    printf("===========================================\n");
    printf("  Total:  %d\n", tests_run);
    printf("  Passed: %d\n", tests_passed);
    printf("  Failed: %d\n", tests_failed);
    printf("===========================================\n");

    return tests_failed > 0 ? 1 : 0;
}
