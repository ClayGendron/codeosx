/*
 * api.c - Anthropic Messages API client (retries, errors, spinner)
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "api.h"
#include "http.h"
#include "net.h"
#include "spinner.h"
#include "tool_display.h"
#include "term.h"
#include "util.h"
#include "cJSON.h"
#include "msgstream.h"
#include "strpack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_RESPONSE_BYTES (64UL * 1024UL * 1024UL)
#define MAX_ERROR_BODY     (64UL * 1024UL)

/* What --upgrade builds, from codeload.github.com. */
#define SOURCE "/ClayGendron/codeosx/tar.gz/refs/heads/main"

static const config_t *g_cfg = NULL;

int api_init(const config_t *config)
{
    char err[512];

    g_cfg = config;
    if (config->use_https
        && net_init(config->tls_mode, config->pqpipe, err, sizeof(err)) != 0) {
        term_error(err);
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
    cJSON *root = r->body ? cJSON_Parse(r->body) : NULL;
    const cJSON *e = cJSON_GetObjectItemCaseSensitive(root, "error");
    const char *type = json_str(e, "type");
    const char *msg = json_str(e, "message");
    size_t n;

    if (type != NULL && msg != NULL) {
        snprintf(err, size, "API error %d %s: %s", r->status, type, msg);
    } else {
        snprintf(err, size, "API error %d: %.200s", r->status,
                 r->body ? r->body : "(empty body)");
    }
    n = strlen(err);
    if (r->request_id[0]) {
        snprintf(err + n, size - n, " (request-id %s)", r->request_id);
    }
    cJSON_Delete(root);
}

/* 429 only when the server says how long to wait. */
static int status_retryable(const http_response_t *r)
{
    return r->status == 408 || r->status == 409 || r->status >= 500     /* 529: overloaded */
        || (r->status == 429 && r->retry_after >= 0);
}

/* Exponential backoff with +/-25% jitter, capped at 60 s. */
static long backoff_ms(int attempt, long retry_after_s)
{
    long ms = attempt < 5 ? 1000L << attempt : 30000L;

    ms += (long)(rand() % (int)(ms / 2 + 1)) - ms / 4;
    if (retry_after_s >= 0 && retry_after_s * 1000L > ms) {
        ms = retry_after_s * 1000L;
    }
    if (ms > 60000L) {
        ms = 60000L;
    }
    return ms;
}

/* Wait before the next attempt; returns 0, or API_INTERRUPTED. */
static int retry_wait(int attempt, long retry_after, const char *err)
{
    long wait_ms = backoff_ms(attempt, retry_after);
    char note[1024];

    spinner_stop();             /* the message goes where the spinner was */
    if (!spinner_blank()) putchar('\n');
    fflush(stdout);
    snprintf(note, sizeof(note), str_get(S_M_RETRY),
             err, (wait_ms + 999) / 1000, attempt + 2, g_cfg->max_retries + 1);
    term_wrap(stderr, note, 0);
    if (util_sleep_ms(wait_ms) != 0) {
        return API_INTERRUPTED;
    }
    spinner_start(NULL);        /* a blank line under the message */
    return 0;
}

/* Mid-stream error types worth another attempt. */
static int stream_error_retryable(const char *type)
{
    static const char TYPES[] = "overloaded_error\0api_error\0timeout_error\0"
                                "rate_limit_error\0";
    const char *t;

    for (t = TYPES; *t != '\0'; t += strlen(t) + 1) {
        if (strcmp(type, t) == 0) return 1;
    }
    return 0;
}

static void server(net_opts_t *opts)
{
    memset(opts, 0, sizeof(*opts));
    opts->host = g_cfg->api_host;
    opts->port = g_cfg->api_port;
    opts->use_tls = g_cfg->use_https;
    opts->idle_timeout_ms = (long)g_cfg->timeout_s * 1000L;
}

static int to_file(void *ctx, const char *data, size_t len)
{
    return fwrite(data, 1, len, (FILE *)ctx) != len;
}

int api_download(void)
{
    net_opts_t opts;
    http_response_t resp;
    char err[512];
    int rc;

    server(&opts);
    if (opts.use_tls) {         /* (without it: a test) */
        opts.host = "codeload.github.com";
        opts.port = 443;
    }
    rc = http_post_stream(&opts, SOURCE, NULL, NULL, 0, to_file, stdout,
                          MAX_ERROR_BODY, &resp, err, sizeof(err));
    if (rc == 0 && resp.status != 200) {
        rc = snprintf(err, sizeof(err), "GitHub answered with status %d", resp.status);
    }
    if (fflush(stdout) != 0) rc = snprintf(err, sizeof(err), "cannot write the download");
    if (rc != 0) term_error(err);
    http_response_free(&resp);
    return rc != 0;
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

    server(&opts);

    strbuf_init(&headers);
    strbuf_appends(&headers, "Content-Type: application/json\r\n"
                   "anthropic-version: " API_VERSION "\r\n"
                   "User-Agent: codeosx/" CODEOSX_VERSION "\r\n");
    if (beta_header != NULL && beta_header[0] != '\0') {
        strbuf_appendf(&headers, "anthropic-beta: %s\r\n", beta_header);
    }
    /* The key goes last and never through a fixed-size format buffer. */
    strbuf_appends(&headers, "x-api-key: ");
    strbuf_appends(&headers, g_cfg->api_key);
    strbuf_appends(&headers, "\r\n");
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
            rc = API_INTERRUPTED;
            *message = ms_cut(&ms);
            break;
        }

        ok2xx = resp.status >= 200 && resp.status < 300;
        if (g_cfg->debug && ok2xx) {
            fprintf(stderr, str_get(S_M_DEBUG_STREAM), ms.events, ms.pings, ms.unknown,
                    ms.max_gap_ms, ms.json_mode ? " (plain JSON body)" : "");
        }
        /* A complete message wins over a broken tail (e.g. last chunk lost). */
        if (ok2xx && (rc == 0 || resp.sink_rc != 0 || ms.state == MS_DONE)) {
            st = ms_finish(&ms, err, err_size);
            if (st == MS_DONE) {
                *message = ms_take(&ms);
                if (ms.bad_tool_input) *flags |= API_F_BAD_INPUT;
                rc = API_OK;
                break;
            }
            retry = st == MS_ERROR ? stream_error_retryable(ms.err_type) : st != MS_BAD;
        } else if (rc == 0) {
            describe_http_error(&resp, err, err_size);
            retry = resp.should_retry == 1
                 || (resp.should_retry != 0 && status_retryable(&resp));
        } else {
            /* Connection failed, or broke mid-body (timeout, reset, bad chunk). */
            if (ok2xx) snprintf(err, err_size, "%s (stream incomplete after %lu events)", why, ms.events);
            else snprintf(err, err_size, "%s", why);
            retry = rc != NET_CONFIG;   /* untrusted cert, no TLS provider: no */
        }

        /*
         * Retry only while no text reached the screen: tools never run from
         * an incomplete stream, so the only cost of a late retry would be
         * duplicated text. We surface the error instead.
         */
        if (ms.shown && retry) {
            size_t n = strlen(err);
            snprintf(err + n, err_size - n, "%s", str_get(S_M_CUT_PARTIAL));
            retry = 0;
        }
        ms_free(&ms);

        if (!retry || attempt >= g_cfg->max_retries) {
            rc = API_ERR;
            break;
        }
        rc = retry_wait(attempt, rc == 0 ? resp.retry_after : -1, err);
        http_response_free(&resp);
        if (rc != 0) break;
    }
    if (rc == API_INTERRUPTED) snprintf(err, err_size, "interrupted");
    http_response_free(&resp);
    ms_free(&ms);
    strbuf_free(&headers);
    return rc;
}
