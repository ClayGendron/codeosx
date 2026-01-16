/*
 * util.h - Utility functions for CodeOSX
 *
 * Common utility functions used throughout the codebase.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>

/*
 * Safe string copy with null termination
 *
 * @param dest Destination buffer
 * @param src Source string
 * @param size Size of destination buffer
 * @return dest pointer
 */
char* util_strncpy_safe(char *dest, const char *src, size_t size);

/*
 * Check if a path is absolute
 *
 * @param path Path to check
 * @return 1 if absolute, 0 if relative
 */
int util_is_absolute_path(const char *path);

/*
 * Create directory if it doesn't exist
 *
 * @param path Directory path to create
 * @return 0 on success, -1 on error
 */
int util_mkdir_p(const char *path);

#endif /* UTIL_H */
