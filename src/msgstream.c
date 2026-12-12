/*
 * msgstream.c - Rebuild a Messages API response from its SSE stream
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "msgstream.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MS_MAX_EVENT (16UL * 1024UL * 1024UL)   /* one SSE event's data */

static int on_event(void *ctx, const char *event, const char *data, size_t len);

void ms_init(msgstream_t *ms, const ms_callbacks_t *cb, size_t max_total)
{
    memset(ms, 0, sizeof(*ms));
    strbuf_init(&ms->acc);
    sse_init(&ms->sse, on_event, ms, MS_MAX_EVENT);
    if (cb != NULL) ms->cb = *cb;
    ms->max_total = max_total;
}

void ms_free(msgstream_t *ms)
{
    cJSON_Delete(ms->msg);
    ms->msg = NULL;
    strbuf_free(&ms->acc);
    sse_free(&ms->sse);
}

cJSON *ms_take(msgstream_t *ms)
{
    cJSON *m = ms->msg;
    ms->msg = NULL;
    return m;
}

static int bad(msgstream_t *ms, const char *why)
{
    if (ms->state != MS_BAD && ms->state != MS_ERROR) {
        ms->state = MS_BAD;
        snprintf(ms->err_msg, sizeof(ms->err_msg), "%s", why);
    }
    return -1;
}

/* Put item under key in obj, replacing any existing value. */
static int put(cJSON *obj, const char *key_in, cJSON *item)
{
    char key[64];

    if (item == NULL) return -1;
    /* Copy: key_in may be item->string, which the cJSON calls free. */
    if (strlen(key_in) >= sizeof(key)) {
        cJSON_Delete(item);
        return 0;
    }
    strcpy(key, key_in);
    if (cJSON_GetObjectItemCaseSensitive(obj, key) != NULL) {
        return cJSON_ReplaceItemInObjectCaseSensitive(obj, key, item) ? 0 : -1;
    }
    return cJSON_AddItemToObject(obj, key, item) ? 0 : -1;
}

/*
 * Move every member of src into dst (replacing). src is left empty.
 * "content" is never moved: ms->content and the open accumulator point into
 * the message's content array, so replacing it (a malformed message_delta)
 * would leave them dangling.
 */
static int merge(cJSON *dst, cJSON *src)
{
    cJSON *it;

    if (!cJSON_IsObject(dst) || !cJSON_IsObject(src)) return 0;
    while (src->child != NULL) {
        it = cJSON_DetachItemViaPointer(src, src->child);
        if (it->string == NULL || strcmp(it->string, "content") == 0
            || put(dst, it->string, it) != 0) {
            cJSON_Delete(it);
        }
    }
    return 0;
}

/* Store a malloc'd string as obj[key] without copying it. */
static int put_owned_string(cJSON *obj, const char *key, char *s)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);

    if (cJSON_IsString(item)) {
        free(item->valuestring);
        item->valuestring = s;
        return 0;
    }
    item = cJSON_CreateString("");
    if (item == NULL) {
        free(s);
        return -1;
    }
    free(item->valuestring);
    item->valuestring = s;
    return put(obj, key, item);
}

static int is_json_field(const char *field)
{
    return strcmp(field, "input") == 0;
}

/* Write the open accumulator into its block. */
static int acc_flush(msgstream_t *ms)
{
    cJSON *v;
    char *s;
    char *t;
    size_t n;
    int rc;

    if (ms->acc_block == NULL) return 0;
    if (ms->acc.oom) {
        ms->acc_block = NULL;
        return bad(ms, "out of memory");
    }
    rc = 0;
    if (is_json_field(ms->acc_field)) {
        if (ms->acc.len > 0) {
            v = cJSON_ParseWithLength(ms->acc.data, ms->acc.len);
            if (v == NULL) {
                /* Incomplete (e.g. cut at max_tokens): never run it. */
                ms->bad_tool_input = 1;
                v = cJSON_CreateObject();
            }
            rc = put(ms->acc_block, "input", v);
        }
        strbuf_free(&ms->acc);
        strbuf_init(&ms->acc);
    } else if (ms->acc.len > 0 || cJSON_GetObjectItemCaseSensitive(ms->acc_block,
                                                                  ms->acc_field) == NULL) {
        n = ms->acc.len;
        s = strbuf_detach(&ms->acc);
        strbuf_init(&ms->acc);
        if (s == NULL) {
            s = (char *)malloc(1);
            if (s != NULL) s[0] = '\0';
        } else {
            t = (char *)realloc(s, n + 1);      /* give back the growth slack */
            if (t != NULL) s = t;
        }
        rc = s ? put_owned_string(ms->acc_block, ms->acc_field, s) : -1;
    }
    ms->acc_block = NULL;
    ms->acc_field = NULL;
    return rc != 0 ? bad(ms, "out of memory") : 0;
}

/* Append to block[field], opening the accumulator for it if needed. */
static int acc_append(msgstream_t *ms, int index, cJSON *block, const char *field,
                      const char *s, size_t n)
{
    const cJSON *cur;

    if (ms->acc_block != block || strcmp(ms->acc_field, field) != 0) {
        if (ms->acc_block != NULL && is_json_field(ms->acc_field)) {
            /* The API never interleaves blocks; don't guess with tool input. */
            return bad(ms, "interleaved tool input in stream");
        }
        if (acc_flush(ms) != 0) return -1;
        ms->acc_block = block;
        ms->acc_index = index;
        ms->acc_field = field;
        if (!is_json_field(field)) {
            cur = cJSON_GetObjectItemCaseSensitive(block, field);
            if (cJSON_IsString(cur) && cur->valuestring[0] != '\0') {
                strbuf_appends(&ms->acc, cur->valuestring);
            }
        }
    }
    ms->total += n;
    if (ms->total > ms->max_total) return bad(ms, "response too large");
    if (strbuf_append(&ms->acc, s, n) != 0) return bad(ms, "out of memory");
    return 0;
}

static const char *str_of(const cJSON *obj, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

static int int_of(const cJSON *obj, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
    return cJSON_IsNumber(v) ? v->valueint : -1;
}

static cJSON *block_at(msgstream_t *ms, int index)
{
    if (ms->acc_block != NULL && ms->acc_index == index) return ms->acc_block;
    if (index < 0 || index >= ms->nblocks) return NULL;
    return cJSON_GetArrayItem(ms->content, index);
}

static int ev_message_start(msgstream_t *ms, cJSON *root)
{
    cJSON *m = cJSON_DetachItemFromObjectCaseSensitive(root, "message");
    cJSON *c;

    if (!cJSON_IsObject(m)) {
        cJSON_Delete(m);
        return bad(ms, "message_start without a message");
    }
    /* A second message_start replaces the first (defensive). */
    ms->acc_block = NULL;
    strbuf_free(&ms->acc);
    strbuf_init(&ms->acc);
    cJSON_Delete(ms->msg);
    ms->msg = m;
    c = cJSON_GetObjectItemCaseSensitive(m, "content");
    if (!cJSON_IsArray(c)) {
        c = cJSON_CreateArray();
        if (put(m, "content", c) != 0) return bad(ms, "out of memory");
    }
    ms->content = c;
    ms->nblocks = cJSON_GetArraySize(c);
    ms->state = MS_STREAMING;
    return 0;
}

static int ev_block_start(msgstream_t *ms, cJSON *root)
{
    int index = int_of(root, "index");
    cJSON *b = cJSON_DetachItemFromObjectCaseSensitive(root, "content_block");
    const char *type;

    if (ms->msg == NULL || !cJSON_IsObject(b) || index < 0 || index > ms->nblocks) {
        cJSON_Delete(b);
        return bad(ms, "unexpected content_block_start");
    }
    if (index == ms->nblocks) {
        cJSON_AddItemToArray(ms->content, b);
        ms->nblocks++;
    } else {
        if (ms->acc_index == index && acc_flush(ms) != 0) {
            cJSON_Delete(b);
            return -1;
        }
        cJSON_ReplaceItemInArray(ms->content, index, b);
    }
    type = str_of(b, "type");
    if (ms->cb.on_block_start) ms->cb.on_block_start(ms->cb.ctx, index, type ? type : "");
    return 0;
}

static int ev_block_delta(msgstream_t *ms, cJSON *root)
{
    int index = int_of(root, "index");
    cJSON *delta = cJSON_GetObjectItemCaseSensitive(root, "delta");
    cJSON *block = block_at(ms, index);
    const char *dt = str_of(delta, "type");
    const char *field = NULL;
    const char *s = NULL;

    if (block == NULL || dt == NULL) return bad(ms, "unexpected content_block_delta");

    if (strcmp(dt, "text_delta") == 0) {
        field = "text";
        s = str_of(delta, "text");
    } else if (strcmp(dt, "input_json_delta") == 0) {
        field = "input";
        s = str_of(delta, "partial_json");
    } else if (strcmp(dt, "thinking_delta") == 0) {
        field = "thinking";
        s = str_of(delta, "thinking");
    } else if (strcmp(dt, "signature_delta") == 0) {
        field = "signature";
        s = str_of(delta, "signature");
    } else if (strcmp(dt, "compaction_delta") == 0) {
        /* The whole summary in one delta; null when none was written. */
        field = "content";
        s = str_of(delta, "content");
        if (s == NULL) return 0;
    } else if (strcmp(dt, "citations_delta") == 0) {
        cJSON *cit = cJSON_DetachItemFromObjectCaseSensitive(delta, "citation");
        cJSON *arr = cJSON_GetObjectItemCaseSensitive(block, "citations");
        if (cit == NULL) return 0;
        if (!cJSON_IsArray(arr)) {
            arr = cJSON_CreateArray();
            if (put(block, "citations", arr) != 0) {
                cJSON_Delete(cit);
                return bad(ms, "out of memory");
            }
        }
        cJSON_AddItemToArray(arr, cit);
        return 0;
    } else {
        ms->unknown++;              /* a newer delta type: skip it */
        return 0;
    }
    if (s == NULL) return bad(ms, "malformed delta");
    if (acc_append(ms, index, block, field, s, strlen(s)) != 0) return -1;
    if (field[0] == 't' && field[1] == 'e' && s[0] != '\0') {     /* "text" */
        ms->shown = 1;
        if (ms->cb.on_text) ms->cb.on_text(ms->cb.ctx, index, s, strlen(s));
    }
    return 0;
}

static int ev_block_stop(msgstream_t *ms, cJSON *root)
{
    int index = int_of(root, "index");
    cJSON *block;
    const char *type;

    if (ms->acc_block != NULL && ms->acc_index == index && acc_flush(ms) != 0) {
        return -1;
    }
    block = block_at(ms, index);
    if (block == NULL) return bad(ms, "unexpected content_block_stop");
    type = str_of(block, "type");
    if (ms->cb.on_block_stop) ms->cb.on_block_stop(ms->cb.ctx, index, type ? type : "");
    return 0;
}

static int ev_message_delta(msgstream_t *ms, cJSON *root)
{
    cJSON *u;
    cJSON *d;

    if (ms->msg == NULL) return bad(ms, "message_delta before message_start");
    d = cJSON_DetachItemFromObjectCaseSensitive(root, "delta");
    merge(ms->msg, d);
    cJSON_Delete(d);
    u = cJSON_DetachItemFromObjectCaseSensitive(root, "usage");
    if (cJSON_IsObject(u)) {
        cJSON *mu = cJSON_GetObjectItemCaseSensitive(ms->msg, "usage");
        if (cJSON_IsObject(mu)) {
            merge(mu, u);
            cJSON_Delete(u);
        } else {
            put(ms->msg, "usage", u);
        }
    } else {
        cJSON_Delete(u);
    }
    /* Anything else (e.g. context_management) is a message-level field. */
    cJSON_DeleteItemFromObjectCaseSensitive(root, "type");
    merge(ms->msg, root);
    return 0;
}

static int on_event(void *ctx, const char *event, const char *data, size_t len)
{
    msgstream_t *ms = (msgstream_t *)ctx;
    cJSON *root;
    const char *type;
    int rc = 0;

    {
        double now = util_now_ms();
        if (ms->events > 0 && now - ms->t_last > ms->max_gap_ms) {
            ms->max_gap_ms = now - ms->t_last;
        }
        ms->t_last = now;
    }
    ms->events++;
    root = cJSON_ParseWithLength(data, len);
    if (root == NULL) {
        return bad(ms, "malformed event in stream");
    }
    type = str_of(root, "type");
    if (type == NULL) type = event;

    if (strcmp(type, "content_block_delta") == 0) {
        rc = ev_block_delta(ms, root);
    } else if (strcmp(type, "ping") == 0) {
        ms->pings++;
    } else if (strcmp(type, "content_block_start") == 0) {
        rc = ev_block_start(ms, root);
    } else if (strcmp(type, "content_block_stop") == 0) {
        rc = ev_block_stop(ms, root);
    } else if (strcmp(type, "message_start") == 0) {
        rc = ev_message_start(ms, root);
    } else if (strcmp(type, "message_delta") == 0) {
        rc = ev_message_delta(ms, root);
    } else if (strcmp(type, "message_stop") == 0) {
        rc = acc_flush(ms);
        if (rc == 0 && ms->msg != NULL) ms->state = MS_DONE;
        else rc = bad(ms, "message_stop before message_start");
    } else if (strcmp(type, "error") == 0) {
        const cJSON *e = cJSON_GetObjectItemCaseSensitive(root, "error");
        const char *et = str_of(e, "type");
        const char *em = str_of(e, "message");
        snprintf(ms->err_type, sizeof(ms->err_type), "%s", et ? et : "error");
        snprintf(ms->err_msg, sizeof(ms->err_msg), "%s", em ? em : "");
        ms->state = MS_ERROR;
        rc = 1;                     /* stop reading */
    } else {
        ms->unknown++;              /* unknown event: ignore */
    }
    cJSON_Delete(root);
    return rc;
}

int ms_feed(void *p, const char *data, size_t len)
{
    msgstream_t *ms = (msgstream_t *)p;
    size_t i;

    if (ms->state == MS_BAD || ms->state == MS_ERROR) return 1;
    if (!ms->sniffed) {
        /*
         * Sniff: a JSON body starts with '{', an event stream never does.
         * Leading blanks may arrive in reads of their own, so decide on the
         * first non-blank byte of the body, whichever read it is in.
         */
        for (i = 0; i < len && (data[i] == ' ' || data[i] == '\r' || data[i] == '\n'
                                || data[i] == '\t'); i++) {
        }
        if (i < len) {
            ms->sniffed = 1;
            ms->json_mode = data[i] == '{';
            if (ms->json_mode) {
                data += i;          /* the blanks before it do not count */
                len -= i;
            }
        }
    }
    if (ms->json_mode) {
        if (ms->acc.len + len > ms->max_total) return bad(ms, "response too large");
        if (strbuf_append(&ms->acc, data, len) != 0) return bad(ms, "out of memory");
        return 0;
    }
    if (sse_feed(&ms->sse, data, len) < 0) {
        bad(ms, "malformed or oversized event stream");
        return 1;
    }
    return ms->state == MS_BAD || ms->state == MS_ERROR ? 1 : 0;
}

int ms_finish(msgstream_t *ms, char *err, size_t err_size)
{
    err[0] = '\0';
    if (ms->json_mode && ms->state == MS_STARTING) {
        ms->msg = cJSON_ParseWithLength(ms->acc.data ? ms->acc.data : "", ms->acc.len);
        strbuf_free(&ms->acc);
        strbuf_init(&ms->acc);
        if (ms->msg == NULL ||
            !cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(ms->msg, "content"))) {
            cJSON_Delete(ms->msg);
            ms->msg = NULL;
            bad(ms, "the API returned a response that could not be parsed");
        } else {
            ms->state = MS_DONE;
        }
    }
    switch (ms->state) {
    case MS_DONE:
        return MS_DONE;
    case MS_ERROR:
        snprintf(err, err_size, "API error (mid-stream) %s: %s",
                 ms->err_type, ms->err_msg);
        return MS_ERROR;
    case MS_BAD:
        snprintf(err, err_size, "%s", ms->err_msg);
        return MS_BAD;
    default:
        snprintf(err, err_size, "stream ended early (%lu events, no message_stop)",
                 ms->events);
        return ms->state;
    }
}
