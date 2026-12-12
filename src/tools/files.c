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

static const char READ_FILE_DESC[] =
    "Read a text file, returned with line numbers (cat -n style). "
    "For a directory, lists its entries (directories end with '/'). "
    "Reads up to 2000 lines starting at 'offset' (1-based). "
    "Read a file before editing or overwriting it.";

static const char READ_FILE_SCHEMA[] =
    "{\"type\":\"object\",\"properties\":{"
    "\"filePath\":{\"type\":\"string\",\"description\":\"Path to the file or directory\"},"
    "\"offset\":{\"type\":\"integer\",\"description\":\"First line to read (1-based, default 1)\"},"
    "\"limit\":{\"type\":\"integer\",\"description\":\"Maximum lines to read (default 2000)\"}"
    "},\"required\":[\"filePath\"]}";

static const char WRITE_FILE_DESC[] =
    "Create a file or replace its entire contents. The parent directory must exist. "
    "An existing file must be read first. Prefer edit_file for changes to existing files.";

static const char WRITE_FILE_SCHEMA[] =
    "{\"type\":\"object\",\"properties\":{"
    "\"filePath\":{\"type\":\"string\",\"description\":\"Path to the file\"},"
    "\"content\":{\"type\":\"string\",\"description\":\"Complete new file contents\"}"
    "},\"required\":[\"filePath\",\"content\"]}";

static const char EDIT_FILE_DESC[] =
    "Replace exact text in a file. oldString must match the file exactly, including "
    "whitespace, and must be unique unless replaceAll is true. Include enough "
    "surrounding lines to make it unique. The file must be read first.";

static const char EDIT_FILE_SCHEMA[] =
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

/*
 * Read an entire regular file into one allocation sized from st_size
 * (grows only if the file grows while we read). Returns 0, or -1 with msg.
 */
static int slurp(const char *path, strbuf_t *out, long max, char *msg, size_t msz)
{
    int fd;
    ssize_t n;
    struct stat st;

    fd = open(path, O_RDONLY);
    if (fd < 0) {
        snprintf(msg, msz, "Cannot open %s: %s", path, strerror(errno));
        return -1;
    }
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        snprintf(msg, msz, "%s is not a regular file", path);
        close(fd);
        return -1;
    }
    if ((long)st.st_size > max) {
        snprintf(msg, msz, "%s is too large to edit (%lu bytes)", path,
                 (unsigned long)st.st_size);
        close(fd);
        return -1;
    }
    strbuf_init(out);
    strbuf_reserve(out, (size_t)st.st_size + 1);
    for (;;) {
        if (out->oom) {
            break;
        }
        if (out->cap - out->len <= 1) {
            strbuf_reserve(out, 65536);
            continue;
        }
        n = read(fd, out->data + out->len, out->cap - out->len - 1);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            if (n < 0) {
                snprintf(msg, msz, "Error reading %s", path);
                close(fd);
                strbuf_free(out);
                return -1;
            }
            break;
        }
        out->len += (size_t)n;
        out->data[out->len] = '\0';
    }
    close(fd);
    if (out->oom) {
        snprintf(msg, msz, "Error reading %s", path);
        strbuf_free(out);
        return -1;
    }
    if ((long)out->len > max) {
        snprintf(msg, msz, "%s is too large to edit (%lu bytes)", path,
                 (unsigned long)out->len);
        strbuf_free(out);
        return -1;
    }
    return 0;
}

/* Make fd's data durable; mode is config_t.fsync_mode (CODEOSX_FSYNC). */
static int sync_fd(int fd, int mode)
{
    switch (mode) {
    case FILES_SYNC_NONE:
        return 0;
#ifdef F_FULLFSYNC
    case FILES_SYNC_FULL:
        if (fcntl(fd, F_FULLFSYNC) == 0) return 0;
        return fsync(fd);       /* not supported by this filesystem */
#endif
    default:
        return fsync(fd);
    }
}

/* A piece of the data to write; write_atomic takes several. */
typedef struct {
    const char *data;
    size_t len;
} seg_t;

static int write_segs(int fd, const seg_t *segs, int nsegs)
{
    int i;
    for (i = 0; i < nsegs; i++) {
        if (segs[i].len > 0 && util_write_all(fd, segs[i].data, segs[i].len) != 0) {
            return -1;
        }
    }
    return 0;
}

/*
 * Write data atomically: temp file in the same directory, sync, rename.
 * Symlinks are written through in place so the link is preserved.
 * The data is given as segments so edit_file can write prefix, replacement
 * and suffix straight from the file buffer without building a copy.
 */
static int write_atomic_segs(const char *path, const seg_t *segs, int nsegs,
                             int sync_mode, char *msg, size_t msz)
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
        if (write_segs(fd, segs, nsegs) != 0) {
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
    if (write_segs(fd, segs, nsegs) != 0 || sync_fd(fd, sync_mode) != 0) {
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

static int write_atomic(const char *path, const char *data, size_t len,
                        int sync_mode, char *msg, size_t msz)
{
    seg_t one;
    one.data = data;
    one.len = len;
    return write_atomic_segs(path, &one, 1, sync_mode, msg, msz);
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

/* read() until len bytes or EOF; returns bytes read or -1. */
static long read_full(int fd, char *buf, size_t len)
{
    size_t got = 0;
    ssize_t n;

    while (got < len) {
        n = read(fd, buf + got, len - got);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            break;
        }
        got += (size_t)n;
    }
    return (long)got;
}

/* Append "%6ld\t" without going through vsnprintf. */
static void append_lineno(strbuf_t *sb, long line)
{
    char tmp[24];
    char *p = tmp + sizeof(tmp);
    unsigned long v = (unsigned long)line;
    int digits = 0;

    *--p = '\t';
    do {
        *--p = (char)('0' + (v % 10));
        v /= 10;
        digits++;
    } while (v != 0);
    while (digits++ < 6) {
        *--p = ' ';
    }
    strbuf_append(sb, p, (size_t)(tmp + sizeof(tmp) - p));
}

#define READ_CHUNK 65536

static void tool_read_file(const cJSON *input, const config_t *config, tool_result_t *out)
{
    const char *arg;
    char *path;
    long offset;
    long limit;
    int fd;
    struct stat st;
    char *buf;
    long n;
    const char *p;
    const char *e;
    const char *q;
    long line;
    long shown;
    long col;
    int at_line_start;
    int truncated_line;
    int stopped;
    int has_more;
    size_t line_start_len;
    size_t est;
    size_t chunk;
    strbuf_t res;
    char summary[96];
    char msg[512];

    COMPAT_UNUSED(config);
    has_more = 0;
    arg = json_str(input, "filePath");
    if (arg == NULL || *arg == '\0') {
        tool_error(out, "Missing required parameter: filePath");
        return;
    }
    offset = json_long(input, "offset", 1);
    limit = json_long(input, "limit", READ_DEFAULT_LIMIT);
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
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        snprintf(msg, sizeof(msg), "Cannot open %s: %s", path, strerror(errno));
        tool_error(out, msg);
        free(path);
        return;
    }
    chunk = (st.st_size >= 0 && st.st_size < READ_CHUNK) ? (size_t)st.st_size + 1 : READ_CHUNK;
    if (chunk < BINARY_SNIFF + 1 && st.st_size >= BINARY_SNIFF) {
        chunk = BINARY_SNIFF + 1;
    }
    buf = (char *)malloc(chunk);
    if (buf == NULL) {
        close(fd);
        tool_error(out, "out of memory");
        free(path);
        return;
    }

    /* First chunk doubles as the binary sniff: no rewind, no second read. */
    n = read_full(fd, buf, chunk);
    if (n < 0) {
        n = 0;
    }
    if (memchr(buf, '\0', (size_t)(n < BINARY_SNIFF ? n : BINARY_SNIFF)) != NULL) {
        snprintf(msg, sizeof(msg), "%s is a binary file (%lu bytes); not shown.",
                 path, (unsigned long)st.st_size);
        tool_ok(out, util_strdup(msg), "Binary file");
        close(fd);
        free(buf);
        seen_record(path);
        free(path);
        return;
    }

    /* One allocation in the common case: shown bytes + ~8 per line. */
    strbuf_init(&res);
    est = (size_t)st.st_size + (size_t)st.st_size / 4 + 128;
    if (est > (size_t)READ_MAX_OUTPUT + READ_MAX_LINE + 256) {
        est = (size_t)READ_MAX_OUTPUT + READ_MAX_LINE + 256;
    }
    strbuf_reserve(&res, est);

    line = 1;
    shown = 0;
    col = 0;
    at_line_start = 1;
    truncated_line = 0;
    stopped = 0;
    line_start_len = 0;
    while (!stopped && n > 0) {
        p = buf;
        e = buf + n;
        while (p < e) {
            q = (const char *)memchr(p, '\n', (size_t)(e - p));
            if (line < offset) {            /* skipping: whole lines at a time */
                if (q == NULL) {
                    p = e;
                    break;
                }
                p = q + 1;
                line++;
                continue;
            }
            if (at_line_start) {
                line_start_len = res.len;
                append_lineno(&res, line);
                at_line_start = 0;
                col = 0;
                truncated_line = 0;
            }
            {
                size_t seg = (size_t)((q ? q : e) - p);
                size_t take = 0;
                if (col < READ_MAX_LINE) {
                    take = (size_t)(READ_MAX_LINE - col);
                    if (take > seg) {
                        take = seg;
                    }
                    strbuf_append(&res, p, take);
                    col += (long)take;
                }
                if (seg > take && !truncated_line) {
                    strbuf_appends(&res, " [line truncated]");
                    truncated_line = 1;
                }
            }
            if (q == NULL) {
                p = e;
                break;
            }
            strbuf_append(&res, "\n", 1);
            p = q + 1;
            at_line_start = 1;
            if ((long)res.len > READ_MAX_OUTPUT) {
                /* Never cut a line: drop it whole and resume from it. */
                res.len = line_start_len;
                res.data[res.len] = '\0';
                stopped = 1;
                has_more = 1;
                break;
            }
            shown++;
            line++;
            if (line >= offset + limit) {
                stopped = 1;
                has_more = (p < e) || read_full(fd, buf, 1) == 1;
                break;
            }
        }
        if (!stopped) {
            n = read_full(fd, buf, chunk);
        }
    }
    if (!stopped && !at_line_start && line >= offset) {
        strbuf_append(&res, "\n", 1);       /* last line had no newline */
        if ((long)res.len > READ_MAX_OUTPUT) {
            res.len = line_start_len;
            res.data[res.len] = '\0';
            has_more = 1;
        } else {
            shown++;
        }
    }
    close(fd);
    free(buf);
    /* Is there more after what we showed? */
    if (has_more) {
        strbuf_appendf(&res, "\n(File continues. Read more with offset=%ld.)\n",
                       offset + shown);
    }

    if (shown == 0 && st.st_size > 0 && !has_more) {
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

static void tool_write_file(const cJSON *input, const config_t *config, tool_result_t *out)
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

    arg = json_str(input, "filePath");
    content = json_str(input, "content");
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
    if (write_atomic(path, content, len, config->fsync_mode, msg, sizeof(msg)) != 0) {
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

static void tool_edit_file(const cJSON *input, const config_t *config, tool_result_t *out)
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
    const char *first;
    const char *end;
    int rc;
    size_t old_len;
    size_t new_len;
    long count;
    char msg[512];
    char summary[96];

    arg = json_str(input, "filePath");
    old_s = json_str(input, "oldString");
    new_s = json_str(input, "newString");
    replace_all = json_bool(input, "replaceAll", 0);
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

    end = file.data + file.len;
    first = find_bytes(file.data, file.len, old_s, old_len);
    if (first == NULL) {
        tool_error(out, "oldString was not found in the file. It must match exactly, "
                        "including whitespace and indentation. Read the file again.");
        strbuf_free(&file);
        free(path);
        return;
    }
    /* Scan the rest once: uniqueness check, count for replaceAll / the error. */
    count = 1;
    p = first + old_len;
    while ((hit = find_bytes(p, (size_t)(end - p), old_s, old_len)) != NULL) {
        count++;
        p = hit + old_len;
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
    if (count == 1) {
        /* prefix + replacement + suffix, written straight from the file buffer */
        seg_t segs[3];
        segs[0].data = file.data;
        segs[0].len = (size_t)(first - file.data);
        segs[1].data = new_s;
        segs[1].len = new_len;
        segs[2].data = first + old_len;
        segs[2].len = (size_t)(end - (first + old_len));
        rc = write_atomic_segs(path, segs, 3, config->fsync_mode, msg, sizeof(msg));
    } else {
        /* exact size: one allocation, no doubling */
        strbuf_reserve(&result, file.len + (size_t)count * new_len
                       - (size_t)count * old_len);
        p = file.data;
        while ((hit = find_bytes(p, (size_t)(end - p), old_s, old_len)) != NULL) {
            strbuf_append(&result, p, (size_t)(hit - p));
            strbuf_append(&result, new_s, new_len);
            p = hit + old_len;
        }
        strbuf_append(&result, p, (size_t)(end - p));
        if (result.oom) {
            strbuf_free(&result);
            strbuf_free(&file);
            tool_error(out, "out of memory");
            free(path);
            return;
        }
        rc = write_atomic(path, result.data, result.len, config->fsync_mode, msg,
                              sizeof(msg));
    }
    strbuf_free(&file);
    if (rc != 0) {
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

const tool_t TOOL_READ_FILE = {
    "read_file", READ_FILE_DESC, READ_FILE_SCHEMA, TOOL_READ_ONLY, tool_read_file
};
const tool_t TOOL_WRITE_FILE = {
    "write_file", WRITE_FILE_DESC, WRITE_FILE_SCHEMA, 0, tool_write_file
};
const tool_t TOOL_EDIT_FILE = {
    "edit_file", EDIT_FILE_DESC, EDIT_FILE_SCHEMA, 0, tool_edit_file
};
