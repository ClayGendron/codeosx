/*
 * CodeOSX - Claude CLI for Mac OS X
 * config.h - Compile-time configuration
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#ifndef CODEOSX_CONFIG_H
#define CODEOSX_CONFIG_H

/* Version */
#define CODEOSX_VERSION "0.1.0"
#define CODEOSX_VERSION_MAJOR 0
#define CODEOSX_VERSION_MINOR 1
#define CODEOSX_VERSION_PATCH 0

/* Banner */
#define CODEOSX_BANNER \
    "   ______          __     ____  ______  __\n" \
    "  / ____/___  ____/ /__  / __ \\/ ___/ |/ /\n" \
    " / /   / __ \\/ __  / _ \\/ / / /\\__ \\|   /\n" \
    "/ /___/ /_/ / /_/ /  __/ /_/ /___/ /   |\n" \
    "\\____/\\____/\\__,_/\\___/\\____//____/_/|_|\n"

/* Feature detection for Mac OS X versions */
#if defined(__APPLE__)
    #include <AvailabilityMacros.h>

    #if defined(MAC_OS_X_VERSION_MIN_REQUIRED)
        #if MAC_OS_X_VERSION_MIN_REQUIRED >= 1050
            #define HAVE_READLINE 1
        #endif

        #if MAC_OS_X_VERSION_MIN_REQUIRED >= 1040
            #define HAVE_KQUEUE 1
        #endif
    #else
        /* Modern macOS - assume all features available */
        #define HAVE_READLINE 1
        #define HAVE_KQUEUE 1
    #endif
#endif

/* Buffer sizes */
#define HTTP_SEND_BUF_SIZE    8192
#define HTTP_RECV_BUF_SIZE    65536
#define JSON_BUF_SIZE         32768
#define LINE_BUF_SIZE         1024
#define HISTORY_SIZE          100
#define MAX_TOOLS             32
#define MAX_MESSAGES          100

/* Timeouts (seconds) */
#define CONNECT_TIMEOUT_SEC   30
#define READ_TIMEOUT_SEC      120
#define SHELL_TIMEOUT_SEC     30

/* API defaults */
#define DEFAULT_API_HOST      "api.anthropic.com"
#define DEFAULT_API_PORT      443
#define DEFAULT_API_VERSION   "2023-06-01"
#define DEFAULT_MODEL         "claude-sonnet-4-5"
#define DEFAULT_MAX_TOKENS    4096
#define DEFAULT_MAX_ITERATIONS 20

/* Error codes */
#define COSX_OK              0
#define COSX_ERR_SOCKET      -1
#define COSX_ERR_TLS         -2
#define COSX_ERR_HTTP        -3
#define COSX_ERR_JSON        -4
#define COSX_ERR_API         -5
#define COSX_ERR_TIMEOUT     -6
#define COSX_ERR_CERT        -7
#define COSX_ERR_MEMORY      -8
#define COSX_ERR_IO          -9
#define COSX_ERR_ARGS        -10

/* C89 compatibility macros */
#ifndef NULL
    #define NULL ((void *)0)
#endif

/* Inline macro for C89 */
#ifndef INLINE
    #if defined(__GNUC__)
        #define INLINE __inline__
    #else
        #define INLINE
    #endif
#endif

/* Boolean type for C89 */
#ifndef BOOL_DEFINED
    #define BOOL_DEFINED
    typedef int bool_t;
    #define TRUE  1
    #define FALSE 0
#endif

/* Size type for older systems */
#ifndef SIZE_T_DEFINED
    #if defined(__SIZE_TYPE__)
        typedef __SIZE_TYPE__ size_t;
    #endif
#endif

#endif /* CODEOSX_CONFIG_H */
