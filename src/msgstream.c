/*
 * msgstream.c - Rebuild a Messages API response from its SSE stream
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "msgstream.h"
#include "strpack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MS_MAX_EVENT (16UL * 1024UL * 1024UL)   /* one SSE event's data */

#define GET cJSON_GetObjectItem
#define DETACH cJSON_DetachItemFromObject

static int on_event(void *ctx, const char *event, const char *data, size_t len);

void ms_init(msgstream_t *ms, const ms_callbacks_t *cb, size_t max_total)
{
    memset(ms, 0, sizeof(*ms));
    sse_init(&ms->sse, on_event, ms, MS_MAX_EVENT);
    ms->cb = cb;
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
        util_strncpy_safe(ms->err_msg, why, sizeof(ms->err_msg));
    }
    return -1;
}

#define ODD (-2)        /* an event that cannot come there, or lacks something */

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
                || !cJSON_SetItemInObject(dst, it->string, it)) {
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
                ms->bad_tool_input++;
                v = cJSON_CreateObject();
            }
            rc = !cJSON_SetItemInObject(ms->acc_block, "input", v);
        }
        strbuf_free(&ms->acc);
    } else if (n > 0 || GET(ms->acc_block, ms->acc_field) == NULL) {
        s = strbuf_detach(&ms->acc);
        t = s ? (char *)realloc(s, n + 1) : NULL;   /* give back the growth slack */
        if (t != NULL) s = t;
        /* The buffer becomes the string: no copy. */
        rc = !cJSON_SetItemInObject(ms->acc_block, ms->acc_field, cJSON_TakeString(s));
    }
    ms->acc_block = NULL;
    return rc != 0 ? bad(ms, "out of memory") : 0;
}

/* The string after s in a list like the ones below. */
static const char *skip(const char *s)
{
    return s + strlen(s) + 1;
}

/* Delta types: type, the block field it extends, the delta's member. */
static const char DELTAS[] =
    "text_delta\0text\0text\0"
    "input_json_delta\0input\0partial_json\0"
    "thinking_delta\0thinking\0thinking\0"
    "signature_delta\0signature\0signature\0"
    "compaction_delta\0content\0content\0";

static int ev_block_delta(msgstream_t *ms, cJSON *root, int index)
{
    cJSON *block = cJSON_GetArrayItem(ms->content, index);
    cJSON *delta = GET(root, "delta");
    const char *dt = json_str(delta, "type");
    const char *field;
    const char *s;
    const cJSON *cur;
    size_t n;

    if (block == NULL || dt == NULL) return ODD;

    if (strcmp(dt, "citations_delta") == 0) {
        cJSON *cit = DETACH(delta, "citation");
        cJSON *arr = GET(block, "citations");
        if (cit == NULL) return 0;
        if (!cJSON_IsArray(arr)) {
            arr = cJSON_CreateArray();
            if (!cJSON_SetItemInObject(block, "citations", arr)) {
                cJSON_Delete(cit);
                return bad(ms, "out of memory");
            }
        }
        cJSON_AddItemToArray(arr, cit);
        return 0;
    }
    for (field = DELTAS; *field != '\0' && strcmp(field, dt) != 0; ) {
        field = skip(skip(skip(field)));
    }
    if (*field == '\0') {
        ms->unknown++;                  /* a newer delta type: skip it */
        return 0;
    }
    field = skip(field);
    s = json_str(delta, skip(field));
    if (s == NULL) {
        /* compaction_delta: the whole summary; null when none was written. */
        return field[1] == 'o' ? 0 : ODD;
    }

    /* Append to block[field], opening the accumulator for it if needed. */
    if (ms->acc_block != block || strcmp(ms->acc_field, field) != 0) {
        if (ms->acc_block != NULL && is_json_field(ms->acc_field)) {
            /* The API never interleaves blocks; don't guess with tool input. */
            return ODD;
        }
        if (acc_flush(ms) != 0) return -1;
        ms->acc_block = block;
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
        ms->cb->on_text(ms->cb->ctx, index, s, n);
    }
    return 0;
}

cJSON *ms_cut(msgstream_t *ms)
{
    cJSON *b;
    const char *s;

    if (ms->acc_block != NULL && ms->acc_field[1] == 'e') acc_flush(ms);    /* "text" */
    ms->acc_block = NULL;
    while ((b = cJSON_GetArrayItem(ms->content, cJSON_GetArraySize(ms->content) - 1)) != NULL) {
        s = json_str(b, "text");
        if (s != NULL) {                /* (the API takes no blank text) */
            if (s[strspn(s, " \t\r\n")] != '\0') break;
        } else if (!ms->open && (GET(b, "input") != NULL || json_str(b, "content") != NULL)) {
            break;                      /* a whole tool call, or summary */
        }
        ms->open = 0;
        cJSON_Delete(cJSON_DetachItemViaPointer(ms->content, b));
    }
    return ms_take(ms);
}

static const char EVENTS[] =
    "content_block_delta\0ping\0content_block_start\0content_block_stop\0"
    "message_start\0message_delta\0message_stop\0error\0";

static int on_event(void *ctx, const char *event, const char *data, size_t len)
{
    msgstream_t *ms = (msgstream_t *)ctx;
    cJSON *root;
    cJSON *b;
    cJSON *old;
    const char *type;
    const char *e;
    char why[64];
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

    for (k = 0, e = EVENTS; *e != '\0' && strcmp(e, type) != 0; k++) e = skip(e);
    switch (k) {
    case 0:                             /* content_block_delta */
        rc = ev_block_delta(ms, root, index);
        break;
    case 1:
        ms->pings++;
        break;
    case 2:                             /* content_block_start */
        b = DETACH(root, "content_block");
        old = cJSON_GetArrayItem(ms->content, index);
        if (!cJSON_IsObject(b)
            || (old == NULL && (ms->msg == NULL || index != cJSON_GetArraySize(ms->content)))) {
            cJSON_Delete(b);
            rc = ODD;
            break;
        }
        if (old == NULL) {
            cJSON_AddItemToArray(ms->content, b);
        } else {
            if (old == ms->acc_block && acc_flush(ms) != 0) {
                cJSON_Delete(b);
                rc = -1;
                break;
            }
            cJSON_ReplaceItemViaPointer(ms->content, old, b);
        }
        goto notify;
    case 3:                             /* content_block_stop */
        b = cJSON_GetArrayItem(ms->content, index);
        if (b == NULL) {
            rc = ODD;
            break;
        }
        if (b == ms->acc_block && acc_flush(ms) != 0) {
            rc = -1;
            break;
        }
    notify:
        type = json_str(b, "type");
        if (!type) type = "";
        ms->open = k == 2;
        if (k == 2) {
            ms->cb->on_block_start(ms->cb->ctx, index, type);
        } else {
            ms->cb->on_block_stop(ms->cb->ctx, index, type);
        }
        break;
    case 4:                             /* message_start */
        b = DETACH(root, "message");
        if (!cJSON_IsObject(b)) {
            cJSON_Delete(b);
            rc = ODD;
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
            if (!cJSON_SetItemInObject(b, "content", ms->content)) {
                rc = bad(ms, "out of memory");
                break;
            }
        }
        ms->state = MS_STREAMING;
        break;
    case 5:                             /* message_delta */
        if (ms->msg == NULL) {
            rc = ODD;
            break;
        }
        merge(ms->msg, DETACH(root, "delta"));
        b = GET(ms->msg, "usage");
        if (cJSON_IsObject(b)) merge(b, DETACH(root, "usage"));
        /* Anything else (e.g. context_management) is a message-level field. */
        cJSON_Delete(DETACH(root, "type"));
        merge(ms->msg, root);
        return 0;
    case 6:                             /* message_stop */
        rc = acc_flush(ms);
        if (rc == 0 && ms->msg != NULL) ms->state = MS_DONE;
        else rc = ODD;
        break;
    case 7:                             /* error */
        b = GET(root, "error");
        e = json_str(b, "type");
        util_strncpy_safe(ms->err_type, e ? e : "error", sizeof(ms->err_type));
        e = json_str(b, "message");
        util_strncpy_safe(ms->err_msg, e ? e : "", sizeof(ms->err_msg));
        ms->state = MS_ERROR;
        rc = 1;                         /* stop reading */
        break;
    default:
        ms->unknown++;                  /* unknown event: ignore */
    }
    if (rc == ODD) {
        snprintf(why, sizeof(why), "unexpected %s in stream", e);
        rc = bad(ms, why);
    }
    cJSON_Delete(root);
    return rc;
}

int ms_feed(void *p, const char *data, size_t len)
{
    msgstream_t *ms = (msgstream_t *)p;

    if (ms->state >= MS_ERROR) return 1;
    if (!ms->sniffed) {
        /*
         * Sniff: a JSON body starts with '{', an event stream never does.
         * Leading blanks may arrive in reads of their own, so decide on the
         * first non-blank byte of the body, whichever read it is in.
         */
        while (len > 0 && (unsigned char)*data <= ' ') {
            data++;
            len--;
        }
        if (len > 0) {
            ms->sniffed = 1;
            ms->json_mode = *data == '{';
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
            bad(ms, str_get(S_M_BAD_REPLY));
        } else {
            ms->state = MS_DONE;
        }
    }
    err[0] = '\0';
    if (ms->state == MS_ERROR) {
        snprintf(err, err_size, "API error (mid-stream) %s: %s",
                 ms->err_type, ms->err_msg);
    } else if (ms->state == MS_BAD) {
        util_strncpy_safe(err, ms->err_msg, err_size);
    } else if (ms->state != MS_DONE) {
        snprintf(err, err_size, str_get(S_M_EARLY_END),
                 ms->events);
    }
    return ms->state;
}
