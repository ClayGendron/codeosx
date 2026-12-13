/*
 * net.c - TCP connections, and HTTPS through the system's TLS or pqpipe
 *
 * Four kinds of connection share one interface (net.h):
 *   K_TCP  plain TCP (CODEOSX_USE_HTTPS=0, local tests)
 *   K_ST   SecureTransport on a socket we connect ourselves (Mac OS X
 *          10.2+; TLS 1.2 from 10.9). Its I/O callbacks block in our wait
 *          loop, so timeouts and Ctrl-C work as for plain TCP.
 *   K_NW   Network.framework (macOS 10.14+, needs clang's blocks): TLS 1.3,
 *          with X25519MLKEM768 on macOS 26. Its callbacks run on a private
 *          queue; we wait for them on a semaphore in 100 ms slices.
 *   K_PQ   the pqpipe program, spawned with a socketpair as its stdin and
 *          stdout: plaintext in and out, like plain TCP.
 *
 * Builds whose deployment target has Network.framework (arm64: 11.0+)
 * leave SecureTransport out; older targets (x86_64: 10.13) carry both and
 * pick at run time. GCC builds have no blocks and use SecureTransport.
 * Non-Apple systems (and make SYSTLS=0) have only pqpipe.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "net.h"
#include "util.h"
#include "compat.h"
#include "strpack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>

#if defined(__APPLE__) && !defined(CODEOSX_NO_SYSTLS)
#include <AvailabilityMacros.h>
#if defined(__BLOCKS__) && !defined(CODEOSX_NO_NW) && defined(MAC_OS_X_VERSION_10_14) \
    && MAC_OS_X_VERSION_MAX_ALLOWED >= MAC_OS_X_VERSION_10_14
#define NET_NW 1
#include <Network/Network.h>
#endif
#if !defined(NET_NW) || MAC_OS_X_VERSION_MIN_REQUIRED < 101400
#define NET_ST 1
#include <Security/SecureTransport.h>
#endif
/* SecureTransport is deprecated (10.15); Network.framework is weak-linked. */
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#if __has_warning("-Wunguarded-availability-new")
#pragma clang diagnostic ignored "-Wunguarded-availability-new"
#endif
#elif defined(__GNUC__) && (__GNUC__ > 4 || (__GNUC__ == 4 && __GNUC_MINOR__ >= 6))
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
#endif

#if defined(NET_ST) || defined(NET_NW)
#define NET_SYS 1
#endif

#ifndef BUILD_EPOCH
#define BUILD_EPOCH 1764000000L     /* 2025-11-24; Makefile passes the real value */
#endif

#define K_TCP 0
#define K_ST  1
#define K_NW  2
#define K_PQ  3

#ifdef NET_NW
struct nwc;
#endif

struct net_conn {
    int kind;                        /* K_* */
    int fd;                          /* socket, or our end of pqpipe's socketpair */
    int efd;                         /* pqpipe's stderr */
    pid_t pid;                       /* pqpipe */
    long idle_ms;
    int io_code;                     /* NET_* reason for the last I/O failure */
    int tls_fail;                    /* connect failed in the TLS layer itself */
    int rx1;                         /* SecureTransport: 1 + the first byte read; 0: none */
    size_t out_fill;                 /* bytes staged in out */
#ifdef NET_ST
    SSLContextRef ssl;
#endif
#ifdef NET_NW
    struct nwc *nw;
#endif
    char err[256];
    unsigned char out[16384];
};

static int g_mode = NET_TLS_AUTO;
static const char *g_pq_env = NULL;  /* CODEOSX_PQPIPE */
static char g_pq[1024];              /* pqpipe's full path once found */
static int g_sys = 0;                /* system TLS this session: 1 works, -1 failed */
static char g_sys_why[128];          /* why it failed (auto then uses pqpipe) */
static char g_status[320];           /* provider and what it negotiated */
static char g_fail[256];             /* why the last connection failed, if none worked */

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
            util_tick();        /* data keeps coming: the spinner still moves */
            return 0;
        }
        if (r < 0 && errno != EINTR) {
            return NET_ERR;
        }
        util_tick();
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

/* Write everything. Returns 0, or a NET_* code. */
static int raw_write_all(net_conn_t *c, const unsigned char *p, size_t len)
{
    ssize_t n;
    int w;

    while (len > 0) {
        if (util_interrupted()) {
            return c->io_code = NET_INTERRUPTED;
        }
        n = write(c->fd, p, len);
        if (n > 0) {
            p += n;
            len -= (size_t)n;
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            w = wait_fd(c->fd, 1, c->idle_ms);
            if (w != 0) {
                return c->io_code = w;
            }
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        snprintf(c->err, sizeof(c->err), "write failed: %s",
                 n < 0 ? strerror(errno) : "connection closed");
        return c->io_code = NET_ERR;
    }
    return 0;
}

static void set_nonblock(int fd)
{
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    fcntl(fd, F_SETFD, FD_CLOEXEC);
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

const char *net_error(net_conn_t *c)
{
    if (c == NULL) {
        return "no connection";
    }
    return c->err[0] ? c->err : code_text(c->io_code);
}

#ifdef NET_SYS
/*
 * A TLS handshake error from SecureTransport or Network.framework (both
 * report SecureTransport's OSStatus codes, SecBase.h). Numbers, not names:
 * old SDKs lack some of the names.
 */
static void tls_describe(net_conn_t *c, long e)
{
    const char *m;

    /* Not a TLS record (types 20-23): a plain HTTP server, a captive portal... */
    if (e == -9800 || (c->rx1 > 0 && ((c->rx1 - 1) & ~3) != 20)) {
        m = "the server did not speak TLS";
    } else if (e == -9814 || e == -9815) {
        if ((long)time(NULL) < BUILD_EPOCH - 86400L) {
            m = "the system clock is wrong: set the correct date and time";
        } else {
            m = "certificate expired or not yet valid (check the system clock)";
        }
    } else if (e == -9843) {
        m = "certificate does not match the host name";
    } else if ((e <= -9807 && e >= -9813) || e == -9825 || e == -9829 || e == -9831) {
        m = "certificate not trusted";
    } else if (e == -9836 || e == -9801 || e == -9824) {
        m = "the server did not speak TLS 1.2 or newer";
    } else {
        m = "TLS handshake failed";
    }
    snprintf(c->err, sizeof(c->err), "%s (error %ld)", m, e);
}

static const char *tls_version(unsigned v)
{
    switch (v) {
    case 0x0304: case 10: return "TLS 1.3";
    case 0x0303: case 8:  return "TLS 1.2";
    case 0x0302: case 7:  return "TLS 1.1";
    case 0x0301: case 4:  return "TLS 1.0";
    default:              return "TLS";
    }
}
#endif

/* ------------------------------------------------------------------ */
/* TCP                                                                 */
/* ------------------------------------------------------------------ */

static int connect_one(net_conn_t *c, const struct sockaddr_in *addr,
                       long timeout_ms)
{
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
     * Requests go out in one flush, so Nagle only delays things: the end
     * of a large body waits for the ACK of the previous segment, which a
     * delayed-ACK server holds ~40 ms.
     */
    one = 1;
    setsockopt(c->fd, IPPROTO_TCP, TCP_NODELAY, (void *)&one, sizeof(one));
    set_nonblock(c->fd);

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

static int tcp_open(net_conn_t *c, const net_opts_t *opts, long cto)
{
    struct hostent *he;
    struct sockaddr_in addr;
    int i;
    int r;

    util_tick();
    he = gethostbyname(opts->host);
    if (he == NULL || he->h_addrtype != AF_INET || he->h_addr_list[0] == NULL) {
        snprintf(c->err, sizeof(c->err), "cannot resolve host %s", opts->host);
        return NET_ERR;
    }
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
    return r;
}

/* ------------------------------------------------------------------ */
/* SecureTransport                                                     */
/* ------------------------------------------------------------------ */

#ifdef NET_ST
/* Blocking callbacks: they wait in raw_read/raw_write_all (timeouts, Ctrl-C). */
static OSStatus st_read(SSLConnectionRef ref, void *data, size_t *len)
{
    net_conn_t *c = (net_conn_t *)ref;
    size_t got = 0;
    int n;

    while (got < *len) {
        n = raw_read(c, (unsigned char *)data + got, *len - got);
        if (n <= 0) {
            *len = got;
            return n == 0 ? errSSLClosedGraceful : errSSLClosedAbort;
        }
        if (c->rx1 == 0) c->rx1 = 1 + *(unsigned char *)data;
        got += (size_t)n;
    }
    return noErr;
}

static OSStatus st_write(SSLConnectionRef ref, const void *data, size_t *len)
{
    if (raw_write_all((net_conn_t *)ref, (const unsigned char *)data, *len) != 0) {
        *len = 0;
        return errSSLClosedAbort;
    }
    return noErr;
}

static int st_open(net_conn_t *c, const net_opts_t *opts, long cto)
{
    char peer[300];
    OSStatus st;
    SSLProtocol v;
    int r;

    r = tcp_open(c, opts, cto);
    if (r != 0) {
        return r;
    }
    c->kind = K_ST;
#if MAC_OS_X_VERSION_MIN_REQUIRED >= 1080
    c->ssl = SSLCreateContext(NULL, kSSLClientSide, kSSLStreamType);
#else
    if (SSLNewContext(false, &c->ssl) != noErr) {
        c->ssl = NULL;
    }
#endif
    if (c->ssl == NULL) {
        snprintf(c->err, sizeof(c->err), "cannot create a TLS context");
        return NET_ERR;
    }
    SSLSetIOFuncs(c->ssl, st_read, st_write);
    SSLSetConnection(c->ssl, c);
    SSLSetPeerDomainName(c->ssl, opts->host, strlen(opts->host));
#if MAC_OS_X_VERSION_MIN_REQUIRED >= 1080
    SSLSetProtocolVersionMin(c->ssl, kTLSProtocol12);   /* the API refuses older */
#endif
    /* Session resumption: the peer ID names the cache entry. */
    snprintf(peer, sizeof(peer), "%s:%d", opts->host, opts->port);
    SSLSetPeerID(c->ssl, peer, strlen(peer));
    c->io_code = 0;
    st = SSLHandshake(c->ssl);
    if (st != noErr) {
        if (c->io_code == NET_TIMEOUT || c->io_code == NET_INTERRUPTED) {
            snprintf(c->err, sizeof(c->err), "TLS handshake: %s", code_text(c->io_code));
            return c->io_code;
        }
        /* The server hanging up mid-handshake counts as a TLS refusal too. */
        c->tls_fail = 1;
        tls_describe(c, (long)st);
        return NET_ERR;
    }
    v = kSSLProtocolUnknown;
    SSLGetNegotiatedProtocolVersion(c->ssl, &v);
    snprintf(g_status, sizeof(g_status), "system, %s (SecureTransport)",
             tls_version((unsigned)v));
    return 0;
}

static void st_free(net_conn_t *c)
{
    if (c->ssl != NULL) {
#if MAC_OS_X_VERSION_MIN_REQUIRED >= 1080
        CFRelease(c->ssl);
#else
        SSLDisposeContext(c->ssl);
#endif
        c->ssl = NULL;
    }
}
#endif /* NET_ST */

/* ------------------------------------------------------------------ */
/* Network.framework                                                   */
/* ------------------------------------------------------------------ */

#ifdef NET_NW
#define NWS_CONNECTING 0
#define NWS_READY      1
#define NWS_FAILED     2
#define NWS_CANCELLED  3
#define NW_WAIT        (-100)

/*
 * Shared with the connection's private serial queue. Callbacks change it
 * only on that queue; we look at it only from blocks run there with
 * dispatch_sync_f, so no locks. It is freed on the queue, once the
 * connection is cancelled and no receive or send is outstanding.
 */
struct nwc {
    nw_connection_t conn;
    dispatch_queue_t q;
    dispatch_semaphore_t sem;        /* signalled after every callback */
    int state;                       /* NWS_* */
    int edom;                        /* nw_error_domain_t of the failure */
    int ecode;
    int rx_busy;
    int rx_eof;
    int rx_err;
    int tx_busy;
    int tx_err;
    int closing;
    unsigned tls_ver;
    size_t rlen;
    size_t roff;
    unsigned char rbuf[16384];
};

typedef struct {
    struct nwc *w;
    int op;
    unsigned char *buf;
    size_t len;
    int ret;
} nw_op_t;

#define NWOP_STATE 0
#define NWOP_READ  1
#define NWOP_SENT  2
#define NWOP_CLOSE 3

static void nw_maybe_free(struct nwc *w)
{
    if (w->closing && w->state == NWS_CANCELLED && !w->rx_busy && !w->tx_busy) {
        nw_release(w->conn);
        dispatch_release(w->sem);
        dispatch_release(w->q);
        free(w);
    }
}

static void nw_on_state(struct nwc *w, nw_connection_state_t s, nw_error_t e)
{
    nw_protocol_definition_t def;
    nw_protocol_metadata_t md;
    sec_protocol_metadata_t sm;

    if (s == nw_connection_state_ready) {
        w->state = NWS_READY;
        def = nw_protocol_copy_tls_definition();
        md = nw_connection_copy_protocol_metadata(w->conn, def);
        if (md != NULL) {
            sm = nw_tls_copy_sec_protocol_metadata(md);
            if (sm != NULL) {
#if MAC_OS_X_VERSION_MIN_REQUIRED < 101500
                if (&sec_protocol_metadata_get_negotiated_tls_protocol_version != NULL) {
                    w->tls_ver = (unsigned)
                        sec_protocol_metadata_get_negotiated_tls_protocol_version(sm);
                }
#else
                w->tls_ver = (unsigned)sec_protocol_metadata_get_negotiated_tls_protocol_version(sm);
#endif
                sec_release(sm);
            }
            nw_release(md);
        }
        nw_release(def);
    } else if (s == nw_connection_state_failed || s == nw_connection_state_waiting) {
        /* waiting: Network.framework would retry later; we fail now. */
        if (w->state != NWS_CANCELLED && w->state != NWS_FAILED) {
            w->state = NWS_FAILED;
            w->edom = e != NULL ? (int)nw_error_get_error_domain(e) : 0;
            w->ecode = e != NULL ? nw_error_get_error_code(e) : 0;
        }
    } else if (s == nw_connection_state_cancelled) {
        w->state = NWS_CANCELLED;
    }
    dispatch_semaphore_signal(w->sem);
    nw_maybe_free(w);
}

static void nw_on_receive(struct nwc *w, dispatch_data_t content, int complete,
                          nw_error_t e)
{
    dispatch_data_t map;
    const void *p;
    size_t n;

    w->rx_busy = 0;
    if (content != NULL) {
        map = dispatch_data_create_map(content, &p, &n);
        if (n > sizeof(w->rbuf)) {
            n = sizeof(w->rbuf);
        }
        memcpy(w->rbuf, p, n);
        w->roff = 0;
        w->rlen = n;
        dispatch_release(map);
    }
    if (complete) {
        w->rx_eof = 1;
    } else if (e != NULL) {
        w->rx_err = nw_error_get_error_code(e);
        if (w->rx_err == 0) {
            w->rx_err = -1;
        }
    }
    dispatch_semaphore_signal(w->sem);
    nw_maybe_free(w);
}

static void nw_on_sent(struct nwc *w, nw_error_t e)
{
    w->tx_busy = 0;
    if (e != NULL) {
        w->tx_err = nw_error_get_error_code(e);
        if (w->tx_err == 0) {
            w->tx_err = -1;
        }
    }
    dispatch_semaphore_signal(w->sem);
    nw_maybe_free(w);
}

/* Runs on the queue (dispatch_sync_f / dispatch_async_f). */
static void nw_step(void *ctx)
{
    nw_op_t *o = (nw_op_t *)ctx;
    struct nwc *w = o->w;
    size_t n;

    switch (o->op) {
    case NWOP_STATE:
        o->ret = w->state == NWS_CONNECTING ? NW_WAIT : w->state;
        break;
    case NWOP_READ:
        if (w->roff < w->rlen) {
            n = w->rlen - w->roff;
            if (n > o->len) {
                n = o->len;
            }
            memcpy(o->buf, w->rbuf + w->roff, n);
            w->roff += n;
            o->ret = (int)n;
        } else if (w->rx_err != 0 || w->state != NWS_READY) {
            o->ret = NET_ERR;
        } else if (w->rx_eof) {
            o->ret = 0;
        } else {
            if (!w->rx_busy) {
                w->rx_busy = 1;
                nw_connection_receive(w->conn, 1, sizeof(w->rbuf),
                    ^(dispatch_data_t d, nw_content_context_t cc, bool done, nw_error_t e) {
                        (void)cc;
                        nw_on_receive(w, d, done, e);
                    });
            }
            o->ret = NW_WAIT;
        }
        break;
    case NWOP_SENT:
        o->ret = w->tx_busy ? NW_WAIT : w->tx_err != 0 ? NET_ERR : 0;
        break;
    case NWOP_CLOSE:
        w->closing = 1;
        if (w->state != NWS_CANCELLED) {
            nw_connection_cancel(w->conn);
        }
        nw_maybe_free(w);
        free(o);
        break;
    }
}

/* Run op on the queue until it stops saying NW_WAIT. Returns 0 or NET_*. */
static int nw_wait(net_conn_t *c, nw_op_t *o, long timeout_ms)
{
    double deadline;

    deadline = util_now_ms() + (double)timeout_ms;
    for (;;) {
        dispatch_sync_f(c->nw->q, o, nw_step);
        if (o->ret != NW_WAIT) {
            return 0;
        }
        if (util_interrupted()) {
            return NET_INTERRUPTED;
        }
        if (util_now_ms() >= deadline) {
            return NET_TIMEOUT;
        }
        dispatch_semaphore_wait(c->nw->sem, dispatch_time(DISPATCH_TIME_NOW, 100000000));
        util_tick();
    }
}

static int nw_open(net_conn_t *c, const net_opts_t *opts, long cto)
{
    struct nwc *w;
    nw_endpoint_t ep;
    nw_parameters_t params;
    nw_op_t op;
    char port[8];
    int r;

    w = (struct nwc *)calloc(1, sizeof(*w));
    if (w == NULL) {
        snprintf(c->err, sizeof(c->err), "out of memory");
        return NET_ERR;
    }
    c->kind = K_NW;
    c->nw = w;
    sprintf(port, "%d", opts->port);
    ep = nw_endpoint_create_host(opts->host, port);
    params = nw_parameters_create_secure_tcp(NW_PARAMETERS_DEFAULT_CONFIGURATION,
        ^(nw_protocol_options_t tcp) {
            nw_tcp_options_set_no_delay(tcp, true);     /* see connect_one() */
        });
    w->conn = nw_connection_create(ep, params);
    nw_release(ep);
    nw_release(params);
    w->q = dispatch_queue_create("codeosx.net", NULL);
    w->sem = dispatch_semaphore_create(0);
    nw_connection_set_queue(w->conn, w->q);
    nw_connection_set_state_changed_handler(w->conn,
        ^(nw_connection_state_t s, nw_error_t e) {
            nw_on_state(w, s, e);
        });
    nw_connection_start(w->conn);

    op.w = w;
    op.op = NWOP_STATE;
    r = nw_wait(c, &op, cto);
    if (r != 0) {
        snprintf(c->err, sizeof(c->err), "%s:%d: connect: %s", opts->host, opts->port,
                 r == NET_TIMEOUT ? "timed out" : code_text(r));
        return r;
    }
    if (op.ret != NWS_READY) {
        dispatch_sync_f(w->q, &op, nw_step);        /* edom/ecode are set now */
        if (w->edom == nw_error_domain_tls) {
            c->tls_fail = 1;
            tls_describe(c, (long)w->ecode);
        } else if (w->edom == nw_error_domain_dns) {
            snprintf(c->err, sizeof(c->err), "cannot resolve host %s", opts->host);
        } else {
            snprintf(c->err, sizeof(c->err), "%s:%d: connect: %s", opts->host, opts->port,
                     w->edom == nw_error_domain_posix ? strerror(w->ecode) : "failed");
        }
        return NET_ERR;
    }
    snprintf(g_status, sizeof(g_status), "system, %s (Network.framework)",
             tls_version(w->tls_ver));
    return 0;
}

static int nw_put(net_conn_t *c, const unsigned char *p, size_t len)
{
    struct nwc *w = c->nw;
    dispatch_data_t d;
    nw_op_t op;
    int r;

    d = dispatch_data_create(p, len, w->q, DISPATCH_DATA_DESTRUCTOR_DEFAULT);  /* copies */
    op.w = w;
    op.op = NWOP_SENT;
    dispatch_sync_f(w->q, &op, nw_step);            /* the previous send is done */
    w->tx_busy = 1;                     /* no send in flight: nothing else touches these */
    w->tx_err = 0;
    nw_connection_send(w->conn, d, NW_CONNECTION_DEFAULT_MESSAGE_CONTEXT, false,
        ^(nw_error_t e) {
            nw_on_sent(w, e);
        });
    dispatch_release(d);
    r = nw_wait(c, &op, c->idle_ms);
    if (r != 0) {
        return c->io_code = r;
    }
    if (op.ret != 0) {
        snprintf(c->err, sizeof(c->err), "write failed: %s", strerror(w->tx_err > 0 ? w->tx_err : EIO));
        return c->io_code = NET_ERR;
    }
    return 0;
}

static int nw_get(net_conn_t *c, unsigned char *buf, size_t len)
{
    nw_op_t op;
    int r;

    op.w = c->nw;
    op.op = NWOP_READ;
    op.buf = buf;
    op.len = len;
    r = nw_wait(c, &op, c->idle_ms);
    if (r != 0) {
        return c->io_code = r;
    }
    if (op.ret < 0) {
        snprintf(c->err, sizeof(c->err), "read failed: %s",
                 c->nw->rx_err > 0 ? strerror(c->nw->rx_err) : "connection lost");
        return c->io_code = NET_ERR;
    }
    return op.ret;
}

static void nw_free(net_conn_t *c)
{
    nw_op_t *o;

    if (c->nw == NULL) {
        return;
    }
    o = (nw_op_t *)malloc(sizeof(*o));
    if (o != NULL) {
        o->w = c->nw;
        o->op = NWOP_CLOSE;
        dispatch_async_f(c->nw->q, o, nw_step);     /* frees o, and w when it can */
    }
    c->nw = NULL;
}
#endif /* NET_NW */

#ifdef NET_SYS
static int sys_open(net_conn_t *c, const net_opts_t *opts, long cto)
{
#ifdef NET_NW
#ifdef NET_ST
    if (&nw_connection_create != NULL)              /* weak: macOS 10.14+ */
#endif
        return nw_open(c, opts, cto);
#endif
#ifdef NET_ST
    return st_open(c, opts, cto);
#endif
}
#endif

/* ------------------------------------------------------------------ */
/* pqpipe                                                              */
/* ------------------------------------------------------------------ */

static int is_exec(const char *p)
{
    struct stat st;

    return p[0] == '/' && stat(p, &st) == 0 && S_ISREG(st.st_mode) && access(p, X_OK) == 0;
}

/* "<first line>\n" plus how to install pqpipe. */
static int install_help(char *err, size_t err_size, const char *first)
{
    snprintf(err, err_size, "%s\n%s", first, str_get(S_PQPIPE_HELP));
    return NET_CONFIG;
}

/*
 * Find pqpipe: CODEOSX_PQPIPE, else PATH (absolute entries only), else
 * /usr/local/bin and /opt/homebrew/bin. Returns 0, or NET_CONFIG.
 */
static int pq_find(char *err, size_t err_size)
{
    static const char FIXED[] = "/usr/local/bin\0/opt/homebrew/bin\0";
    const char *path;
    const char *p;
    size_t n;

    if (g_pq[0] != '\0') {
        return 0;
    }
    if (g_pq_env != NULL) {
        if (strlen(g_pq_env) < sizeof(g_pq) && is_exec(g_pq_env)) {
            strcpy(g_pq, g_pq_env);
            return 0;
        }
        snprintf(err, err_size, "CODEOSX_PQPIPE=%.200s is not an executable file "
                 "(give its full path).", g_pq_env);
        return NET_CONFIG;
    }
    path = getenv("PATH");
    for (p = path != NULL ? path : ""; ; p += n + 1) {
        n = strcspn(p, ":");
        if (p[0] == '/' && n + 8 < sizeof(g_pq)) {
            memcpy(g_pq, p, n);
            strcpy(g_pq + n, "/pqpipe");
            if (is_exec(g_pq)) {
                return 0;
            }
        }
        if (p[n] == '\0') {
            break;
        }
    }
    for (p = FIXED; *p != '\0'; p += strlen(p) + 1) {
        sprintf(g_pq, "%s/pqpipe", p);
        if (is_exec(g_pq)) {
            return 0;
        }
    }
    g_pq[0] = '\0';
    return NET_CONFIG;
}

/* The last non-empty line of s, made safe for the terminal. */
static void last_line(char *dst, size_t size, char *s)
{
    char *p;
    char *q;
    size_t n;

    for (n = strlen(s); n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r'); n--) {
        s[n - 1] = '\0';
    }
    p = strrchr(s, '\n');
    p = p != NULL ? p + 1 : s;
    for (q = p; *q != '\0'; q++) {
        if ((unsigned char)*q < 0x20 || (unsigned char)*q == 0x7f) {
            *q = '?';
        }
    }
    util_strncpy_safe(dst, p, size);
}

/* Read what pqpipe wrote to stderr so far (non-blocking) onto buf. */
static void pq_drain(net_conn_t *c, char *buf, size_t size)
{
    size_t len = strlen(buf);
    ssize_t n;
    char *nl;

    while (c->efd >= 0) {
        if (len + 1 >= size) {
            nl = strrchr(buf, '\n');        /* keep the last (partial) line */
            len = nl != NULL ? strlen(nl + 1) : 0;
            memmove(buf, nl != NULL ? nl + 1 : buf, len);
            buf[len] = '\0';
        }
        n = read(c->efd, buf + len, size - 1 - len);
        if (n <= 0) {
            if (n == 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) {
                close(c->efd);
                c->efd = -1;
            }
            if (n < 0 && errno == EINTR) {
                continue;
            }
            break;
        }
        len += (size_t)n;
        buf[len] = '\0';
    }
}

/* Wait for pqpipe to exit (it has closed its end). Returns its status. */
static int pq_reap(net_conn_t *c)
{
    int status = -1;
    int i;
    pid_t r;

    if (c->pid <= 0) {
        return -1;
    }
    for (i = 0; i < 200; i++) {
        r = waitpid(c->pid, &status, WNOHANG);
        if (r == c->pid || (r < 0 && errno != EINTR)) {
            break;
        }
        if (i == 199) {
            kill(c->pid, SIGKILL);
            while (waitpid(c->pid, &status, 0) < 0 && errno == EINTR) {
                /* retry */
            }
            break;
        }
        util_sleep_ms(10);
    }
    c->pid = 0;
    return status;
}

static int pq_open(net_conn_t *c, const net_opts_t *opts, long cto)
{
    static char flag_v[] = "-v";
    char hostport[300];
    char *argv[4];
    char eb[512];
    char *p;
    char *t;
    int sv[2];
    int ep[2];
    int fd;
    int r;
    int st;
    double deadline;

    c->kind = K_PQ;
    if (opts->host[0] == '-' || strlen(opts->host) + 8 > sizeof(hostport)) {
        snprintf(c->err, sizeof(c->err), "bad host name for pqpipe");
        return NET_CONFIG;
    }
    sprintf(hostport, "%s:%d", opts->host, opts->port);
    argv[0] = g_pq;
    argv[1] = flag_v;                   /* -v: report the handshake on stderr */
    argv[2] = hostport;                 /* no shell anywhere: argv as is */
    argv[3] = NULL;
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
        snprintf(c->err, sizeof(c->err), "socketpair: %s", strerror(errno));
        return NET_ERR;
    }
    if (pipe(ep) != 0) {
        snprintf(c->err, sizeof(c->err), "pipe: %s", strerror(errno));
        close(sv[0]);
        close(sv[1]);
        return NET_ERR;
    }
    c->pid = fork();
    if (c->pid == 0) {
        /* Own process group: Ctrl-C in the terminal is ours to handle. */
        setpgid(0, 0);
        dup2(sv[1], 0);
        dup2(sv[1], 1);
        dup2(ep[1], 2);
        for (fd = 3; fd < 256; fd++) close(fd);
        execv(argv[0], argv);
        {
            static const char msg[] = "pqpipe: cannot run it\n";
            if (write(2, msg, sizeof(msg) - 1) < 0) {
                /* nothing to do */
            }
        }
        _exit(127);
    }
    close(sv[1]);
    close(ep[1]);
    if (c->pid < 0) {
        c->pid = 0;
        close(sv[0]);
        close(ep[0]);
        snprintf(c->err, sizeof(c->err), "cannot start pqpipe: %s", strerror(errno));
        return NET_ERR;
    }
    c->fd = sv[0];
    c->efd = ep[0];
    set_nonblock(c->fd);
    set_nonblock(c->efd);

    /*
     * With -v, pqpipe reports "pqpipe: TLS 1.3, <suite>, group <name> (...)"
     * once the handshake is done; on failure it prints one line and exits.
     * Only a line that starts with "pqpipe: TLS 1." counts: an error line
     * that merely mentions "TLS 1.x" must not pass for a handshake.
     */
    eb[0] = '\0';
    deadline = util_now_ms() + (double)cto;
    for (;;) {
        pq_drain(c, eb, sizeof(eb));
        p = strncmp(eb, "pqpipe: TLS 1.", 14) == 0 ? eb : strstr(eb, "\npqpipe: TLS 1.");
        if (p != NULL) {
            p = strchr(p + 1, ' ');     /* -> " TLS 1." */
        }
        if (p != NULL && strchr(p, '\n') != NULL) {
            break;
        }
        if (c->efd < 0) {               /* it exited */
            st = pq_reap(c);
            last_line(c->err, sizeof(c->err), eb);
            if (c->err[0] == '\0') {
                snprintf(c->err, sizeof(c->err), "pqpipe failed (exit status %d)",
                         WIFEXITED(st) ? WEXITSTATUS(st) : -1);
            }
            /* Usage/config errors, certificates and alerts fail again. */
            r = (WIFEXITED(st) && WEXITSTATUS(st) >= 2) || strstr(c->err, "certificate")
                || strstr(c->err, "alert") ? NET_CONFIG : NET_ERR;
            return r;
        }
        r = wait_fd(c->efd, 0, (long)(deadline - util_now_ms()));
        if (r != 0) {
            snprintf(c->err, sizeof(c->err), "%.200s: pqpipe: %s", hostport,
                     r == NET_TIMEOUT ? "timed out" : code_text(r));
            return r;
        }
    }
    /* "TLS 1.3" and the group, for /status */
    t = strstr(p, "group ");
    r = (int)strcspn(t != NULL ? t + 6 : "", " \n");
    snprintf(g_status, sizeof(g_status), "pqpipe, %.7s%s%.*s (%.200s)", p + 1,
             t != NULL ? ", " : "", r, t != NULL ? t + 6 : "", g_pq);
    return 0;
}

static void pq_free(net_conn_t *c)
{
    if (c->pid > 0) {
        kill(c->pid, SIGTERM);
    }
    if (c->efd >= 0) {
        close(c->efd);
        c->efd = -1;
    }
    if (c->fd >= 0) {
        close(c->fd);
        c->fd = -1;
    }
    if (c->pid > 0) {
        while (waitpid(c->pid, NULL, 0) < 0 && errno == EINTR) {
            /* retry */
        }
        c->pid = 0;
    }
}

/* EOF from pqpipe: clean only if it exited 0 (the server's close_notify). */
static int pq_eof(net_conn_t *c)
{
    char eb[512];
    int st;

    eb[0] = '\0';
    pq_drain(c, eb, sizeof(eb));
    st = pq_reap(c);
    if (WIFEXITED(st) && WEXITSTATUS(st) == 0) {
        return 0;
    }
    last_line(c->err, sizeof(c->err), eb);
    if (c->err[0] == '\0') {
        snprintf(c->err, sizeof(c->err), "pqpipe exited (exit status %d)",
                 WIFEXITED(st) ? WEXITSTATUS(st) : -1);
    }
    return c->io_code = NET_ERR;
}

/* ------------------------------------------------------------------ */
/* Provider choice                                                     */
/* ------------------------------------------------------------------ */

int net_have_system_tls(void)
{
#ifdef NET_SYS
    return 1;
#else
    return 0;
#endif
}

int net_init(int tls_mode, const char *pqpipe, char *err, size_t err_size)
{
    g_mode = tls_mode;
    g_pq_env = pqpipe != NULL && pqpipe[0] != '\0' ? pqpipe : NULL;
    g_pq[0] = '\0';
    g_sys = 0;
    g_status[0] = '\0';
    g_fail[0] = '\0';
    if (tls_mode == NET_TLS_SYSTEM && !net_have_system_tls()) {
        snprintf(err, err_size, "CODEOSX_TLS=system, but this build has no system TLS "
                 "(set CODEOSX_TLS=pqpipe or auto).");
        return -1;
    }
    if (tls_mode == NET_TLS_PQPIPE && pq_find(err, err_size) != 0) {
        if (g_pq_env == NULL) {
            install_help(err, err_size, "CODEOSX_TLS=pqpipe, but pqpipe was not found.");
        }
        return -1;
    }
    return 0;
}

void net_cleanup(void)
{
    g_sys = 0;
}

void net_tls_status(char *buf, size_t size)
{
    if (g_status[0] != '\0') {
        snprintf(buf, size, "%s", g_status);
    } else {
        snprintf(buf, size, g_fail[0] != '\0' ? "%s, not connected: %s" : "%s (not connected yet)",
                 g_mode == NET_TLS_PQPIPE ? "pqpipe" : g_mode == NET_TLS_SYSTEM ? "system"
                 : net_have_system_tls() ? "auto: system, else pqpipe" : "pqpipe", g_fail);
    }
    if (g_sys < 0 && strlen(buf) + 20 < size) {
        snprintf(buf + strlen(buf), size - strlen(buf), "; system TLS: %s", g_sys_why);
    }
}

/* A connection failed: its first line, for /status until one works. */
static void net_failed(const char *err)
{
    snprintf(g_fail, sizeof(g_fail), "%.*s", (int)strcspn(err, "\n"), err);
}

static void conn_reset(net_conn_t *c)
{
#ifdef NET_ST
    st_free(c);
#endif
#ifdef NET_NW
    nw_free(c);
#endif
    pq_free(c);
    c->kind = K_TCP;
    c->io_code = 0;
    c->tls_fail = 0;
    c->err[0] = '\0';
}

net_conn_t *net_connect(const net_opts_t *opts, int *code,
                        char *err, size_t err_size)
{
    net_conn_t *c;
    char first[256];
    long cto;
    int r;

    *code = NET_ERR;
    c = (net_conn_t *)calloc(1, sizeof(*c));
    if (c == NULL) {
        snprintf(err, err_size, "out of memory");
        return NULL;
    }
    c->fd = -1;
    c->efd = -1;
    c->idle_ms = opts->idle_timeout_ms > 0 ? opts->idle_timeout_ms : 300000L;
    cto = opts->connect_timeout_ms > 0 ? opts->connect_timeout_ms : 30000L;

    if (!opts->use_tls) {
        r = tcp_open(c, opts, cto);
        goto out;
    }
#ifdef NET_SYS
    if (g_mode != NET_TLS_PQPIPE && g_sys >= 0) {
        r = sys_open(c, opts, cto);
        if (r == 0) {
            g_sys = 1;
            goto out;
        }
        /*
         * auto: a TLS-level failure (not DNS, connect or timeout) before
         * any system connection has worked means this system's TLS cannot
         * talk to the server; use pqpipe for the rest of the session.
         */
        if (!c->tls_fail || g_mode == NET_TLS_SYSTEM || g_sys > 0) {
            if (c->tls_fail && r == NET_ERR) {
                r = NET_CONFIG;         /* a handshake fails the same way again */
            }
            goto out;
        }
        g_sys = -1;
        util_strncpy_safe(g_sys_why, c->err, sizeof(g_sys_why));
        conn_reset(c);
    }
#endif
    if (pq_find(err, err_size) != 0) {
        if (g_pq_env == NULL) {
            if (g_sys < 0) {
                snprintf(first, sizeof(first), "This Mac's TLS can't connect to %.60s: %s.",
                         opts->host, g_sys_why);
            } else {
                snprintf(first, sizeof(first), "%s",
                         g_mode == NET_TLS_PQPIPE ? "CODEOSX_TLS=pqpipe, but pqpipe was not found."
                         : "This build of CodeOSX uses pqpipe for HTTPS, and it was not found.");
            }
            install_help(err, err_size, first);
        }
        net_failed(g_pq_env == NULL ? "pqpipe was not found" : err);
        *code = NET_CONFIG;
        net_close(c);
        return NULL;
    }
    r = pq_open(c, opts, cto);

out:
    if (r != 0) {
        if (strncmp(c->err, opts->host, strlen(opts->host)) == 0
            || strncmp(c->err, "pqpipe", 6) == 0 || strncmp(c->err, "cannot", 6) == 0) {
            snprintf(err, err_size, "%s", c->err);
        } else {
            snprintf(err, err_size, "%s:%d: %s", opts->host, opts->port, c->err);
        }
        if (opts->use_tls) net_failed(err);
        *code = r;
        net_close(c);
        return NULL;
    }
    *code = 0;
    return c;
}

/* ------------------------------------------------------------------ */
/* I/O                                                                 */
/* ------------------------------------------------------------------ */

/* Send p now, through whatever this connection is. */
static int put(net_conn_t *c, const unsigned char *p, size_t len)
{
#ifdef NET_ST
    size_t done;
    OSStatus st;

    if (c->kind == K_ST) {
        c->io_code = 0;
        st = SSLWrite(c->ssl, p, len, &done);
        if (st != noErr) {
            if (c->err[0] == '\0') {
                snprintf(c->err, sizeof(c->err), "TLS write failed (error %ld)", (long)st);
            }
            return c->io_code ? c->io_code : NET_ERR;
        }
        return 0;
    }
#endif
#ifdef NET_NW
    if (c->kind == K_NW) {
        return nw_put(c, p, len);
    }
#endif
    return raw_write_all(c, p, len);
}

int net_write(net_conn_t *c, const void *data, size_t len)
{
    int rc;

    c->io_code = 0;
    /* Stage small pieces: headers and body go out together. */
    if (c->out_fill + len <= sizeof(c->out)) {
        memcpy(c->out + c->out_fill, data, len);
        c->out_fill += len;
        return 0;
    }
    rc = net_flush(c);
    if (rc != 0) {
        return rc;
    }
    if (len < sizeof(c->out) / 2) {
        memcpy(c->out, data, len);
        c->out_fill = len;
        return 0;
    }
    return put(c, (const unsigned char *)data, len);
}

int net_flush(net_conn_t *c)
{
    int rc;

    c->io_code = 0;
    if (c->out_fill == 0) {
        return 0;
    }
    rc = put(c, c->out, c->out_fill);
    c->out_fill = 0;
    return rc;
}

int net_read(net_conn_t *c, void *buf, size_t len)
{
    int n;
#ifdef NET_ST
    size_t got;
    OSStatus st;
#endif

    c->io_code = 0;
#ifdef NET_ST
    if (c->kind == K_ST) {
        got = 0;
        st = SSLRead(c->ssl, buf, len, &got);
        if (got > 0) {
            return (int)got;
        }
        if (c->io_code == NET_TIMEOUT || c->io_code == NET_INTERRUPTED) {
            return c->io_code;
        }
        if (st == errSSLClosedGraceful || st == errSSLClosedNoNotify) {
            return 0;                   /* close_notify, or TCP EOF without it */
        }
        if (c->err[0] == '\0') {
            snprintf(c->err, sizeof(c->err), "TLS read failed (error %ld)", (long)st);
        }
        return NET_ERR;
    }
#endif
#ifdef NET_NW
    if (c->kind == K_NW) {
        return nw_get(c, (unsigned char *)buf, len);
    }
#endif
    n = raw_read(c, (unsigned char *)buf, len);
    if (n == 0 && c->kind == K_PQ) {
        return pq_eof(c);
    }
    if (n >= 0) {
        return n;
    }
    return c->io_code ? c->io_code : NET_ERR;
}

int net_reusable(net_conn_t *c)
{
    fd_set set;
    struct timeval tv;
#ifdef NET_ST
    SSLSessionState ss;
    size_t pending;
#endif

    if (c == NULL) {
        return 0;
    }
#ifdef NET_NW
    if (c->kind == K_NW) {
        nw_op_t op;

        op.w = c->nw;
        op.op = NWOP_STATE;
        dispatch_sync_f(c->nw->q, &op, nw_step);
        return op.ret == NWS_READY && !c->nw->rx_eof && !c->nw->rx_err
            && c->nw->roff == c->nw->rlen;
    }
#endif
    if (c->fd < 0) {
        return 0;
    }
#ifdef NET_ST
    if (c->kind == K_ST) {
        pending = 0;
        if (SSLGetSessionState(c->ssl, &ss) != noErr || ss != kSSLConnected
            || SSLGetBufferedReadSize(c->ssl, &pending) != noErr || pending != 0) {
            return 0;
        }
    }
#endif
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
    conn_reset(c);
    if (c->fd >= 0) {
        close(c->fd);
    }
    free(c);
}
