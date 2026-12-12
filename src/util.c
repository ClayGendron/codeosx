/*
 * util.c - Small helpers shared across CodeOSX
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "util.h"
#include "compat.h"
#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/types.h>

/* ------------------------------------------------------------------ */
/* Interrupt handling                                                  */
/* ------------------------------------------------------------------ */

static volatile sig_atomic_t g_interrupted = 0;

static void on_sigint(int sig)
{
    COMPAT_UNUSED(sig);
    g_interrupted = 1;
}

void util_install_signals(void)
{
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;            /* no SA_RESTART: let blocking calls see EINTR */
    sigaction(SIGINT, &sa, NULL);

    /* A dropped connection must surface as a write error, not kill us. */
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = SIG_IGN;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGPIPE, &sa, NULL);
}

int util_interrupted(void)
{
    return g_interrupted != 0;
}

void util_clear_interrupt(void)
{
    g_interrupted = 0;
}

/* ------------------------------------------------------------------ */
/* Time                                                                */
/* ------------------------------------------------------------------ */

double util_now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec * 1000.0 + (double)tv.tv_usec / 1000.0;
}

static void (*g_tick)(void) = NULL;

void util_set_tick(void (*tick)(void))
{
    g_tick = tick;
}

void util_tick(void)
{
    if (g_tick != NULL) {
        g_tick();
    }
}

int util_sleep_ms(long ms)
{
    double end;
    double now;
    struct timeval tv;
    long left;

    end = util_now_ms() + (double)ms;
    for (;;) {
        if (util_interrupted()) {
            return -1;
        }
        now = util_now_ms();
        if (now >= end) {
            return 0;
        }
        left = (long)(end - now);
        if (left > 100) {
            left = 100;
        }
        tv.tv_sec = 0;
        tv.tv_usec = left * 1000;
        select(0, NULL, NULL, NULL, &tv);
    }
}

/* ------------------------------------------------------------------ */
/* Growable byte buffer                                                */
/* ------------------------------------------------------------------ */

void strbuf_init(strbuf_t *sb)
{
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
    sb->oom = 0;
}

/* Grow so that need bytes fit; doubling unless exact is set. */
static int strbuf_grow(strbuf_t *sb, size_t need, int exact)
{
    size_t cap;
    char *p;

    cap = sb->cap ? sb->cap : 256;
    if (exact && need > cap) {
        cap = need;
    }
    while (cap < need) {
        if (cap > ((size_t)-1) / 2) {
            cap = need;
            break;
        }
        cap *= 2;
    }
    p = (char *)realloc(sb->data, cap);
    if (p == NULL) {
        sb->oom = 1;
        return -1;
    }
    if (sb->data == NULL) {
        p[0] = '\0';
    }
    sb->data = p;
    sb->cap = cap;
    return 0;
}

int strbuf_reserve(strbuf_t *sb, size_t extra)
{
    size_t need;

    if (sb->oom) {
        return -1;
    }
    need = sb->len + extra + 1;
    if (need < sb->len) {
        sb->oom = 1;
        return -1;
    }
    if (need > sb->cap) {
        return strbuf_grow(sb, need, 1);
    }
    return 0;
}

int strbuf_append(strbuf_t *sb, const char *data, size_t len)
{
    size_t need;

    if (sb->oom) {
        return -1;
    }
    need = sb->len + len + 1;
    if (need < sb->len) {           /* overflow */
        sb->oom = 1;
        return -1;
    }
    if (need > sb->cap && strbuf_grow(sb, need, 0) != 0) {
        return -1;
    }
    if (len > 0) {
        memcpy(sb->data + sb->len, data, len);
    }
    sb->len += len;
    sb->data[sb->len] = '\0';
    return 0;
}

int strbuf_appends(strbuf_t *sb, const char *s)
{
    return strbuf_append(sb, s, strlen(s));
}

int strbuf_appendf(strbuf_t *sb, const char *fmt, ...)
{
    char tmp[1024];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n < 0) {
        return -1;
    }
    if ((size_t)n >= sizeof(tmp)) {
        n = (int)sizeof(tmp) - 1;
    }
    return strbuf_append(sb, tmp, (size_t)n);
}

char *strbuf_detach(strbuf_t *sb)
{
    char *p;

    if (sb->data == NULL && !sb->oom) {
        strbuf_append(sb, "", 0);
    }
    p = sb->data;
    strbuf_init(sb);
    return p;
}

void strbuf_free(strbuf_t *sb)
{
    free(sb->data);
    strbuf_init(sb);
}

/* ------------------------------------------------------------------ */
/* JSON accessors                                                      */
/* ------------------------------------------------------------------ */

const char *json_str(const cJSON *obj, const char *name)
{
    const cJSON *v;

    v = cJSON_GetObjectItemCaseSensitive(obj, name);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

long json_long(const cJSON *obj, const char *name, long def)
{
    const cJSON *v;

    v = cJSON_GetObjectItemCaseSensitive(obj, name);
    if (!cJSON_IsNumber(v)) {
        return def;
    }
    if (v->valuedouble > 2147483647.0) {
        return 2147483647L;
    }
    if (v->valuedouble < -2147483647.0) {
        return -2147483647L;
    }
    return (long)v->valuedouble;
}

int json_bool(const cJSON *obj, const char *name, int def)
{
    const cJSON *v;

    v = cJSON_GetObjectItemCaseSensitive(obj, name);
    if (cJSON_IsBool(v)) {
        return cJSON_IsTrue(v) ? 1 : 0;
    }
    return def;
}

/* ------------------------------------------------------------------ */
/* Strings and files                                                   */
/* ------------------------------------------------------------------ */

char *util_strncpy_safe(char *dest, const char *src, size_t size)
{
    if (size == 0) {
        return dest;
    }
    strncpy(dest, src, size - 1);
    dest[size - 1] = '\0';
    return dest;
}

char *util_strdup(const char *s)
{
    size_t n;
    char *p;

    if (s == NULL) {
        return NULL;
    }
    n = strlen(s) + 1;
    p = (char *)malloc(n);
    if (p != NULL) {
        memcpy(p, s, n);
    }
    return p;
}

int util_is_absolute_path(const char *path)
{
    return path != NULL && path[0] == '/';
}

int util_write_all(int fd, const char *buf, size_t len)
{
    ssize_t n;

    while (len > 0) {
        n = write(fd, buf, len);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        buf += n;
        len -= (size_t)n;
    }
    return 0;
}
