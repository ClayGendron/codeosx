/*
 * sse.h - Incremental Server-Sent Events (text/event-stream) parser
 *
 * Feed it body bytes split anywhere (mid-line, mid-CRLF, mid-UTF-8); it
 * calls back once per complete event with the event name and the joined
 * data lines. Only the current partial line and the current event's data
 * are held, in two buffers that are reused across events.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef SSE_H
#define SSE_H

#include <stddef.h>
#include "util.h"

/* Return 0 to continue, non-zero to stop (sse_feed returns that value). */
typedef int (*sse_event_fn)(void *ctx, const char *event,
                            const char *data, size_t len);

typedef struct {
    strbuf_t line;          /* partial line carried between feeds */
    strbuf_t data;          /* data lines of the current event, '\n'-joined */
    char event[32];         /* "event:" field of the current event */
    int has_data;
    int skip_lf;            /* previous feed ended on CR: drop a leading LF */
    size_t max_event;       /* data larger than this is an error */
    sse_event_fn fn;
    void *ctx;
    unsigned long events;   /* events dispatched */
} sse_t;

void sse_init(sse_t *s, sse_event_fn fn, void *ctx, size_t max_event);

/*
 * Returns 0, the callback's non-zero value, or -1 on a protocol error
 * (event too large, out of memory).
 */
int sse_feed(sse_t *s, const char *buf, size_t len);

void sse_free(sse_t *s);

#endif /* SSE_H */
