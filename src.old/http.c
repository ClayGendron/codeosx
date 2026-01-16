/*
 * CodeOSX - Claude CLI for Mac OS X
 * http.c - HTTP/1.1 client with chunked transfer encoding
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#include "http.h"
#include "tls.h"
#include "cli.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Static buffers */
static char send_buf[HTTP_SEND_BUF_SIZE];
static char recv_buf[HTTP_RECV_BUF_SIZE];
static char error_msg[256];

/*
 * Parse HTTP status line: "HTTP/1.1 200 OK"
 */
static int parse_status_line(const char *line, int *status_code)
{
    if (strncmp(line, "HTTP/", 5) != 0) {
        return COSX_ERR_HTTP;
    }

    /* Find status code after first space */
    line = strchr(line, ' ');
    if (line == NULL) {
        return COSX_ERR_HTTP;
    }
    line++;

    *status_code = atoi(line);
    if (*status_code < 100 || *status_code > 599) {
        return COSX_ERR_HTTP;
    }

    return COSX_OK;
}

/*
 * Parse a header line
 */
static void parse_header(const char *line, http_response_t *response)
{
    const char *value;
    size_t name_len;

    /* Find colon separator */
    value = strchr(line, ':');
    if (value == NULL) {
        return;
    }

    name_len = (size_t)(value - line);
    value++;

    /* Skip whitespace after colon */
    while (*value == ' ' || *value == '\t') {
        value++;
    }

    /* Check for known headers (case-insensitive) */
    if (name_len == 12 && strncasecmp(line, "Content-Type", 12) == 0) {
        strncpy(response->content_type, value, sizeof(response->content_type) - 1);
        response->content_type[sizeof(response->content_type) - 1] = '\0';
    }
    else if (name_len == 17 && strncasecmp(line, "Transfer-Encoding", 17) == 0) {
        if (strncasecmp(value, "chunked", 7) == 0) {
            response->chunked = 1;
        }
    }
}

/*
 * Read chunked transfer encoding body
 */
static int read_chunked_body(tls_conn_t *conn, char **body, size_t *body_len)
{
    char line[32];
    size_t chunk_size;
    size_t total;
    size_t capacity;
    char *buf;
    char *new_buf;
    int ret;
    int i;

    total = 0;
    capacity = 4096;
    buf = (char *)malloc(capacity);
    if (buf == NULL) {
        return COSX_ERR_MEMORY;
    }

    for (;;) {
        /* Update spinner while reading */
        cli_spinner_tick();

        /* Read chunk size line */
        ret = tls_read_line(conn, line, sizeof(line));
        if (ret < 0) {
            free(buf);
            return ret;
        }

        /* Parse hex chunk size */
        chunk_size = 0;
        for (i = 0; line[i] != '\0' && isxdigit((unsigned char)line[i]); i++) {
            chunk_size *= 16;
            if (line[i] >= '0' && line[i] <= '9') {
                chunk_size += (size_t)(line[i] - '0');
            } else if (line[i] >= 'a' && line[i] <= 'f') {
                chunk_size += (size_t)(line[i] - 'a' + 10);
            } else if (line[i] >= 'A' && line[i] <= 'F') {
                chunk_size += (size_t)(line[i] - 'A' + 10);
            }
        }

        if (chunk_size == 0) {
            /* Final chunk - read trailing CRLF */
            tls_read_line(conn, line, sizeof(line));
            break;
        }

        /* Grow buffer if needed */
        if (total + chunk_size + 1 > capacity) {
            capacity = (total + chunk_size + 1) * 2;
            new_buf = (char *)realloc(buf, capacity);
            if (new_buf == NULL) {
                free(buf);
                return COSX_ERR_MEMORY;
            }
            buf = new_buf;
        }

        /* Read chunk data */
        ret = tls_read(conn, buf + total, chunk_size);
        if (ret < 0) {
            free(buf);
            return ret;
        }
        total += chunk_size;

        /* Read trailing CRLF after chunk data */
        tls_read_line(conn, line, sizeof(line));
    }

    buf[total] = '\0';
    *body = buf;
    *body_len = total;

    return COSX_OK;
}

/*
 * Read Content-Length body
 */
static int read_content_length_body(tls_conn_t *conn, size_t content_length,
                                    char **body, size_t *body_len)
{
    char *buf;
    size_t total;
    int ret;

    buf = (char *)malloc(content_length + 1);
    if (buf == NULL) {
        return COSX_ERR_MEMORY;
    }

    total = 0;
    while (total < content_length) {
        /* Update spinner while reading */
        cli_spinner_tick();

        ret = tls_read(conn, buf + total, content_length - total);
        if (ret <= 0) {
            break;
        }
        total += (size_t)ret;
    }

    buf[total] = '\0';
    *body = buf;
    *body_len = total;

    return COSX_OK;
}

int http_post(const char *host, int port, const char *path,
              const char *headers, const char *body, size_t body_len,
              http_response_t *response)
{
    tls_conn_t *conn;
    int ret;
    int len;
    char line[1024];
    size_t content_length;
    int in_headers;

    /* Initialize response */
    memset(response, 0, sizeof(http_response_t));

    /* Connect to server */
    conn = tls_connect(host, port);
    if (conn == NULL) {
        snprintf(error_msg, sizeof(error_msg), "TLS connection failed: %s",
                 tls_error_string(COSX_ERR_TLS));
        return COSX_ERR_TLS;
    }

    /* Build request */
    len = snprintf(send_buf, sizeof(send_buf),
                   "POST %s HTTP/1.1\r\n"
                   "Host: %s\r\n"
                   "Content-Length: %zu\r\n"
                   "Connection: close\r\n"
                   "%s"
                   "\r\n",
                   path, host, body_len,
                   headers ? headers : "");

    if (len < 0 || (size_t)len >= sizeof(send_buf)) {
        tls_close(conn);
        snprintf(error_msg, sizeof(error_msg), "Request too large");
        return COSX_ERR_HTTP;
    }

    /* Send request headers */
    ret = tls_write(conn, send_buf, (size_t)len);
    if (ret < 0) {
        tls_close(conn);
        snprintf(error_msg, sizeof(error_msg), "Failed to send request");
        return COSX_ERR_TLS;
    }

    /* Send request body */
    if (body != NULL && body_len > 0) {
        ret = tls_write(conn, body, body_len);
        if (ret < 0) {
            tls_close(conn);
            snprintf(error_msg, sizeof(error_msg), "Failed to send body");
            return COSX_ERR_TLS;
        }
    }

    /* Read status line */
    ret = tls_read_line(conn, line, sizeof(line));
    if (ret < 0) {
        tls_close(conn);
        snprintf(error_msg, sizeof(error_msg), "Failed to read response");
        return COSX_ERR_HTTP;
    }

    ret = parse_status_line(line, &response->status_code);
    if (ret != COSX_OK) {
        tls_close(conn);
        snprintf(error_msg, sizeof(error_msg), "Invalid HTTP response");
        return ret;
    }

    /* Read headers */
    content_length = 0;
    in_headers = 1;
    while (in_headers) {
        /* Update spinner while reading headers */
        cli_spinner_tick();

        ret = tls_read_line(conn, line, sizeof(line));
        if (ret < 0) {
            tls_close(conn);
            return COSX_ERR_HTTP;
        }

        if (line[0] == '\0') {
            /* Empty line = end of headers */
            in_headers = 0;
        } else {
            parse_header(line, response);

            /* Check for Content-Length */
            if (strncasecmp(line, "Content-Length:", 15) == 0) {
                content_length = (size_t)atol(line + 15);
            }
        }
    }

    /* Read body */
    if (response->chunked) {
        ret = read_chunked_body(conn, &response->body, &response->body_len);
    } else if (content_length > 0) {
        ret = read_content_length_body(conn, content_length,
                                       &response->body, &response->body_len);
    } else {
        /* No body */
        response->body = NULL;
        response->body_len = 0;
        ret = COSX_OK;
    }

    tls_close(conn);
    return ret;
}

void http_response_free(http_response_t *response)
{
    if (response != NULL && response->body != NULL) {
        free(response->body);
        response->body = NULL;
        response->body_len = 0;
    }
}

const char *http_error_string(void)
{
    return error_msg;
}
