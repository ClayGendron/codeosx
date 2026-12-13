/*
 * net.h - TCP connections, and HTTPS through the system's TLS or pqpipe
 *
 * Every blocking wait goes through one loop that:
 *   - enforces an idle timeout (no bytes in either direction for N ms),
 *   - returns promptly when Ctrl-C sets the interrupt flag,
 *   - calls util_tick() about every 100 ms (spinner).
 *
 * CodeOSX has no TLS code of its own. HTTPS goes through one of:
 *   system  the operating system's TLS: Network.framework on macOS 10.14+
 *           (clang builds; TLS 1.3, and X25519MLKEM768 on macOS 26), else
 *           SecureTransport on Mac OS X 10.2+ (TLS 1.2 from 10.9 on).
 *           Certificates are checked against the system's trust settings.
 *   pqpipe  the separate pqpipe program (TLS 1.3 + X25519MLKEM768), run
 *           as a helper that relays plaintext over a socketpair.
 * CODEOSX_TLS=auto (the default) uses the system's TLS, and pqpipe after
 * a TLS-level failure (protocol version, handshake, certificate trust).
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
#define NET_CONFIG       -4     /* fails the same way every time: do not retry */

/* TLS providers (CODEOSX_TLS) */
#define NET_TLS_AUTO     0
#define NET_TLS_SYSTEM   1
#define NET_TLS_PQPIPE   2

typedef struct net_conn net_conn_t;

typedef struct {
    const char *host;
    int port;
    int use_tls;
    long connect_timeout_ms;    /* <= 0 means 30 s */
    long idle_timeout_ms;       /* <= 0 means 300 s */
} net_opts_t;

/*
 * Choose the TLS provider (NET_TLS_*). pqpipe: CODEOSX_PQPIPE, or NULL to
 * search PATH, /usr/local/bin and /opt/homebrew/bin. Returns 0, or -1 with
 * err filled when the provider asked for cannot work (no system TLS in
 * this build; CODEOSX_TLS=pqpipe and no pqpipe found).
 */
int net_init(int tls_mode, const char *pqpipe, char *err, size_t err_size);
void net_cleanup(void);

/* 1 if this build has a system TLS provider. */
int net_have_system_tls(void);

/* The TLS provider in use, for /status ("system, TLS 1.3 (...)"). */
void net_tls_status(char *buf, size_t size);

/*
 * Connect (and complete the TLS handshake if use_tls).
 * Returns NULL on failure with err filled and *code set to a NET_* value.
 */
net_conn_t *net_connect(const net_opts_t *opts, int *code,
                        char *err, size_t err_size);

/*
 * Buffered write: small pieces are gathered in a staging buffer and large
 * ones written through. Call net_flush() once at the end. Returns 0, or
 * a NET_* code.
 */
int net_write(net_conn_t *c, const void *data, size_t len);
int net_flush(net_conn_t *c);

/* 1 if an idle connection looks able to carry another request. */
int net_reusable(net_conn_t *c);

/* Read up to len bytes. Returns > 0 bytes, 0 at clean EOF, or a NET_* code. */
int net_read(net_conn_t *c, void *buf, size_t len);

/* Human-readable description of the last error on this connection. */
const char *net_error(net_conn_t *c);

void net_close(net_conn_t *c);

#endif /* NET_H */
