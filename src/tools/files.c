/*
 * files.c - read, write, edit tools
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
#include "../strpack.h"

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
    while (g_seen_count > 0) free(g_seen[--g_seen_count].path);
    g_seen_next = 0;
}

/* An error naming path (fmt takes path, then strerror(errno)). */
static void err(tool_result_t *out, const char *fmt, const char *path)
{
    char msg[1024];

    snprintf(msg, sizeof(msg), fmt, path, strerror(errno));
    tool_error(out, msg);
}

static seen_t *seen_find(const char *path)
{
    int i;

    for (i = 0; i < g_seen_count; i++) {
        if (strcmp(g_seen[i].path, path) == 0) return &g_seen[i];
    }
    return NULL;
}

static void seen_record(const char *path)
{
    struct stat st;
    seen_t *s;

    if (stat(path, &st) != 0) return;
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
 * filePath made absolute (no normalization), or NULL with out set: out of
 * memory, or (stale) an existing file not read, or changed since it was read.
 */
static char *target(const char *arg, tool_result_t *out, int stale)
{
    char cwd[MAX_PATH_LEN];
    char *path;
    struct stat st;
    seen_t *s;
    const char *why = NULL;

    if (util_is_absolute_path(arg) || getcwd(cwd, sizeof(cwd)) == NULL) {
        path = util_strdup(arg);
    } else {
        path = (char *)malloc(strlen(cwd) + strlen(arg) + 2);
        if (path != NULL) sprintf(path, "%s/%s", cwd, arg);
    }
    if (path == NULL) {
        tool_error(out, "out of memory");
        return NULL;
    }
    if (stale && stat(path, &st) == 0) {
        s = seen_find(path);
        if (s == NULL) {
            why = "File exists but has not been read in this session. "
                  "Read it with the read tool first.";
        } else if (s->mtime != st.st_mtime || s->size != st.st_size) {
            why = "File changed on disk since it was last read. "
                  "Read it again before modifying it.";
        }
    }
    if (why != NULL) {
        tool_error(out, why);
        free(path);
        return NULL;
    }
    return path;
}

/* ------------------------------------------------------------------ */
/* Whole-file I/O                                                      */
/* ------------------------------------------------------------------ */

/* read() until len bytes or EOF; returns bytes read or -1. */
static long read_full(int fd, char *buf, size_t len)
{
    size_t got = 0;
    ssize_t n;

    while (got < len) {
        n = read(fd, buf + got, len - got);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return -1;
        if (n == 0) break;
        got += (size_t)n;
    }
    return (long)got;
}

/*
 * Read an entire regular file of at most EDIT_MAX_FILE bytes into one
 * allocation sized from st_size. Returns 0, or -1 with out set.
 */
static int slurp(const char *path, strbuf_t *buf, tool_result_t *out)
{
    int fd;
    long n;
    struct stat st;
    char msg[512];

    strbuf_init(buf);
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        err(out, "Cannot open %s: %s", path);
        return -1;
    }
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        err(out, "%s is not a regular file", path);
        close(fd);
        return -1;
    }
    /* Sized from st_size; grows only if the file grows while we read. */
    n = 0;
    if ((long)st.st_size <= EDIT_MAX_FILE) {
        strbuf_reserve(buf, (size_t)st.st_size + 1);
        while (!buf->oom && (long)buf->len <= EDIT_MAX_FILE) {
            size_t room = buf->cap - buf->len - 1;
            if ((n = read_full(fd, buf->data + buf->len, room)) < 0) break;
            buf->len += (size_t)n;
            buf->data[buf->len] = '\0';
            if ((size_t)n < room) break;
            strbuf_reserve(buf, 65536);
        }
    }
    close(fd);
    if (n < 0 || buf->oom) {
        err(out, "Error reading %s", path);
    } else if ((long)st.st_size > EDIT_MAX_FILE || (long)buf->len > EDIT_MAX_FILE) {
        snprintf(msg, sizeof(msg), "%s is too large to edit (%lu bytes)", path,
                 buf->data != NULL ? (unsigned long)buf->len : (unsigned long)st.st_size);
        tool_error(out, msg);
    } else {
        return 0;
    }
    strbuf_free(buf);
    return -1;
}

/* Make fd's data durable; mode is config_t.fsync_mode (CODEOSX_FSYNC). */
static int sync_fd(int fd, int mode)
{
    if (mode == FILES_SYNC_NONE) return 0;
#ifdef F_FULLFSYNC
    if (mode == FILES_SYNC_FULL && fcntl(fd, F_FULLFSYNC) == 0) return 0;
#endif
    return fsync(fd);
}

/*
 * Write data atomically: temp file in the same directory, sync, rename.
 * Symlinks are written through in place so the link is preserved.
 * Returns 0, or -1 with out set.
 */
static int write_atomic(const char *path, const char *data, size_t len, int sync_mode,
                        tool_result_t *out)
{
    struct stat st;
    char *tmp = NULL;
    int fd;
    int exists = lstat(path, &st) == 0;
    mode_t mode = 0666;

    if (exists && S_ISLNK(st.st_mode)) {
        fd = open(path, O_WRONLY | O_TRUNC);
    } else {
        if (exists && !S_ISREG(st.st_mode)) {
            err(out, "%s is not a regular file", path);
            return -1;
        }
        if (exists) mode = st.st_mode & 07777;
        tmp = (char *)malloc(strlen(path) + 40);
        if (tmp == NULL) {
            tool_error(out, "out of memory");
            return -1;
        }
        sprintf(tmp, "%s.codeosx-%lu.tmp", path, (unsigned long)getpid());
        fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, mode);
        /* umask must not change an existing mode */
        if (fd >= 0 && exists) fchmod(fd, mode);
    }
    if (fd < 0) {
        err(out, "Cannot write %s: %s", path);
        free(tmp);
        return -1;
    }
    if ((len > 0 && util_write_all(fd, data, len) != 0) ||
        (tmp != NULL && sync_fd(fd, sync_mode) != 0)) {
        err(out, "Write failed for %s: %s", path);
        close(fd);
    } else {
        close(fd);
        if (tmp == NULL) return 0;
        if (rename(tmp, path) == 0) {
            free(tmp);
            return 0;
        }
        err(out, "Cannot replace %s: %s", path);
    }
    if (tmp != NULL) unlink(tmp);
    free(tmp);
    return -1;
}

static long count_lines(const char *s, size_t len)
{
    long n = 0;
    size_t i;

    for (i = 0; i < len; i++) {
        if (s[i] == '\n') n++;
    }
    if (len > 0 && s[len - 1] != '\n') n++;
    return n;
}

/* ------------------------------------------------------------------ */
/* read                                                           */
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
    int n = 0;
    int i;
    int more = 0;
    strbuf_t res;
    char msg[64];

    d = opendir(path);
    if (d == NULL) {
        err(out, "Cannot open directory %s: %s", path);
        return;
    }
    names = (char **)malloc(sizeof(char *) * LIST_MAX_ENTRIES);
    if (names == NULL) {
        closedir(d);
        tool_error(out, "out of memory");
        return;
    }
    strbuf_init(&res);
    while ((e = readdir(d)) != NULL) {
        char *name;
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        if (n >= LIST_MAX_ENTRIES) {
            more++;
            continue;
        }
        res.len = 0;
        strbuf_appendf(&res, "%s/%s", path, e->d_name);
        name = (char *)malloc(strlen(e->d_name) + 2);
        if (name == NULL) continue;
        strcpy(name, e->d_name);
        if (res.data != NULL && stat(res.data, &st) == 0 && S_ISDIR(st.st_mode)) {
            strcat(name, "/");
        }
        names[n++] = name;
    }
    closedir(d);
    qsort(names, (size_t)n, sizeof(char *), cmp_str);

    strbuf_free(&res);
    for (i = 0; i < n; i++) {
        strbuf_appends(&res, names[i]);
        strbuf_appends(&res, "\n");
        free(names[i]);
    }
    free(names);
    if (more > 0) strbuf_appendf(&res, "... and %d more entries\n", more);
    if (n == 0) strbuf_appends(&res, "(empty directory)\n");
    sprintf(msg, "%d entries", n + more);
    tool_ok(out, strbuf_detach(&res), msg);
}

#define READ_CHUNK 65536

static void tool_read(const cJSON *input, const config_t *config, tool_result_t *out)
{
    const char *arg = json_str(input, "filePath");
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
    long line = 1;
    long shown = 0;
    long col = -1;          /* -1 at the start of a line */
    int has_more = 0;
    size_t ls = 0;
    strbuf_t res;
    char msg[512];

    COMPAT_UNUSED(config);
    if (arg == NULL || *arg == '\0') {
        tool_error(out, "Missing required parameter: filePath");
        return;
    }
    offset = json_long(input, "offset", 1);
    limit = json_long(input, "limit", READ_DEFAULT_LIMIT);
    if (offset < 1) offset = 1;
    if (limit < 1) limit = READ_DEFAULT_LIMIT;

    if ((path = target(arg, out, 0)) == NULL) return;
    if (stat(path, &st) != 0 || (!S_ISDIR(st.st_mode) && (fd = open(path, O_RDONLY)) < 0)) {
        err(out, "Cannot open %s: %s", path);
        free(path);
        return;
    }
    if (S_ISDIR(st.st_mode)) {
        list_directory(path, out);
        free(path);
        return;
    }
    buf = (char *)malloc(READ_CHUNK);
    if (buf == NULL) {
        close(fd);
        tool_error(out, "out of memory");
        free(path);
        return;
    }

    /* First chunk doubles as the binary sniff: no rewind, no second read. */
    n = read_full(fd, buf, READ_CHUNK);
    if (n < 0) n = 0;
    if (memchr(buf, '\0', (size_t)(n < BINARY_SNIFF ? n : BINARY_SNIFF)) != NULL) {
        snprintf(msg, sizeof(msg), "%s is a binary file (%lu bytes); not shown.",
                 path, (unsigned long)st.st_size);
        tool_ok(out, util_strdup(msg), "binary file");
        goto done;
    }

    strbuf_init(&res);
    for (;; n = read_full(fd, buf, READ_CHUNK)) {
        if (n <= 0) {
            if (col < 0) break;
            buf[0] = '\n';      /* the last line had no newline */
            n = 1;
        }
        for (p = buf, e = buf + n; p < e; line++) {
            q = (const char *)memchr(p, '\n', (size_t)(e - p));
            if (line >= offset) {
                size_t seg = (size_t)((q ? q : e) - p);
                size_t take = 0;
                if (col < 0) {
                    if (line >= offset + limit) {
                        has_more = 1;
                        goto stop;
                    }
                    ls = res.len;
                    strbuf_appendf(&res, "%6ld\t", line);
                    col = 0;
                }
                if (col < READ_MAX_LINE) {
                    take = (size_t)(READ_MAX_LINE - col);
                    if (take > seg) take = seg;
                    strbuf_append(&res, p, take);
                    col += (long)take;
                }
                if (seg > take && col <= READ_MAX_LINE) {
                    strbuf_appends(&res, " [line truncated]");
                    col = READ_MAX_LINE + 1;
                }
            }
            if (q == NULL) break;   /* the line goes on in the next chunk */
            p = q + 1;
            if (col >= 0) {
                strbuf_append(&res, "\n", 1);
                /* Never cut a line: drop it whole and resume from it. */
                if ((long)res.len > READ_MAX_OUTPUT) goto full;
                shown++;
                col = -1;
            }
        }
    }
    goto stop;
full:
    res.len = ls;
    res.data[ls] = '\0';
    has_more = 1;
stop:
    if (has_more) {
        strbuf_appendf(&res, "\n(File continues. Read more with offset=%ld.)\n",
                       offset + shown);
    }
    if (shown == 0 && st.st_size > 0 && !has_more) {
        strbuf_free(&res);
        snprintf(msg, sizeof(msg), "offset %ld is past the end of %s", offset, path);
        tool_error(out, msg);
        close(fd);
        free(buf);
        free(path);
        return;
    }
    if (st.st_size == 0) strbuf_appends(&res, "(empty file)\n");
    sprintf(msg, "%ld line%s", shown, shown == 1 ? "" : "s");
    tool_ok(out, strbuf_detach(&res), msg);
done:
    close(fd);
    free(buf);
    seen_record(path);
    free(path);
}

/* ------------------------------------------------------------------ */
/* write                                                          */
/* ------------------------------------------------------------------ */

static void tool_write(const cJSON *input, const config_t *config, tool_result_t *out)
{
    const char *arg = json_str(input, "filePath");
    const char *content = json_str(input, "content");
    char *path;
    struct stat st;
    int existed;
    size_t len;
    long lines;
    char msg[512];
    char summary[128];
    strbuf_t old;
    tool_result_t unused;

    if (arg == NULL || *arg == '\0' || content == NULL) {
        tool_error(out, "Missing required parameters: filePath and content");
        return;
    }
    if ((path = target(arg, out, 1)) == NULL) return;
    existed = stat(path, &st) == 0;
    len = strlen(content);
    strbuf_init(&old);
    if (existed && S_ISREG(st.st_mode)) {   /* for the terminal's diff, if it can be read */
        tool_result_init(&unused);
        slurp(path, &old, &unused);
        tool_result_free(&unused);
    }
    if (write_atomic(path, content, len, config->fsync_mode, out) == 0) {
        seen_record(path);
        lines = count_lines(content, len);
        snprintf(msg, sizeof(msg), "%s %s (%lu bytes, %ld lines)",
                 existed ? "Overwrote" : "Created", path, (unsigned long)len, lines);
        snprintf(summary, sizeof(summary), "%s, %ld line%s",
                 existed ? "overwrote" : "created", lines, lines == 1 ? "" : "s");
        tool_ok(out, util_strdup(msg), summary);
        out->created = !existed;
        if (old.data != NULL && memchr(old.data, '\0', old.len) == NULL) {
            out->old_len = old.len;
            out->old_text = strbuf_detach(&old);
        }
    }
    strbuf_free(&old);
    free(path);
}

/* ------------------------------------------------------------------ */
/* edit                                                           */
/* ------------------------------------------------------------------ */

/* Binary-safe substring search (memmem is not available on old systems). */
static const char *find_bytes(const char *hay, size_t hlen,
                              const char *needle, size_t nlen)
{
    const char *p;
    const char *end;

    if (nlen > hlen) return NULL;
    end = hay + (hlen - nlen);
    for (p = hay; p <= end; p++) {
        p = (const char *)memchr(p, needle[0], (size_t)(end - p) + 1);
        if (p == NULL) return NULL;
        if (memcmp(p, needle, nlen) == 0) return p;
    }
    return NULL;
}

typedef struct {
    const char *old_s;
    const char *new_s;
    size_t old_len;
    const char *hit;            /* its next match in the file */
} edit_t;

static void tool_edit(const cJSON *input, const config_t *config, tool_result_t *out)
{
    const char *arg = json_str(input, "filePath");
    const cJSON *list = cJSON_GetObjectItem(input, "edits");
    const cJSON *item;
    const cJSON *key;
    cJSON *parsed = NULL;
    edit_t *edits = NULL;
    edit_t *e;
    edit_t *last = NULL;
    char *path = NULL;
    strbuf_t file;
    strbuf_t result;
    strbuf_t bad;
    const char *p;
    const char *end;
    long count;
    long total = 0;
    int n = 1;
    int i;
    char msg[512];

    strbuf_init(&file);
    strbuf_init(&result);
    strbuf_init(&bad);
    /* Models also send the list as a JSON string, or one edit without a list. */
    if (json_str(input, "edits") != NULL) list = parsed = cJSON_Parse(json_str(input, "edits"));
    item = list != NULL ? list : input;
    if (cJSON_IsArray(item)) {
        n = cJSON_GetArraySize(item);
        item = item->child;
    }
    /* Either a list or one edit at the top: with both, one would be lost. */
    if (arg == NULL || *arg == '\0' || item == NULL
        || (list != NULL) == (json_str(input, "oldString") != NULL)) {
        tool_error(out, "Missing required parameters: filePath, and edits: a list of "
                        "{oldString, newString}");
        goto done;
    }
    if ((path = target(arg, out, 1)) == NULL || slurp(path, &file, out) != 0) goto done;
    if ((edits = (edit_t *)calloc((size_t)n, sizeof(edit_t))) == NULL) {
        tool_error(out, "out of memory");
        goto done;
    }

    /* Every edit is matched against the file as it was read. */
    end = file.data + file.len;
    for (i = 0; i < n; i++, item = item->next) {
        const char *why = NULL;
        e = &edits[i];
        e->old_s = json_str(item, "oldString");
        e->new_s = json_str(item, "newString");
        count = 0;
        if (e->old_s == NULL || e->new_s == NULL) {
            why = "oldString and newString are required.";
        } else if ((e->old_len = strlen(e->old_s)) == 0) {
            why = "oldString is empty. Use the write tool to create a file.";
        } else if (strcmp(e->old_s, e->new_s) == 0) {
            why = "oldString and newString are identical; nothing to change.";
        } else {
            for (p = file.data; (p = find_bytes(p, (size_t)(end - p), e->old_s, e->old_len)) != NULL;
                 p += e->old_len) {
                if (count++ == 0) e->hit = p;
            }
            if (count == 0) {
                why = "oldString was not found in the file. It must match exactly, "
                      "including whitespace and indentation. Read the file again.";
            } else if (count > 1 && !json_bool(item, "replaceAll", 0)) {
                snprintf(msg, sizeof(msg),
                         "oldString occurs %ld times. Add surrounding lines to make it unique, "
                         "or set replaceAll to true.", count);
                why = msg;
            }
        }
        /* Models put a second replacement in "oldString2": never drop it silently. */
        for (key = item->child; key != NULL; key = key->next) {
            if (key->string != NULL && strncmp(key->string, "oldString", 9) == 0
                && key->string[9] != '\0' && cJSON_IsString(key) && key->valuestring[0] != '\0') {
                why = "Put each replacement in its own item of edits.";
            }
        }
        total += count;
        if (why != NULL) {
            if (n > 1) {
                char at[64];
                sprintf(at, "%sedits[%d]: ", bad.len > 0 ? "\n" : "No edit was applied. ", i);
                strbuf_appends(&bad, at);
            }
            strbuf_appends(&bad, why);
        }
    }

    /* The new contents: the matches in file order. */
    for (p = file.data; bad.len == 0; p = e->hit + e->old_len,
             e->hit = find_bytes(p, (size_t)(end - p), e->old_s, e->old_len), last = e) {
        e = NULL;
        for (i = 0; i < n; i++) {
            if (edits[i].hit != NULL && (e == NULL || edits[i].hit < e->hit)) e = &edits[i];
        }
        if (e == NULL) break;
        if (e->hit < p) {
            sprintf(msg, "No edit was applied. edits[%d] and edits[%d] overlap. "
                    "Merge them into one edit.", (int)(last - edits), (int)(e - edits));
            strbuf_appends(&bad, msg);
            break;
        }
        strbuf_append(&result, p, (size_t)(e->hit - p));
        strbuf_appends(&result, e->new_s);
    }
    strbuf_append(&result, p, (size_t)(end - p));
    if (bad.len > 0) {
        tool_error(out, bad.data);
    } else if (result.oom || bad.oom) {
        tool_error(out, "out of memory");
    } else if (write_atomic(path, result.data, result.len, config->fsync_mode, out) == 0) {
        seen_record(path);
        snprintf(msg, sizeof(msg), "Edited %s: replaced %ld occurrence%s.",
                 path, total, total == 1 ? "" : "s");
        tool_ok(out, util_strdup(msg), "");
        if (total > 1) sprintf(out->summary, "%ld places", total);
        /* For the terminal's diff */
        out->old_len = file.len;
        out->old_text = strbuf_detach(&file);
        out->new_len = result.len;
        out->new_text = strbuf_detach(&result);
    }
done:
    free(edits);
    cJSON_Delete(parsed);
    strbuf_free(&bad);
    strbuf_free(&result);
    strbuf_free(&file);
    free(path);
}

const tool_t TOOL_READ_FILE = {
    "read", S_READ_DESC, S_READ_SCHEMA, TOOL_READ_ONLY, tool_read
};
const tool_t TOOL_WRITE_FILE = {
    "write", S_WRITE_DESC, S_WRITE_SCHEMA, 0, tool_write
};
const tool_t TOOL_EDIT_FILE = {
    "edit", S_EDIT_DESC, S_EDIT_SCHEMA, 0, tool_edit
};
