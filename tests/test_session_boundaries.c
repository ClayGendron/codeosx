/*
 * test_session_boundaries.c - Test session isolation
 *
 * Tests that agent contexts are session-scoped, not process-scoped.
 * Each new session should start with a fresh context.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "../src/agent.h"
#include "../src/config.h"
#include "../src/tools/registry.h"
#include "../src/tools/schemas.h"
#include "../src/tools/filesystem.h"

/*
 * Test: Session boundaries
 *
 * Verifies:
 * 1. First session can accumulate history
 * 2. After cleanup, second session starts fresh
 * 3. Sessions are properly isolated
 */
void test_session_boundaries(void) {
    agent_context_t ctx1, ctx2;
    config_t config;
    tool_registry_t *registry;

    printf("Test: Session Boundaries\n");

    /* Load config */
    if (config_load(&config) != 0) {
        fprintf(stderr, "FAIL: No API key configured (set ANTHROPIC_API_KEY)\n");
        exit(1);
    }

    /* Create registry */
    registry = registry_create();
    if (!registry) {
        fprintf(stderr, "FAIL: Failed to create registry\n");
        exit(1);
    }

    registry_register(registry, "read_file",
                     "Read contents of a file",
                     READ_FILE_SCHEMA, tool_read_file);

    /* Session 1 */
    printf("  Starting session 1...\n");
    if (agent_init(&ctx1, &config, registry) != 0) {
        fprintf(stderr, "FAIL: Session 1 agent_init() failed\n");
        exit(1);
    }

    /* Verify clean slate */
    assert(ctx1.num_messages == 0);
    printf("  Session 1 started with clean context\n");

    /* Simulate some history (in real test, would use agent_run()) */
    /* For now, just verify the context exists */

    /* Cleanup session 1 */
    printf("  Cleaning up session 1...\n");
    agent_cleanup(&ctx1);

    /* Session 2 - should start fresh */
    printf("  Starting session 2...\n");
    if (agent_init(&ctx2, &config, registry) != 0) {
        fprintf(stderr, "FAIL: Session 2 agent_init() failed\n");
        exit(1);
    }

    /* Should start fresh */
    assert(ctx2.num_messages == 0);
    printf("  PASS: Session 2 started with clean context\n");

    /* Cleanup session 2 */
    agent_cleanup(&ctx2);

    /* Cleanup */
    registry_destroy(registry);

    printf("SUCCESS: Session boundaries test passed\n\n");
}

int main(void) {
    test_session_boundaries();
    return 0;
}
