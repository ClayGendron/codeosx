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

#define GET cJSON_GetObjectItemCaseSensitive
#define DETACH cJSON_DetachItemFromObjectCaseSensitive

static int on_event(void *ctx, const char *event, const char *data, size_t len);

void ms_init(msgstream_t *ms, const ms_callbacks_t *cb, size_t max_total)
{
    memset(ms, 0, sizeof(*ms));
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
    if (ms->state < MS_ERROR) {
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
    if (GET(obj, key) != NULL) {
        return cJSON_ReplaceItemInObjectCaseSensitive(obj, key, item) ? 0 : -1;
    }
    return cJSON_AddItemToObject(obj, key, item) ? 0 : -1;
}

/*
 * Move every member of src into dst (replacing), then delete src.
 * "content" is never moved: ms->content and the open accumulator point into
 * the message's content array, so replacing it (a malformed message_delta)
 * would leave them dangling.
 */
static void merge(cJSON *dst, cJSON *src)
{
    cJSON *it;

    if (cJSON_IsObject(dst) && cJSON_IsObject(src)) {
        while (src->child != NULL) {
            it = cJSON_DetachItemViaPointer(src, src->child);
            if (it->string == NULL || strcmp(it->string, "content") == 0
                || put(dst, it->string, it) != 0) {
                cJSON_Delete(it);
            }
        }
    }
    cJSON_Delete(src);
}

static int is_json_field(const char *field)
{
    return field[0] == 'i';             /* "input" */
}

/* Write the open accumulator into its block. */
static int acc_flush(msgstream_t *ms)
{
    cJSON *v;
    char *s;
    char *t;
    size_t n = ms->acc.len;
    int rc = 0;

    if (ms->acc_block == NULL) return 0;
    if (ms->acc.oom) {
        ms->acc_block = NULL;
        return bad(ms, "out of memory");
    }
    if (is_json_field(ms->acc_field)) {
        if (n > 0) {
            v = cJSON_ParseWithLength(ms->acc.data, n);
            if (v == NULL) {
                /* Incomplete (e.g. cut at max_tokens): never run it. */
                ms->bad_tool_input = 1;
                v = cJSON_CreateObject();
            }
            rc = put(ms->acc_block, "input", v);
        }
        strbuf_free(&ms->acc);
    } else if (n > 0 || GET(ms->acc_block, ms->acc_field) == NULL) {
        s = strbuf_detach(&ms->acc);
        t = s ? (char *)realloc(s, n + 1) : NULL;   /* give back the growth slack */
        if (t != NULL) s = t;
        v = GET(ms->acc_block, ms->acc_field);
        if (s == NULL) {
            rc = -1;
        } else if (cJSON_IsString(v)) {
            /* Store the buffer as the string without copying it. */
            free(v->valuestring);
            v->valuestring = s;
        } else if ((v = cJSON_CreateString("")) == NULL) {
            free(s);
            rc = -1;
        } else {
            free(v->valuestring);
            v->valuestring = s;
            rc = put(ms->acc_block, ms->acc_field, v);
        }
    }
    ms->acc_block = NULL;
    return rc != 0 ? bad(ms, "out of memory") : 0;
}

static cJSON *block_at(msgstream_t *ms, int index)
{
    if (ms->acc_block != NULL && ms->acc_index == index) return ms->acc_block;
    if (index < 0 || index >= ms->nblocks) return NULL;
    return cJSON_GetArrayItem(ms->content, index);
}

/* Delta types: type, the block field it extends, the delta's member. */
static const char DELTAS[] =
    "text_delta\0text\0text\0"
    "input_json_delta\0input\0partial_json\0"
    "thinking_delta\0thinking\0thinking\0"
    "signature_delta\0signature\0signature\0"
    "compaction_delta\0content\0content\0";

static int ev_block_delta(msgstream_t *ms, cJSON *root, int index, cJSON *block)
{
    cJSON *delta = GET(root, "delta");
    const char *dt = json_str(delta, "type");
    const char *field;
    const char *s;
    const cJSON *cur;
    size_t n;

    if (block == NULL || dt == NULL) return bad(ms, "unexpected content_block_delta");

    if (strcmp(dt, "citations_delta") == 0) {
        cJSON *cit = DETACH(delta, "citation");
        cJSON *arr = GET(block, "citations");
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
    }
    for (field = DELTAS, n = 0; *field != '\0' && (n % 3 != 0 || strcmp(field, dt) != 0);
         n++) {
        field += strlen(field) + 1;
    }
    if (*field == '\0') {
        ms->unknown++;                  /* a newer delta type: skip it */
        return 0;
    }
    field += strlen(field) + 1;
    s = json_str(delta, field + strlen(field) + 1);
    if (s == NULL) {
        /* compaction_delta: the whole summary; null when none was written. */
        return field[1] == 'o' ? 0 : bad(ms, "malformed delta");
    }

    /* Append to block[field], opening the accumulator for it if needed. */
    if (ms->acc_block != block || strcmp(ms->acc_field, field) != 0) {
        if (ms->acc_block != NULL && is_json_field(ms->acc_field)) {
            /* The API never interleaves blocks; don't guess with tool input. */
            return bad(ms, "interleaved tool input in stream");
        }
        if (acc_flush(ms) != 0) return -1;
        ms->acc_block = block;
        ms->acc_index = index;
        ms->acc_field = field;
        cur = GET(block, field);
        if (!is_json_field(field) && cJSON_IsString(cur)) {
            strbuf_appends(&ms->acc, cur->valuestring);
        }
    }
    n = strlen(s);
    ms->total += n;
    if (ms->total > ms->max_total) return bad(ms, "response too large");
    if (strbuf_append(&ms->acc, s, n) != 0) return bad(ms, "out of memory");
    if (field[1] == 'e' && n > 0) {     /* "text" */
        ms->shown = 1;
        if (ms->cb.on_text) ms->cb.on_text(ms->cb.ctx, index, s, n);
    }
    return 0;
}

static const char EVENTS[] =
    "content_block_delta\0ping\0content_block_start\0content_block_stop\0"
    "message_start\0message_delta\0message_stop\0error\0";

static int on_event(void *ctx, const char *event, const char *data, size_t len)
{
    msgstream_t *ms = (msgstream_t *)ctx;
    cJSON *root;
    cJSON *b;
    const char *type;
    const char *e;
    int index;
    int k;
    int rc = 0;
    double now = util_now_ms();

    if (ms->events++ > 0 && now - ms->t_last > ms->max_gap_ms) {
        ms->max_gap_ms = now - ms->t_last;
    }
    ms->t_last = now;
    root = cJSON_ParseWithLength(data, len);
    if (root == NULL) {
        return bad(ms, "malformed event in stream");
    }
    type = json_str(root, "type");
    if (type == NULL) type = event;
    index = (int)json_long(root, "index", -1);

    for (k = 0, e = EVENTS; *e != '\0' && strcmp(e, type) != 0; k++) e += strlen(e) + 1;
    switch (k) {
    case 0:                             /* content_block_delta */
        rc = ev_block_delta(ms, root, index, block_at(ms, index));
        break;
    case 1:
        ms->pings++;
        break;
    case 2:                             /* content_block_start */
        b = DETACH(root, "content_block");
        if (ms->msg == NULL || !cJSON_IsObject(b) || index < 0 || index > ms->nblocks) {
            cJSON_Delete(b);
            rc = bad(ms, "unexpected content_block_start");
            break;
        }
        if (index == ms->nblocks) {
            cJSON_AddItemToArray(ms->content, b);
            ms->nblocks++;
        } else {
            if (ms->acc_index == index && acc_flush(ms) != 0) {
                cJSON_Delete(b);
                rc = -1;
                break;
            }
            cJSON_ReplaceItemInArray(ms->content, index, b);
        }
        goto notify;
    case 3:                             /* content_block_stop */
        if (ms->acc_block != NULL && ms->acc_index == index && acc_flush(ms) != 0) {
            rc = -1;
            break;
        }
        b = block_at(ms, index);
        if (b == NULL) {
            rc = bad(ms, "unexpected content_block_stop");
            break;
        }
    notify:
        type = json_str(b, "type");
        if (!type) type = "";
        if (k == 2) {
            if (ms->cb.on_block_start) ms->cb.on_block_start(ms->cb.ctx, index, type);
        } else if (ms->cb.on_block_stop) {
            ms->cb.on_block_stop(ms->cb.ctx, index, type);
        }
        break;
    case 4:                             /* message_start */
        b = DETACH(root, "message");
        if (!cJSON_IsObject(b)) {
            cJSON_Delete(b);
            rc = bad(ms, "message_start without a message");
            break;
        }
        /* A second message_start replaces the first (defensive). */
        ms->acc_block = NULL;
        strbuf_free(&ms->acc);
        cJSON_Delete(ms->msg);
        ms->msg = b;
        ms->content = GET(b, "content");
        if (!cJSON_IsArray(ms->content)) {
            ms->content = cJSON_CreateArray();
            if (put(b, "content", ms->content) != 0) {
                rc = bad(ms, "out of memory");
                break;
            }
        }
        ms->nblocks = cJSON_GetArraySize(ms->content);
        ms->state = MS_STREAMING;
        break;
    case 5:                             /* message_delta */
        if (ms->msg == NULL) {
            rc = bad(ms, "message_delta before message_start");
            break;
        }
        merge(ms->msg, DETACH(root, "delta"));
        b = DETACH(root, "usage");
        if (cJSON_IsObject(b) && !cJSON_IsObject(GET(ms->msg, "usage"))) {
            put(ms->msg, "usage", b);
        } else {
            merge(GET(ms->msg, "usage"), b);
        }
        /* Anything else (e.g. context_management) is a message-level field. */
        cJSON_DeleteItemFromObjectCaseSensitive(root, "type");
        merge(ms->msg, root);
        return 0;
    case 6:                             /* message_stop */
        rc = acc_flush(ms);
        if (rc == 0 && ms->msg != NULL) ms->state = MS_DONE;
        else rc = bad(ms, "message_stop before message_start");
        break;
    case 7:                             /* error */
        b = GET(root, "error");
        e = json_str(b, "type");
        snprintf(ms->err_type, sizeof(ms->err_type), "%s", e ? e : "error");
        e = json_str(b, "message");
        snprintf(ms->err_msg, sizeof(ms->err_msg), "%s", e ? e : "");
        ms->state = MS_ERROR;
        rc = 1;                         /* stop reading */
        break;
    default:
        ms->unknown++;                  /* unknown event: ignore */
    }
    cJSON_Delete(root);
    return rc;
}

int ms_feed(void *p, const char *data, size_t len)
{
    msgstream_t *ms = (msgstream_t *)p;
    size_t i;

    if (ms->state >= MS_ERROR) return 1;
    if (!ms->sniffed) {
        /*
         * Sniff: a JSON body starts with '{', an event stream never does.
         * Leading blanks may arrive in reads of their own, so decide on the
         * first non-blank byte of the body, whichever read it is in.
         */
        for (i = 0; i < len && strchr(" \r\n\t", data[i]) != NULL && data[i]; i++) {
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
    }
    return ms->state >= MS_ERROR;
}

int ms_finish(msgstream_t *ms, char *err, size_t err_size)
{
    if (ms->json_mode && ms->state == MS_STARTING) {
        ms->msg = cJSON_ParseWithLength(ms->acc.data ? ms->acc.data : "", ms->acc.len);
        strbuf_free(&ms->acc);
        if (!cJSON_IsArray(GET(ms->msg, "content"))) {
            cJSON_Delete(ms->msg);
            ms->msg = NULL;
            bad(ms, "the API returned a response that could not be parsed");
        } else {
            ms->state = MS_DONE;
        }
    }
    err[0] = '\0';
    if (ms->state == MS_ERROR) {
        snprintf(err, err_size, "API error (mid-stream) %s: %s",
                 ms->err_type, ms->err_msg);
    } else if (ms->state == MS_BAD) {
        snprintf(err, err_size, "%s", ms->err_msg);
    } else if (ms->state != MS_DONE) {
        snprintf(err, err_size, "stream ended early (%lu events, no message_stop)",
                 ms->events);
    }
    return ms->state;
}
