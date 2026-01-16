/*
 * http_client.h - HTTP client with BearSSL TLS support
 *
 * Provides HTTPS POST functionality for Claude API communication
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef HTTP_CLIENT_H
#define HTTP_CLIENT_H

#include <stddef.h>
#include "config.h"

/*
 * Initialize HTTP client with configuration
 *
 * @param config Pointer to configuration struct
 * @return 0 on success, -1 on error
 */
int http_client_init(const config_t *config);

/*
 * POST JSON to specified path and get response
 *
 * @param path API endpoint path (e.g., "/v1/messages")
 * @param json_body JSON payload as string
 * @param response_body Output: pointer to response body string (caller must free)
 * @param response_len Output: length of response body
 * @return 0 on success, -1 on error
 */
int http_post_json(const char *path, const char *json_body,
                   char **response_body, size_t *response_len);

/*
 * Clean up HTTP client resources
 */
void http_client_cleanup(void);

/*
 * Get last error message
 *
 * @return Error message string (do not free)
 */
const char* http_get_error(void);

#endif /* HTTP_CLIENT_H */
