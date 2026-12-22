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
int util_esc = 0;

static void on_sigint(int sig)
{
    COMPAT_UNUSED(sig);
    g_interrupted = 1;
}

void (*util_dying)(void) = NULL;

/* Only async-signal-safe calls here and in util_dying. */
void util_die(int sig)
{
    if (util_dying != NULL) util_dying();
    signal(sig, SIG_DFL);
    raise(sig);
}

void util_install_signals(void)
{
    static const int fatal[] = { SIGTERM, SIGHUP, SIGQUIT };
    struct sigaction sa;
    struct sigaction old;
    int i;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;            /* no SA_RESTART: let blocking calls see EINTR */
    sigaction(SIGINT, &sa, NULL);

    sa.sa_handler = util_die;
    for (i = 0; i < 3; i++) {   /* ignored (nohup codeosx ...) stays ignored */
        if (sigaction(fatal[i], NULL, &old) == 0 && old.sa_handler != SIG_IGN) {
            sigaction(fatal[i], &sa, NULL);
        }
    }

    /* A dropped connection must surface as a write error, not kill us. */
    sa.sa_handler = SIG_IGN;
    sigaction(SIGPIPE, &sa, NULL);
}

int util_interrupted(void)
{
    return g_interrupted ? UTIL_CTRL_C : util_esc;
}

void util_clear_interrupt(void)
{
    g_interrupted = 0;
    util_esc = 0;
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
int util_key_fd = -1;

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

int util_wait_fd(int fd, int want_write, long ms)
{
    fd_set rd;
    fd_set wr;
    fd_set *set = want_write ? &wr : &rd;
    struct timeval tv;
    double end = util_now_ms() + (double)ms;
    long left;
    int r;

    for (;;) {
        if (util_interrupted()) {
            return UTIL_INTERRUPTED;
        }
        left = (long)(end - util_now_ms());
        if (left <= 0) {
            return UTIL_TIMEOUT;
        }
        util_tick();        /* when data keeps coming too: the spinner still moves */
        FD_ZERO(&rd);
        FD_ZERO(&wr);
        if (fd >= 0) {
            FD_SET(fd, set);
        }
        if (util_key_fd >= 0) {
            FD_SET(util_key_fd, &rd);
        }
        tv.tv_sec = 0;
        tv.tv_usec = (left < 100 ? left : 100) * 1000;
        r = select((fd > util_key_fd ? fd : util_key_fd) + 1, &rd, &wr, NULL, &tv);
        if (r < 0 && errno != EINTR) {
            return -1;
        }
        if (r > 0 && fd >= 0 && FD_ISSET(fd, set)) {
            return 0;
        }
    }
}

int util_sleep_ms(long ms)
{
    return util_wait_fd(-1, 0, ms) == UTIL_TIMEOUT ? 0 : -1;
}

/* ------------------------------------------------------------------ */
/* Growable byte buffer                                                */
/* ------------------------------------------------------------------ */

void strbuf_init(strbuf_t *sb)
{
    memset(sb, 0, sizeof(*sb));
}

/* Make room for extra more bytes and the NUL; doubling unless exact is set. */
static int strbuf_grow(strbuf_t *sb, size_t extra, int exact)
{
    size_t need = sb->len + extra + 1;
    size_t cap = sb->cap * 2;
    char *p;

    if (sb->oom) {
        return -1;
    }
    if (need < sb->len) {           /* overflow */
        sb->oom = 1;
        return -1;
    }
    if (need <= sb->cap) {
        return 0;
    }
    if (cap < 256) {
        cap = 256;
    }
    if (exact || cap < need) {
        cap = need;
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
    return strbuf_grow(sb, extra, 1);
}

int strbuf_append(strbuf_t *sb, const char *data, size_t len)
{
    if (strbuf_grow(sb, len, 0) != 0) {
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
    if ((size_t)n < sizeof(tmp)) {
        return strbuf_append(sb, tmp, (size_t)n);
    }
    if (strbuf_grow(sb, (size_t)n, 0) != 0) {
        return -1;
    }
    va_start(ap, fmt);
    vsnprintf(sb->data + sb->len, (size_t)n + 1, fmt, ap);
    va_end(ap);
    sb->len += (size_t)n;
    return 0;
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
    long n;

    v = cJSON_GetObjectItemCaseSensitive(obj, name);
    if (!cJSON_IsNumber(v)) {
        return def;
    }
    /* The integer part of the number's text (an exponent is not applied). */
    n = strtol(v->valuestring, NULL, 10);
    if (n > 2147483647L) {
        return 2147483647L;
    }
    if (n < -2147483647L) {
        return -2147483647L;
    }
    return n;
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
    return s != NULL ? strdup(s) : NULL;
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
