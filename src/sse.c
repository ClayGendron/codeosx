/*
 * sse.c - Incremental Server-Sent Events (text/event-stream) parser
 *
 * Follows the WHATWG event-stream rules that matter for the Messages API:
 * lines end in LF, CR or CRLF; a blank line dispatches; "event:" names the
 * event; "data:" lines are joined with LF; lines starting with ':' are
 * comments; one space after the colon is dropped; other fields (id, retry)
 * are ignored.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "sse.h"

#include <string.h>

void sse_init(sse_t *s, sse_event_fn fn, void *ctx, size_t max_event)
{
    memset(s, 0, sizeof(*s));
    strbuf_init(&s->line);
    strbuf_init(&s->data);
    s->fn = fn;
    s->ctx = ctx;
    s->max_event = max_event;
}

void sse_free(sse_t *s)
{
    strbuf_free(&s->line);
    strbuf_free(&s->data);
}

/* Handle one complete line (terminator removed). */
static int sse_line(sse_t *s, const char *p, size_t n)
{
    const char *v;
    size_t fn;
    size_t vn;
    int rc;

    if (n == 0) {                       /* blank line: dispatch */
        if (!s->has_data) {
            s->event[0] = '\0';
            return 0;
        }
        s->events++;
        rc = s->fn(s->ctx, s->event[0] ? s->event : "message",
                   s->data.data ? s->data.data : "", s->data.len);
        s->data.len = 0;                /* keep the allocation */
        if (s->data.data) s->data.data[0] = '\0';
        s->has_data = 0;
        s->event[0] = '\0';
        return rc;
    }
    if (p[0] == ':') {
        return 0;                       /* comment */
    }
    v = (const char *)memchr(p, ':', n);
    if (v == NULL) {
        fn = n;
        v = p + n;
        vn = 0;
    } else {
        fn = (size_t)(v - p);
        v++;
        vn = n - fn - 1;
        if (vn > 0 && *v == ' ') {
            v++;
            vn--;
        }
    }
    if (fn == 4 && memcmp(p, "data", 4) == 0) {
        if (s->data.len + vn + 1 > s->max_event) {
            return -1;
        }
        if (s->has_data && strbuf_append(&s->data, "\n", 1) != 0) {
            return -1;
        }
        if (strbuf_append(&s->data, v, vn) != 0) {
            return -1;
        }
        s->has_data = 1;
    } else if (fn == 5 && memcmp(p, "event", 5) == 0) {
        if (vn >= sizeof(s->event)) {
            vn = sizeof(s->event) - 1;
        }
        memcpy(s->event, v, vn);
        s->event[vn] = '\0';
    }
    return 0;
}

int sse_feed(sse_t *s, const char *buf, size_t len)
{
    const char *p;
    const char *end;
    const char *eol;
    int rc;

    p = buf;
    end = buf + len;
    if (s->skip_lf && p < end) {
        if (*p == '\n') p++;
        s->skip_lf = 0;
    }
    while (p < end) {
        /* Find the next CR or LF. */
        eol = p;
        while (eol < end && *eol != '\n' && *eol != '\r') eol++;
        if (eol == end) {
            /* Partial line: keep it for the next feed. */
            if (s->line.len + (size_t)(end - p) > s->max_event) {
                return -1;
            }
            if (strbuf_append(&s->line, p, (size_t)(end - p)) != 0) {
                return -1;
            }
            return 0;
        }
        if (s->line.len > 0) {
            /* Complete a carried-over line. */
            if (strbuf_append(&s->line, p, (size_t)(eol - p)) != 0) {
                return -1;
            }
            rc = sse_line(s, s->line.data, s->line.len);
            s->line.len = 0;
        } else {
            rc = sse_line(s, p, (size_t)(eol - p));   /* zero-copy */
        }
        if (*eol == '\r') {
            if (eol + 1 < end) {
                if (eol[1] == '\n') eol++;
            } else {
                s->skip_lf = 1;
            }
        }
        p = eol + 1;
        if (rc != 0) {
            return rc;
        }
    }
    return 0;
}
