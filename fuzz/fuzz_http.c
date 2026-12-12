/*
 * fuzz_http.c - src/http.c: HTTP/1.1 response parsing
 *
 * The input is everything the server sends back: status line, headers,
 * and a chunked, Content-Length or read-to-EOF body. http.c reads through
 * the net_* functions; this file defines them (a link-time seam: the fuzz
 * build does not link net.c), so net_read() hands out the input in pieces
 * of the size a split mode chooses. http.c itself is unchanged.
 *
 * Oracle: return code, status, parsed headers and the body bytes the sink
 * (or the buffer) receives are the same for every chunking. A sink that
 * stops early stops at the same byte count every time.
 */

#include "fuzz.h"
#include "http.h"
#include "net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Fake net.c                                                          */
/* ------------------------------------------------------------------ */

struct net_conn {
    int open;
};

static struct net_conn g_fake;
static const unsigned char *g_in;
static size_t g_in_len;
static size_t g_in_off;
static fuzz_split_t g_split;
static int g_end_code;          /* what net_read returns after the input: 0 or NET_* */
static int g_conns;             /* connections opened by this request */

net_conn_t *net_connect(const net_opts_t *opts, int *code, char *err, size_t err_size)
{
    (void)opts;
    if (g_conns++ > 0) {
        /* http.c retries once on a fresh connection; the server is gone. */
        *code = NET_ERR;
        snprintf(err, err_size, "connection refused");
        return NULL;
    }
    g_fake.open = 1;
    return &g_fake;
}

int net_write(net_conn_t *c, const void *data, size_t len)
{
    (void)c;
    (void)data;
    (void)len;
    return 0;
}

int net_flush(net_conn_t *c)
{
    (void)c;
    return 0;
}

int net_reusable(net_conn_t *c)
{
    (void)c;
    return 0;
}

int net_read(net_conn_t *c, void *buf, size_t len)
{
    size_t n;

    FUZZ_ASSERT(c == &g_fake && c->open);
    FUZZ_ASSERT(len > 0);
    if (g_in_off >= g_in_len) {
        return g_end_code;
    }
    do {
        n = fuzz_split_next(&g_split, g_in_len - g_in_off);
    } while (n == 0);               /* 0 would mean EOF */
    if (n > len) n = len;
    memcpy(buf, g_in + g_in_off, n);
    g_in_off += n;
    return (int)n;
}

const char *net_error(net_conn_t *c)
{
    (void)c;
    return g_end_code == NET_ERR ? "connection reset" : "";
}

void net_close(net_conn_t *c)
{
    if (c == NULL) return;
    FUZZ_ASSERT(c == &g_fake && c->open);
    c->open = 0;
}

/* ------------------------------------------------------------------ */

typedef struct {
    fuzz_buf_t body;
    size_t stop_at;             /* stop once this many bytes arrived (0: never) */
} sink_t;

static int sink(void *ctx, const char *data, size_t len)
{
    sink_t *s = (sink_t *)ctx;

    FUZZ_ASSERT(len > 0);
    if (s->stop_at && s->body.len + len >= s->stop_at) {
        fuzz_buf_add(&s->body, data, s->stop_at - s->body.len);
        return 5;
    }
    fuzz_buf_add(&s->body, data, len);
    return 0;
}

static int run(const unsigned char *data, size_t size, int mode, unsigned long h,
               fuzz_buf_t *log)
{
    net_opts_t opts;
    http_response_t resp;
    http_piece_t piece;
    sink_t s;
    int use_sink;
    size_t max_body;
    char err[256];
    char tmp[256];
    int rc;

    g_in = data;
    g_in_len = size;
    g_in_off = 0;
    g_conns = 0;
    g_end_code = (h & 0x300) == 0 ? NET_TIMEOUT : ((h & 0x300) == 0x100 ? NET_ERR : 0);
    fuzz_split_init(&g_split, mode, h);

    memset(&opts, 0, sizeof(opts));
    opts.host = "api.example.test";
    opts.port = 443;
    opts.use_tls = 1;
    piece.data = "{}";
    piece.len = 2;
    fuzz_buf_init(&s.body);
    s.stop_at = (h & 0xC00) == 0 ? (size_t)(h >> 16) % 64 + 1 : 0;
    use_sink = (h & 0x1000) == 0;
    max_body = (h & 0x6000) == 0 ? (size_t)(h >> 20) % 128 : 64UL * 1024UL;

    rc = http_post_stream(&opts, "/v1/messages", "x-api-key: k\r\n", &piece, 1,
                          use_sink ? sink : NULL, &s, max_body, &resp,
                          err, sizeof(err));
    FUZZ_ASSERT(!g_fake.open || rc == 0);   /* failures close the connection */
    FUZZ_ASSERT(strlen(resp.request_id) < sizeof(resp.request_id));
    FUZZ_ASSERT(strlen(resp.content_type) < sizeof(resp.content_type));
    if (rc == 0) {
        FUZZ_ASSERT(resp.status >= 200 && resp.status <= 599);
        if (resp.body != NULL) {
            FUZZ_ASSERT(resp.body[resp.body_len] == '\0');
            FUZZ_ASSERT(resp.body_len <= max_body);
        }
    }

    fuzz_buf_init(log);
    sprintf(tmp, "rc %d status %d retry %ld should %d sink %d", rc, resp.status,
            resp.retry_after, resp.should_retry, resp.sink_rc);
    fuzz_buf_adds(log, tmp);
    fuzz_buf_adds(log, resp.request_id);
    fuzz_buf_adds(log, resp.content_type);
    fuzz_buf_adds(log, err);
    fuzz_buf_add(log, s.body.data, s.body.len);
    fuzz_buf_adds(log, "|");
    if (resp.body != NULL) fuzz_buf_add(log, resp.body, resp.body_len);
    http_response_free(&resp);
    fuzz_buf_free(&s.body);
    http_disconnect();              /* never carry a cached connection over */
    return rc;
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    return 0;
}

int LLVMFuzzerTestOneInput(const unsigned char *data, size_t size)
{
    unsigned long h = fuzz_hash(data, size);
    fuzz_buf_t ref;
    fuzz_buf_t got;
    int rc_ref;
    int rc;
    int mode;

    rc_ref = run(data, size, FUZZ_SPLIT_WHOLE, h, &ref);
    for (mode = FUZZ_SPLIT_BYTES; mode < FUZZ_SPLIT_MODES; mode++) {
        rc = run(data, size, mode, h, &got);
        if (rc != rc_ref || !fuzz_buf_eq(&ref, &got)) {
            fuzz_fail("http: split mode %d gave a different result (rc %d vs %d)",
                      mode, rc, rc_ref);
        }
        fuzz_buf_free(&got);
    }
    fuzz_buf_free(&ref);
    return 0;
}
