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
#include "cJSON.h"
#include "msgstream.h"

#define API_OK            0
#define API_ERR          -1     /* failed after retries, or not retryable */
#define API_INTERRUPTED  -2     /* Ctrl-C */

#define API_VERSION "2026-10-21"

/* Choose the HTTPS provider (net_init). Returns 0 or -1 (message printed). */
int api_init(const config_t *config);
void api_cleanup(void);

/* api_messages flags */
#define API_F_SHOWN      1      /* text reached the callbacks (the screen) */
#define API_F_BAD_INPUT  2      /* a tool_use input did not parse: do not run */

/*
 * POST a Messages API request whose body is the concatenation of nbody
 * pieces. With "stream": true in the body, text deltas go to cb as they
 * arrive; a plain JSON response (stream off) is parsed whole. Either way the
 * message (same shape as a non-streaming response) is returned in *message.
 * Failures are retried with backoff while nothing has reached the screen.
 * Returns API_OK, API_ERR or API_INTERRUPTED; err describes failures.
 */
int api_messages(const http_piece_t *body, int nbody, const char *beta_header,
                 const ms_callbacks_t *cb, cJSON **message, int *flags,
                 char *err, size_t err_size);

/*
 * For --upgrade: write CodeOSX's newest source (a .tar.gz from GitHub) to
 * standard output. Sends no API key. Returns 0, or 1 (message printed).
 */
int api_download(void);

#endif /* API_H */
