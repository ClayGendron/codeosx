/*
 * CodeOSX - Claude CLI for Mac OS X
 * tls.c - TLS connection wrapper using BearSSL
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#include "tls.h"
#include "certs.h"
#include "bearssl.h"
#include "cli.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <netdb.h>
#include <fcntl.h>

/* TLS connection structure */
struct tls_conn {
    int socket_fd;
    br_ssl_client_context sc;
    br_x509_minimal_context xc;
    unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
    br_sslio_context ioc;
    char host[256];
    int connected;
};

/* Static error message buffer */
static char error_msg[256];

/*
 * Low-level socket I/O callback for BearSSL
 * Uses select() with 100ms timeout to allow spinner animation
 */
static int sock_read(void *ctx, unsigned char *buf, size_t len)
{
    int fd;
    ssize_t rlen;
    fd_set readfds;
    struct timeval tv;
    int ret;

    fd = *(int *)ctx;

    for (;;) {
        /* Set up select with 100ms timeout */
        FD_ZERO(&readfds);
        FD_SET(fd, &readfds);
        tv.tv_sec = 0;
        tv.tv_usec = 100000;  /* 100ms */

        ret = select(fd + 1, &readfds, NULL, NULL, &tv);

        if (ret < 0) {
            if (errno == EINTR) {
                cli_spinner_tick();
                continue;
            }
            return -1;
        }

        if (ret == 0) {
            /* Timeout - no data yet, update spinner and retry */
            cli_spinner_tick();
            continue;
        }

        /* Data available, read it */
        rlen = read(fd, buf, len);
        if (rlen <= 0) {
            if (rlen < 0 && errno == EINTR) {
                cli_spinner_tick();
                continue;
            }
            return -1;
        }
        return (int)rlen;
    }
}

static int sock_write(void *ctx, const unsigned char *buf, size_t len)
{
    int fd;
    ssize_t wlen;
    fd_set writefds;
    struct timeval tv;
    int ret;

    fd = *(int *)ctx;

    for (;;) {
        /* Wait for socket to be writable with 100ms timeout */
        FD_ZERO(&writefds);
        FD_SET(fd, &writefds);
        tv.tv_sec = 0;
        tv.tv_usec = 100000;  /* 100ms */

        ret = select(fd + 1, NULL, &writefds, NULL, &tv);
        if (ret < 0) {
            if (errno == EINTR) {
                cli_spinner_tick();
                continue;
            }
            return -1;
        }
        if (ret == 0) {
            /* Timeout - tick spinner and retry */
            cli_spinner_tick();
            continue;
        }

        wlen = write(fd, buf, len);
        if (wlen <= 0) {
            if (wlen < 0 && errno == EINTR) {
                cli_spinner_tick();
                continue;
            }
            return -1;
        }
        return (int)wlen;
    }
}

int tls_init(void)
{
    /* Initialize trust anchors */
    return certs_init();
}

void tls_cleanup(void)
{
    /* Nothing to clean up for BearSSL */
}

tls_conn_t *tls_connect(const char *host, int port)
{
    tls_conn_t *conn;
    struct hostent *he;
    struct sockaddr_in server_addr;
    int err;
    unsigned state;
    int flags;
    int connect_ret;

    /* Allocate connection structure */
    conn = (tls_conn_t *)malloc(sizeof(tls_conn_t));
    if (conn == NULL) {
        snprintf(error_msg, sizeof(error_msg), "Memory allocation failed");
        return NULL;
    }
    memset(conn, 0, sizeof(tls_conn_t));
    conn->socket_fd = -1;

    /* Save hostname for SNI */
    strncpy(conn->host, host, sizeof(conn->host) - 1);
    conn->host[sizeof(conn->host) - 1] = '\0';

    /* Resolve hostname */
    cli_spinner_tick();
    he = gethostbyname(host);
    if (he == NULL) {
        snprintf(error_msg, sizeof(error_msg), "Failed to resolve host: %s", host);
        free(conn);
        return NULL;
    }

    /* Create socket */
    conn->socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (conn->socket_fd < 0) {
        snprintf(error_msg, sizeof(error_msg), "Socket creation failed: %s", strerror(errno));
        free(conn);
        return NULL;
    }

    /* Set non-blocking for connect with spinner */
    flags = fcntl(conn->socket_fd, F_GETFL, 0);
    fcntl(conn->socket_fd, F_SETFL, flags | O_NONBLOCK);

    /* Connect to server (non-blocking) */
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons((unsigned short)port);
    memcpy(&server_addr.sin_addr, he->h_addr_list[0], (size_t)he->h_length);

    connect_ret = connect(conn->socket_fd, (struct sockaddr *)&server_addr, sizeof(server_addr));
    if (connect_ret < 0 && errno != EINPROGRESS) {
        snprintf(error_msg, sizeof(error_msg), "Connection failed: %s", strerror(errno));
        close(conn->socket_fd);
        free(conn);
        return NULL;
    }

    /* Wait for connection to complete with spinner ticks */
    if (connect_ret < 0) {
        /* EINPROGRESS - poll with select */
        fd_set writefds;
        struct timeval tv;
        int ret;
        int elapsed;
        socklen_t errlen;

        for (elapsed = 0; elapsed < 30000; elapsed += 100) {
            FD_ZERO(&writefds);
            FD_SET(conn->socket_fd, &writefds);
            tv.tv_sec = 0;
            tv.tv_usec = 100000;  /* 100ms */

            ret = select(conn->socket_fd + 1, NULL, &writefds, NULL, &tv);
            if (ret < 0) {
                if (errno == EINTR) {
                    cli_spinner_tick();
                    continue;
                }
                snprintf(error_msg, sizeof(error_msg), "Connect select failed: %s", strerror(errno));
                close(conn->socket_fd);
                free(conn);
                return NULL;
            }
            if (ret == 0) {
                cli_spinner_tick();
                continue;
            }

            /* Check for connect error */
            err = 0;
            errlen = sizeof(err);
            getsockopt(conn->socket_fd, SOL_SOCKET, SO_ERROR, &err, &errlen);
            if (err != 0) {
                snprintf(error_msg, sizeof(error_msg), "Connection failed: %s", strerror(err));
                close(conn->socket_fd);
                free(conn);
                return NULL;
            }
            break;  /* Connected */
        }

        if (elapsed >= 30000) {
            snprintf(error_msg, sizeof(error_msg), "Connection timed out (30s)");
            close(conn->socket_fd);
            free(conn);
            return NULL;
        }
    }

    /* Restore blocking mode for BearSSL I/O */
    fcntl(conn->socket_fd, F_SETFL, flags);

    /* Initialize X.509 certificate validator */
    br_x509_minimal_init(&conn->xc, &br_sha256_vtable,
                         certs_get_trust_anchors(), certs_get_trust_anchor_count());

    /* Initialize SSL client context */
    br_ssl_client_init_full(&conn->sc, &conn->xc,
                            certs_get_trust_anchors(), certs_get_trust_anchor_count());

    /* Set I/O buffer */
    br_ssl_engine_set_buffer(&conn->sc.eng, conn->iobuf, sizeof(conn->iobuf), 1);

    /* Reset client context with server name (SNI) */
    if (br_ssl_client_reset(&conn->sc, host, 0) == 0) {
        snprintf(error_msg, sizeof(error_msg), "SSL client reset failed");
        close(conn->socket_fd);
        free(conn);
        return NULL;
    }

    /* Initialize I/O wrapper */
    br_sslio_init(&conn->ioc, &conn->sc.eng, sock_read, &conn->socket_fd,
                  sock_write, &conn->socket_fd);

    /* Perform TLS handshake by attempting a flush */
    br_sslio_flush(&conn->ioc);

    /* Check for handshake errors */
    state = br_ssl_engine_current_state(&conn->sc.eng);
    if (state == BR_SSL_CLOSED) {
        err = br_ssl_engine_last_error(&conn->sc.eng);
        snprintf(error_msg, sizeof(error_msg), "TLS handshake failed: error %d", err);
        close(conn->socket_fd);
        free(conn);
        return NULL;
    }

    conn->connected = 1;
    return conn;
}

void tls_close(tls_conn_t *conn)
{
    if (conn == NULL) {
        return;
    }

    /* Only attempt SSL close if connection was fully established */
    if (conn->connected) {
        /* Check if engine is in a valid state before closing */
        unsigned state = br_ssl_engine_current_state(&conn->sc.eng);
        if (state != BR_SSL_CLOSED) {
            br_sslio_close(&conn->ioc);
        }
    }

    if (conn->socket_fd >= 0) {
        close(conn->socket_fd);
        conn->socket_fd = -1;
    }

    free(conn);
}

int tls_write(tls_conn_t *conn, const void *data, size_t len)
{
    int ret;

    if (conn == NULL || !conn->connected) {
        return COSX_ERR_TLS;
    }

    ret = br_sslio_write_all(&conn->ioc, data, len);
    if (ret < 0) {
        return COSX_ERR_TLS;
    }

    /* Flush to ensure data is sent */
    ret = br_sslio_flush(&conn->ioc);
    if (ret < 0) {
        return COSX_ERR_TLS;
    }

    return (int)len;
}

int tls_read(tls_conn_t *conn, void *buf, size_t len)
{
    int ret;

    if (conn == NULL || !conn->connected) {
        return COSX_ERR_TLS;
    }

    ret = br_sslio_read(&conn->ioc, buf, len);
    if (ret < 0) {
        int err = br_ssl_engine_last_error(&conn->sc.eng);
        if (err == BR_ERR_OK) {
            return 0;  /* EOF */
        }
        return COSX_ERR_TLS;
    }

    return ret;
}

int tls_read_line(tls_conn_t *conn, char *buf, size_t buf_size)
{
    size_t pos;
    int ret;
    char c;

    if (conn == NULL || !conn->connected) {
        return COSX_ERR_TLS;
    }

    pos = 0;
    while (pos < buf_size - 1) {
        ret = br_sslio_read(&conn->ioc, &c, 1);
        if (ret < 0) {
            int err = br_ssl_engine_last_error(&conn->sc.eng);
            if (err == BR_ERR_OK && pos > 0) {
                break;  /* EOF with data */
            }
            return COSX_ERR_TLS;
        }
        if (ret == 0) {
            break;  /* EOF */
        }

        if (c == '\n') {
            break;
        }
        buf[pos++] = c;
    }

    /* Remove trailing \r if present */
    if (pos > 0 && buf[pos - 1] == '\r') {
        pos--;
    }

    buf[pos] = '\0';
    return (int)pos;
}

const char *tls_error_string(int error_code)
{
    switch (error_code) {
        case COSX_OK:
            return "Success";
        case COSX_ERR_TLS:
            return error_msg[0] ? error_msg : "TLS error";
        default:
            return "Unknown error";
    }
}
