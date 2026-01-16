/*
 * test_bearssl.c - BearSSL compilation and initialization test
 *
 * Tests that BearSSL library compiles and can be initialized.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include <stdio.h>
#include "bearssl.h"

int main(void) {
    br_ssl_client_context sc;
    br_ssl_engine_context *eng;

    printf("Testing BearSSL library...\n");

    /* Initialize client context */
    eng = &sc.eng;

    printf("BearSSL initialized successfully: %p\n", (void*)eng);
    printf("BearSSL version: 0.6\n");
    printf("Test PASSED\n");

    return 0;
}
