/*
 * util.c - Utility functions for CodeOSX
 *
 * Common utility functions used throughout the codebase.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "util.h"
#include <string.h>
#include <sys/stat.h>
#include <errno.h>

/*
 * Safe string copy with null termination
 */
char* util_strncpy_safe(char *dest, const char *src, size_t size) {
    if (size == 0) {
        return dest;
    }
    strncpy(dest, src, size - 1);
    dest[size - 1] = '\0';
    return dest;
}

/*
 * Check if a path is absolute
 */
int util_is_absolute_path(const char *path) {
    if (!path || path[0] == '\0') {
        return 0;
    }
    /* Unix absolute paths start with / */
    return path[0] == '/';
}

/*
 * Create directory if it doesn't exist
 */
int util_mkdir_p(const char *path) {
    struct stat st;

    /* Check if directory already exists */
    if (stat(path, &st) == 0) {
        if (S_ISDIR(st.st_mode)) {
            return 0;  /* Directory exists */
        }
        errno = ENOTDIR;
        return -1;  /* Path exists but is not a directory */
    }

    /* Create directory */
    if (mkdir(path, 0755) == 0) {
        return 0;
    }

    /* mkdir failed */
    return -1;
}
