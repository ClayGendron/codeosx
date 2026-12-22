/*
 * fuzz_files.c - read line logic and edit matching (src/tools/files.c)
 *
 * The tools work on real files, so this target uses a private temporary
 * directory (fast enough on a local disk or tmpfs). Input layout:
 *   byte 0      flags: bit 0 replaceAll (of the first edit); bits 1-3 how
 *               often the content is repeated (to cross the 64 KB read
 *               chunks, the 2000-byte line cap and the 256 KB output cap);
 *               bit 4 a single edit goes in a list too; bits 5-7 replaceAll
 *               of the other edits
 *   byte 1, 2   offset and limit selectors
 *   rest        content, then up to 4 times 0xFE oldString 0xFE newString
 * Oracle: read's text equals a plain reference implementation;
 * edit accepts or refuses exactly when it should, and the file then
 * holds the reference replacements (all of them, or none).
 */

#include "fuzz.h"
#include "tools/files.h"
#include "tools/registry.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#define MAX_LINE   2000
#define MAX_OUTPUT (256L * 1024L)
#define SNIFF      8000

static char g_dir[1024];
static char g_path[1100];

static void cleanup(void)
{
    unlink(g_path);
    rmdir(g_dir);
}

static config_t g_config;     /* zeroed: no fsync */

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    const char *t = getenv("TMPDIR");

    (void)argc;
    (void)argv;
    if (t == NULL || *t == '\0' || strlen(t) > 900) t = "/tmp";
    sprintf(g_dir, "%s/codeosx-fuzz-files-XXXXXX", t);
    if (mkdtemp(g_dir) == NULL) fuzz_fail("files: mkdtemp failed");
    sprintf(g_path, "%s/f.txt", g_dir);
    atexit(cleanup);
    g_config.fsync_mode = FILES_SYNC_NONE;
    return 0;
}

static void write_file(const unsigned char *d, size_t n)
{
    int fd = open(g_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    size_t off;
    ssize_t w;

    FUZZ_ASSERT(fd >= 0);
    for (off = 0; off < n; off += (size_t)w) {
        w = write(fd, d + off, n - off);
        FUZZ_ASSERT(w > 0);
    }
    close(fd);
}

static void slurp(fuzz_buf_t *out)
{
    unsigned char tmp[65536];
    int fd = open(g_path, O_RDONLY);
    ssize_t n;

    FUZZ_ASSERT(fd >= 0);
    fuzz_buf_init(out);
    while ((n = read(fd, tmp, sizeof(tmp))) > 0) fuzz_buf_add(out, tmp, (size_t)n);
    close(fd);
}

/* What read should return for content c (the text, or NULL = error). */
static void reference_read(const unsigned char *c, size_t n, long offset, long limit,
                           fuzz_buf_t *res, int *is_error)
{
    size_t pos = 0;
    size_t e;
    size_t start;
    size_t take;
    long line = 1;
    long shown = 0;
    int has_more = 0;
    char tmp[128];

    *is_error = 0;
    fuzz_buf_init(res);
    if (memchr(c, '\0', n < SNIFF ? n : SNIFF) != NULL) {
        sprintf(tmp, " is a binary file (%lu bytes); not shown.", (unsigned long)n);
        fuzz_buf_add(res, g_path, strlen(g_path));
        fuzz_buf_add(res, tmp, strlen(tmp));
        return;
    }
    while (pos < n) {
        for (e = pos; e < n && c[e] != '\n'; e++) {
        }
        if (line >= offset) {
            if (line >= offset + limit) {
                has_more = 1;
                break;
            }
            start = res->len;
            sprintf(tmp, "%6ld\t", line);
            fuzz_buf_add(res, tmp, strlen(tmp));
            take = e - pos > MAX_LINE ? MAX_LINE : e - pos;
            fuzz_buf_add(res, c + pos, take);
            if (e - pos > MAX_LINE) fuzz_buf_add(res, " [line truncated]", 17);
            fuzz_buf_add(res, "\n", 1);
            if ((long)res->len > MAX_OUTPUT) {
                res->len = start;
                has_more = 1;
                break;
            }
            shown++;
        }
        line++;
        pos = e < n ? e + 1 : n;
    }
    if (has_more) {
        sprintf(tmp, "\n(File continues. Read more with offset=%ld.)\n", offset + shown);
        fuzz_buf_add(res, tmp, strlen(tmp));
    }
    if (shown == 0 && n > 0 && !has_more) {
        *is_error = 1;
        return;
    }
    if (n == 0) fuzz_buf_add(res, "(empty file)\n", 13);
}

#define MAX_EDITS 4

typedef struct {
    char *old_s;
    char *new_s;
    int all;
} pair_t;

/*
 * Marks each edit's matches in the content (non-overlapping, left to right),
 * then builds the result. Returns 0 if the edits must be refused.
 */
static int reference_edits(const unsigned char *c, size_t n, const pair_t *e, int ne,
                           fuzz_buf_t *out)
{
    unsigned char *owner = (unsigned char *)calloc(n + 1, 1);   /* 1 + edit; 255: inside */
    size_t ol;
    size_t i;
    long count;
    int ok = 1;
    int k;

    FUZZ_ASSERT(owner != NULL);
    fuzz_buf_init(out);
    for (k = 0; k < ne; k++) {
        ol = strlen(e[k].old_s);
        if (ol == 0 || strcmp(e[k].old_s, e[k].new_s) == 0) {
            ok = 0;
            continue;
        }
        count = 0;
        for (i = 0; ol <= n && i <= n - ol; ) {
            if (memcmp(c + i, e[k].old_s, ol) != 0) {
                i++;
                continue;
            }
            count++;
            owner[i] = owner[i] != 0 ? 254 : (unsigned char)(k + 1);
            if (owner[i] == 254) ok = 0;
            for (i++, ol--; ol > 0; i++, ol--) {
                if (owner[i] != 0) ok = 0;
                owner[i] = 255;
            }
            ol = strlen(e[k].old_s);
        }
        if (count == 0 || (count > 1 && !e[k].all)) ok = 0;
    }
    for (i = 0; ok && i < n; ) {
        if (owner[i] == 0) {
            fuzz_buf_add(out, c + i, 1);
            i++;
        } else {
            k = owner[i] - 1;
            fuzz_buf_add(out, e[k].new_s, strlen(e[k].new_s));
            i += strlen(e[k].old_s);
        }
    }
    free(owner);
    return ok;
}

static const long OFFSETS[] = { 1, 1, 1, 2, 3, 10, 1000, 2000, 2001, 99999, 0, -5 };
static const long LIMITS[] = { 2000, 2000, 1, 2, 3, 10, 1999, 100000, 0, -1 };
static const int REPEATS[] = { 1, 1, 1, 1, 2, 40, 300, 3000 };

int LLVMFuzzerTestOneInput(const unsigned char *data, size_t size)
{
    const unsigned char *p;
    const unsigned char *end;
    const unsigned char *s;
    pair_t e[MAX_EDITS];
    int ne = 0;
    int accept;
    unsigned char *content;
    size_t clen;
    size_t one;
    int rep;
    int i;
    long offset;
    long limit;
    long eoff;
    long elim;
    int ref_err;
    cJSON *in;
    cJSON *list;
    cJSON *it;
    tool_result_t res;
    fuzz_buf_t ref;
    fuzz_buf_t after;
    fuzz_buf_t want;

    if (size < 3) return 0;
    rep = REPEATS[(data[0] >> 1) & 7];
    offset = OFFSETS[data[1] % (sizeof(OFFSETS) / sizeof(OFFSETS[0]))];
    limit = LIMITS[data[2] % (sizeof(LIMITS) / sizeof(LIMITS[0]))];
    p = data + 3;
    end = data + size;
    s = (const unsigned char *)memchr(p, 0xFE, (size_t)(end - p));
    one = (size_t)((s ? s : end) - p);
    if (one * (size_t)rep > 2000000) rep = 1;
    clen = one * (size_t)rep;
    content = (unsigned char *)malloc(clen ? clen : 1);
    FUZZ_ASSERT(content != NULL);
    for (i = 0; i < rep; i++) memcpy(content + (size_t)i * one, p, one);
    do {                                /* s: the 0xFE before an oldString, or NULL */
        for (i = 0; i < 2; i++) {
            const unsigned char *from = s ? s + 1 : end;
            char *z;

            s = s ? (const unsigned char *)memchr(from, 0xFE, (size_t)(end - from)) : NULL;
            z = fuzz_dupz(from, (size_t)((s ? s : end) - from));
            if (i == 0) e[ne].old_s = z;
            else e[ne].new_s = z;
        }
        e[ne].all = ne == 0 ? data[0] & 1 : (data[0] >> (4 + ne)) & 1;
    } while (++ne < MAX_EDITS && s != NULL);

    files_reset_state();
    write_file(content, clen);

    /* read */
    in = cJSON_CreateObject();
    cJSON_AddStringToObject(in, "filePath", g_path);
    cJSON_AddNumberToObject(in, "offset", (double)offset);
    cJSON_AddNumberToObject(in, "limit", (double)limit);
    tool_result_init(&res);
    TOOL_READ_FILE.handler(in, &g_config, &res);
    cJSON_Delete(in);
    eoff = offset < 1 ? 1 : offset;
    elim = limit < 1 ? 2000 : limit;
    reference_read(content, clen, eoff, elim, &ref, &ref_err);
    FUZZ_ASSERT(res.text != NULL);
    if (ref_err != res.is_error) {
        fuzz_fail("files: read is_error %d, expected %d (%.200s)", res.is_error,
                  ref_err, res.text);
    }
    if (!ref_err && (strlen(res.text) != ref.len || memcmp(res.text, ref.data, ref.len) != 0)) {
        fuzz_fail("files: read text differs from the reference (%lu vs %lu bytes)",
                  (unsigned long)strlen(res.text), (unsigned long)ref.len);
    }
    tool_result_free(&res);
    fuzz_buf_free(&ref);

    /* edit: allowed only after a successful read (an error is not a read) */
    in = cJSON_CreateObject();
    cJSON_AddStringToObject(in, "filePath", g_path);
    list = ne > 1 || (data[0] & 16) ? cJSON_CreateArray() : NULL;
    for (i = 0; i < ne; i++) {
        it = list != NULL ? cJSON_CreateObject() : in;
        cJSON_AddStringToObject(it, "oldString", e[i].old_s);
        cJSON_AddStringToObject(it, "newString", e[i].new_s);
        cJSON_AddBoolToObject(it, "replaceAll", e[i].all);
        if (list != NULL) cJSON_AddItemToArray(list, it);
    }
    if (list != NULL) cJSON_AddItemToObject(in, "edits", list);
    tool_result_init(&res);
    TOOL_EDIT_FILE.handler(in, &g_config, &res);
    cJSON_Delete(in);
    accept = reference_edits(content, clen, e, ne, &want) && !ref_err;
    slurp(&after);
    if (!accept) {
        if (!res.is_error) fuzz_fail("files: edit should have been refused");
        if (after.len != clen || (clen && memcmp(after.data, content, clen) != 0)) {
            fuzz_fail("files: a refused edit changed the file");
        }
    } else {
        if (res.is_error) fuzz_fail("files: edit refused: %.200s", res.text);
        if (!fuzz_buf_eq(&after, &want)) {
            fuzz_fail("files: edited file differs from the reference (%lu vs %lu bytes)",
                      (unsigned long)after.len, (unsigned long)want.len);
        }
    }
    tool_result_free(&res);
    fuzz_buf_free(&after);
    fuzz_buf_free(&want);
    for (i = 0; i < ne; i++) {
        free(e[i].old_s);
        free(e[i].new_s);
    }
    free(content);
    return 0;
}
