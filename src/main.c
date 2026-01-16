/*
 * main.c - Entry point for CodeOSX
 *
 * A Claude CLI implementation for Mac OS X 10.0+
 * Built with pure C89 for maximum compatibility
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "util.h"
#include "cli.h"
#include "http_client.h"

#define CODEOSX_VERSION "0.1.0-alpha"
#define BUILD_DATE __DATE__

/*
 * Print version information
 */
void print_version(void) {
    printf("CodeOSX version %s (build date: %s)\n", CODEOSX_VERSION, BUILD_DATE);
    printf("A Claude CLI for Mac OS X 10.0+\n");
    printf("Built with C89 for maximum compatibility\n");
}

/*
 * Print usage information
 */
void print_usage(const char *program_name) {
    printf("Usage: %s [options]\n", program_name);
    printf("\n");
    printf("Options:\n");
    printf("  --version           Show version information\n");
    printf("  --help              Show this help message\n");
    printf("  --test-connection   Test API connection (future)\n");
    printf("\n");
}

/*
 * Main entry point
 */
int main(int argc, char *argv[]) {
    int i;
    config_t config;

    /* Parse command line arguments */
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--version") == 0 || strcmp(argv[i], "-v") == 0) {
            print_version();
            return 0;
        }
        else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
        else {
            fprintf(stderr, "Error: Unknown option: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }

    /* Load configuration */
    if (config_load(&config) != 0) {
        fprintf(stderr, "Error: Failed to load configuration\n");
        return 1;
    }

    /* Initialize HTTP client */
    if (http_client_init(&config) != 0) {
        fprintf(stderr, "Error: Failed to initialize HTTP client\n");
        return 1;
    }

    /* Run interactive CLI */
    print_version();
    printf("\n");
    cli_run_interactive(&config);

    /* Cleanup */
    http_client_cleanup();

    return 0;
}
