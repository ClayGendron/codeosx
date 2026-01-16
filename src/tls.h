/*
 * CodeOSX - Claude CLI for Mac OS X
 * tls.h - TLS connection wrapper using BearSSL
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#ifndef CODEOSX_TLS_H
#define CODEOSX_TLS_H

#include "config.h"
#include <stddef.h>

/* Opaque TLS connection handle */
typedef struct tls_conn tls_conn_t;

/*
 * Initialize the TLS subsystem.
 * Must be called once before any other TLS functions.
 * Returns COSX_OK on success, error code on failure.
 */
int tls_init(void);

/*
 * Clean up the TLS subsystem.
 * Call when done with all TLS operations.
 */
void tls_cleanup(void);

/*
 * Create a new TLS connection to host:port.
 * Returns connection handle on success, NULL on failure.
 */
tls_conn_t *tls_connect(const char *host, int port);

/*
 * Close and free a TLS connection.
 */
void tls_close(tls_conn_t *conn);

/*
 * Write data over TLS connection.
 * Returns number of bytes written, or negative error code.
 */
int tls_write(tls_conn_t *conn, const void *data, size_t len);

/*
 * Read data from TLS connection.
 * Returns number of bytes read, 0 on EOF, or negative error code.
 */
int tls_read(tls_conn_t *conn, void *buf, size_t len);

/*
 * Read a line (until \n) from TLS connection.
 * Returns length of line (excluding null terminator), or negative error code.
 * Line is null-terminated in buf.
 */
int tls_read_line(tls_conn_t *conn, char *buf, size_t buf_size);

/*
 * Get last TLS error message.
 */
const char *tls_error_string(int error_code);

#endif /* CODEOSX_TLS_H */
