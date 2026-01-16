/*
 * http_client.c - HTTP client wrapper for CodeOSX
 *
 * Thin wrapper around http.c/tls.c that provides the interface
 * expected by agent.c while using the robust implementation.
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "http_client.h"
#include "http.h"
#include "tls.h"
#include "cli.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static config_t client_config;
static char error_msg[512];
static int initialized = 0;

/*
 * Set error message
 */
static void set_error(const char *msg) {
    strncpy(error_msg, msg, sizeof(error_msg) - 1);
    error_msg[sizeof(error_msg) - 1] = '\0';
}

/*
 * Initialize HTTP client with configuration
 */
int http_client_init(const config_t *config) {
    int ret;

    if (!config) {
        set_error("Invalid configuration");
        return -1;
    }

    /* Initialize TLS and certificate trust anchors */
    ret = tls_init();
    if (ret != COSX_OK) {
        set_error("Failed to initialize TLS");
        return -1;
    }

    /* Copy configuration */
    memcpy(&client_config, config, sizeof(config_t));
    initialized = 1;

    return 0;
}

/*
 * Perform JSON POST request
 */
int http_post_json(const char *path, const char *json_body,
                   char **response_body, size_t *response_len) {
    http_response_t response;
    char headers[512];
    int ret;

    if (!initialized) {
        set_error("HTTP client not initialized");
        return -1;
    }

    if (!path || !json_body || !response_body || !response_len) {
        set_error("Invalid parameters");
        return -1;
    }

    /* Build headers */
    snprintf(headers, sizeof(headers),
             "Content-Type: application/json\r\n"
             "x-api-key: %s\r\n"
             "anthropic-version: 2023-06-01\r\n",
             client_config.api_key);

    /* Start spinner */
    cli_spinner_start();

    /* Make HTTP POST request */
    ret = http_post(client_config.api_host, client_config.api_port,
                   path, headers, json_body, strlen(json_body), &response);

    /* Stop spinner */
    cli_spinner_stop();

    if (ret != COSX_OK) {
        snprintf(error_msg, sizeof(error_msg),
                "HTTP request failed: %s", http_error_string());
        return -1;
    }

    /* Check HTTP status code */
    if (response.status_code != 200) {
        snprintf(error_msg, sizeof(error_msg),
                "API returned status %d", response.status_code);
        if (response.body) {
            /* Include first 200 chars of error response */
            size_t err_len = response.body_len > 200 ? 200 : response.body_len;
            snprintf(error_msg + strlen(error_msg),
                    sizeof(error_msg) - strlen(error_msg),
                    ": %.*s", (int)err_len, response.body);
        }
        http_response_free(&response);
        return -1;
    }

    /* Return response body */
    *response_body = response.body;
    *response_len = response.body_len;

    /* Note: Caller must free response_body */
    return 0;
}

/*
 * Clean up HTTP client
 */
void http_client_cleanup(void) {
    tls_cleanup();
    initialized = 0;
}

/*
 * Get last error message
 */
const char* http_get_error(void) {
    return error_msg;
}
