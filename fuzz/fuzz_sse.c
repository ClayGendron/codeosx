/*
 * fuzz_sse.c - src/sse.c: the Server-Sent Events parser
 *
 * The input is a response body. It is fed whole, one byte at a time and in
 * random pieces (seeded from the input), with a random event size limit.
 * Oracle: every run dispatches the same events (name + data) and returns
 * the same result, wherever the chunk boundaries fall; event names stay
 * NUL-terminated and short.
 */

#include "fuzz.h"
#include "sse.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    fuzz_buf_t log;
    unsigned long stop_after;   /* callback returns 7 at this event (0: never) */
    unsigned long n;
} rec_t;

static int on_event(void *ctx, const char *event, const char *data, size_t len)
{
    rec_t *r = (rec_t *)ctx;
    size_t en = strlen(event);

    FUZZ_ASSERT(en < 32);
    FUZZ_ASSERT(data != NULL && data[len] == '\0');     /* data is NUL-terminated */
    fuzz_buf_adds(&r->log, event);
    fuzz_buf_add(&r->log, &len, sizeof(len));
    fuzz_buf_add(&r->log, data, len);
    r->n++;
    return r->stop_after && r->n == r->stop_after ? 7 : 0;
}

static int run(const unsigned char *data, size_t size, int mode, unsigned long seed,
               size_t max_event, unsigned long stop_after, fuzz_buf_t *log)
{
    sse_t s;
    rec_t r;
    fuzz_split_t sp;
    size_t off = 0;
    size_t n;
    int rc = 0;
    unsigned char *piece;

    fuzz_buf_init(&r.log);
    r.stop_after = stop_after;
    r.n = 0;
    sse_init(&s, on_event, &r, max_event);
    fuzz_split_init(&sp, mode, seed);
    while (off < size) {
        n = fuzz_split_next(&sp, size - off);
        piece = fuzz_dup(data + off, n);        /* exact size: over-reads trap */
        rc = sse_feed(&s, (const char *)piece, n);
        free(piece);
        off += n;
        if (rc != 0) break;
    }
    FUZZ_ASSERT(s.events == r.n);
    sse_free(&s);
    *log = r.log;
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
    size_t max_event;
    unsigned long stop_after;
    fuzz_buf_t ref;
    fuzz_buf_t got;
    int rc_ref;
    int rc;
    int mode;

    /* Mostly a roomy limit; sometimes a tiny one to hit the limit checks. */
    max_event = (h & 3) == 0 ? (size_t)(h >> 8) % 64 : 1024 * 1024;
    stop_after = (h & 0x30) == 0 ? (h >> 12) % 8 : 0;

    rc_ref = run(data, size, FUZZ_SPLIT_WHOLE, 0, max_event, stop_after, &ref);
    for (mode = FUZZ_SPLIT_BYTES; mode < FUZZ_SPLIT_MODES; mode++) {
        rc = run(data, size, mode, h, max_event, stop_after, &got);
        /*
         * The size limit counts the carried partial line, so a small limit
         * can trip earlier for some splits than for others: compare only
         * when neither run hit it.
         */
        if (rc_ref != -1 && rc != -1) {
            if (rc != rc_ref || !fuzz_buf_eq(&ref, &got)) {
                fuzz_fail("sse: split mode %d gave a different result "
                          "(rc %d vs %d, log %lu vs %lu bytes)", mode, rc, rc_ref,
                          (unsigned long)got.len, (unsigned long)ref.len);
            }
        }
        fuzz_buf_free(&got);
    }
    fuzz_buf_free(&ref);
    return 0;
}
