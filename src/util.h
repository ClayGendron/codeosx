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

/* Non-zero once Ctrl-C was pressed and not yet cleared. */
int util_interrupted(void);

/* Clear the interrupt flag (start of a new turn / prompt). */
void util_clear_interrupt(void);

/* ------------------------------------------------------------------ */
/* Time                                                                */
/* ------------------------------------------------------------------ */

/* Milliseconds from an arbitrary epoch (gettimeofday based). */
double util_now_ms(void);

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
/* Strings and files                                                   */
/* ------------------------------------------------------------------ */

char *util_strncpy_safe(char *dest, const char *src, size_t size);
char *util_strdup(const char *s);
int util_is_absolute_path(const char *path);
int util_mkdir_p(const char *path);

/*
 * Write all bytes to fd, retrying on EINTR / short writes.
 * Returns 0 on success, -1 on error.
 */
int util_write_all(int fd, const char *buf, size_t len);

/* Write a NUL-terminated string to stdout (unbuffered fd 1). */
void util_term_write(const char *s);

#endif /* UTIL_H */
