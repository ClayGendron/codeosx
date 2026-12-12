/*
 * fuzz_utf8.c - tool_utf8_sanitize() in src/tools/registry.c
 *
 * Tool output (command output, file contents) is cleaned to valid UTF-8
 * before it goes into a JSON request. The sanitizer has a word-at-a-time
 * fast path that depends on alignment, so the input is run at every
 * offset within a word.
 * Oracle: the result equals a plain byte-by-byte reference, is valid UTF-8
 * (no overlongs, surrogates or code points above U+10FFFF) and has no NUL.
 */

#include "fuzz.h"
#include "tools/registry.h"

#include <stdlib.h>
#include <string.h>

/* Length of the valid UTF-8 sequence at p (1..4), or 0 if invalid. */
static size_t valid_at(const unsigned char *p, size_t left)
{
    unsigned long cp;
    size_t need;
    size_t k;

    if (p[0] < 0x80) return p[0] != 0;
    if (p[0] >= 0xC2 && p[0] <= 0xDF) { need = 1; cp = p[0] & 0x1F; }
    else if (p[0] >= 0xE0 && p[0] <= 0xEF) { need = 2; cp = p[0] & 0x0F; }
    else if (p[0] >= 0xF0 && p[0] <= 0xF4) { need = 3; cp = p[0] & 0x07; }
    else return 0;
    if (need >= left) return 0;
    for (k = 1; k <= need; k++) {
        if ((p[k] & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (p[k] & 0x3F);
    }
    if (need == 2 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) return 0;
    if (need == 3 && (cp < 0x10000 || cp > 0x10FFFF)) return 0;
    return need + 1;
}

static void reference(unsigned char *p, size_t len)
{
    size_t i = 0;
    size_t n;

    while (i < len) {
        n = valid_at(p + i, len - i);
        if (n == 0) {
            p[i++] = '?';
        } else {
            i += n;
        }
    }
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    return 0;
}

int LLVMFuzzerTestOneInput(const unsigned char *data, size_t size)
{
    unsigned char *ref;
    unsigned char *buf;
    size_t align;
    size_t i;
    size_t n;

    ref = fuzz_dup(data, size);
    reference(ref, size);
    for (i = 0; i < size; i += n) {
        n = valid_at(ref + i, size - i);
        FUZZ_ASSERT(n > 0);                 /* the reference output is clean */
    }

    for (align = 0; align < sizeof(unsigned long); align++) {
        buf = (unsigned char *)malloc(size + align + 1);
        FUZZ_ASSERT(buf != NULL);
        if (size) memcpy(buf + align, data, size);
        buf[align + size] = 0xC3;           /* a lead byte just past the end */
        tool_utf8_sanitize((char *)buf + align, size);
        if (size && memcmp(buf + align, ref, size) != 0) {
            for (i = 0; buf[align + i] == ref[i]; i++) {
            }
            fuzz_fail("utf8: alignment %lu differs from the reference at byte %lu "
                      "(0x%02x vs 0x%02x)", (unsigned long)align, (unsigned long)i,
                      buf[align + i], ref[i]);
        }
        FUZZ_ASSERT(buf[align + size] == 0xC3);     /* nothing written past len */
        free(buf);
    }
    free(ref);
    return 0;
}
