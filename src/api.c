/*
 * api.c - Anthropic Messages API client (retries, errors, spinner)
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "api.h"
#include "http.h"
#include "net.h"
#include "cli.h"
#include "util.h"
#include "cJSON.h"
#include "msgstream.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_RESPONSE_BYTES (64UL * 1024UL * 1024UL)
#define MAX_ERROR_BODY     (64UL * 1024UL)

static const config_t *g_cfg = NULL;

int api_init(const config_t *config)
{
    char err[256];

    g_cfg = config;
    net_set_tick(cli_spinner_tick);
    /* Trust anchors (and a possibly large CA bundle) only matter for TLS. */
    if (config->use_https && net_init(config->ca_file, err, sizeof(err)) != 0) {
        fprintf(stderr, "Error: %s\n", err);
        return -1;
    }
    return 0;
}

void api_cleanup(void)
{
    http_disconnect();
    net_cleanup();
}

/* "API error 429 rate_limit_error: message" from an error body. */
static void describe_http_error(const http_response_t *r, char *err, size_t size)
{
    cJSON *root;
    cJSON *e;
    cJSON *type;
    cJSON *msg;

    root = r->body ? cJSON_Parse(r->body) : NULL;
    e = root ? cJSON_GetObjectItemCaseSensitive(root, "error") : NULL;
    type = e ? cJSON_GetObjectItemCaseSensitive(e, "type") : NULL;
    msg = e ? cJSON_GetObjectItemCaseSensitive(e, "message") : NULL;
    if (cJSON_IsString(type) && cJSON_IsString(msg)) {
        snprintf(err, size, "API error %d %s: %s", r->status,
                 type->valuestring, msg->valuestring);
    } else {
        snprintf(err, size, "API error %d: %.200s", r->status,
                 r->body ? r->body : "(empty body)");
    }
    if (r->request_id[0]) {
        size_t n = strlen(err);
        snprintf(err + n, size - n, " (request-id %s)", r->request_id);
    }
    cJSON_Delete(root);
}

static int status_retryable(int status)
{
    return status == 408 || status == 409 || status == 429
        || status >= 500;    /* includes 529 overloaded */
}

/* Exponential backoff with +/-25% jitter, capped at 60 s. */
static long backoff_ms(int attempt, long retry_after_s)
{
    long ms;
    long jitter;

    ms = 1000L << (attempt < 6 ? attempt : 6);
    if (ms > 30000L) {
        ms = 30000L;
    }
    jitter = (long)(rand() % (int)(ms / 2 + 1)) - ms / 4;
    ms += jitter;
    if (retry_after_s >= 0 && retry_after_s * 1000L > ms) {
        ms = retry_after_s * 1000L;
    }
    if (ms > 60000L) {
        ms = 60000L;
    }
    return ms < 250 ? 250 : ms;
}

static void setup_request(net_opts_t *o, strbuf_t *h, const char *beta_header)
{
    net_opts_t opts;
    strbuf_t headers;

    memset(&opts, 0, sizeof(opts));
    opts.host = g_cfg->api_host;
    opts.port = g_cfg->api_port;
    opts.use_tls = g_cfg->use_https;
    opts.connect_timeout_ms = 30000L;
    opts.idle_timeout_ms = (long)g_cfg->timeout_s * 1000L;

    strbuf_init(&headers);
    strbuf_appends(&headers, "Content-Type: application/json\r\n");
    strbuf_appendf(&headers, "anthropic-version: %s\r\n", API_VERSION);
    strbuf_appendf(&headers, "User-Agent: codeosx/%s\r\n", CODEOSX_VERSION);
    if (beta_header != NULL && beta_header[0] != '\0') {
        strbuf_appendf(&headers, "anthropic-beta: %s\r\n", beta_header);
    }
    /* The key goes last and never through a fixed-size format buffer. */
    strbuf_appends(&headers, "x-api-key: ");
    strbuf_appends(&headers, g_cfg->api_key);
    strbuf_appends(&headers, "\r\n");
    *o = opts;
    *h = headers;
}

/* Wait before the next attempt; returns 0, or API_INTERRUPTED. */
static int retry_wait(int attempt, long retry_after, const char *err)
{
    long wait_ms = backoff_ms(attempt, retry_after);

    cli_spinner_stop();
    fprintf(stderr, "  %s\n  Retrying in %lds (attempt %d of %d)...\n",
            err, (wait_ms + 999) / 1000, attempt + 2, g_cfg->max_retries + 1);
    if (util_sleep_ms(wait_ms) != 0) {
        return API_INTERRUPTED;
    }
    cli_spinner_start(NULL);
    return 0;
}

/* Mid-stream error types worth another attempt. */
static int stream_error_retryable(const char *type)
{
    return strcmp(type, "overloaded_error") == 0 || strcmp(type, "api_error") == 0
        || strcmp(type, "timeout_error") == 0 || strcmp(type, "rate_limit_error") == 0;
}

int api_messages(const http_piece_t *body, int nbody, const char *beta_header,
                        const ms_callbacks_t *cb, cJSON **message, int *flags,
                        char *err, size_t err_size)
{
    net_opts_t opts;
    http_response_t resp;
    strbuf_t headers;
    msgstream_t ms;
    int attempt;
    int rc;
    int st;
    int retry;
    int ok2xx;
    char why[512];

    *message = NULL;
    *flags = 0;
    err[0] = '\0';

    setup_request(&opts, &headers, beta_header);
    if (headers.oom) {
        snprintf(err, err_size, "out of memory");
        strbuf_free(&headers);
        return API_ERR;
    }

    for (attempt = 0; ; attempt++) {
        ms_init(&ms, cb, MAX_RESPONSE_BYTES);
        rc = http_post_stream(&opts, "/v1/messages", headers.data,
                              body, nbody,
                              ms_feed, &ms, MAX_ERROR_BODY,
                              &resp, why, sizeof(why));
        if (ms.shown) *flags |= API_F_SHOWN;

        if (rc == NET_INTERRUPTED || util_interrupted()) {
            http_response_free(&resp);
            ms_free(&ms);
            strbuf_free(&headers);
            snprintf(err, err_size, "interrupted");
            return API_INTERRUPTED;
        }

        ok2xx = resp.status >= 200 && resp.status < 300;
        if (g_cfg->debug && ok2xx) {
            fprintf(stderr, "[debug] stream: %lu events, %lu pings, %lu ignored, "
                    "longest gap %.0f ms%s\n", ms.events, ms.pings, ms.unknown,
                    ms.max_gap_ms, ms.json_mode ? " (plain JSON body)" : "");
        }
        /* A complete message wins over a broken tail (e.g. last chunk lost). */
        if (ok2xx && (rc == 0 || resp.sink_rc != 0 || ms.state == MS_DONE)) {
            st = ms_finish(&ms, err, err_size);
            if (st == MS_DONE) {
                *message = ms_take(&ms);
                if (ms.bad_tool_input) *flags |= API_F_BAD_INPUT;
                http_response_free(&resp);
                ms_free(&ms);
                strbuf_free(&headers);
                return API_OK;
            }
            retry = st == MS_ERROR ? stream_error_retryable(ms.err_type) : st != MS_BAD;
        } else if (rc == 0) {
            describe_http_error(&resp, err, err_size);
            retry = resp.should_retry == 1
                 || (resp.should_retry != 0 && status_retryable(resp.status));
            if (resp.status == 429 && resp.retry_after < 0 && resp.should_retry != 1) {
                retry = 0;
            }
        } else {
            /* Connection failed, or broke mid-body (timeout, reset, bad chunk). */
            if (ok2xx) {
                snprintf(err, err_size, "%s (stream incomplete after %lu events)",
                         why, ms.events);
            } else {
                snprintf(err, err_size, "%s", why);
            }
            retry = rc != NET_CONFIG;   /* bad CA file / untrusted cert: no */
        }

        /*
         * Retry only while nothing reached the screen: tools never run from
         * an incomplete stream, so the only cost of a late retry would be
         * duplicated text. We surface the error instead.
         */
        if (ms.shown && retry) {
            size_t n = strlen(err);
            snprintf(err + n, err_size - n, " (response cut off after partial output; "
                     "nothing was run)");
            retry = 0;
        }
        ms_free(&ms);

        if (!retry || attempt >= g_cfg->max_retries) {
            http_response_free(&resp);
            strbuf_free(&headers);
            return API_ERR;
        }
        rc = retry_wait(attempt, rc == 0 ? resp.retry_after : -1, err);
        http_response_free(&resp);
        if (rc != 0) {
            snprintf(err, err_size, "interrupted");
            strbuf_free(&headers);
            return API_INTERRUPTED;
        }
    }
}
