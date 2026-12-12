/*
 * fuzz_json.c - src/cJSON.c: parse and print round trip
 *
 * The input is parsed from an exact-size buffer with no NUL after it
 * (cJSON_ParseWithLength, as msgstream.c does), then printed, re-parsed
 * and printed again.
 * Oracle: anything cJSON accepts prints, the print parses back, printing
 * is idempotent (print(parse(print(x))) == print(x), formatted and not),
 * and a deep duplicate prints the same. (cJSON_Compare is not used as an
 * oracle: with duplicate keys it compares against the first one.)
 */

#include "fuzz.h"
#include "cJSON.h"

#include <stdlib.h>
#include <string.h>

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    return 0;
}

int LLVMFuzzerTestOneInput(const unsigned char *data, size_t size)
{
    cJSON *a;
    cJSON *b;
    cJSON *dup;
    char *p1;
    char *p2;
    char *f1;
    char *f2;
    char *z;

    a = cJSON_ParseWithLength((const char *)data, size);

    /*
     * The NUL-terminated entry point (api.c, agent.c) agrees. Known quirk:
     * cJSON skips a UTF-8 BOM only when 5 bytes are available, so a BOM plus
     * one byte parses with the NUL and fails without it.
     */
    z = fuzz_dupz(data, size);
    b = cJSON_Parse(z);
    if (memchr(data, '\0', size) == NULL
        && !(size < 5 && size >= 3 && memcmp(data, "\357\273\277", 3) == 0)) {
        FUZZ_ASSERT((a == NULL) == (b == NULL));
    }
    cJSON_Delete(b);
    free(z);

    if (a == NULL) {
        return 0;
    }
    p1 = cJSON_PrintUnformatted(a);
    f1 = cJSON_Print(a);
    FUZZ_ASSERT(p1 != NULL && f1 != NULL);

    b = cJSON_Parse(p1);
    if (b == NULL) fuzz_fail("json: printed output does not parse: %.200s", p1);
    p2 = cJSON_PrintUnformatted(b);
    f2 = cJSON_Print(b);
    FUZZ_ASSERT(p2 != NULL && f2 != NULL);
    if (strcmp(p1, p2) != 0) fuzz_fail("json: print not idempotent:\n%.300s\n%.300s", p1, p2);
    if (strcmp(f1, f2) != 0) fuzz_fail("json: formatted print not idempotent");

    dup = cJSON_Duplicate(a, 1);
    FUZZ_ASSERT(dup != NULL);
    z = cJSON_PrintUnformatted(dup);
    FUZZ_ASSERT(z != NULL);
    if (strcmp(z, p1) != 0) fuzz_fail("json: duplicate prints differently");
    (void)cJSON_Compare(a, dup, 1);     /* exercised, not checked (see above) */
    cJSON_free(z);
    cJSON_Delete(dup);

    /*
     * cJSON_Minify is not covered: CodeOSX does not use it, and it mistakes
     * the quote in "\\" for an escaped one (the string runs on).
     */

    cJSON_free(p1);
    cJSON_free(p2);
    cJSON_free(f1);
    cJSON_free(f2);
    cJSON_Delete(a);
    cJSON_Delete(b);
    return 0;
}
