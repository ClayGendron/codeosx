/*
 * ui_caps.c - Terminal capability detection for CodeOSX UI library
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_caps.h"
#include <stdlib.h>
#include <string.h>

int ui_caps_is_dumb(void)
{
    const char *term = getenv("TERM");
    return term == NULL || term[0] == '\0' || strcmp(term, "dumb") == 0;
}
