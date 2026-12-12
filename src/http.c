/*
 * http.c - Minimal HTTP/1.1 client with one persistent connection
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "http.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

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

typedef struct {
    net_conn_t *c;
    unsigned char buf[4096];
    size_t pos;
    size_t len;
    int eof;
    int got_any;                /* any response byte received */
    int code;                   /* NET_* code of the last failure */
} reader_t;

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
    n = net_read(r->c, r->buf, sizeof(r->buf));
    if (n < 0) {
        r->code = n;
        return n;
    }
    if (n == 0) {
        r->eof = 1;
        return 0;
    }
    r->pos = 0;
    r->len = (size_t)n;
    r->got_any = 1;
    return 1;
}

/* Read one CRLF/LF-terminated line (terminator stripped). */
static int read_line(reader_t *r, char *line, size_t size)
{
    size_t n;
    int f;
    char ch;

    n = 0;
    for (;;) {
        f = fill(r);
        if (f < 0) {
            return f;
        }
        if (f == 0) {
            r->code = NET_ERR;
            return NET_ERR;             /* EOF inside headers */
        }
        ch = (char)r->buf[r->pos++];
        if (ch == '\n') {
            break;
        }
        if (n + 1 >= size) {
            r->code = NET_ERR;
            return NET_ERR;             /* line too long */
        }
        line[n++] = ch;
    }
    if (n > 0 && line[n - 1] == '\r') {
        n--;
    }
    line[n] = '\0';
    return (int)n;
}

/*
 * Where body bytes go: either a bounded buffer, or a caller's sink that
 * sees each decoded slice straight from the 4 KB read buffer (no copy).
 */
typedef struct {
    strbuf_t buf;
    size_t max;                 /* cap for buf (not applied to the sink) */
    http_sink_fn sink;
    void *sink_ctx;
    int sink_rc;                /* non-zero once the sink asked to stop */
} out_t;

static int emit(reader_t *r, out_t *o, const char *data, size_t len)
{
    if (o->sink != NULL) {
        o->sink_rc = o->sink(o->sink_ctx, data, len);
        if (o->sink_rc != 0) {
            r->code = NET_ERR;
            return NET_ERR;
        }
        return 0;
    }
    if (o->buf.len + len > o->max || strbuf_append(&o->buf, data, len) != 0) {
        r->code = NET_ERR;
        return NET_ERR;
    }
    return 0;
}

/* Emit exactly len bytes. */
static int read_exact(reader_t *r, out_t *out, size_t len)
{
    size_t take;
    int f;

    while (len > 0) {
        f = fill(r);
        if (f < 0) {
            return f;
        }
        if (f == 0) {
            r->code = NET_ERR;
            return NET_ERR;             /* truncated */
        }
        take = r->len - r->pos;
        if (take > len) {
            take = len;
        }
        if (emit(r, out, (const char *)r->buf + r->pos, take) != 0) {
            return NET_ERR;
        }
        r->pos += take;
        len -= take;
    }
    return 0;
}

static int header_is(const char *line, const char *name, const char **value)
{
    size_t n;

    n = strlen(name);
    if (strncasecmp(line, name, n) != 0 || line[n] != ':') {
        return 0;
    }
    line += n + 1;
    while (*line == ' ' || *line == '\t') {
        line++;
    }
    *value = line;
    return 1;
}

/* Parse a non-negative decimal; returns -1 if malformed. */
static long parse_decimal(const char *s)
{
    long v;
    int any;

    v = 0;
    any = 0;
    while (*s >= '0' && *s <= '9') {
        if (v > 100000000L) {
            return -1;
        }
        v = v * 10 + (*s - '0');
        s++;
        any = 1;
    }
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    return (any && *s == '\0') ? v : -1;
}

static int parse_chunk_size(const char *line, size_t *out)
{
    size_t v;
    int any;
    int d;

    v = 0;
    any = 0;
    for (; *line; line++) {
        if (*line >= '0' && *line <= '9') {
            d = *line - '0';
        } else if (*line >= 'a' && *line <= 'f') {
            d = *line - 'a' + 10;
        } else if (*line >= 'A' && *line <= 'F') {
            d = *line - 'A' + 10;
        } else {
            break;
        }
        if (v > (((size_t)-1) >> 4)) {
            return -1;
        }
        v = v * 16 + (size_t)d;
        any = 1;
    }
    if (!any || (*line != '\0' && *line != ';' && *line != ' ' && *line != '\t')) {
        return -1;
    }
    *out = v;
    return 0;
}

static int read_chunked(reader_t *r, out_t *out)
{
    char line[256];
    size_t size;
    int rc;

    for (;;) {
        rc = read_line(r, line, sizeof(line));
        if (rc < 0) {
            return rc;
        }
        if (parse_chunk_size(line, &size) != 0) {
            r->code = NET_ERR;
            return NET_ERR;
        }
        if (size == 0) {
            break;
        }
        if (out->sink == NULL && (size > out->max || out->buf.len + size > out->max)) {
            r->code = NET_ERR;
            return NET_ERR;
        }
        rc = read_exact(r, out, size);
        if (rc < 0) {
            return rc;
        }
        rc = read_line(r, line, sizeof(line));      /* CRLF after data */
        if (rc < 0) {
            return rc;
        }
        if (rc != 0) {
            r->code = NET_ERR;
            return NET_ERR;
        }
    }
    /* Trailers until blank line */
    for (;;) {
        rc = read_line(r, line, sizeof(line));
        if (rc < 0) {
            return rc;
        }
        if (rc == 0) {
            return 0;
        }
    }
}

static int read_to_eof(reader_t *r, out_t *out)
{
    int f;
    size_t take;

    for (;;) {
        f = fill(r);
        if (f < 0) {
            return f;
        }
        if (f == 0) {
            return 0;
        }
        take = r->len - r->pos;
        if (emit(r, out, (const char *)r->buf + r->pos, take) != 0) {
            return NET_ERR;
        }
        r->pos = r->len;
    }
}

void http_disconnect(void)
{
    net_close(g_conn);
    g_conn = NULL;
}

/* The cached connection, if it can carry this request; else NULL. */
static net_conn_t *take_cached(const net_opts_t *opts)
{
    net_conn_t *c;

    c = g_conn;
    g_conn = NULL;
    if (c == NULL) {
        return NULL;
    }
    if (g_conn_port != opts->port || g_conn_tls != opts->use_tls
        || strcmp(g_conn_host, opts->host) != 0
        || util_now_ms() - g_conn_idle_since > KEEPALIVE_MAX_IDLE_MS
        || !net_reusable(c)) {
        net_close(c);
        return NULL;
    }
    return c;
}

static void put_cached(const net_opts_t *opts, net_conn_t *c)
{
    http_disconnect();
    g_conn = c;
    util_strncpy_safe(g_conn_host, opts->host, sizeof(g_conn_host));
    g_conn_port = opts->port;
    g_conn_tls = opts->use_tls;
    g_conn_idle_since = util_now_ms();
}

int http_post_stream(const net_opts_t *opts, const char *path,
                     const char *extra_headers,
                     const http_piece_t *body, int nbody,
                     http_sink_fn sink, void *sink_ctx, size_t max_body,
                     http_response_t *resp, char *err, size_t err_size)
{
    net_conn_t *c;
    reader_t *r;
    strbuf_t req;
    out_t out;
    char *line;
    const char *v;
    long content_length;
    int chunked;
    int keep;
    int reused;
    int attempt;
    int code;
    int rc;
    int i;
    unsigned long body_len;

    memset(resp, 0, sizeof(*resp));
    resp->retry_after = -1;
    resp->should_retry = -1;
    err[0] = '\0';

    body_len = 0;
    for (i = 0; i < nbody; i++) {
        body_len += (unsigned long)body[i].len;
    }
    strbuf_init(&req);
    strbuf_appendf(&req, "POST %s HTTP/1.1\r\n", path);
    strbuf_appendf(&req, "Host: %s\r\n", opts->host);
    strbuf_appendf(&req, "Content-Length: %lu\r\n", body_len);
    if (extra_headers != NULL) {
        strbuf_appends(&req, extra_headers);
    }
    strbuf_appends(&req, "\r\n");
    r = (reader_t *)calloc(1, sizeof(*r));
    line = (char *)malloc(LINE_MAX_LEN);
    if (req.oom || r == NULL || line == NULL) {
        snprintf(err, err_size, "out of memory");
        strbuf_free(&req);
        free(r);
        free(line);
        return NET_ERR;
    }
    memset(&out, 0, sizeof(out));
    strbuf_init(&out.buf);
    out.max = max_body;

    /*
     * A reused connection may have been closed by the server while idle.
     * If it fails before any response byte arrives, retry once on a fresh
     * connection (no backoff: this is not a server error).
     */
    for (attempt = 0; ; attempt++) {
        c = take_cached(opts);
        reused = c != NULL;
        if (c == NULL) {
            c = net_connect(opts, &code, err, err_size);
            if (c == NULL) {
                strbuf_free(&req);
                free(r);
                free(line);
                return code;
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
            net_close(c);
            strbuf_free(&req);
            free(r);
            free(line);
            return rc;
        }

        memset(r, 0, sizeof(*r));
        r->c = c;
        rc = read_line(r, line, LINE_MAX_LEN);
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

    /* Status line + headers (skipping any 1xx interim responses). */
    for (;;) {
        if (rc < 0) {
            goto fail_read;
        }
        if (strncmp(line, "HTTP/1.", 7) != 0 || strlen(line) < 12) {
            snprintf(err, err_size, "malformed HTTP status line");
            rc = NET_ERR;
            goto fail;
        }
        if (line[7] == '0') {
            keep = 0;                   /* HTTP/1.0: no implicit keep-alive */
        }
        resp->status = atoi(line + 9);
        if (resp->status < 100 || resp->status > 599) {
            snprintf(err, err_size, "malformed HTTP status line");
            rc = NET_ERR;
            goto fail;
        }
        for (;;) {
            rc = read_line(r, line, LINE_MAX_LEN);
            if (rc < 0) {
                goto fail_read;
            }
            if (rc == 0) {
                break;
            }
            if (header_is(line, "Content-Length", &v)) {
                content_length = parse_decimal(v);
                if (content_length < 0) {
                    snprintf(err, err_size, "bad Content-Length");
                    rc = NET_ERR;
                    goto fail;
                }
            } else if (header_is(line, "Transfer-Encoding", &v)) {
                chunked = strncasecmp(v, "chunked", 7) == 0;
            } else if (header_is(line, "Connection", &v)) {
                if (strncasecmp(v, "close", 5) == 0) {
                    keep = 0;
                }
            } else if (header_is(line, "Retry-After", &v)) {
                resp->retry_after = parse_decimal(v);
            } else if (header_is(line, "x-should-retry", &v)) {
                resp->should_retry = strncasecmp(v, "true", 4) == 0 ? 1 : 0;
            } else if (header_is(line, "request-id", &v)) {
                util_strncpy_safe(resp->request_id, v, sizeof(resp->request_id));
            } else if (header_is(line, "Content-Type", &v)) {
                util_strncpy_safe(resp->content_type, v, sizeof(resp->content_type));
            }
        }
        if (resp->status >= 200) {
            break;
        }
        content_length = -1;            /* 1xx: no body, read the next response */
        chunked = 0;
        rc = read_line(r, line, LINE_MAX_LEN);
    }

    /* Only a successful response goes to the sink; errors are buffered. */
    if (resp->status >= 200 && resp->status < 300 && sink != NULL) {
        out.sink = sink;
        out.sink_ctx = sink_ctx;
    }
    if (chunked) {
        rc = read_chunked(r, &out);
    } else if (content_length >= 0) {
        if (out.sink == NULL && (size_t)content_length > max_body) {
            snprintf(err, err_size, "response too large");
            rc = NET_ERR;
            goto fail;
        }
        if (out.sink == NULL) {
            strbuf_reserve(&out.buf, (size_t)content_length);
        }
        rc = read_exact(r, &out, (size_t)content_length);
    } else {
        keep = 0;                       /* body ends at EOF */
        rc = read_to_eof(r, &out);
    }
    if (out.sink_rc != 0) {
        resp->sink_rc = out.sink_rc;
        snprintf(err, err_size, "response stopped by consumer");
        rc = NET_ERR;
        goto fail;
    }
    if (rc < 0) {
        goto fail_read;
    }
    if (out.buf.oom) {
        snprintf(err, err_size, "out of memory");
        rc = NET_ERR;
        goto fail;
    }

    resp->body_len = out.buf.len;
    resp->body = out.sink != NULL ? NULL : strbuf_detach(&out.buf);
    strbuf_free(&out.buf);
    /* Bytes past the response would be a protocol error: do not reuse. */
    if (keep && r->pos == r->len) {
        put_cached(opts, c);
    } else {
        net_close(c);
    }
    free(line);
    free(r);
    return 0;

fail_read:
    rc = r->code ? r->code : rc;
    snprintf(err, err_size, "reading response: %s",
             rc == NET_ERR && net_error(c)[0] && strcmp(net_error(c), "connection error") != 0
                 ? net_error(c)
                 : (rc == NET_TIMEOUT ? "timed out"
                    : rc == NET_INTERRUPTED ? "interrupted"
                    : "connection closed or malformed response"));
fail:
    strbuf_free(&out.buf);
    free(line);
    free(r);
    net_close(c);
    return rc < 0 ? rc : NET_ERR;
}

void http_response_free(http_response_t *resp)
{
    if (resp != NULL) {
        free(resp->body);
        resp->body = NULL;
        resp->body_len = 0;
    }
}
