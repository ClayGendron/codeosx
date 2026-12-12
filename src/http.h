/*
 * http.h - Minimal HTTP/1.1 client (persistent connection, one request at a time)
 *
 * Handles Content-Length, chunked, and read-until-close bodies, skips 1xx
 * responses, and reports truncated bodies as errors.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef HTTP_H
#define HTTP_H

#include <stddef.h>
#include "net.h"

/* One piece of a request body; the body is the pieces in order. */
typedef struct {
    const char *data;
    size_t len;
} http_piece_t;

typedef struct {
    int status;
    char *body;                 /* NUL-terminated; caller frees via http_response_free */
    size_t body_len;
    long retry_after;           /* seconds from Retry-After, or -1 */
    int should_retry;           /* x-should-retry: 1 true, 0 false, -1 absent */
    char request_id[96];        /* request-id header, if any */
    char content_type[64];      /* Content-Type header, if any */
    int sink_rc;                /* non-zero: the sink stopped the body */
} http_response_t;

/*
 * Body consumer for http_post_stream: called with each decoded slice of a
 * 2xx body (chunk framing already removed; slices split anywhere).
 * Return 0 to continue, non-zero to stop reading (reported in sink_rc).
 */
typedef int (*http_sink_fn)(void *ctx, const char *data, size_t len);

/*
 * POST the body (the concatenation of nbody pieces) to
 * http(s)://opts->host:opts->port/path, over a kept-alive connection when
 * one is cached. extra_headers: zero or more "Name: value\r\n" lines.
 *
 * A 2xx body is handed to sink slice by slice and never buffered
 * (resp->body stays NULL). Other bodies are buffered up to max_body so the
 * error can be described. Returns 0 when the whole response was read, or a
 * NET_* code (NET_ERR with resp->sink_rc set when the sink stopped it).
 */
int http_post_stream(const net_opts_t *opts, const char *path,
                     const char *extra_headers,
                     const http_piece_t *body, int nbody,
                     http_sink_fn sink, void *sink_ctx, size_t max_body,
                     http_response_t *resp, char *err, size_t err_size);

void http_response_free(http_response_t *resp);

/* Close the cached keep-alive connection, if any. */
void http_disconnect(void);

#endif /* HTTP_H */
