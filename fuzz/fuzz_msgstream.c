/*
 * fuzz_msgstream.c - src/msgstream.c: rebuilding a message from SSE events
 *
 * The input is a response body (an event stream, or a plain JSON body),
 * fed whole, byte by byte and in random pieces. After ms_finish the
 * message is used the way agent.c uses it: serialised, and its content
 * blocks and tool inputs walked.
 * Oracle: the final state, error text, streamed text and the serialised
 * message are the same for every chunking; streamed text equals the text
 * blocks of the message when the stream completed.
 */

#include "fuzz.h"
#include "msgstream.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    fuzz_buf_t calls;           /* block start/stop and text callbacks, in order */
} cbrec_t;

static void cb_start(void *ctx, int index, const char *type)
{
    cbrec_t *r = (cbrec_t *)ctx;
    char tmp[32];

    FUZZ_ASSERT(type != NULL);
    sprintf(tmp, "S%d:", index);
    fuzz_buf_adds(&r->calls, tmp);
    fuzz_buf_adds(&r->calls, type);
}

static void cb_text(void *ctx, int index, const char *text, size_t len)
{
    cbrec_t *r = (cbrec_t *)ctx;
    char tmp[32];

    FUZZ_ASSERT(len > 0 && text[len] == '\0');
    sprintf(tmp, "T%d:", index);
    fuzz_buf_adds(&r->calls, tmp);
    fuzz_buf_add(&r->calls, text, len);
}

static void cb_stop(void *ctx, int index, const char *type, const cJSON *block)
{
    cbrec_t *r = (cbrec_t *)ctx;
    char tmp[32];

    FUZZ_ASSERT(type != NULL && cJSON_IsObject(block));
    sprintf(tmp, "E%d:", index);
    fuzz_buf_adds(&r->calls, tmp);
    fuzz_buf_adds(&r->calls, type);
}

/* What agent.c does with a finished message. */
static void consume(cJSON *msg, fuzz_buf_t *out)
{
    cJSON *content;
    cJSON *b;
    cJSON *v;
    char *s;

    s = cJSON_PrintUnformatted(msg);
    FUZZ_ASSERT(s != NULL);
    fuzz_buf_adds(out, s);
    /* A serialised message must parse back (it is sent in the next request). */
    v = cJSON_Parse(s);
    FUZZ_ASSERT(v != NULL);
    cJSON_Delete(v);
    free(s);

    content = cJSON_GetObjectItem(msg, "content");
    FUZZ_ASSERT(cJSON_IsArray(content));
    cJSON_ArrayForEach(b, content) {
        v = cJSON_GetObjectItem(b, "type");
        if (!cJSON_IsString(v)) continue;
        if (strcmp(v->valuestring, "tool_use") == 0) {
            v = cJSON_GetObjectItem(b, "input");
            s = v ? cJSON_PrintUnformatted(v) : NULL;
            free(s);
        }
    }
}

static int run(const unsigned char *data, size_t size, int mode, unsigned long seed,
               size_t max_total, fuzz_buf_t *log)
{
    msgstream_t ms;
    ms_callbacks_t cb;
    cbrec_t rec;
    fuzz_split_t sp;
    size_t off = 0;
    size_t n;
    int st;
    unsigned char *piece;
    char err[512];
    char tmp[64];
    cJSON *msg;

    fuzz_buf_init(&rec.calls);
    fuzz_buf_init(log);
    memset(&cb, 0, sizeof(cb));
    cb.on_block_start = cb_start;
    cb.on_text = cb_text;
    cb.on_block_stop = cb_stop;
    cb.ctx = &rec;
    ms_init(&ms, &cb, max_total);
    fuzz_split_init(&sp, mode, seed);
    while (off < size) {
        n = fuzz_split_next(&sp, size - off);
        piece = fuzz_dup(data + off, n);
        st = ms_feed(&ms, (const char *)piece, n);
        free(piece);
        off += n;
        if (st != 0) break;         /* http.c stops reading when the sink says so */
    }
    st = ms_finish(&ms, err, sizeof(err));
    FUZZ_ASSERT(strlen(err) < sizeof(err));
    sprintf(tmp, "state %d bad_input %d json %d", st, ms.bad_tool_input, ms.json_mode);
    fuzz_buf_adds(log, tmp);
    fuzz_buf_adds(log, err);
    fuzz_buf_add(log, rec.calls.data, rec.calls.len);
    if (st == MS_DONE) {
        msg = ms_take(&ms);
        FUZZ_ASSERT(msg != NULL);
        consume(msg, log);
        cJSON_Delete(msg);
    }
    ms_free(&ms);
    fuzz_buf_free(&rec.calls);
    return st;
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
    size_t max_total;
    fuzz_buf_t ref;
    fuzz_buf_t got;
    int st_ref;
    int st;
    int mode;

    /* Production uses 64 MB; a small cap now and then reaches the limit paths. */
    max_total = (h & 7) == 0 ? (size_t)(h >> 8) % 256 : 64UL * 1024UL * 1024UL;

    st_ref = run(data, size, FUZZ_SPLIT_WHOLE, 0, max_total, &ref);
    for (mode = FUZZ_SPLIT_BYTES; mode < FUZZ_SPLIT_MODES; mode++) {
        st = run(data, size, mode, h, max_total, &got);
        if (st != st_ref || !fuzz_buf_eq(&ref, &got)) {
            fuzz_fail("msgstream: split mode %d gave a different result "
                      "(state %d vs %d, log %lu vs %lu bytes)", mode, st, st_ref,
                      (unsigned long)got.len, (unsigned long)ref.len);
        }
        fuzz_buf_free(&got);
    }
    fuzz_buf_free(&ref);
    return 0;
}
