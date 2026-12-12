/*
 * net.h - TCP and TLS connections with deadlines and Ctrl-C support
 *
 * Every blocking wait goes through one select() loop that:
 *   - enforces an idle timeout (no bytes in either direction for N ms),
 *   - returns promptly when Ctrl-C sets the interrupt flag,
 *   - calls an optional tick callback about every 100 ms (spinner).
 *
 * TLS uses BearSSL with a deliberately small client profile: TLS 1.2 only,
 * ECDHE key exchange, AES-GCM or ChaCha20-Poly1305, RSA or ECDSA certificates.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef NET_H
#define NET_H

#include <stddef.h>

/* Result codes (negative) */
#define NET_ERR          -1     /* generic I/O or protocol error */
#define NET_TIMEOUT      -2     /* idle timeout expired */
#define NET_INTERRUPTED  -3     /* Ctrl-C */
#define NET_CONFIG       -4     /* bad local setup (CA file): do not retry */

typedef struct net_conn net_conn_t;

typedef struct {
    const char *host;
    int port;
    int use_tls;
    long connect_timeout_ms;    /* <= 0 means 30 s */
    long idle_timeout_ms;       /* <= 0 means 300 s */
} net_opts_t;

/* Called roughly every 100 ms while waiting (may be NULL). */
void net_set_tick(void (*tick)(void));

/*
 * Prepare TLS: load trust anchors (embedded + optional PEM bundle).
 * Returns 0 on success; on failure err describes the problem.
 */
int net_init(const char *ca_file, char *err, size_t err_size);
void net_cleanup(void);

/*
 * Connect (and complete the TLS handshake if use_tls).
 * Returns NULL on failure with err filled and *code set to a NET_* value.
 */
net_conn_t *net_connect(const net_opts_t *opts, int *code,
                        char *err, size_t err_size);

/* Write all bytes and flush. Returns 0, or a NET_* code. */
int net_write_all(net_conn_t *c, const void *data, size_t len);

/*
 * Buffered write: small pieces are gathered (TLS: into the record buffer;
 * TCP: into a staging buffer) and large ones written through. Call
 * net_flush() once at the end. Returns 0, or a NET_* code.
 */
int net_write(net_conn_t *c, const void *data, size_t len);
int net_flush(net_conn_t *c);

/* 1 if an idle connection looks able to carry another request. */
int net_reusable(net_conn_t *c);

/* 1 if this connection's TLS handshake resumed a cached session. */
int net_resumed(net_conn_t *c);

/* Read up to len bytes. Returns > 0 bytes, 0 at clean EOF, or a NET_* code. */
int net_read(net_conn_t *c, void *buf, size_t len);

/* Human-readable description of the last error on this connection. */
const char *net_error(net_conn_t *c);

void net_close(net_conn_t *c);

#endif /* NET_H */
