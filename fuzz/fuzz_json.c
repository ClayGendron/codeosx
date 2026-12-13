/*
 * fuzz_json.c - src/cJSON.c: parse and print round trip
 *
 * The input is parsed from an exact-size buffer with no NUL after it
 * (cJSON_ParseWithLength, as msgstream.c does), then printed, re-parsed
 * and printed again.
 * Oracle: anything cJSON accepts prints, the print parses back, and
 * printing is idempotent (print(parse(print(x))) == print(x)). CodeOSX's
 * cJSON prints unformatted only; it has no Duplicate, Compare or Minify.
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
    char *p1;
    char *p2;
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
    FUZZ_ASSERT(p1 != NULL);

    b = cJSON_Parse(p1);
    if (b == NULL) fuzz_fail("json: printed output does not parse: %.200s", p1);
    p2 = cJSON_PrintUnformatted(b);
    FUZZ_ASSERT(p2 != NULL);
    if (strcmp(p1, p2) != 0) fuzz_fail("json: print not idempotent:\n%.300s\n%.300s", p1, p2);

    free(p1);
    free(p2);
    cJSON_Delete(a);
    cJSON_Delete(b);
    return 0;
}
