/*
 * CodeOSX - Claude CLI for Mac OS X
 * http.h - HTTP/1.1 client
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#ifndef CODEOSX_HTTP_H
#define CODEOSX_HTTP_H

#include "config.h"
#include <stddef.h>

/* HTTP response structure */
typedef struct {
    int status_code;
    char *body;
    size_t body_len;
    char content_type[128];
    int chunked;
} http_response_t;

/*
 * Perform an HTTP POST request over TLS.
 *
 * host: Server hostname
 * port: Server port (usually 443)
 * path: Request path (e.g., "/v1/messages")
 * headers: Additional headers (can be NULL)
 * body: Request body
 * body_len: Length of request body
 * response: Output response structure
 *
 * Returns COSX_OK on success, error code on failure.
 * Caller must free response->body when done.
 */
int http_post(const char *host, int port, const char *path,
              const char *headers, const char *body, size_t body_len,
              http_response_t *response);

/*
 * Free resources in an HTTP response.
 */
void http_response_free(http_response_t *response);

/*
 * Get error message for last HTTP error.
 */
const char *http_error_string(void);

#endif /* CODEOSX_HTTP_H */
