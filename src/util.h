/*
 * util.h - Small helpers shared across CodeOSX
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>

/* ------------------------------------------------------------------ */
/* Interrupt handling                                                  */
/* ------------------------------------------------------------------ */

/*
 * Install SIGINT/SIGPIPE handling. SIGINT sets a flag (no SA_RESTART), so
 * blocking calls return EINTR and every wait loop can notice the flag.
 */
void util_install_signals(void);

/* End the program by signal sig, from its handler; util_dying, if set, runs first. */
void util_die(int sig);
extern void (*util_dying)(void);

#define UTIL_CTRL_C 1
#define UTIL_ESC    2

/* Non-zero once the user stopped what runs, until cleared: one of these. */
int util_interrupted(void);

/* Set to UTIL_ESC when Esc is pressed while a turn runs (lineedit.c). */
extern int util_esc;

/* Clear both (start of a new turn / prompt). */
void util_clear_interrupt(void);

/* ------------------------------------------------------------------ */
/* Time                                                                */
/* ------------------------------------------------------------------ */

/* Milliseconds from an arbitrary epoch (gettimeofday based). */
double util_now_ms(void);

/*
 * The tick: called about every 100 ms by every loop that waits (network,
 * child processes), to keep the spinner moving. Set once, in main.
 */
void util_set_tick(void (*tick)(void));
void util_tick(void);

/* Where the tick reads keys (-1: nowhere): the loops that wait look at it too. */
extern int util_key_fd;

/*
 * Wait up to ms milliseconds until fd can be read (or written, if want_write).
 * Returns 0 when it can, -1 if select failed, or one of these (the values
 * are net.h's NET_ERR, NET_TIMEOUT and NET_INTERRUPTED).
 */
#define UTIL_TIMEOUT     (-2)
#define UTIL_INTERRUPTED (-3)
int util_wait_fd(int fd, int want_write, long ms);

/*
 * Sleep for up to ms milliseconds, waking early on interrupt.
 * Returns 0 if the full time elapsed, -1 if interrupted.
 */
int util_sleep_ms(long ms);

/* ------------------------------------------------------------------ */
/* Growable byte buffer                                                */
/* ------------------------------------------------------------------ */

typedef struct {
    char *data;     /* always NUL-terminated when non-NULL */
    size_t len;
    size_t cap;
    int oom;        /* set if any append failed */
} strbuf_t;

void strbuf_init(strbuf_t *sb);
int strbuf_append(strbuf_t *sb, const char *data, size_t len);
/* Make room for at least extra more bytes (plus the NUL) in one allocation. */
int strbuf_reserve(strbuf_t *sb, size_t extra);
int strbuf_appends(strbuf_t *sb, const char *s);
/* printf-style append, limited to 1024 bytes per call */
int strbuf_appendf(strbuf_t *sb, const char *fmt, ...);
/* Transfer ownership of the data (never NULL unless oom) */
char *strbuf_detach(strbuf_t *sb);
void strbuf_free(strbuf_t *sb);

/* ------------------------------------------------------------------ */
/* JSON accessors                                                      */
/* ------------------------------------------------------------------ */

/*
 * A member of a cJSON object (case-sensitive name), or NULL / def if obj
 * is not an object, the member is missing or has another type. json_long
 * clamps to +-2147483647.
 */
struct cJSON;
const char *json_str(const struct cJSON *obj, const char *name);
long json_long(const struct cJSON *obj, const char *name, long def);
int json_bool(const struct cJSON *obj, const char *name, int def);

/* ------------------------------------------------------------------ */
/* Strings and files                                                   */
/* ------------------------------------------------------------------ */

char *util_strncpy_safe(char *dest, const char *src, size_t size);
char *util_strdup(const char *s);
int util_is_absolute_path(const char *path);

/*
 * Write all bytes to fd, retrying on EINTR / short writes.
 * Returns 0 on success, -1 on error.
 */
int util_write_all(int fd, const char *buf, size_t len);

#endif /* UTIL_H */
