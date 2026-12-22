/*
 * fuzz_markdown.c - Model text on its way to the terminal
 *
 * Covers md_print(), the streaming renderer (md_stream_*),
 * the syntax highlighter behind fenced code (syntax.c) and term_safe().
 * The input is the model's text; stdout is captured in a temporary file.
 *
 * Built twice:
 *   fuzz_markdown       colour terminal: term_color() is made to
 *                       answer 1 by showing it a pty on fd 1 once at start
 *                       (it caches the answer), so the Markdown renderer runs;
 *   fuzz_markdown_plain no colour (-DFUZZ_MD_PLAIN): the escaping printers.
 *
 * Oracles (CONTRIBUTING.md: untrusted text goes through term_safe() or
 * the Markdown renderer, "which strip control characters"):
 *   - no C0 control byte except LF and TAB, no DEL and no C1 control
 *     (U+0080 to U+009F) reaches stdout;
 *   - ESC appears only as the renderer's own SGR sequences ESC [ 0-9; m
 *     (none at all without colour);
 *   - the streamed render (text cut at random points) prints exactly what
 *     md_print prints for the whole text, as markdown.h promises
 *     (FUZZ_MD_NO_DIFF=1 skips this; FUZZ_MD_DUMP=prefix saves both renders
 *     when they differ).
 */

#if defined(__linux__)
#define _GNU_SOURCE
#endif

#include "fuzz.h"
#include "markdown.h"
#include "term.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_rd = -1;           /* read side of the capture file */
static int g_color;

static void capture_reset(void)
{
    fflush(stdout);
    if (fseek(stdout, 0L, SEEK_SET) != 0 || ftruncate(1, 0) != 0) {
        fuzz_fail("markdown: cannot reset the capture file");
    }
}

static void capture_take(fuzz_buf_t *out)
{
    char tmp[4096];
    off_t off = 0;
    ssize_t n;

    fflush(stdout);
    fuzz_buf_init(out);
    for (;;) {
        n = pread(g_rd, tmp, sizeof(tmp), off);
        if (n <= 0) break;
        fuzz_buf_add(out, tmp, (size_t)n);
        off += n;
    }
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    const char *dir;
    char buf[1024];
    int fd;

    (void)argc;
    (void)argv;
    putenv("TERM=xterm");
    putenv("NO_COLOR=");
#ifndef FUZZ_MD_PLAIN
    {
        int m = posix_openpt(O_RDWR | O_NOCTTY);
        int s = -1;
        int saved = dup(1);
        if (m >= 0 && grantpt(m) == 0 && unlockpt(m) == 0) {
            s = open(ptsname(m), O_RDWR | O_NOCTTY);
        }
        if (s >= 0 && saved >= 0) {
            fflush(stdout);
            dup2(s, 1);
            g_color = term_color();      /* cached from here on */
            dup2(saved, 1);
        }
        if (s >= 0) close(s);
        if (m >= 0) close(m);
        if (saved >= 0) close(saved);
        if (!g_color) {
            fprintf(stderr, "fuzz_markdown: could not get a pty; colour output is "
                    "not covered (use fuzz_markdown_plain)\n");
        }
    }
#endif
    dir = getenv("TMPDIR");
    if (dir == NULL || *dir == '\0' || strlen(dir) > sizeof(buf) - 32) dir = "/tmp";
    sprintf(buf, "%s/codeosx-fuzz-md-XXXXXX", dir);
    fd = mkstemp(buf);
    if (fd < 0) fuzz_fail("markdown: mkstemp failed");
    g_rd = open(buf, O_RDONLY);
    unlink(buf);
    fflush(stdout);
    if (g_rd < 0 || dup2(fd, 1) < 0) fuzz_fail("markdown: cannot redirect stdout");
    close(fd);
#ifdef FUZZ_MD_PLAIN
    g_color = term_color();          /* stdout is a file now: 0 */
    FUZZ_ASSERT(!g_color);
#endif
    /* Fully buffered: one write per run instead of one per putchar. */
    setvbuf(stdout, NULL, _IOFBF, 1 << 16);
    return 0;
}

/* FUZZ_MD_DUMP=prefix: on a mismatch, write both renders to prefix.whole/.stream */
static void dump(const char *what, const fuzz_buf_t *o)
{
    const char *pre = getenv("FUZZ_MD_DUMP");
    char path[1024];
    FILE *f;

    if (pre == NULL || strlen(pre) > sizeof(path) - 16) return;
    sprintf(path, "%s.%s", pre, what);
    f = fopen(path, "wb");
    if (f == NULL) return;
    fwrite(o->data, 1, o->len, f);
    fclose(f);
}

static void check_terminal_safe(const fuzz_buf_t *o, int color, const char *what)
{
    size_t i;
    unsigned char c;

    for (i = 0; i < o->len; i++) {
        c = o->data[i];
        if (c == 0x1b) {
            if (!color) {
                fuzz_fail("%s: ESC at byte %lu without colour", what, (unsigned long)i);
            }
            if (i + 1 >= o->len || o->data[i + 1] != '[') {
                fuzz_fail("%s: ESC not followed by '[' at byte %lu", what, (unsigned long)i);
            }
            for (i += 2; i < o->len && ((o->data[i] >= '0' && o->data[i] <= '9')
                                        || o->data[i] == ';'); i++) {
            }
            if (i >= o->len || o->data[i] != 'm') {
                fuzz_fail("%s: escape sequence other than SGR near byte %lu",
                          what, (unsigned long)i);
            }
            continue;
        }
        if ((c < 0x20 && c != '\n' && c != '\t') || c == 0x7f) {
            fuzz_fail("%s: raw control byte 0x%02x reached the terminal at byte %lu",
                      what, (unsigned)c, (unsigned long)i);
        }
        if (c == 0xC2 && i + 1 < o->len && o->data[i + 1] >= 0x80 && o->data[i + 1] < 0xA0) {
            fuzz_fail("%s: C1 control U+%04x reached the terminal at byte %lu",
                      what, (unsigned)o->data[i + 1], (unsigned long)i);
        }
    }
}

int LLVMFuzzerTestOneInput(const unsigned char *data, size_t size)
{
    unsigned long h = fuzz_hash(data, size);
    fuzz_split_t sp;
    fuzz_buf_t whole;
    fuzz_buf_t streamed;
    fuzz_buf_t safe;
    char *text;
    char *piece;
    char env[32];
    size_t i;
    size_t j;
    size_t off;
    size_t n;
    size_t max;

    /* Terminal width: usually 80, sometimes tiny to stress wrapping. */
    sprintf(env, "COLUMNS=%lu", (h & 3) == 0 ? (h >> 4) % 12 + 1 : 80UL);
    putenv(env);

    /* The whole text with NULs removed (a C string cannot carry them). */
    text = (char *)malloc(size + 1);
    FUZZ_ASSERT(text != NULL);
    for (i = j = 0; i < size; i++) {
        if (data[i] != '\0') text[j++] = (char)data[i];
    }
    text[j] = '\0';

    capture_reset();
    md_print(text);
    capture_take(&whole);
    check_terminal_safe(&whole, g_color, "md_print");

    capture_reset();
    md_stream_begin();
    fuzz_split_init(&sp, FUZZ_SPLIT_BYTES + (int)((h >> 8) & 1), h);
    for (off = 0; off < size; off += n) {
        n = fuzz_split_next(&sp, size - off);
        if (n == 0) continue;
        piece = (char *)fuzz_dup(data + off, n);
        md_stream_feed(piece, n);
        free(piece);
    }
    md_stream_end();
    FUZZ_ASSERT(!md_stream_active());
    capture_take(&streamed);
    check_terminal_safe(&streamed, g_color, "md_stream");

    /* Without colour a NUL is shown as ^@ when streamed but ends the C string. */
    if ((g_color || memchr(data, '\0', size) == NULL)
        && getenv("FUZZ_MD_NO_DIFF") == NULL && !fuzz_buf_eq(&whole, &streamed)) {
        for (i = 0; i < whole.len && i < streamed.len
                    && whole.data[i] == streamed.data[i]; i++) {
        }
        dump("whole", &whole);
        dump("stream", &streamed);
        fuzz_fail("markdown: streamed output differs from the whole render at byte %lu "
                  "(%lu vs %lu bytes)", (unsigned long)i, (unsigned long)streamed.len,
                  (unsigned long)whole.len);
    }

    max = (h & 0x30) == 0 ? (size_t)(h >> 12) % 32 : 0;
    capture_reset();
    term_safe(text, max);
    capture_take(&safe);
    check_terminal_safe(&safe, 0, "term_safe");

    fuzz_buf_free(&whole);
    fuzz_buf_free(&streamed);
    fuzz_buf_free(&safe);
    free(text);
    return 0;
}
