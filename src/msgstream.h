/*
 * msgstream.h - Rebuild a Messages API response from its SSE stream
 *
 * Used as an http_post_stream sink. Raw body bytes go through the SSE
 * parser; each event updates one cJSON message object that ends up with
 * the same shape as a non-streaming response body:
 *   message_start        -> the message (id, model, usage, empty content)
 *   content_block_start  -> the block as sent (text "", tool_use input {},
 *                           thinking "", redacted_thinking/server blocks whole)
 *   *_delta              -> text / thinking / signature appended, tool input
 *                           JSON collected and parsed once at block stop,
 *                           citations appended; unknown deltas ignored
 *   message_delta        -> stop_reason etc. and usage merged in
 *   message_stop         -> done
 *   error                -> error type and message recorded
 * Long strings are collected in a buffer that becomes the cJSON string
 * (no copy), so a block costs O(n), not O(n^2).
 *
 * If the body is plain JSON (a proxy or mock that ignored "stream"), it is
 * buffered and parsed whole instead.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef MSGSTREAM_H
#define MSGSTREAM_H

#include <stddef.h>
#include "cJSON.h"
#include "sse.h"

typedef struct {
    /* type is the block's "type" ("text", "tool_use", ...). */
    void (*on_block_start)(void *ctx, int index, const char *type);
    /* A text_delta; text is NUL-terminated, len > 0. */
    void (*on_text)(void *ctx, int index, const char *text, size_t len);
    void (*on_block_stop)(void *ctx, int index, const char *type);
    void *ctx;
} ms_callbacks_t;

#define MS_STARTING   0     /* nothing parsed yet */
#define MS_STREAMING  1
#define MS_DONE       2     /* message_stop seen (or whole JSON parsed) */
#define MS_ERROR      3     /* "error" event */
#define MS_BAD        4     /* malformed stream / limits / out of memory */

typedef struct {
    int state;
    int json_mode;          /* body turned out to be plain JSON */
    int sniffed;            /* first non-blank body byte seen: mode decided */
    cJSON *msg;             /* the message being built */
    cJSON *content;         /* msg's content array (owned by msg) */
    /* The one open string accumulator: block + field. */
    cJSON *acc_block;
    const char *acc_field;  /* "text", "thinking", "signature", "input" */
    strbuf_t acc;
    int open;               /* the last block has started and not ended */
    int bad_tool_input;     /* tool_use inputs that did not parse */
    int shown;              /* on_text was called */
    char err_type[64];
    char err_msg[256];
    size_t total;           /* delta bytes received */
    size_t max_total;
    unsigned long events;
    unsigned long unknown;  /* events/deltas ignored */
    unsigned long pings;
    double t_last;          /* time of the last event (util_now_ms) */
    double max_gap_ms;      /* longest silence between events */
    sse_t sse;
    const ms_callbacks_t *cb;
} msgstream_t;

/* cb is not copied. */
void ms_init(msgstream_t *ms, const ms_callbacks_t *cb, size_t max_total);

/* http_sink_fn: feed raw body bytes. Non-zero stops the HTTP read. */
int ms_feed(void *ms, const char *data, size_t len);

/*
 * Call after the body ended. Returns MS_DONE (message available via
 * ms_take), or the failure state with a description in err.
 */
int ms_finish(msgstream_t *ms, char *err, size_t err_size);

/* Ownership of the finished message moves to the caller. */
cJSON *ms_take(msgstream_t *ms);

/*
 * The user stopped the reply: what came of it so far, as a message that can
 * go into the transcript (text up to there; no half tool call, thinking or
 * summary; no thinking at the end). Its content can be empty. NULL: nothing came.
 */
cJSON *ms_cut(msgstream_t *ms);

void ms_free(msgstream_t *ms);

#endif /* MSGSTREAM_H */
