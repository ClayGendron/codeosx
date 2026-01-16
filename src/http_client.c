/*
 * http_client.c - HTTP client with BearSSL TLS support
 *
 * Provides HTTPS POST functionality for Claude API communication
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "http_client.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <arpa/inet.h>
#include "bearssl.h"

/* Static configuration */
static config_t client_config;
static char error_msg[512] = {0};

/* BearSSL trust anchors (simplified for development) */
static const br_x509_trust_anchor TAs[] = {
    /* We'll use system-provided certificates for now */
};

/*
 * Set error message
 */
static void set_error(const char *msg) {
    strncpy(error_msg, msg, sizeof(error_msg) - 1);
    error_msg[sizeof(error_msg) - 1] = '\0';
}

/*
 * Get last error message
 */
const char* http_get_error(void) {
    return error_msg;
}

/*
 * Initialize HTTP client with configuration
 */
int http_client_init(const config_t *config) {
    if (!config) {
        set_error("NULL configuration");
        return -1;
    }

    memcpy(&client_config, config, sizeof(config_t));
    return 0;
}

/*
 * Clean up HTTP client resources
 */
void http_client_cleanup(void) {
    /* Nothing to clean up for now */
}

/*
 * Connect to host and port
 *
 * @param host Hostname to connect to
 * @param port Port number
 * @return Socket file descriptor, or -1 on error
 */
static int connect_to_host(const char *host, int port) {
    struct hostent *server;
    struct sockaddr_in serv_addr;
    int sockfd;

    /* Create socket */
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        set_error("Cannot create socket");
        return -1;
    }

    /* Get server address */
    server = gethostbyname(host);
    if (server == NULL) {
        set_error("Cannot resolve hostname");
        close(sockfd);
        return -1;
    }

    /* Set up server address structure */
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    memcpy(&serv_addr.sin_addr.s_addr, server->h_addr, server->h_length);
    serv_addr.sin_port = htons(port);

    /* Connect */
    if (connect(sockfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        set_error("Cannot connect to server");
        close(sockfd);
        return -1;
    }

    return sockfd;
}

/*
 * Read from socket
 */
static int sock_read(void *ctx, unsigned char *buf, size_t len) {
    int fd;
    ssize_t rlen;

    fd = *(int*)ctx;
    rlen = read(fd, buf, len);
    if (rlen < 0) {
        return -1;
    }
    return (int)rlen;
}

/*
 * Write to socket
 */
static int sock_write(void *ctx, const unsigned char *buf, size_t len) {
    int fd;
    ssize_t wlen;

    fd = *(int*)ctx;
    wlen = write(fd, buf, len);
    if (wlen < 0) {
        return -1;
    }
    return (int)wlen;
}

/*
 * Parse HTTP response and extract body
 *
 * @param response Full HTTP response
 * @param response_len Length of response
 * @param body_out Output: pointer to body (points into response)
 * @param body_len_out Output: length of body
 * @return 0 on success, -1 on error
 */
static int parse_http_response(const char *response, size_t response_len,
                               const char **body_out, size_t *body_len_out) {
    const char *header_end;
    const char *status_line;
    int status_code;

    /* Find end of headers (\\r\\n\\r\\n) */
    header_end = strstr(response, "\r\n\r\n");
    if (!header_end) {
        set_error("Invalid HTTP response: no header delimiter");
        return -1;
    }

    /* Parse status line */
    status_line = response;
    if (sscanf(status_line, "HTTP/%*d.%*d %d", &status_code) != 1) {
        set_error("Invalid HTTP response: cannot parse status line");
        return -1;
    }

    /* Check status code */
    if (status_code != 200) {
        snprintf(error_msg, sizeof(error_msg),
                "HTTP error: status code %d", status_code);
        return -1;
    }

    /* Body starts after header delimiter */
    *body_out = header_end + 4;
    *body_len_out = response_len - (size_t)(*body_out - response);

    return 0;
}

/*
 * POST JSON to specified path and get response
 */
int http_post_json(const char *path, const char *json_body,
                   char **response_body, size_t *response_len) {
    int sockfd;
    br_ssl_client_context sc;
    br_sslio_context ioc;
    br_x509_minimal_context xc;
    unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
    char request[8192];
    char response[65536];
    int request_len;
    size_t n;
    size_t total;
    const char *body;
    size_t body_len;

    /* Validate inputs */
    if (!path || !json_body || !response_body || !response_len) {
        set_error("NULL parameter");
        return -1;
    }

    /* Connect to server */
    sockfd = connect_to_host(client_config.api_host, client_config.api_port);
    if (sockfd < 0) {
        return -1;
    }

    /* Initialize BearSSL */
    br_ssl_client_init_full(&sc, &xc, TAs, 0);
    br_ssl_engine_set_buffer(&sc.eng, iobuf, sizeof(iobuf), 1);
    br_ssl_client_reset(&sc, client_config.api_host, 0);

    /* Initialize SSL I/O */
    br_sslio_init(&ioc, &sc.eng, sock_read, &sockfd, sock_write, &sockfd);

    /* Build HTTP request */
    request_len = snprintf(request, sizeof(request),
        "POST %s HTTP/1.1\r\n"
        "Host: %s\r\n"
        "Content-Type: application/json\r\n"
        "x-api-key: %s\r\n"
        "anthropic-version: 2023-06-01\r\n"
        "Content-Length: %lu\r\n"
        "\r\n"
        "%s",
        path, client_config.api_host, client_config.api_key,
        (unsigned long)strlen(json_body), json_body);

    if (request_len < 0 || request_len >= (int)sizeof(request)) {
        set_error("Request too large");
        close(sockfd);
        return -1;
    }

    /* Send request */
    if (br_sslio_write_all(&ioc, request, request_len) < 0) {
        set_error("Failed to send request");
        close(sockfd);
        return -1;
    }

    if (br_sslio_flush(&ioc) < 0) {
        set_error("Failed to flush request");
        close(sockfd);
        return -1;
    }

    /* Read response */
    total = 0;
    while (total < sizeof(response) - 1) {
        n = br_sslio_read(&ioc, (unsigned char*)(response + total),
                         sizeof(response) - total - 1);
        if (n <= 0) {
            break;
        }
        total += n;
    }
    response[total] = '\0';

    /* Close connection */
    br_sslio_close(&ioc);
    close(sockfd);

    if (total == 0) {
        set_error("Empty response from server");
        return -1;
    }

    /* Parse response */
    if (parse_http_response(response, total, &body, &body_len) < 0) {
        return -1;
    }

    /* Allocate and copy response body */
    *response_body = (char*)malloc(body_len + 1);
    if (!*response_body) {
        set_error("Out of memory");
        return -1;
    }

    memcpy(*response_body, body, body_len);
    (*response_body)[body_len] = '\0';
    *response_len = body_len;

    return 0;
}
