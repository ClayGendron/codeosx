/*
 * fuzz_files.c - read_file line logic and edit_file matching (src/tools/files.c)
 *
 * The tools work on real files, so this target uses a private temporary
 * directory (fast enough on a local disk or tmpfs). Input layout:
 *   byte 0      flags: bit 0 replaceAll; bits 1-3 how often the content is
 *               repeated (to cross the 64 KB read chunks, the 2000-byte line
 *               cap and the 256 KB output cap)
 *   byte 1, 2   offset and limit selectors
 *   rest        content 0xFE oldString 0xFE newString
 * Oracle: read_file's text equals a plain reference implementation;
 * edit_file accepts or refuses exactly when it should, and the file then
 * holds the reference replacement.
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

/* What read_file should return for content c (the text, or NULL = error). */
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

/* Non-overlapping, left to right; returns the count, builds the result. */
static long reference_replace(const unsigned char *c, size_t n, const char *old_s,
                              const char *new_s, fuzz_buf_t *out)
{
    size_t ol = strlen(old_s);
    size_t i = 0;
    long count = 0;

    fuzz_buf_init(out);
    if (ol == 0) return 0;              /* refused by edit_file */
    while (i < n) {
        if (ol <= n - i && memcmp(c + i, old_s, ol) == 0) {
            fuzz_buf_add(out, new_s, strlen(new_s));
            i += ol;
            count++;
        } else {
            fuzz_buf_add(out, c + i, 1);
            i++;
        }
    }
    return count;
}

static const long OFFSETS[] = { 1, 1, 1, 2, 3, 10, 1000, 2000, 2001, 99999, 0, -5 };
static const long LIMITS[] = { 2000, 2000, 1, 2, 3, 10, 1999, 100000, 0, -1 };
static const int REPEATS[] = { 1, 1, 1, 1, 2, 40, 300, 3000 };

int LLVMFuzzerTestOneInput(const unsigned char *data, size_t size)
{
    const unsigned char *p;
    const unsigned char *end;
    const unsigned char *s1;
    const unsigned char *s2;
    unsigned char *content;
    size_t clen;
    size_t one;
    char *old_s;
    char *new_s;
    int rep;
    int i;
    int replace_all;
    long offset;
    long limit;
    long eoff;
    long elim;
    long count;
    int ref_err;
    cJSON *in;
    tool_result_t res;
    fuzz_buf_t ref;
    fuzz_buf_t after;
    fuzz_buf_t want;

    if (size < 3) return 0;
    replace_all = data[0] & 1;
    rep = REPEATS[(data[0] >> 1) & 7];
    offset = OFFSETS[data[1] % (sizeof(OFFSETS) / sizeof(OFFSETS[0]))];
    limit = LIMITS[data[2] % (sizeof(LIMITS) / sizeof(LIMITS[0]))];
    p = data + 3;
    end = data + size;
    s1 = (const unsigned char *)memchr(p, 0xFE, (size_t)(end - p));
    s2 = s1 ? (const unsigned char *)memchr(s1 + 1, 0xFE, (size_t)(end - s1 - 1)) : NULL;
    one = (size_t)((s1 ? s1 : end) - p);
    if (one * (size_t)rep > 2000000) rep = 1;
    clen = one * (size_t)rep;
    content = (unsigned char *)malloc(clen ? clen : 1);
    FUZZ_ASSERT(content != NULL);
    for (i = 0; i < rep; i++) memcpy(content + (size_t)i * one, p, one);
    old_s = s1 ? fuzz_dupz(s1 + 1, (size_t)((s2 ? s2 : end) - s1 - 1)) : fuzz_dupz(p, 0);
    new_s = s2 ? fuzz_dupz(s2 + 1, (size_t)(end - s2 - 1)) : fuzz_dupz(p, 0);

    files_reset_state();
    write_file(content, clen);

    /* read_file */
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
        fuzz_fail("files: read_file is_error %d, expected %d (%.200s)", res.is_error,
                  ref_err, res.text);
    }
    if (!ref_err && (strlen(res.text) != ref.len || memcmp(res.text, ref.data, ref.len) != 0)) {
        fuzz_fail("files: read_file text differs from the reference (%lu vs %lu bytes)",
                  (unsigned long)strlen(res.text), (unsigned long)ref.len);
    }
    tool_result_free(&res);
    fuzz_buf_free(&ref);

    /* edit_file: allowed only after a successful read (an error is not a read) */
    in = cJSON_CreateObject();
    cJSON_AddStringToObject(in, "filePath", g_path);
    cJSON_AddStringToObject(in, "oldString", old_s);
    cJSON_AddStringToObject(in, "newString", new_s);
    cJSON_AddBoolToObject(in, "replaceAll", replace_all);
    tool_result_init(&res);
    TOOL_EDIT_FILE.handler(in, &g_config, &res);
    cJSON_Delete(in);
    count = reference_replace(content, clen, old_s, new_s, &want);
    slurp(&after);
    if (old_s[0] == '\0' || strcmp(old_s, new_s) == 0 || count == 0
        || (count > 1 && !replace_all) || ref_err) {
        if (!res.is_error) fuzz_fail("files: edit_file should have been refused");
        if (after.len != clen || (clen && memcmp(after.data, content, clen) != 0)) {
            fuzz_fail("files: a refused edit changed the file");
        }
    } else {
        if (res.is_error) fuzz_fail("files: edit_file refused: %.200s", res.text);
        if (!fuzz_buf_eq(&after, &want)) {
            fuzz_fail("files: edited file differs from the reference (%lu vs %lu bytes)",
                      (unsigned long)after.len, (unsigned long)want.len);
        }
    }
    tool_result_free(&res);
    fuzz_buf_free(&after);
    fuzz_buf_free(&want);
    free(old_s);
    free(new_s);
    free(content);
    return 0;
}
