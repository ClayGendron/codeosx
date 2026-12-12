/*
 * files.c - read_file, write_file, edit_file tools
 *
 * Safety properties:
 *   - Writes are atomic (temp file + fsync + rename) and keep the file mode.
 *   - Edits/overwrites of an existing file are refused unless the file was
 *     read in this session and has not changed on disk since (staleness check).
 *   - Everything is binary-safe; results are sanitized to valid UTF-8 by the
 *     registry before they reach the API.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "files.h"
#include "../util.h"
#include "../compat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/types.h>
#include <sys/stat.h>

#define READ_DEFAULT_LIMIT  2000L
#define READ_MAX_LINE       2000
#define READ_MAX_OUTPUT     (256L * 1024L)
#define LIST_MAX_ENTRIES    1000
#define EDIT_MAX_FILE       (32L * 1024L * 1024L)
#define BINARY_SNIFF        8000

/* ------------------------------------------------------------------ */
/* Descriptions and schemas                                            */
/* ------------------------------------------------------------------ */

const char *READ_FILE_DESC =
    "Read a text file, returned with line numbers (cat -n style). "
    "For a directory, lists its entries (directories end with '/'). "
    "Reads up to 2000 lines starting at 'offset' (1-based). "
    "Read a file before editing or overwriting it.";

const char *READ_FILE_SCHEMA =
    "{\"type\":\"object\",\"properties\":{"
    "\"filePath\":{\"type\":\"string\",\"description\":\"Path to the file or directory\"},"
    "\"offset\":{\"type\":\"integer\",\"description\":\"First line to read (1-based, default 1)\"},"
    "\"limit\":{\"type\":\"integer\",\"description\":\"Maximum lines to read (default 2000)\"}"
    "},\"required\":[\"filePath\"]}";

const char *WRITE_FILE_DESC =
    "Create a file or replace its entire contents. The parent directory must exist. "
    "An existing file must be read first. Prefer edit_file for changes to existing files.";

const char *WRITE_FILE_SCHEMA =
    "{\"type\":\"object\",\"properties\":{"
    "\"filePath\":{\"type\":\"string\",\"description\":\"Path to the file\"},"
    "\"content\":{\"type\":\"string\",\"description\":\"Complete new file contents\"}"
    "},\"required\":[\"filePath\",\"content\"]}";

const char *EDIT_FILE_DESC =
    "Replace exact text in a file. oldString must match the file exactly, including "
    "whitespace, and must be unique unless replaceAll is true. Include enough "
    "surrounding lines to make it unique. The file must be read first.";

const char *EDIT_FILE_SCHEMA =
    "{\"type\":\"object\",\"properties\":{"
    "\"filePath\":{\"type\":\"string\",\"description\":\"Path to the file\"},"
    "\"oldString\":{\"type\":\"string\",\"description\":\"Exact text to replace\"},"
    "\"newString\":{\"type\":\"string\",\"description\":\"Replacement text\"},"
    "\"replaceAll\":{\"type\":\"boolean\",\"description\":\"Replace every occurrence (default false)\"}"
    "},\"required\":[\"filePath\",\"oldString\",\"newString\"]}";

/* ------------------------------------------------------------------ */
/* Path + staleness bookkeeping                                        */
/* ------------------------------------------------------------------ */

#define SEEN_MAX 256

typedef struct {
    char *path;
    time_t mtime;
    off_t size;
} seen_t;

static seen_t g_seen[SEEN_MAX];
static int g_seen_count = 0;
static int g_seen_next = 0;

void files_reset_state(void)
{
    int i;

    for (i = 0; i < g_seen_count; i++) {
        free(g_seen[i].path);
    }
    memset(g_seen, 0, sizeof(g_seen));
    g_seen_count = 0;
    g_seen_next = 0;
}

/* Make an absolute path (no normalization). Caller frees. */
static char *abs_path(const char *path)
{
    char cwd[MAX_PATH_LEN];
    strbuf_t sb;

    if (util_is_absolute_path(path) || getcwd(cwd, sizeof(cwd)) == NULL) {
        return util_strdup(path);
    }
    strbuf_init(&sb);
    strbuf_appends(&sb, cwd);
    strbuf_appends(&sb, "/");
    strbuf_appends(&sb, path);
    return strbuf_detach(&sb);
}

static seen_t *seen_find(const char *path)
{
    int i;

    for (i = 0; i < g_seen_count; i++) {
        if (strcmp(g_seen[i].path, path) == 0) {
            return &g_seen[i];
        }
    }
    return NULL;
}

static void seen_record(const char *path)
{
    struct stat st;
    seen_t *s;

    if (stat(path, &st) != 0) {
        return;
    }
    s = seen_find(path);
    if (s == NULL) {
        if (g_seen_count < SEEN_MAX) {
            s = &g_seen[g_seen_count++];
        } else {
            s = &g_seen[g_seen_next];
            g_seen_next = (g_seen_next + 1) % SEEN_MAX;
            free(s->path);
        }
        s->path = util_strdup(path);
    }
    s->mtime = st.st_mtime;
    s->size = st.st_size;
}

/*
 * Returns NULL if it is safe to modify an existing file, else a message.
 * Non-existent files are always fine.
 */
static const char *stale_check(const char *path)
{
    struct stat st;
    seen_t *s;

    if (stat(path, &st) != 0) {
        return NULL;
    }
    s = seen_find(path);
    if (s == NULL) {
        return "File exists but has not been read in this session. "
               "Read it with read_file first.";
    }
    if (s->mtime != st.st_mtime || s->size != st.st_size) {
        return "File changed on disk since it was last read. "
               "Read it again before modifying it.";
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Whole-file I/O                                                      */
/* ------------------------------------------------------------------ */

/* Read an entire regular file. Returns 0, or -1 with msg filled. */
static int slurp(const char *path, strbuf_t *out, long max, char *msg, size_t msz)
{
    FILE *fp;
    char buf[8192];
    size_t n;
    struct stat st;

    if (stat(path, &st) != 0) {
        snprintf(msg, msz, "Cannot open %s: %s", path, strerror(errno));
        return -1;
    }
    if (!S_ISREG(st.st_mode)) {
        snprintf(msg, msz, "%s is not a regular file", path);
        return -1;
    }
    if ((long)st.st_size > max) {
        snprintf(msg, msz, "%s is too large to edit (%lu bytes)", path,
                 (unsigned long)st.st_size);
        return -1;
    }
    fp = fopen(path, "rb");
    if (fp == NULL) {
        snprintf(msg, msz, "Cannot open %s: %s", path, strerror(errno));
        return -1;
    }
    strbuf_init(out);
    while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) {
        strbuf_append(out, buf, n);
    }
    if (ferror(fp) || out->oom) {
        snprintf(msg, msz, "Error reading %s", path);
        fclose(fp);
        strbuf_free(out);
        return -1;
    }
    fclose(fp);
    if (out->data == NULL) {
        strbuf_append(out, "", 0);
    }
    return 0;
}

/*
 * Write data atomically: temp file in the same directory, fsync, rename.
 * Symlinks are written through in place so the link is preserved.
 */
static int write_atomic(const char *path, const char *data, size_t len,
                        char *msg, size_t msz)
{
    struct stat st;
    strbuf_t tmp;
    int fd;
    int exists;
    mode_t mode;

    exists = lstat(path, &st) == 0;
    if (exists && S_ISLNK(st.st_mode)) {
        fd = open(path, O_WRONLY | O_TRUNC);
        if (fd < 0) {
            snprintf(msg, msz, "Cannot write %s: %s", path, strerror(errno));
            return -1;
        }
        if (util_write_all(fd, data, len) != 0) {
            snprintf(msg, msz, "Write failed for %s: %s", path, strerror(errno));
            close(fd);
            return -1;
        }
        close(fd);
        return 0;
    }
    if (exists && !S_ISREG(st.st_mode)) {
        snprintf(msg, msz, "%s is not a regular file", path);
        return -1;
    }
    mode = exists ? (st.st_mode & 07777) : 0666;

    strbuf_init(&tmp);
    strbuf_appendf(&tmp, "%s.codeosx-%lu.tmp", path, (unsigned long)getpid());
    if (tmp.oom) {
        snprintf(msg, msz, "out of memory");
        return -1;
    }
    fd = open(tmp.data, O_WRONLY | O_CREAT | O_EXCL, mode);
    if (fd < 0) {
        snprintf(msg, msz, "Cannot write %s: %s", path, strerror(errno));
        strbuf_free(&tmp);
        return -1;
    }
    if (exists) {
        fchmod(fd, mode);           /* umask must not change an existing mode */
    }
    if (util_write_all(fd, data, len) != 0 || fsync(fd) != 0) {
        snprintf(msg, msz, "Write failed for %s: %s", path, strerror(errno));
        close(fd);
        unlink(tmp.data);
        strbuf_free(&tmp);
        return -1;
    }
    close(fd);
    if (rename(tmp.data, path) != 0) {
        snprintf(msg, msz, "Cannot replace %s: %s", path, strerror(errno));
        unlink(tmp.data);
        strbuf_free(&tmp);
        return -1;
    }
    strbuf_free(&tmp);
    return 0;
}

static long count_lines(const char *s, size_t len)
{
    long n;
    size_t i;

    n = 0;
    for (i = 0; i < len; i++) {
        if (s[i] == '\n') {
            n++;
        }
    }
    if (len > 0 && s[len - 1] != '\n') {
        n++;
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* read_file                                                           */
/* ------------------------------------------------------------------ */

static int cmp_str(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static void list_directory(const char *path, tool_result_t *out)
{
    DIR *d;
    struct dirent *e;
    struct stat st;
    char **names;
    int n;
    int i;
    int more;
    strbuf_t full;
    strbuf_t res;
    char summary[64];

    d = opendir(path);
    if (d == NULL) {
        strbuf_init(&res);
        strbuf_appendf(&res, "Cannot open directory %s: %s", path, strerror(errno));
        tool_error(out, res.data ? res.data : "Cannot open directory");
        strbuf_free(&res);
        return;
    }
    names = (char **)malloc(sizeof(char *) * LIST_MAX_ENTRIES);
    if (names == NULL) {
        closedir(d);
        tool_error(out, "out of memory");
        return;
    }
    n = 0;
    more = 0;
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) {
            continue;
        }
        if (n >= LIST_MAX_ENTRIES) {
            more++;
            continue;
        }
        strbuf_init(&full);
        strbuf_appendf(&full, "%s/%s", path, e->d_name);
        strbuf_init(&res);
        strbuf_appends(&res, e->d_name);
        if (full.data != NULL && stat(full.data, &st) == 0 && S_ISDIR(st.st_mode)) {
            strbuf_appends(&res, "/");
        }
        strbuf_free(&full);
        names[n++] = strbuf_detach(&res);
    }
    closedir(d);
    qsort(names, (size_t)n, sizeof(char *), cmp_str);

    strbuf_init(&res);
    for (i = 0; i < n; i++) {
        strbuf_appends(&res, names[i]);
        strbuf_appends(&res, "\n");
        free(names[i]);
    }
    free(names);
    if (more > 0) {
        strbuf_appendf(&res, "... and %d more entries\n", more);
    }
    if (n == 0) {
        strbuf_appends(&res, "(empty directory)\n");
    }
    sprintf(summary, "Listed %d entries", n + more);
    tool_ok(out, strbuf_detach(&res), summary);
}

void tool_read_file(const cJSON *input, const config_t *config, tool_result_t *out)
{
    const char *arg;
    char *path;
    long offset;
    long limit;
    FILE *fp;
    struct stat st;
    char buf[8192];
    size_t n;
    size_t i;
    long line;
    long shown;
    int col;
    int at_line_start;
    int truncated_line;
    int stopped;
    int has_more;
    strbuf_t res;
    char summary[96];
    char msg[512];

    COMPAT_UNUSED(config);
    has_more = 0;
    arg = tool_arg_str(input, "filePath");
    if (arg == NULL || *arg == '\0') {
        tool_error(out, "Missing required parameter: filePath");
        return;
    }
    offset = tool_arg_long(input, "offset", 1);
    limit = tool_arg_long(input, "limit", READ_DEFAULT_LIMIT);
    if (offset < 1) {
        offset = 1;
    }
    if (limit < 1) {
        limit = READ_DEFAULT_LIMIT;
    }

    path = abs_path(arg);
    if (path == NULL) {
        tool_error(out, "out of memory");
        return;
    }
    if (stat(path, &st) != 0) {
        snprintf(msg, sizeof(msg), "Cannot open %s: %s", path, strerror(errno));
        tool_error(out, msg);
        free(path);
        return;
    }
    if (S_ISDIR(st.st_mode)) {
        list_directory(path, out);
        free(path);
        return;
    }
    fp = fopen(path, "rb");
    if (fp == NULL) {
        snprintf(msg, sizeof(msg), "Cannot open %s: %s", path, strerror(errno));
        tool_error(out, msg);
        free(path);
        return;
    }

    /* Binary sniff */
    n = fread(buf, 1, BINARY_SNIFF < sizeof(buf) ? BINARY_SNIFF : sizeof(buf), fp);
    if (memchr(buf, '\0', n) != NULL) {
        snprintf(msg, sizeof(msg), "%s is a binary file (%lu bytes); not shown.",
                 path, (unsigned long)st.st_size);
        tool_ok(out, util_strdup(msg), "Binary file");
        fclose(fp);
        seen_record(path);
        free(path);
        return;
    }
    rewind(fp);

    strbuf_init(&res);
    line = 1;
    shown = 0;
    col = 0;
    at_line_start = 1;
    truncated_line = 0;
    stopped = 0;
    while (!stopped && (n = fread(buf, 1, sizeof(buf), fp)) > 0) {
        for (i = 0; i < n; i++) {
            if (line >= offset && line < offset + limit) {
                if (at_line_start) {
                    strbuf_appendf(&res, "%6ld\t", line);
                    at_line_start = 0;
                    col = 0;
                    truncated_line = 0;
                }
                if (buf[i] == '\n') {
                    strbuf_append(&res, "\n", 1);
                    shown++;
                } else if (col < READ_MAX_LINE) {
                    strbuf_append(&res, &buf[i], 1);
                    col++;
                } else if (!truncated_line) {
                    strbuf_appends(&res, " [line truncated]");
                    truncated_line = 1;
                }
                if ((long)res.len > READ_MAX_OUTPUT) {
                    stopped = 1;
                    has_more = 1;
                    break;
                }
            }
            if (buf[i] == '\n') {
                line++;
                at_line_start = 1;
                if (line >= offset + limit) {
                    stopped = 1;
                    has_more = (i + 1 < n) || fread(buf, 1, 1, fp) == 1;
                    break;
                }
            }
        }
    }
    if (!at_line_start && line >= offset && line < offset + limit) {
        strbuf_append(&res, "\n", 1);       /* last line had no newline */
        shown++;
    }
    /* Is there more after what we showed? */
    if (has_more) {
        strbuf_appendf(&res, "\n(File continues. Read more with offset=%ld.)\n",
                       offset + shown);
    }
    fclose(fp);

    if (shown == 0 && st.st_size > 0) {
        strbuf_free(&res);
        snprintf(msg, sizeof(msg), "offset %ld is past the end of %s", offset, path);
        tool_error(out, msg);
        free(path);
        return;
    }
    if (st.st_size == 0) {
        strbuf_appends(&res, "(empty file)\n");
    }
    seen_record(path);
    sprintf(summary, "Read %ld line%s", shown, shown == 1 ? "" : "s");
    tool_ok(out, strbuf_detach(&res), summary);
    free(path);
}

/* ------------------------------------------------------------------ */
/* write_file                                                          */
/* ------------------------------------------------------------------ */

void tool_write_file(const cJSON *input, const config_t *config, tool_result_t *out)
{
    const char *arg;
    const char *content;
    char *path;
    const char *stale;
    struct stat st;
    int existed;
    size_t len;
    char msg[512];
    char summary[128];

    COMPAT_UNUSED(config);
    arg = tool_arg_str(input, "filePath");
    content = tool_arg_str(input, "content");
    if (arg == NULL || *arg == '\0' || content == NULL) {
        tool_error(out, "Missing required parameters: filePath and content");
        return;
    }
    path = abs_path(arg);
    if (path == NULL) {
        tool_error(out, "out of memory");
        return;
    }
    stale = stale_check(path);
    if (stale != NULL) {
        tool_error(out, stale);
        free(path);
        return;
    }
    existed = stat(path, &st) == 0;
    len = strlen(content);
    if (write_atomic(path, content, len, msg, sizeof(msg)) != 0) {
        tool_error(out, msg);
        free(path);
        return;
    }
    seen_record(path);
    snprintf(msg, sizeof(msg), "%s %s (%lu bytes, %ld lines)",
             existed ? "Overwrote" : "Created", path,
             (unsigned long)len, count_lines(content, len));
    snprintf(summary, sizeof(summary), "%s %lu bytes",
             existed ? "Overwrote" : "Created", (unsigned long)len);
    tool_ok(out, util_strdup(msg), summary);
    free(path);
}

/* ------------------------------------------------------------------ */
/* edit_file                                                           */
/* ------------------------------------------------------------------ */

/* Binary-safe substring search (memmem is not available on old systems). */
static const char *find_bytes(const char *hay, size_t hlen,
                              const char *needle, size_t nlen)
{
    const char *p;
    const char *end;

    if (nlen == 0 || nlen > hlen) {
        return NULL;
    }
    end = hay + (hlen - nlen);
    for (p = hay; p <= end; p++) {
        p = (const char *)memchr(p, needle[0], (size_t)(end - p) + 1);
        if (p == NULL) {
            return NULL;
        }
        if (memcmp(p, needle, nlen) == 0) {
            return p;
        }
    }
    return NULL;
}

void tool_edit_file(const cJSON *input, const config_t *config, tool_result_t *out)
{
    const char *arg;
    const char *old_s;
    const char *new_s;
    int replace_all;
    char *path;
    const char *stale;
    strbuf_t file;
    strbuf_t result;
    const char *p;
    const char *hit;
    const char *end;
    size_t old_len;
    size_t new_len;
    long count;
    char msg[512];
    char summary[96];

    COMPAT_UNUSED(config);
    arg = tool_arg_str(input, "filePath");
    old_s = tool_arg_str(input, "oldString");
    new_s = tool_arg_str(input, "newString");
    replace_all = tool_arg_bool(input, "replaceAll", 0);
    if (arg == NULL || *arg == '\0' || old_s == NULL || new_s == NULL) {
        tool_error(out, "Missing required parameters: filePath, oldString, newString");
        return;
    }
    old_len = strlen(old_s);
    new_len = strlen(new_s);
    if (old_len == 0) {
        tool_error(out, "oldString is empty. Use write_file to create a file.");
        return;
    }
    if (strcmp(old_s, new_s) == 0) {
        tool_error(out, "oldString and newString are identical; nothing to change.");
        return;
    }

    path = abs_path(arg);
    if (path == NULL) {
        tool_error(out, "out of memory");
        return;
    }
    stale = stale_check(path);
    if (stale != NULL) {
        tool_error(out, stale);
        free(path);
        return;
    }
    if (slurp(path, &file, EDIT_MAX_FILE, msg, sizeof(msg)) != 0) {
        tool_error(out, msg);
        free(path);
        return;
    }

    /* Count non-overlapping occurrences */
    count = 0;
    p = file.data;
    end = file.data + file.len;
    while ((hit = find_bytes(p, (size_t)(end - p), old_s, old_len)) != NULL) {
        count++;
        p = hit + old_len;
    }
    if (count == 0) {
        tool_error(out, "oldString was not found in the file. It must match exactly, "
                        "including whitespace and indentation. Read the file again.");
        strbuf_free(&file);
        free(path);
        return;
    }
    if (count > 1 && !replace_all) {
        snprintf(msg, sizeof(msg),
                 "oldString occurs %ld times. Add surrounding lines to make it unique, "
                 "or set replaceAll to true.", count);
        tool_error(out, msg);
        strbuf_free(&file);
        free(path);
        return;
    }

    strbuf_init(&result);
    p = file.data;
    count = 0;
    while ((hit = find_bytes(p, (size_t)(end - p), old_s, old_len)) != NULL) {
        strbuf_append(&result, p, (size_t)(hit - p));
        strbuf_append(&result, new_s, new_len);
        p = hit + old_len;
        count++;
        if (!replace_all) {
            break;
        }
    }
    strbuf_append(&result, p, (size_t)(end - p));
    strbuf_free(&file);
    if (result.oom) {
        strbuf_free(&result);
        tool_error(out, "out of memory");
        free(path);
        return;
    }

    if (write_atomic(path, result.data, result.len, msg, sizeof(msg)) != 0) {
        strbuf_free(&result);
        tool_error(out, msg);
        free(path);
        return;
    }
    strbuf_free(&result);
    seen_record(path);
    snprintf(msg, sizeof(msg), "Edited %s: replaced %ld occurrence%s.",
             path, count, count == 1 ? "" : "s");
    sprintf(summary, "Replaced %ld occurrence%s", count, count == 1 ? "" : "s");
    tool_ok(out, util_strdup(msg), summary);
    free(path);
}
