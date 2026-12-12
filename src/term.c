/*
 * term.c - The terminal: colour, width, raw keys, printing untrusted text
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "term.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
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
        if ((v[0] == 'U' || v[0] == 'u') && (v[1] == 'T' || v[1] == 't')
            && (v[2] == 'F' || v[2] == 'f')
            && (v[3] == '8' || (v[3] == '-' && v[4] == '8'))) {
            return 1;
        }
    }
    return 0;
}

int term_width(void)
{
    struct winsize w;
    const char *cols;

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0 && w.ws_col > 0) {
        return w.ws_col;
    }
    cols = getenv("COLUMNS");
    if (cols != NULL && atoi(cols) > 0) return atoi(cols);
    return 80;
}

void term_safe_n(const char *s, size_t len)
{
    size_t i;
    unsigned char c;

    for (i = 0; i < len; i++) {
        c = (unsigned char)s[i];
        if (c == '\n' || c == '\t' || (c >= 0x20 && c != 0x7f)) {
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

    if (s == NULL) {
        return;
    }
    n = strlen(s);
    if (max_bytes > 0 && n > max_bytes) {
        term_safe_n(s, max_bytes);
        fputs("...", stdout);
    } else {
        term_safe_n(s, n);
    }
}

/* ------------------------------------------------------------------ */
/* Raw keys                                                            */
/* ------------------------------------------------------------------ */

static struct termios g_saved;
static int g_raw = 0;

int term_raw_on(void)
{
    struct termios raw;

    if (g_raw) return 0;
    if (tcgetattr(STDIN_FILENO, &g_saved) == -1) return -1;
    raw = g_saved;
    /* No canonical mode, echo, signals or input/output processing. */
    raw.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
    raw.c_iflag &= ~(IXON | ICRNL | BRKINT | INPCK | ISTRIP);
    raw.c_oflag &= ~(OPOST);
    raw.c_cflag |= (CS8);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 1;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) return -1;
    g_raw = 1;
    return 0;
}

void term_raw_off(void)
{
    if (!g_raw) return;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_saved);
    g_raw = 0;
}

int term_read_key(void)
{
    int nread;
    char c;
    char seq[3];

    while ((nread = read(STDIN_FILENO, &c, 1)) != 1) {
        if (nread == -1) return -1;
    }
    if (c == KEY_ESC) {
        if (read(STDIN_FILENO, &seq[0], 1) != 1) return KEY_ESC;
        if (read(STDIN_FILENO, &seq[1], 1) != 1) return KEY_ESC;
        if (seq[0] == '[') {
            switch (seq[1]) {
                case 'A': return KEY_ARROW_UP;
                case 'B': return KEY_ARROW_DOWN;
                case 'C': return KEY_ARROW_RIGHT;
                case 'D': return KEY_ARROW_LEFT;
            }
        }
        return KEY_ESC;
    }
    if (c == '\r') {
        return KEY_ENTER;   /* raw mode does not map CR to NL */
    }
    return c;
}
