/*
 * api.h - Anthropic Messages API client (retries, errors, spinner)
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef API_H
#define API_H

#include <stddef.h>
#include "config.h"
#include "http.h"

#define API_OK            0
#define API_ERR          -1     /* failed after retries, or not retryable */
#define API_INTERRUPTED  -2     /* Ctrl-C */

#define API_VERSION "2026-10-21"

/* Initialise TLS trust anchors. Returns 0 or -1 (message printed). */
int api_init(const config_t *config);
void api_cleanup(void);

/*
 * POST a Messages API request body, given as pieces written in order. On success returns API_OK and
 * *response (malloc'd JSON text, caller frees). On failure returns
 * API_ERR / API_INTERRUPTED with a human-readable message in err.
 * beta_header: value for anthropic-beta, or NULL.
 */
int api_messages(const http_piece_t *body, int nbody, const char *beta_header,
                 char **response, char *err, size_t err_size);

#endif /* API_H */
