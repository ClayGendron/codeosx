/*
 * config.c - Configuration management for CodeOSX
 *
 * Handles loading environment variables, validating API keys,
 * and setting default values for all configuration options.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "config.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/*
 * Validates an API key format.
 */
int config_validate_api_key(const char *api_key) {
    if (!api_key || strlen(api_key) < 10) {
        return 0;
    }
    if (strncmp(api_key, "sk-ant-", 7) != 0) {
        return 0;
    }
    return 1;
}

/*
 * Loads configuration from environment variables.
 */
int config_load(config_t *config) {
    char *api_key;
    char *host;
    char *port;
    char *use_https;
    char *model;
    char *max_tokens;
    char *max_iterations;

    /* Clear config struct */
    memset(config, 0, sizeof(config_t));

    /* Load API key (required) */
    api_key = getenv("ANTHROPIC_API_KEY");
    if (!api_key || !config_validate_api_key(api_key)) {
        fprintf(stderr, "Error: ANTHROPIC_API_KEY not set or invalid\n");
        fprintf(stderr, "Please set your API key: export ANTHROPIC_API_KEY=sk-ant-...\n");
        return -1;
    }
    strncpy(config->api_key, api_key, MAX_API_KEY_LEN - 1);
    config->api_key[MAX_API_KEY_LEN - 1] = '\0';

    /* Load API host (default: api.anthropic.com) */
    host = getenv("CODEOSX_API_HOST");
    strncpy(config->api_host, host ? host : "api.anthropic.com", MAX_HOST_LEN - 1);
    config->api_host[MAX_HOST_LEN - 1] = '\0';

    /* Load API port (default: 443) */
    port = getenv("CODEOSX_API_PORT");
    config->api_port = port ? atoi(port) : 443;

    /* Load HTTPS flag (default: 1) */
    use_https = getenv("CODEOSX_USE_HTTPS");
    config->use_https = use_https ? atoi(use_https) : 1;

    /* Load model (default: claude-sonnet-4-5-20250929) */
    model = getenv("CODEOSX_MODEL");
    strncpy(config->model, model ? model : "claude-sonnet-4-5-20250929", MAX_MODEL_LEN - 1);
    config->model[MAX_MODEL_LEN - 1] = '\0';

    /* Load max tokens (default: 4096) */
    max_tokens = getenv("CODEOSX_MAX_TOKENS");
    config->max_tokens = max_tokens ? atoi(max_tokens) : 4096;

    /* Load prompt caching (default: 1) */
    config->prompt_caching = 1;

    /* Load max iterations (default: 25) */
    max_iterations = getenv("CODEOSX_MAX_ITERATIONS");
    config->max_iterations = max_iterations ? atoi(max_iterations) : 25;

    /* Set default paths */
    strncpy(config->history_file, getenv("HOME") ? getenv("HOME") : "/tmp", MAX_PATH_LEN - 1);
    strncat(config->history_file, "/.codeosx_history", MAX_PATH_LEN - strlen(config->history_file) - 1);

    strncpy(config->session_db_path, getenv("HOME") ? getenv("HOME") : "/tmp", MAX_PATH_LEN - 1);
    strncat(config->session_db_path, "/.codeosx/sessions.db", MAX_PATH_LEN - strlen(config->session_db_path) - 1);

    /* Set default agent */
    strncpy(config->current_agent, "build", MAX_AGENT_LEN - 1);

    /* Debug mode (default: 0) */
    config->debug = 0;

    return 0;
}
