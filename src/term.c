/*
 * term.c - The terminal: colour, width, echo, printing untrusted text
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "term.h"
#include "util.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <signal.h>
#include <sys/ioctl.h>

int term_is_dumb(void)
{
    const char *t = getenv("TERM");
    return t == NULL || t[0] == '\0' || strcmp(t, "dumb") == 0;
}

int term_color(void)
{
    static int cached = -1;
    if (cached < 0) {
        const char *nc = getenv("NO_COLOR");
        cached = isatty(1) && !term_is_dumb() && (nc == NULL || *nc == '\0');
    }
    return cached;
}

const char *term_c(const char *code)
{
    return term_color() ? code : "";
}

/* The locale's charset, POSIX order: LC_ALL, then LC_CTYPE, then LANG. */
int term_utf8(void)
{
    static const char *const vars[] = { "LC_ALL", "LC_CTYPE", "LANG" };
    const char *v = NULL;
    int i;

    if (term_is_dumb()) return 0;
    for (i = 0; i < 3 && (v == NULL || *v == '\0'); i++) v = getenv(vars[i]);
    if (v == NULL) return 0;
    for (; *v; v++) {           /* "UTF-8", "utf8", "UTF8", ... */
        if ((v[0] | 32) == 'u' && (v[1] | 32) == 't' && (v[2] | 32) == 'f'
            && (v[3] == '8' || (v[3] == '-' && v[4] == '8'))) {
            return 1;
        }
    }
    return 0;
}

unsigned long term_utf8_next(const char *str, size_t n, int *len)
{
    const unsigned char *s = (const unsigned char *)str;
    unsigned long cp = s[0];
    int need = cp < 0x80 ? 0 : cp < 0xC0 ? -1 : cp < 0xE0 ? 1 : cp < 0xF0 ? 2 : cp < 0xF8 ? 3 : -1;
    static const unsigned long MIN[] = { 0, 0x80, 0x800, 0x10000 };     /* less: overlong */
    int k;

    *len = 1;
    if (need < 0) return 0xFFFD;
    cp &= 0x7F >> need;
    for (k = 1; k <= need; k++) {
        if ((size_t)k >= n || (s[k] & 0xC0) != 0x80) {
            *len = k;
            return 0xFFFD;
        }
        cp = (cp << 6) | (s[k] & 0x3F);
    }
    if (cp < MIN[need] || cp > 0x10FFFF || (cp >= 0xD800 && cp < 0xE000)) return 0xFFFD;
    *len = need + 1;
    return cp;
}

/*
 * Code points from U+0300 on that do not take one column, as pairs of
 * LEB128 numbers: the gap since the last range, then (length - 1) * 2 + 1
 * if wide (East Asian wide, emoji shown as emoji), + 0 if zero width
 * (combining marks, joiners, selectors). Generated from range tables.
 */
static const unsigned char WIDTHS[] = {
    0x00, 0xde, 0x01, 0x93, 0x02, 0x0c, 0x87, 0x02, 0x58, 0x01, 0x10, 0x48,
    0x14, 0x30, 0x28, 0x10, 0x00, 0x65, 0x2e, 0x92, 0x14, 0xbf, 0x01, 0xd0,
    0x12, 0x9e, 0x01, 0xc0, 0x05, 0x7e, 0x8b, 0x04, 0x08, 0x1a, 0x08, 0x31,
    0x08, 0x6b, 0x5e, 0x9a, 0x04, 0x03, 0xcd, 0x01, 0x07, 0x03, 0x01, 0x02,
    0x01, 0x89, 0x04, 0x03, 0x15, 0x03, 0x32, 0x17, 0x2b, 0x01, 0x13, 0x01,
    0x0d, 0x01, 0x08, 0x03, 0x11, 0x03, 0x05, 0x03, 0x08, 0x01, 0x05, 0x01,
    0x15, 0x01, 0x07, 0x03, 0x01, 0x01, 0x04, 0x01, 0x02, 0x01, 0x07, 0x01,
    0x04, 0x03, 0x1c, 0x01, 0x23, 0x01, 0x01, 0x01, 0x04, 0x05, 0x01, 0x01,
    0x3d, 0x05, 0x18, 0x01, 0x0e, 0x01, 0xdb, 0x06, 0x03, 0x33, 0x01, 0x04,
    0x01, 0xaa, 0x06, 0x9f, 0xd9, 0x03, 0xb0, 0x0e, 0xc7, 0xae, 0x01, 0xdc,
    0x42, 0xff, 0x07, 0x80, 0x06, 0x1e, 0x10, 0x1e, 0x00, 0x3f, 0xaf, 0x01,
    0x00, 0x00, 0xc1, 0x01, 0x7f, 0x0d, 0x9d, 0xe0, 0x03, 0x01, 0xca, 0x01,
    0x01, 0xbe, 0x01, 0x01, 0x02, 0x13, 0x65, 0xa3, 0x01, 0xae, 0x01, 0x9f,
    0x0d, 0x30, 0xff, 0x01, 0xe0, 0x01, 0x17, 0xa0, 0x02, 0xe7, 0x03, 0x70,
    0x9f, 0x02, 0x80, 0x0a, 0xfb, 0xff, 0x0f, 0x82, 0x82, 0x28, 0xde, 0x03
};

int term_cp_width(unsigned long cp)
{
    const unsigned char *p = WIDTHS;
    unsigned long at = 0x300;
    unsigned long v[2];
    int k;
    int sh;

    while (cp >= at && p < WIDTHS + sizeof(WIDTHS)) {
        for (k = 0; k < 2; k++) {
            v[k] = 0;
            sh = 0;
            do {
                v[k] |= (unsigned long)(*p & 127) << sh;
                sh += 7;
            } while (*p++ & 128);
        }
        at += v[0];                     /* the range starts here */
        if (cp < at) break;
        at += v[1] >> 1;                /* and ends here */
        if (cp <= at) return (int)(v[1] & 1) * 2;
        at++;
    }
    return 1;
}

/* Rows or columns of stdout's terminal, else $LINES / $COLUMNS, else 24 / 80. */
static int term_dim(int rows)
{
    struct winsize w;
    const char *v;
    int n;

    n = ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0 ? (rows ? w.ws_row : w.ws_col) : 0;
    if (n > 0) return n;
    v = getenv(rows ? "LINES" : "COLUMNS");
    if (v != NULL && (n = atoi(v)) > 0) return n;
    return rows ? 24 : 80;
}

int term_width(void)
{
    return term_dim(0);
}

int term_text_width(void)
{
    int w = term_width();

    return w > TERM_TEXT ? TERM_TEXT : w;
}

int term_height(void)
{
    return term_dim(1);
}

void term_safe_n(const char *s, size_t len)
{
    size_t i;
    unsigned char c;

    for (i = 0; i < len; i++) {
        c = (unsigned char)s[i];
        if (c == 0xC2 && i + 1 < len && (s[i + 1] & 0xE0) == 0x80) {
            putchar('?');               /* U+0080 to U+009F: controls too */
            i++;
        } else if (c == '\n' || c == '\t' || (c >= 0x20 && c != 0x7f)) {
            putchar(c);
        } else {
            putchar('^');
            putchar(c == 0x7f ? '?' : (int)(c + '@'));
        }
    }
}

void term_safe(const char *s, size_t max_bytes)
{
    size_t n;
    int cut;

    if (s == NULL) {
        return;
    }
    n = strlen(s);
    cut = max_bytes > 0 && n > max_bytes;
    term_safe_n(s, cut ? max_bytes : n);
    if (cut) fputs("...", stdout);
}

/*
 * Columns of s[0..n) printed by term_wrap: a control character shows as
 * ^X; a UTF-8 continuation byte takes none (wide characters count as one).
 */
static int wrap_cols(const char *s, size_t n)
{
    int c = 0;

    while (n-- > 0) {
        c += (unsigned char)*s < 0x20 || *s == 0x7f ? 2 : ((unsigned char)*s & 0xC0) != 0x80;
        s++;
    }
    return c;
}

void term_wrap(FILE *f, const char *s, int col)
{
    int w = isatty(fileno(f)) ? term_text_width() : 0x7fff;     /* not a terminal: no wrap */
    int hang;
    int fresh;
    size_t lead;
    size_t sp;
    size_t n;
    size_t k;
    const char *g;

    while (*s != '\0') {
        /*
         * Continuation rows: under the text after a column gap (or 2 in
         * from the margin if that leaves too little room), else the margin.
         */
        lead = strspn(s, " ");
        hang = (int)lead;
        g = lead > 0 ? strstr(s + lead, "  ") : NULL;
        k = g != NULL ? (size_t)(g - s) + strspn(g, " ") : 0;
        if (g != NULL && k < strcspn(s, "\n")) hang = (int)k + 20 <= w ? (int)k : hang + 2;
        fresh = 1;
        while (*s != '\0' && *s != '\n') {
            sp = strspn(s, " ");
            n = strcspn(s + sp, " \n");
            k = (size_t)wrap_cols(s + sp, n);
            if (!fresh && col + (int)(sp + k) > w && hang + (int)k <= w) {
                fprintf(f, "\n%*s", hang, "");
                col = hang;
            } else {
                fprintf(f, "%.*s", (int)sp, s);
                col += (int)sp;
            }
            for (s += sp; n > 0; n--, s++) {
                if ((unsigned char)*s < 0x20 || *s == 0x7f) {
                    fprintf(f, "^%c", *s == 0x7f ? '?' : *s + '@');
                } else {
                    putc(*s, f);
                }
            }
            col += (int)k;
            fresh = 0;
        }
        if (*s == '\n') putc(*s++, f);
        col = 0;
    }
}

void term_error(const char *msg)
{
    fflush(stdout);
    fprintf(stderr, "%sError:%s ", term_c(C_RED), term_c(C_RESET));
    term_wrap(stderr, msg, 7);
    putc('\n', stderr);
}

/* ------------------------------------------------------------------ */
/* Echo                                                                */
/* ------------------------------------------------------------------ */

static struct termios g_echo_saved;     /* as it was before term_echo(0) */
static struct termios g_echo_quiet;     /* while echo is off */
static int g_echo_off = 0;
volatile int term_resumed = 0;
/* The last one is Ctrl-Z (echo_stop); the others kill (echo_fatal). */
static const int ECHO_SIGS[] = { SIGTERM, SIGHUP, SIGQUIT, SIGTSTP };
#define N_ECHO_SIGS 4
static struct sigaction g_echo_old[N_ECHO_SIGS];

#define PASTE_ON  "\033[?2004h"
#define PASTE_OFF "\033[?2004l"

/* Bracketed paste, so a paste typed ahead stays one message (8 bytes). */
static void paste_raw(int on, int flush)
{
    if (isatty(STDOUT_FILENO)) {
        if (flush) fflush(stdout);
        if (write(STDOUT_FILENO, on ? PASTE_ON : PASTE_OFF, 8) < 0) {
            /* nothing to do: the terminal is gone */
        }
    }
}

/* Killed while echo is off: give the shell its terminal back first. */
static void echo_fatal(int sig)
{
    paste_raw(0, 1);
    tcsetattr(STDIN_FILENO, TCSANOW, &g_echo_saved);
    util_die(sig);
}

static void echo_handlers(int install);

/* Ctrl-Z while echo is off: the terminal as it was, stop; on fg, quiet again. */
static void echo_stop(int sig)
{
    int saved_errno = errno;
    sigset_t set;

    paste_raw(0, 0);
    tcsetattr(STDIN_FILENO, TCSANOW, &g_echo_saved);
    signal(sig, SIG_DFL);
    sigemptyset(&set);
    sigaddset(&set, sig);
    sigprocmask(SIG_UNBLOCK, &set, NULL);
    raise(sig);                         /* stopped here until fg */
    term_resumed = 1;
    echo_handlers(1);
    tcsetattr(STDIN_FILENO, TCSANOW, &g_echo_quiet);
    paste_raw(1, 0);
    errno = saved_errno;
}

/* Our handlers in (1), or the ones before back (0). */
static void echo_handlers(int install)
{
    struct sigaction sa;
    int i;

    memset(&sa, 0, sizeof(sa));
    sigemptyset(&sa.sa_mask);
    for (i = 0; i < N_ECHO_SIGS; i++) {
        sa.sa_handler = i == N_ECHO_SIGS - 1 ? echo_stop : echo_fatal;
        sigaction(ECHO_SIGS[i], install ? &sa : &g_echo_old[i], NULL);
    }
}

int term_echo(int on)
{
    int i;

    if (on) {
        if (!g_echo_off) return 0;
        paste_raw(0, 1);
        tcsetattr(STDIN_FILENO, TCSANOW, &g_echo_saved);
        echo_handlers(0);
        g_echo_off = 0;
        return 1;
    }
    if (g_echo_off) return 1;
    if (!isatty(STDIN_FILENO) || tcgetattr(STDIN_FILENO, &g_echo_saved) != 0) return -1;
    g_echo_quiet = g_echo_saved;
    /*
     * Not line mode either: with echo off in line mode, Terminal.app shows
     * its password (key) icon. Return stays \r: as \n it would reach the
     * line editor as Ctrl-J, a new line in the message, not Enter. Ctrl-C
     * still interrupts.
     */
    g_echo_quiet.c_lflag &= ~(tcflag_t)(ECHO | ECHONL | ICANON | IEXTEN);
    g_echo_quiet.c_iflag &= ~(tcflag_t)ICRNL;
    g_echo_quiet.c_cc[VMIN] = 1;
    g_echo_quiet.c_cc[VTIME] = 0;
    for (i = 0; i < N_ECHO_SIGS; i++) sigaction(ECHO_SIGS[i], NULL, &g_echo_old[i]);
    echo_handlers(1);
    if (tcsetattr(STDIN_FILENO, TCSANOW, &g_echo_quiet) != 0) {
        echo_handlers(0);
        return -1;
    }
    paste_raw(1, 1);
    g_echo_off = 1;
    return 0;
}

/*
 * For the line editor: the terminal as it was before term_echo(0), without
 * setting it. Going back through line mode would make the terminal replay
 * the keys typed meanwhile, echoed and with Return turned into \n; the editor
 * switches straight from one key-at-a-time mode to its own.
 */
int term_echo_handoff(struct termios *orig)
{
    if (!g_echo_off) return tcgetattr(STDIN_FILENO, orig) == 0 ? 0 : -1;
    *orig = g_echo_saved;
    echo_handlers(0);
    g_echo_off = 0;
    return 0;
}
