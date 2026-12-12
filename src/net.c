/*
 * net.c - TCP and TLS connections with deadlines and Ctrl-C support
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "net.h"
#include "certs.h"
#include "util.h"
#include "compat.h"
#include "bearssl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>

#ifndef BUILD_EPOCH
#define BUILD_EPOCH 1764000000L     /* 2025-11-24; Makefile passes the real value */
#endif

struct net_conn {
    int fd;
    int use_tls;
    long idle_ms;
    int io_code;                     /* NET_* reason for the last I/O failure */
    size_t out_fill;                 /* TCP: bytes staged in iobuf */
    char err[256];
    br_ssl_client_context sc;
    br_x509_minimal_context xc;
    br_sslio_context ioc;
    int resumed;                     /* last handshake resumed a session */
#ifdef NET_TLS_MONO
    /* Half-duplex: 16.3 KB instead of 32.4 KB. HTTP/1.1 is request then
     * response, so nothing is lost except reading an early error response
     * while the request body is still being sent. */
    unsigned char iobuf[BR_SSL_BUFSIZE_MONO];
#else
    unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
#endif
};

/*
 * One cached TLS session (we talk to one API host). Reconnecting with it
 * skips the ECDHE + certificate work and one network round trip, when
 * the server supports session-ID resumption.
 */
static br_ssl_session_parameters g_sess;
static char g_sess_host[256];
static int g_sess_port = 0;
static int g_sess_valid = 0;

static void (*g_tick)(void) = NULL;

void net_set_tick(void (*tick)(void))
{
    g_tick = tick;
}

static const char *g_ca_file = NULL;
static int g_certs_ready = 0;

/*
 * The trust store is built on the first TLS connection, so the prompt and
 * plain-HTTP runs never wait for a CA bundle to be parsed. A bundle that
 * cannot be opened still fails here, at startup.
 */
int net_init(const char *ca_file, char *err, size_t err_size)
{
    FILE *fp;

    g_ca_file = ca_file;
    g_certs_ready = 0;
    if (ca_file != NULL && ca_file[0] != '\0') {
        fp = fopen(ca_file, "rb");
        if (fp == NULL) {
            snprintf(err, err_size, "cannot open CA file %s", ca_file);
            return -1;
        }
        fclose(fp);
    }
    return 0;
}

void net_cleanup(void)
{
    memset(&g_sess, 0, sizeof(g_sess));
    g_sess_valid = 0;
    certs_cleanup();
    g_certs_ready = 0;
}

/* ------------------------------------------------------------------ */
/* The one wait loop                                                   */
/* ------------------------------------------------------------------ */

/*
 * Wait until fd is readable (want_write == 0) or writable (want_write != 0).
 * Returns 0 when ready, NET_TIMEOUT after timeout_ms of nothing,
 * NET_INTERRUPTED on Ctrl-C, NET_ERR on select failure.
 */
static int wait_fd(int fd, int want_write, long timeout_ms)
{
    fd_set set;
    struct timeval tv;
    double deadline;
    int r;

    deadline = util_now_ms() + (double)timeout_ms;
    for (;;) {
        if (util_interrupted()) {
            return NET_INTERRUPTED;
        }
        if (util_now_ms() >= deadline) {
            return NET_TIMEOUT;
        }
        FD_ZERO(&set);
        FD_SET(fd, &set);
        tv.tv_sec = 0;
        tv.tv_usec = 100000;
        r = select(fd + 1, want_write ? NULL : &set, want_write ? &set : NULL,
                   NULL, &tv);
        if (r > 0) {
            return 0;
        }
        if (r < 0 && errno != EINTR) {
            return NET_ERR;
        }
        if (g_tick != NULL) {
            g_tick();
        }
    }
}

static int raw_read(net_conn_t *c, unsigned char *buf, size_t len)
{
    ssize_t n;
    int w;

    for (;;) {
        if (util_interrupted()) {
            c->io_code = NET_INTERRUPTED;
            return -1;
        }
        n = read(c->fd, buf, len);
        if (n > 0) {
            return (int)n;
        }
        if (n == 0) {
            c->io_code = 0;          /* EOF */
            return 0;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            w = wait_fd(c->fd, 0, c->idle_ms);
            if (w != 0) {
                c->io_code = w;
                return -1;
            }
            continue;
        }
        if (errno == EINTR) {
            continue;
        }
        c->io_code = NET_ERR;
        snprintf(c->err, sizeof(c->err), "read failed: %s", strerror(errno));
        return -1;
    }
}

static int raw_write(net_conn_t *c, const unsigned char *buf, size_t len)
{
    ssize_t n;
    int w;

    for (;;) {
        if (util_interrupted()) {
            c->io_code = NET_INTERRUPTED;
            return -1;
        }
        n = write(c->fd, buf, len);
        if (n > 0) {
            return (int)n;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            w = wait_fd(c->fd, 1, c->idle_ms);
            if (w != 0) {
                c->io_code = w;
                return -1;
            }
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        c->io_code = NET_ERR;
        snprintf(c->err, sizeof(c->err), "write failed: %s",
                 n < 0 ? strerror(errno) : "connection closed");
        return -1;
    }
}

/* BearSSL low-level callbacks */
static int sock_read_cb(void *ctx, unsigned char *buf, size_t len)
{
    int n;
    n = raw_read((net_conn_t *)ctx, buf, len);
    return n > 0 ? n : -1;          /* BearSSL treats 0 as error too */
}

static int sock_write_cb(void *ctx, const unsigned char *buf, size_t len)
{
    return raw_write((net_conn_t *)ctx, buf, len);
}

/* ------------------------------------------------------------------ */
/* Errors                                                              */
/* ------------------------------------------------------------------ */

static const char *code_text(int code)
{
    switch (code) {
    case NET_TIMEOUT:     return "timed out waiting for the server";
    case NET_INTERRUPTED: return "interrupted";
    default:              return "connection error";
    }
}

static void describe_tls_error(net_conn_t *c, int e)
{
    time_t now;

    now = time(NULL);
    if (c->io_code == NET_TIMEOUT || c->io_code == NET_INTERRUPTED) {
        snprintf(c->err, sizeof(c->err), "%s", code_text(c->io_code));
        return;
    }
    if ((e == BR_ERR_X509_EXPIRED || e == BR_ERR_X509_TIME_UNKNOWN)
        && (long)now < BUILD_EPOCH - 86400L) {
        snprintf(c->err, sizeof(c->err),
                 "TLS certificate check failed because the system clock is wrong "
                 "(it is set before this program was built). Set the correct date "
                 "and time, then try again.");
        return;
    }
    switch (e) {
    case BR_ERR_X509_EXPIRED:
        snprintf(c->err, sizeof(c->err),
                 "TLS certificate expired or not yet valid (check the system clock)");
        break;
    case BR_ERR_X509_NOT_TRUSTED:
        snprintf(c->err, sizeof(c->err),
                 "TLS certificate is not trusted. If you are behind a proxy that "
                 "inspects HTTPS, set CODEOSX_CA_FILE to its CA bundle (PEM).");
        break;
    case BR_ERR_X509_BAD_SERVER_NAME:
        snprintf(c->err, sizeof(c->err), "TLS certificate does not match host name");
        break;
    case BR_ERR_NO_RANDOM:
        snprintf(c->err, sizeof(c->err),
                 "no secure random source available (is /dev/urandom present?)");
        break;
    case BR_ERR_BAD_VERSION:
    case BR_ERR_BAD_CIPHER_SUITE:
        snprintf(c->err, sizeof(c->err),
                 "server and CodeOSX share no TLS version/cipher (BearSSL error %d)", e);
        break;
    default:
        if (e >= BR_ERR_SEND_FATAL_ALERT) {
            snprintf(c->err, sizeof(c->err), "TLS error: sent alert %d",
                     e - BR_ERR_SEND_FATAL_ALERT);
        } else if (e >= BR_ERR_RECV_FATAL_ALERT) {
            snprintf(c->err, sizeof(c->err), "TLS error: server sent alert %d",
                     e - BR_ERR_RECV_FATAL_ALERT);
        } else if (c->err[0] == '\0') {
            snprintf(c->err, sizeof(c->err), "TLS error %d", e);
        }
        break;
    }
}

const char *net_error(net_conn_t *c)
{
    if (c == NULL) {
        return "no connection";
    }
    return c->err[0] ? c->err : code_text(c->io_code);
}

/* ------------------------------------------------------------------ */
/* Minimal BearSSL client profile                                      */
/* ------------------------------------------------------------------ */

/*
 * Each knob selects one BearSSL implementation instead of the
 * runtime-dispatched defaults, so the linker pulls in only that code
 * (sizes: spikes/mem/tlsknobs.sh). The defaults below cost no handshake
 * time; CODEOSX_TLS_EC=1 (make TLS_SMALL=1) saves ~10 KB more for ~1.5 ms
 * per handshake on a modern x86-64.
 *   CODEOSX_TLS_EC     0 BearSSL default (P-256 m31 + X25519 m31 + generic i31)
 *                      1 X25519 m31 + generic i31 for all NIST curves
 *                      2 generic i31 only (no X25519)
 *                      3 X25519 i31 + generic i31
 *   CODEOSX_TLS_AES    0 BearSSL default (AES-NI/POWER8 when present)
 *                      1 portable constant-time only (default here)
 *                      2 no AES-GCM suites at all
 *   CODEOSX_TLS_CHAPOL 0 BearSSL default (SSE2 / ctmulq dispatch)
 *                      1 portable ChaCha20 + Poly1305 only (default here)
 *                      2 no ChaCha20-Poly1305 suites
 *   CODEOSX_TLS_RSA    0 BearSSL default (i62 on 64-bit), 1 i31 (larger)
 *   CODEOSX_TLS_RSAPUB 1 also register RSA key exchange (unused by the
 *                      ECDHE-only suite list, so 0 by default)
 */
#ifndef CODEOSX_TLS_EC
#define CODEOSX_TLS_EC 0
#endif
#ifndef CODEOSX_TLS_AES
#define CODEOSX_TLS_AES 1
#endif
#ifndef CODEOSX_TLS_CHAPOL
#define CODEOSX_TLS_CHAPOL 1
#endif
#ifndef CODEOSX_TLS_RSA
#define CODEOSX_TLS_RSA 0
#endif
#ifndef CODEOSX_TLS_RSAPUB
#define CODEOSX_TLS_RSAPUB 0
#endif

#include <limits.h>
#if ULONG_MAX > 0xFFFFFFFFUL
#define NET_64BIT 1
#else
#define NET_64BIT 0
#endif

/*
 * ChaCha20-Poly1305 first: without AES instructions it is the fastest
 * record cipher BearSSL has (portable code, measured on x86-64: ~400 MB/s
 * vs ~60-110 MB/s for constant-time AES-GCM), and Apple Silicon and
 * PowerPC have no BearSSL AES-instruction path at all.
 */
static const uint16_t SUITES[] = {
#if CODEOSX_TLS_CHAPOL != 2 && CODEOSX_TLS_AES != 0
    BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
    BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
#endif
#if CODEOSX_TLS_AES != 2
    BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
    BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
#endif
#if CODEOSX_TLS_CHAPOL != 2 && CODEOSX_TLS_AES == 0
    BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
    BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
#endif
#if CODEOSX_TLS_AES != 2
    BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
    BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384
#endif
};

#if CODEOSX_TLS_EC == 1 || CODEOSX_TLS_EC == 3
#if CODEOSX_TLS_EC == 1
#define NET_X25519 br_ec_c25519_m31
#else
#define NET_X25519 br_ec_c25519_i31
#endif
#define NET_EC(curve) ((curve) == BR_EC_curve25519 ? &NET_X25519 : &br_ec_prime_i31)

static const unsigned char *ec_generator(int curve, size_t *len)
{
    return NET_EC(curve)->generator(curve, len);
}

static const unsigned char *ec_order(int curve, size_t *len)
{
    return NET_EC(curve)->order(curve, len);
}

static size_t ec_xoff(int curve, size_t *len)
{
    return NET_EC(curve)->xoff(curve, len);
}

static uint32_t ec_mul(unsigned char *G, size_t Glen,
                       const unsigned char *kb, size_t kblen, int curve)
{
    return NET_EC(curve)->mul(G, Glen, kb, kblen, curve);
}

static size_t ec_mulgen(unsigned char *R, const unsigned char *x, size_t xlen,
                        int curve)
{
    return NET_EC(curve)->mulgen(R, x, xlen, curve);
}

static uint32_t ec_muladd(unsigned char *A, const unsigned char *B, size_t len,
                          const unsigned char *x, size_t xlen,
                          const unsigned char *y, size_t ylen, int curve)
{
    return NET_EC(curve)->muladd(A, B, len, x, xlen, y, ylen, curve);
}

/* X25519 for key exchange, generic code for P-256/384/521 (signatures). */
static const br_ec_impl NET_EC_IMPL = {
    (uint32_t)0x23800000,
    ec_generator, ec_order, ec_xoff, ec_mul, ec_mulgen, ec_muladd
};
#define NET_EC_PTR (&NET_EC_IMPL)
#elif CODEOSX_TLS_EC == 2
#define NET_EC_PTR (&br_ec_prime_i31)
#else
#define NET_EC_PTR br_ec_get_default()
#endif

#if CODEOSX_TLS_RSA == 1
#define NET_RSA_VRFY br_rsa_i31_pkcs1_vrfy
#else
#define NET_RSA_VRFY br_rsa_pkcs1_vrfy_get_default()
#endif

static void tls_profile_init(net_conn_t *c)
{
    const br_x509_trust_anchor *tas;
    size_t ntas;
    const br_ec_impl *ec;

    tas = certs_get_trust_anchors();
    ntas = certs_get_trust_anchor_count();
    ec = NET_EC_PTR;

    br_ssl_client_zero(&c->sc);
    br_ssl_engine_set_versions(&c->sc.eng, BR_TLS12, BR_TLS12);
    br_ssl_engine_set_suites(&c->sc.eng, SUITES, sizeof(SUITES) / sizeof(SUITES[0]));

    /* Certificate validation */
    br_x509_minimal_init(&c->xc, &br_sha256_vtable, tas, ntas);
    br_x509_minimal_set_hash(&c->xc, br_sha256_ID, &br_sha256_vtable);
    br_x509_minimal_set_hash(&c->xc, br_sha384_ID, &br_sha384_vtable);
    br_x509_minimal_set_hash(&c->xc, br_sha512_ID, &br_sha512_vtable);
    br_x509_minimal_set_rsa(&c->xc, NET_RSA_VRFY);
    br_x509_minimal_set_ecdsa(&c->xc, ec, br_ecdsa_i31_vrfy_asn1);
    br_ssl_engine_set_x509(&c->sc.eng, &c->xc.vtable);

    /* Handshake primitives */
#if CODEOSX_TLS_RSAPUB
    br_ssl_client_set_default_rsapub(&c->sc);
#endif
    br_ssl_engine_set_rsavrfy(&c->sc.eng, NET_RSA_VRFY);
    br_ssl_engine_set_ecdsa(&c->sc.eng, br_ecdsa_i31_vrfy_asn1);
    br_ssl_engine_set_ec(&c->sc.eng, ec);
    br_ssl_engine_set_hash(&c->sc.eng, br_sha256_ID, &br_sha256_vtable);
    br_ssl_engine_set_hash(&c->sc.eng, br_sha384_ID, &br_sha384_vtable);
    br_ssl_engine_set_hash(&c->sc.eng, br_sha512_ID, &br_sha512_vtable);
    br_ssl_engine_set_prf_sha256(&c->sc.eng, &br_tls12_sha256_prf);
    br_ssl_engine_set_prf_sha384(&c->sc.eng, &br_tls12_sha384_prf);

    /* Record layer */
#if CODEOSX_TLS_AES == 0
    br_ssl_engine_set_default_aes_gcm(&c->sc.eng);
#elif CODEOSX_TLS_AES == 1
    br_ssl_engine_set_gcm(&c->sc.eng, &br_sslrec_in_gcm_vtable,
                          &br_sslrec_out_gcm_vtable);
#if NET_64BIT
    br_ssl_engine_set_aes_ctr(&c->sc.eng, &br_aes_ct64_ctr_vtable);
    br_ssl_engine_set_ghash(&c->sc.eng, br_ghash_ctmul64);
#else
    br_ssl_engine_set_aes_ctr(&c->sc.eng, &br_aes_ct_ctr_vtable);
    br_ssl_engine_set_ghash(&c->sc.eng, br_ghash_ctmul32);
#endif
#endif
#if CODEOSX_TLS_CHAPOL == 0
    br_ssl_engine_set_default_chapol(&c->sc.eng);
#elif CODEOSX_TLS_CHAPOL == 1
    br_ssl_engine_set_chapol(&c->sc.eng, &br_sslrec_in_chapol_vtable,
                             &br_sslrec_out_chapol_vtable);
    br_ssl_engine_set_chacha20(&c->sc.eng, br_chacha20_ct_run);
    br_ssl_engine_set_poly1305(&c->sc.eng, br_poly1305_ctmul_run);
#endif
}

/* ------------------------------------------------------------------ */
/* Connect                                                             */
/* ------------------------------------------------------------------ */

static int connect_one(net_conn_t *c, const struct sockaddr_in *addr,
                       long timeout_ms)
{
    int flags;
    int r;
    int soerr;
    int one;
    socklen_t len;

    c->fd = socket(AF_INET, SOCK_STREAM, 0);
    if (c->fd < 0) {
        snprintf(c->err, sizeof(c->err), "socket: %s", strerror(errno));
        return NET_ERR;
    }
    /*
     * BearSSL already hands us whole TLS records, so Nagle only delays
     * things: the 2nd handshake flight (3 small records) and the request
     * body wait for an ACK of the previous segment, which a delayed-ACK
     * server holds ~40 ms (measured: +41-44 ms per stall, 2 per request).
     */
    one = 1;
    setsockopt(c->fd, IPPROTO_TCP, TCP_NODELAY, (void *)&one, sizeof(one));
    flags = fcntl(c->fd, F_GETFL, 0);
    fcntl(c->fd, F_SETFL, flags | O_NONBLOCK);

    r = connect(c->fd, (const struct sockaddr *)addr, sizeof(*addr));
    if (r < 0 && errno != EINPROGRESS && errno != EINTR) {
        snprintf(c->err, sizeof(c->err), "connect: %s", strerror(errno));
        close(c->fd);
        c->fd = -1;
        return NET_ERR;
    }
    if (r < 0) {
        r = wait_fd(c->fd, 1, timeout_ms);
        if (r != 0) {
            snprintf(c->err, sizeof(c->err), "connect: %s",
                     r == NET_TIMEOUT ? "timed out" : code_text(r));
            close(c->fd);
            c->fd = -1;
            return r;
        }
        soerr = 0;
        len = (socklen_t)sizeof(soerr);
        getsockopt(c->fd, SOL_SOCKET, SO_ERROR, (void *)&soerr, &len);
        if (soerr != 0) {
            snprintf(c->err, sizeof(c->err), "connect: %s", strerror(soerr));
            close(c->fd);
            c->fd = -1;
            return NET_ERR;
        }
    }
    /* Stay non-blocking: every read/write goes through wait_fd(). */
    return 0;
}

net_conn_t *net_connect(const net_opts_t *opts, int *code,
                        char *err, size_t err_size)
{
    net_conn_t *c;
    struct hostent *he;
    struct sockaddr_in addr;
    long cto;
    int i;
    int r;
    int resume;
    unsigned state;

    *code = NET_ERR;
    c = (net_conn_t *)calloc(1, sizeof(*c));
    if (c == NULL) {
        snprintf(err, err_size, "out of memory");
        return NULL;
    }
    c->fd = -1;
    c->use_tls = opts->use_tls;
    c->idle_ms = opts->idle_timeout_ms > 0 ? opts->idle_timeout_ms : 300000L;
    cto = opts->connect_timeout_ms > 0 ? opts->connect_timeout_ms : 30000L;

    if (g_tick != NULL) {
        g_tick();
    }
    he = gethostbyname(opts->host);
    if (he == NULL || he->h_addrtype != AF_INET || he->h_addr_list[0] == NULL) {
        snprintf(err, err_size, "cannot resolve host %s", opts->host);
        free(c);
        return NULL;
    }

    /* Try each address in turn */
    r = NET_ERR;
    for (i = 0; he->h_addr_list[i] != NULL; i++) {
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons((unsigned short)opts->port);
        memcpy(&addr.sin_addr, he->h_addr_list[i], sizeof(addr.sin_addr));
        r = connect_one(c, &addr, cto);
        if (r == 0 || r == NET_INTERRUPTED) {
            break;
        }
    }
    if (r != 0) {
        snprintf(err, err_size, "%s:%d: %s", opts->host, opts->port, c->err);
        *code = r;
        free(c);
        return NULL;
    }

    if (c->use_tls) {
        if (!g_certs_ready) {
            if (certs_init(g_ca_file, err, err_size) != 0) {
                *code = NET_CONFIG;
                net_close(c);
                return NULL;
            }
            g_certs_ready = 1;
        }
        tls_profile_init(c);
#ifdef NET_TLS_MONO
        br_ssl_engine_set_buffer(&c->sc.eng, c->iobuf, sizeof(c->iobuf), 0);
#else
        br_ssl_engine_set_buffer(&c->sc.eng, c->iobuf, sizeof(c->iobuf), 1);
#endif
        resume = g_sess_valid && g_sess_port == opts->port
              && strcmp(g_sess_host, opts->host) == 0;
        if (resume) {
            br_ssl_engine_set_session_parameters(&c->sc.eng, &g_sess);
        }
        if (!br_ssl_client_reset(&c->sc, opts->host, resume)) {
            describe_tls_error(c, br_ssl_engine_last_error(&c->sc.eng));
            snprintf(err, err_size, "%s", c->err);
            *code = NET_ERR;
            net_close(c);
            return NULL;
        }
        br_sslio_init(&c->ioc, &c->sc.eng, sock_read_cb, c, sock_write_cb, c);

        /* Drive the handshake to completion. */
        br_sslio_flush(&c->ioc);
        state = br_ssl_engine_current_state(&c->sc.eng);
        if (state == BR_SSL_CLOSED) {
            int e = br_ssl_engine_last_error(&c->sc.eng);

            g_sess_valid = 0;
            describe_tls_error(c, e);
            snprintf(err, err_size, "%s", c->err);
            *code = c->io_code ? c->io_code : NET_ERR;
            /*
             * A certificate the trust store rejects will be rejected again:
             * report it at once instead of retrying for seconds.
             */
            if (*code == NET_ERR && e > BR_ERR_X509_OK && e < BR_ERR_X509_OK + 32) {
                *code = NET_CONFIG;
            }
            net_close(c);
            return NULL;
        }
        {
            br_ssl_session_parameters sp;

            br_ssl_engine_get_session_parameters(&c->sc.eng, &sp);
            c->resumed = resume && sp.session_id_len == g_sess.session_id_len
                && memcmp(sp.session_id, g_sess.session_id, sp.session_id_len) == 0;
            g_sess = sp;
            g_sess_valid = sp.session_id_len > 0;
            util_strncpy_safe(g_sess_host, opts->host, sizeof(g_sess_host));
            g_sess_port = opts->port;
        }
    }
    *code = 0;
    return c;
}

/* ------------------------------------------------------------------ */
/* I/O                                                                 */
/* ------------------------------------------------------------------ */

int net_write_all(net_conn_t *c, const void *data, size_t len)
{
    int rc;

    rc = net_write(c, data, len);
    return rc != 0 ? rc : net_flush(c);
}

static int raw_write_all(net_conn_t *c, const unsigned char *p, size_t len)
{
    int n;

    while (len > 0) {
        n = raw_write(c, p, len);
        if (n < 0) {
            return c->io_code ? c->io_code : NET_ERR;
        }
        p += n;
        len -= (size_t)n;
    }
    return 0;
}

int net_write(net_conn_t *c, const void *data, size_t len)
{
    int rc;

    c->io_code = 0;
    if (c->use_tls) {
        /* Buffered: records go out when the buffer fills or on net_flush(). */
        if (br_sslio_write_all(&c->ioc, data, len) < 0) {
            describe_tls_error(c, br_ssl_engine_last_error(&c->sc.eng));
            return c->io_code ? c->io_code : NET_ERR;
        }
        return 0;
    }
    /* Plain TCP: stage small pieces in the (otherwise unused) TLS buffer. */
    if (c->out_fill + len <= sizeof(c->iobuf)) {
        memcpy(c->iobuf + c->out_fill, data, len);
        c->out_fill += len;
        return 0;
    }
    rc = net_flush(c);
    if (rc != 0) {
        return rc;
    }
    if (len < sizeof(c->iobuf) / 2) {
        memcpy(c->iobuf, data, len);
        c->out_fill = len;
        return 0;
    }
    return raw_write_all(c, (const unsigned char *)data, len);
}

int net_flush(net_conn_t *c)
{
    int rc;

    c->io_code = 0;
    if (c->use_tls) {
        if (br_sslio_flush(&c->ioc) < 0) {
            describe_tls_error(c, br_ssl_engine_last_error(&c->sc.eng));
            return c->io_code ? c->io_code : NET_ERR;
        }
        return 0;
    }
    rc = raw_write_all(c, c->iobuf, c->out_fill);
    c->out_fill = 0;
    return rc;
}

int net_read(net_conn_t *c, void *buf, size_t len)
{
    int n;
    int e;

    c->io_code = 0;
    if (c->use_tls) {
        n = br_sslio_read(&c->ioc, buf, len);
        if (n > 0) {
            return n;
        }
        e = br_ssl_engine_last_error(&c->sc.eng);
        if (c->io_code == NET_TIMEOUT || c->io_code == NET_INTERRUPTED) {
            return c->io_code;
        }
        if (e == BR_ERR_OK) {
            return 0;                   /* clean close_notify */
        }
        if (e == BR_ERR_IO && c->io_code == 0) {
            return 0;                   /* TCP EOF without close_notify */
        }
        describe_tls_error(c, e);
        return NET_ERR;
    }
    n = raw_read(c, (unsigned char *)buf, len);
    if (n >= 0) {
        return n;
    }
    return c->io_code ? c->io_code : NET_ERR;
}

int net_resumed(net_conn_t *c)
{
    return c != NULL && c->resumed;
}

int net_reusable(net_conn_t *c)
{
    fd_set set;
    struct timeval tv;

    if (c == NULL || c->fd < 0) {
        return 0;
    }
    if (c->use_tls) {
        unsigned st = br_ssl_engine_current_state(&c->sc.eng);
        if ((st & BR_SSL_CLOSED) || !(st & BR_SSL_SENDAPP) || (st & BR_SSL_RECVAPP)) {
            return 0;
        }
    }
    /* On an idle connection the server only ever sends close_notify/FIN. */
    FD_ZERO(&set);
    FD_SET(c->fd, &set);
    tv.tv_sec = 0;
    tv.tv_usec = 0;
    return select(c->fd + 1, &set, NULL, NULL, &tv) == 0;
}

void net_close(net_conn_t *c)
{
    if (c == NULL) {
        return;
    }
    if (c->fd >= 0) {
        close(c->fd);
    }
    free(c);
}
