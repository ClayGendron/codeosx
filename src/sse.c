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
    memset(s, 0, sizeof(*s));       /* also empties both buffers */
    s->fn = fn;
    s->ctx = ctx;
    s->max_event = max_event;
}

void sse_free(sse_t *s)
{
    strbuf_free(&s->line);
    strbuf_free(&s->data);
}

/* Handle the complete line in s->line (terminator removed). */
static int sse_line(sse_t *s)
{
    const char *p = s->line.data;       /* NUL-terminated */
    size_t n = s->line.len;
    const char *v;
    size_t k;
    int rc = 0;

    s->line.len = 0;
    if (n == 0) {                       /* blank line: dispatch */
        if (s->data.len > 0) {
            s->events++;
            s->data.data[--s->data.len] = '\0';     /* the last line's LF */
            rc = s->fn(s->ctx, s->event[0] ? s->event : "message",
                       s->data.data, s->data.len);
            s->data.len = 0;            /* keep the allocation */
        }
        s->event[0] = '\0';
        return rc;
    }
    v = (const char *)memchr(p, ':', n);
    k = v != NULL ? (size_t)(v - p) : n;        /* ":..." (k 0) is a comment */
    v = p + k + (v != NULL);
    if (*v == ' ') v++;
    n -= (size_t)(v - p);
    if (k == 4 && memcmp(p, "data", 4) == 0) {
        if (s->data.len + n + 1 > s->max_event || strbuf_append(&s->data, v, n) != 0) {
            return -1;
        }
        return strbuf_append(&s->data, "\n", 1);
    }
    if (k == 5 && memcmp(p, "event", 5) == 0) {
        util_strncpy_safe(s->event, v, sizeof(s->event));
    }
    return 0;
}

int sse_feed(sse_t *s, const char *buf, size_t len)
{
    size_t n;
    int rc;

    while (len > 0) {
        if (s->skip_lf && *buf == '\n') {
            n = 0;                      /* the LF of a CRLF */
            s->skip_lf = 0;
        } else {
            for (n = 0; n < len && buf[n] != '\n' && buf[n] != '\r'; n++) {
            }
            if (s->line.len + n > s->max_event || strbuf_append(&s->line, buf, n) != 0) {
                return -1;
            }
            s->skip_lf = 0;
            if (n == len) break;        /* a partial line: kept for the next feed */
            s->skip_lf = buf[n] == '\r';
            rc = sse_line(s);
            if (rc != 0) return rc;
        }
        buf += n + 1;
        len -= n + 1;
    }
    return 0;
}
