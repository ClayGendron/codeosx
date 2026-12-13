/*
 * http.c - Minimal HTTP/1.1 client with one persistent connection
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "http.h"
#include "util.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define LINE_MAX_LEN 8192

/*
 * Keep-alive: reuse the connection for the next request when it has been
 * idle for at most this long. Longer gaps reconnect (with TLS session
 * resumption when the server allows it): a NAT or proxy that silently
 * dropped the connection would otherwise cost a full idle timeout.
 */
#define KEEPALIVE_MAX_IDLE_MS 30000.0

static net_conn_t *g_conn = NULL;
static char g_conn_host[256];
static int g_conn_port = 0;
static int g_conn_tls = 0;
static double g_conn_idle_since = 0.0;

/*
 * Where body bytes go: either a bounded buffer, or a caller's sink that
 * sees each decoded slice straight from the 4 KB read buffer (no copy).
 */
typedef struct {
    net_conn_t *c;
    size_t pos;
    size_t len;
    int eof;
    int got_any;                /* any response byte received */
    int code;                   /* NET_* code of the last failure */
    strbuf_t buf;
    size_t max;                 /* cap for buf (not applied to the sink) */
    http_sink_fn sink;
    void *sink_ctx;
    int sink_rc;                /* non-zero once the sink asked to stop */
    unsigned char data[4096];
    char line[LINE_MAX_LEN];
} reader_t;

static int fail(reader_t *r)
{
    r->code = NET_ERR;
    return NET_ERR;
}

/* Refill the buffer. Returns 1 if data available, 0 on EOF, <0 on error. */
static int fill(reader_t *r)
{
    int n;

    if (r->pos < r->len) {
        return 1;
    }
    if (r->eof) {
        return 0;
    }
    n = net_read(r->c, r->data, sizeof(r->data));
    if (n <= 0) {
        if (n == 0) r->eof = 1;
        else r->code = n;
        return n;
    }
    r->pos = 0;
    r->len = (size_t)n;
    r->got_any = 1;
    return 1;
}

/* Read one CRLF/LF-terminated line into r->line (terminator stripped). */
static int read_line(reader_t *r, size_t size)
{
    size_t n = 0;
    int f;
    char ch;

    for (;;) {
        f = fill(r);
        if (f < 0) {
            return f;
        }
        if (f == 0) {
            return fail(r);             /* EOF inside headers */
        }
        ch = (char)r->data[r->pos++];
        if (ch == '\n') {
            break;
        }
        if (n + 1 >= size) {
            return fail(r);             /* line too long */
        }
        r->line[n++] = ch;
    }
    if (n > 0 && r->line[n - 1] == '\r') {
        n--;
    }
    r->line[n] = '\0';
    return (int)n;
}

/*
 * Emit len bytes of body (to_eof: up to EOF, which is then no error).
 */
static int read_body(reader_t *r, size_t len, int to_eof)
{
    size_t take;
    int f;

    while (len > 0) {
        f = fill(r);
        if (f <= 0) {
            return f < 0 ? f : to_eof ? 0 : fail(r);     /* truncated */
        }
        take = r->len - r->pos;
        if (take > len) {
            take = len;
        }
        if (r->sink != NULL) {
            r->sink_rc = r->sink(r->sink_ctx, (const char *)r->data + r->pos, take);
            if (r->sink_rc != 0) {
                return fail(r);
            }
        } else if (r->buf.len + take > r->max
                   || strbuf_append(&r->buf, (const char *)r->data + r->pos, take) != 0) {
            return fail(r);
        }
        r->pos += take;
        len -= take;
    }
    return 0;
}

/* Parse a non-negative decimal; returns -1 if malformed. */
static long parse_decimal(const char *s)
{
    long v = 0;
    const char *p = s;

    while (*p >= '0' && *p <= '9') {
        if (v > 100000000L) {
            return -1;
        }
        v = v * 10 + (*p++ - '0');
    }
    return p > s && p[strspn(p, " \t")] == '\0' ? v : -1;
}

static int read_chunked(reader_t *r)
{
    size_t size;
    const char *p;
    int rc;
    int d;

    for (;;) {
        rc = read_line(r, 256);
        if (rc < 0) {
            return rc;
        }
        size = 0;
        for (p = r->line; ; p++) {
            d = *p | 32;
            if (*p >= '0' && *p <= '9') {
                d = *p - '0';
            } else if (d >= 'a' && d <= 'f') {
                d -= 'a' - 10;
            } else {
                break;
            }
            if (size > (((size_t)-1) >> 4)) {
                return fail(r);
            }
            size = size * 16 + (size_t)d;
        }
        if (p == r->line || (*p != '\0' && *p != ';' && *p != ' ' && *p != '\t')) {
            return fail(r);
        }
        if (size == 0) {
            break;
        }
        if (r->sink == NULL && (size > r->max || r->buf.len + size > r->max)) {
            return fail(r);
        }
        rc = read_body(r, size, 0);
        if (rc < 0) {
            return rc;
        }
        rc = read_line(r, 256);                 /* CRLF after data */
        if (rc != 0) {
            return rc < 0 ? rc : fail(r);
        }
    }
    /* Trailers until blank line */
    do {
        rc = read_line(r, 256);
    } while (rc > 0);
    return rc;
}

void http_disconnect(void)
{
    net_close(g_conn);
    g_conn = NULL;
}

/* "Name: value" headers we look at, in the order of the switch below. */
static const char HEADERS[] =
    "content-length\0transfer-encoding\0connection\0retry-after\0"
    "x-should-retry\0request-id\0";

int http_post_stream(const net_opts_t *opts, const char *path,
                     const char *extra_headers,
                     const http_piece_t *body, int nbody,
                     http_sink_fn sink, void *sink_ctx, size_t max_body,
                     http_response_t *resp, char *err, size_t err_size)
{
    net_conn_t *c = NULL;
    reader_t *r;
    strbuf_t req;
    const char *v;
    const char *h;
    long content_length;
    int chunked;
    int keep;
    int reused;
    int attempt;
    int rc;
    int i;
    size_t n;
    unsigned long body_len = 0;

    memset(resp, 0, sizeof(*resp));
    resp->retry_after = -1;
    resp->should_retry = -1;
    err[0] = '\0';

    for (i = 0; i < nbody; i++) {
        body_len += (unsigned long)body[i].len;
    }
    strbuf_init(&req);
    strbuf_appendf(&req, "POST %s HTTP/1.1\r\nHost: %s\r\nContent-Length: %lu\r\n",
                   path, opts->host, body_len);
    if (extra_headers != NULL) {
        strbuf_appends(&req, extra_headers);
    }
    strbuf_appends(&req, "\r\n");
    r = (reader_t *)malloc(sizeof(*r));
    if (req.oom || r == NULL) {
        snprintf(err, err_size, "out of memory");
        strbuf_free(&req);
        free(r);
        return NET_ERR;
    }
    memset(r, 0, offsetof(reader_t, data));

    /*
     * A reused connection may have been closed by the server while idle.
     * If it fails before any response byte arrives, retry once on a fresh
     * connection (no backoff: this is not a server error).
     */
    for (attempt = 0; ; attempt++) {
        /* The cached connection, if it can carry this request. */
        c = g_conn;
        g_conn = NULL;
        if (c != NULL && (g_conn_port != opts->port || g_conn_tls != opts->use_tls
                          || strcmp(g_conn_host, opts->host) != 0
                          || util_now_ms() - g_conn_idle_since > KEEPALIVE_MAX_IDLE_MS
                          || !net_reusable(c))) {
            net_close(c);
            c = NULL;
        }
        reused = c != NULL;
        if (c == NULL) {
            c = net_connect(opts, &rc, err, err_size);
            if (c == NULL) {
                strbuf_free(&req);
                free(r);
                return rc;
            }
        }

        /* Headers and body in one flush: no tiny header-only record. */
        rc = net_write(c, req.data, req.len);
        for (i = 0; rc == 0 && i < nbody; i++) {
            rc = net_write(c, body[i].data, body[i].len);
        }
        if (rc == 0) {
            rc = net_flush(c);
        }
        if (rc != 0) {
            if (reused && rc != NET_INTERRUPTED && attempt == 0) {
                net_close(c);
                continue;
            }
            snprintf(err, err_size, "sending request: %s", net_error(c));
            strbuf_free(&req);
            goto fail;
        }

        memset(r, 0, offsetof(reader_t, data));
        r->c = c;
        rc = read_line(r, LINE_MAX_LEN);
        if (rc < 0 && reused && !r->got_any && r->code != NET_INTERRUPTED
            && attempt == 0) {
            net_close(c);
            continue;
        }
        break;
    }
    strbuf_free(&req);
    content_length = -1;
    chunked = 0;
    keep = 1;
    r->max = max_body;

    /* Status line + headers (skipping any 1xx interim responses). */
    for (;;) {
        if (rc < 0) {
            goto fail_read;
        }
        if (strncmp(r->line, "HTTP/1.", 7) != 0 || strlen(r->line) < 12
            || (resp->status = atoi(r->line + 9)) < 100 || resp->status > 599) {
            snprintf(err, err_size, "malformed HTTP status line");
            goto fail_err;
        }
        if (r->line[7] == '0') {
            keep = 0;                   /* HTTP/1.0: no implicit keep-alive */
        }
        for (;;) {
            rc = read_line(r, LINE_MAX_LEN);
            if (rc < 0) {
                goto fail_read;
            }
            if (rc == 0) {
                break;
            }
            for (i = 0, h = HEADERS; *h != '\0'; i++, h += n + 1) {
                n = strlen(h);
                if (strncasecmp(r->line, h, n) == 0 && r->line[n] == ':') {
                    break;
                }
            }
            if (*h == '\0') {
                continue;
            }
            v = r->line + n + 1;
            v += strspn(v, " \t");
            switch (i) {
            case 0:
                content_length = parse_decimal(v);
                if (content_length < 0) {
                    snprintf(err, err_size, "bad Content-Length");
                    goto fail_err;
                }
                break;
            case 1:
                chunked = strncasecmp(v, "chunked", 7) == 0;
                break;
            case 2:
                if (strncasecmp(v, "close", 5) == 0) {
                    keep = 0;
                }
                break;
            case 3:
                resp->retry_after = parse_decimal(v);
                break;
            case 4:
                resp->should_retry = strncasecmp(v, "true", 4) == 0;
                break;
            case 5:
                util_strncpy_safe(resp->request_id, v, sizeof(resp->request_id));
            }
        }
        if (resp->status >= 200) {
            break;
        }
        content_length = -1;            /* 1xx: no body, read the next response */
        chunked = 0;
        rc = read_line(r, LINE_MAX_LEN);
    }

    /* Only a successful response goes to the sink; errors are buffered. */
    if (resp->status < 300 && sink != NULL) {
        r->sink = sink;
        r->sink_ctx = sink_ctx;
    }
    if (chunked) {
        rc = read_chunked(r);
    } else if (content_length >= 0) {
        if (r->sink == NULL) {
            if ((size_t)content_length > max_body) {
                snprintf(err, err_size, "response too large");
                goto fail_err;
            }
            strbuf_reserve(&r->buf, (size_t)content_length);
        }
        rc = read_body(r, (size_t)content_length, 0);
    } else {
        keep = 0;                       /* body ends at EOF */
        rc = read_body(r, (size_t)-1, 1);
    }
    if (r->sink_rc != 0) {
        resp->sink_rc = r->sink_rc;
        snprintf(err, err_size, "response stopped by consumer");
        goto fail_err;
    }
    if (rc < 0) {
        goto fail_read;
    }
    if (r->buf.oom) {
        snprintf(err, err_size, "out of memory");
        goto fail_err;
    }

    resp->body_len = r->buf.len;
    resp->body = r->sink != NULL ? NULL : strbuf_detach(&r->buf);
    /* Bytes past the response would be a protocol error: do not reuse. */
    if (keep && r->pos == r->len) {
        http_disconnect();
        g_conn = c;
        util_strncpy_safe(g_conn_host, opts->host, sizeof(g_conn_host));
        g_conn_port = opts->port;
        g_conn_tls = opts->use_tls;
        g_conn_idle_since = util_now_ms();
        c = NULL;
    }
    rc = 0;
    goto done;

fail_read:
    rc = r->code ? r->code : rc;
    v = net_error(c);
    snprintf(err, err_size, "reading response: %s",
             rc == NET_ERR && v[0] && strcmp(v, "connection error") != 0 ? v
                 : rc == NET_TIMEOUT ? "timed out"
                 : rc == NET_INTERRUPTED ? "interrupted"
                 : "connection closed or malformed response");
    goto fail;
fail_err:
    rc = NET_ERR;
fail:
    if (rc >= 0) rc = NET_ERR;
done:
    strbuf_free(&r->buf);
    free(r);
    net_close(c);
    return rc;
}

void http_response_free(http_response_t *resp)
{
    if (resp != NULL) {
        free(resp->body);
        resp->body = NULL;
        resp->body_len = 0;
    }
}
