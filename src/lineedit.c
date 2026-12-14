/*
 * lineedit.c - The input box: a small line editor between two rules
 *
 * The message being typed sits between a rule above and a rule below,
 * wrapped at spaces to the terminal's width. After each key the box is
 * drawn again whole, in one write, with the cursor hidden: it knows how
 * many rows it takes, so it can go back up to its top rule. Only a space
 * that ends a row reaches the last column, so the cursor always has a
 * place after the text. A
 * box taller than the screen shows the rows around the cursor. When the
 * terminal gets narrower, terminals that re-wrap old lines (Terminal.app,
 * iTerm2) make the box taller; the way back up counts that only where the
 * terminal is known to do it, so it never goes above the box's top rule.
 * On Enter the box is replaced by the message in grey.
 *
 * Keys: Left/Right, Home/End (Ctrl-A/E), Ctrl-B/F, Alt or Ctrl with an
 * arrow (Alt-B/F) by word, Backspace, Delete, Ctrl-K/U (to the end/start
 * of the line), Ctrl-W (word before), Ctrl-L (push the screen up into the
 * scrollback and show the banner, as /clear does, keeping the conversation
 * and the text typed). Up and
 * Down move between rows, then through the messages sent before. A new
 * line: \ then Enter, Ctrl-J or Alt-Enter; a paste keeps its newlines
 * (bracketed paste, or Enter arriving with more input right behind it).
 * Input that is not UTF-8 becomes '?', so the text is always valid.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "lineedit.h"
#include "term.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/time.h>

#define PROMPT_W  2         /* "> " and the indent under it */
#define TAB_W     4         /* a tab is shown as this many spaces */
#define ESC_MS    50        /* the rest of an escape sequence comes within */
#define HIST_MAX  50
#define HINT_MS   3000      /* the hint goes away after this long */

#define K_EOF     (-2)      /* le_getc: stdin closed */
#define K_RESIZE  (-3)      /* le_getc: the terminal changed size */

#define HINT_SPACES "  "

typedef struct {
    size_t at;              /* byte offset where the row starts */
    int w;                  /* columns it takes, prompt included */
} le_row_t;

typedef struct {
    strbuf_t *b;            /* the text */
    size_t cur;             /* cursor: a byte offset in it */
    int up;                 /* rows from the top rule down to the cursor */
    int top;                /* first text row shown (box taller than screen) */
    const char *hint;       /* under the box until a key is pressed */
    const char *hint0;      /* the hint asked for (Ctrl-C shows it again) */
    int hpos;               /* history entry shown; g_hist_n: what was typed */
    char *draft;            /* what was typed, while going through history */

    /* Layout at the last width (le_layout) */
    le_row_t *rows;         /* where each row starts, and its columns */
    int nrows;
    int rows_cap;
    int crow;               /* cursor row and column */
    int ccol;

    /* The last drawing: the way back up after a resize, and its shape */
    int drawn_w;
    int drawn_vis;          /* text rows shown */
    int drawn_hint;         /* 1: the hint was under it */
    int drawn_top;
    int drawn_crow;
    int drawn_ccol;
    int drawn_up;
} le_t;

static char *g_hist[HIST_MAX];
static int g_hist_n = 0;
static struct termios g_saved;
static volatile sig_atomic_t g_winch = 0;
static int g_resize_ok = 0;             /* le_getc may return K_RESIZE */
static const int LE_SIGS[] = { SIGWINCH, SIGTERM, SIGHUP };   /* resize, then fatal */
static struct sigaction g_old_sig[3];

/* ------------------------------------------------------------------ */
/* Terminal                                                            */
/* ------------------------------------------------------------------ */

int lineedit_usable(void)
{
    return isatty(STDIN_FILENO) && isatty(STDOUT_FILENO) && !term_is_dumb();
}

static long g_ahead;         /* bytes typed before the box opened, unread */
static int g_was_ahead;     /* the last byte read was one of them */

/*
 * Keys one at a time, no echo, Ctrl-C and Ctrl-Z as bytes. Output is
 * left as it is ("\n" still starts a new line). TCSANOW keeps whatever
 * was typed ahead.
 */
static int le_raw_on(void)
{
    struct termios t;

    int queued = 0;

    if (term_echo_handoff(&g_saved) != 0) return -1;
    t = g_saved;
    t.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
    t.c_iflag &= ~(IXON | ICRNL | INLCR);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &t) != 0) {
        tcsetattr(STDIN_FILENO, TCSANOW, &g_saved);
        fputs("\033[?2004l", stdout);
        return -1;
    }
    /* Typed while a reply ran: an Enter in there sends, it is no paste. */
    if (ioctl(STDIN_FILENO, FIONREAD, &queued) != 0 || queued < 0) queued = 0;
    g_ahead = queued;
    fputs("\033[?2004h", stdout);           /* bracketed paste on */
    return 0;
}

static void le_raw_off(void)
{
    fputs("\033[?2004l", stdout);
    fflush(stdout);
    tcsetattr(STDIN_FILENO, TCSANOW, &g_saved);
}

static void on_winch(int sig)
{
    (void)sig;
    g_winch = 1;
}

/* Killed while the box is up: the terminal as it was, then die. */
static void on_fatal(int sig)
{
    static const char reset[] = "\033[?2004l\033[?25h";

    tcsetattr(STDIN_FILENO, TCSANOW, &g_saved);
    if (write(STDOUT_FILENO, reset, sizeof(reset) - 1) < 0) {
        /* nothing to do */
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

static void le_signals(int on)
{
    struct sigaction sa;
    int i;

    memset(&sa, 0, sizeof(sa));
    sigemptyset(&sa.sa_mask);
    for (i = 0; i < 3; i++) {
        sa.sa_handler = i == 0 ? on_winch : on_fatal;   /* no SA_RESTART: read sees EINTR */
        if (on) sigaction(LE_SIGS[i], &sa, &g_old_sig[i]);
        else sigaction(LE_SIGS[i], &g_old_sig[i], NULL);
    }
}

/* 1 if more input is waiting (or arrives within ms). */
static int le_ready(long ms)
{
    fd_set fds;
    struct timeval tv;

    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    return select(STDIN_FILENO + 1, &fds, NULL, NULL, &tv) > 0;
}

/* The next byte; -1 if none within ms (ms < 0: wait), K_EOF at the end. */
static int le_getc(long ms)
{
    unsigned char c;
    ssize_t n;

    if (ms >= 0 && !le_ready(ms)) return -1;
    for (;;) {
        n = read(STDIN_FILENO, &c, 1);
        if (n == 1) {
            g_was_ahead = g_ahead > 0;
            if (g_ahead > 0) g_ahead--;
            return c;
        }
        if (n < 0 && errno == EINTR) {
            if (g_winch && g_resize_ok) return K_RESIZE;
            if (util_interrupted()) return 3;   /* a SIGINT from outside: Ctrl-C */
            continue;
        }
        return K_EOF;
    }
}

static int le_width(void)
{
    int w = term_width();
    return w < PROMPT_W + 8 ? PROMPT_W + 8 : w;
}

/* ------------------------------------------------------------------ */
/* Layout                                                              */
/* ------------------------------------------------------------------ */

/* Columns of the character at s (n bytes left); *len gets its bytes. */
static int le_cw(const char *s, size_t n, int *len)
{
    if (*s == '\t') {
        *len = 1;
        return TAB_W;
    }
    return term_cp_width(term_utf8_next(s, n, len));
}

/* End the current row at col columns; a new one starts at byte at. */
static int le_addrow(le_t *e, size_t at, int col)
{
    le_row_t *p;

    if (e->nrows > 0) e->rows[e->nrows - 1].w = col;
    if (e->nrows == e->rows_cap) {
        p = (le_row_t *)realloc(e->rows, sizeof(le_row_t) * (size_t)(e->rows_cap + 16));
        if (p == NULL) return -1;
        e->rows = p;
        e->rows_cap += 16;
    }
    e->rows[e->nrows++].at = at;
    return 0;
}

/*
 * Rows of the text at width w (text up to column w - 2), wrapped after
 * the last space that fits (or anywhere in a word too long for a row),
 * and where the cursor is.
 */
static int le_layout(le_t *e, int w)
{
    const char *s = e->b->data != NULL ? e->b->data : "";
    size_t n = e->b->len;
    size_t i = 0;
    size_t sp = 0;          /* after the last space in this row; 0: none */
    int sp_col = 0;
    int col = PROMPT_W;
    int cw;
    int len;
    int brk;
    char c;

    e->nrows = 0;
    if (le_addrow(e, 0, 0) != 0) return -1;
    e->crow = 0;
    e->ccol = PROMPT_W;
    while (i < n) {
        c = s[i];
        cw = le_cw(s + i, n - i, &len);
        /* A newline, or a space where the row is full (it takes the last column), ends it. */
        brk = c == '\n' || (c == ' ' && col + 1 > w - 1 && col > PROMPT_W);
        if (!brk && col + cw > w - 1 && col > PROMPT_W) {
            if (sp > e->rows[e->nrows - 1].at && c != '\t') {
                /* The word since the last space moves down whole. */
                if (le_addrow(e, sp, sp_col) != 0) return -1;
                if (e->cur >= sp && e->cur < i) {
                    e->crow = e->nrows - 1;
                    e->ccol -= sp_col - PROMPT_W;
                }
                col -= sp_col - PROMPT_W;
            } else {
                if (le_addrow(e, i, col) != 0) return -1;
                col = PROMPT_W;
            }
            sp = 0;
        }
        if (i == e->cur) {
            e->crow = e->nrows - 1;
            e->ccol = col;
        }
        if (brk) {
            i++;
            if (le_addrow(e, i, col + (c == ' ')) != 0) return -1;
            col = PROMPT_W;
            sp = 0;
            continue;
        }
        col += cw;
        i += (size_t)len;
        if (c == ' ' || c == '\t') {
            sp = i;
            sp_col = col;
        }
    }
    e->rows[e->nrows - 1].w = col;
    if (e->cur >= n) {
        e->crow = e->nrows - 1;
        e->ccol = col;
    }
    return 0;
}

/* Where row r ends (its newline excluded); *wrapped: it goes on below. */
static size_t le_row_end(const le_t *e, int r, int *wrapped)
{
    size_t end;

    *wrapped = 0;
    if (r + 1 >= e->nrows) return e->b->len;
    end = e->rows[r + 1].at;
    if (end > 0 && e->b->data[end - 1] == '\n') return end - 1;
    *wrapped = 1;
    return end;
}

/* ------------------------------------------------------------------ */
/* Drawing                                                             */
/* ------------------------------------------------------------------ */

static void le_rule(strbuf_t *o, int w)
{
    /* An em dash (Mac Roman, in every Mac OS X font; box drawing is not) */
    const char *dash = term_utf8() ? "\342\200\224" : "-";     /* U+2014 */
    int k;

    strbuf_appends(o, term_c(C_DIM));
    for (k = 0; k < w; k++) strbuf_appends(o, dash);
    strbuf_appends(o, term_c(C_RESET));
}

/* Row r with its prompt or indent; grey: the whole of it dimmed. */
static void le_row(const le_t *e, strbuf_t *o, int r, int grey)
{
    const char *s = e->b->data;
    size_t i = e->rows[r].at;
    size_t end;
    int wrapped;

    end = le_row_end(e, r, &wrapped);
    /* grey: all dim; else row 0's ">" bold */
    strbuf_appends(o, term_c(grey ? C_DIM : r ? "" : C_BOLD));
    strbuf_appends(o, r ? " " : ">");
    if (!grey && !r) strbuf_appends(o, term_c(C_RESET));
    strbuf_appends(o, " ");
    for (; i < end; i++) {
        if (s[i] == '\t') {
            strbuf_append(o, "    ", TAB_W);
        } else {
            strbuf_append(o, s + i, 1);
        }
    }
    if (grey) strbuf_appends(o, term_c(C_RESET));
}

/* The cursor n rows up (c 'A') or columns right ('C'), if n > 0. */
static void le_csi(strbuf_t *o, int n, int c)
{
    if (n > 0) strbuf_appendf(o, "\033[%d%c", n, c);
}

/* Back to the top rule, everything below it cleared. */
static void le_home(le_t *e, strbuf_t *o)
{
    strbuf_appends(o, "\r");
    le_csi(o, e->up, 'A');
    strbuf_appends(o, "\033[J");
    e->up = 0;
}

static void le_write(strbuf_t *o)
{
    if (o->data != NULL) fwrite(o->data, 1, o->len, stdout);
    fflush(stdout);
    strbuf_free(o);
}

/*
 * Draw the box. When it has the same shape as last time (width, rows,
 * hint), only its text rows are rewritten, each in place: the rules are
 * not touched and nothing is erased below. Less to draw on a slow Mac,
 * and Terminal.app before OS X 10.9 lost the top rule when every key
 * erased the box and drew it again. Otherwise it is erased from the top
 * rule down and drawn whole.
 */
static void le_draw(le_t *e)
{
    strbuf_t o;
    int w = le_width();
    int vis;
    int last;
    int line;
    int r;
    int same;

    if (le_layout(e, w) != 0) return;
    /* Text rows that fit on the screen with the rules (and the hint) */
    vis = term_height() - 3 - (e->hint != NULL ? 1 : 0);
    if (vis < 1) vis = 1;
    if (e->nrows <= vis) {
        vis = e->nrows;
        e->top = 0;
    } else {
        if (e->crow < e->top) e->top = e->crow;
        if (e->crow >= e->top + vis) e->top = e->crow - vis + 1;
        if (e->top > e->nrows - vis) e->top = e->nrows - vis;
    }

    same = e->up > 0 && w == e->drawn_w && vis == e->drawn_vis && e->top == e->drawn_top
           && (e->hint != NULL) == e->drawn_hint;
    strbuf_init(&o);
    strbuf_appends(&o, "\033[?25l");           /* cursor hidden while drawing */
    if (same) {
        strbuf_appends(&o, "\r");
        le_csi(&o, e->up - 1, 'A');             /* the first text row */
        for (r = e->top; r < e->top + vis; r++) {
            if (r > e->top) strbuf_appends(&o, "\n");
            le_row(e, &o, r, 0);
            strbuf_appends(&o, "\033[K");      /* the rest of the old row */
        }
        last = vis;
    } else {
        le_home(e, &o);
        le_rule(&o, w);
        strbuf_appends(&o, "\n");
        for (r = e->top; r < e->top + vis; r++) {
            le_row(e, &o, r, 0);
            strbuf_appends(&o, "\n");
        }
        le_rule(&o, w);
        last = 1 + vis;
        if (e->hint != NULL) {          /* ASCII, cut to fit on one row */
            strbuf_appendf(&o, "\n%s%s%.*s%s", HINT_SPACES, term_c(C_DIM),
                           w - 1 - (int)sizeof(HINT_SPACES), e->hint, term_c(C_RESET));
            last++;
        }
    }
    line = 1 + e->crow - e->top;
    le_csi(&o, last - line, 'A');
    strbuf_appends(&o, "\r");
    le_csi(&o, e->ccol, 'C');
    strbuf_appends(&o, "\033[?25h");
    e->up = e->drawn_up = line;
    e->drawn_w = w;
    e->drawn_vis = vis;
    e->drawn_hint = e->hint != NULL;
    e->drawn_top = e->top;
    e->drawn_crow = e->crow;
    e->drawn_ccol = e->ccol;
    le_write(&o);
}

/* Lines a line of len columns takes once a terminal re-wraps it to w. */
static int le_reflowed(int len, int w)
{
    return len <= w ? 1 : (len + w - 1) / w;
}

/*
 * 1 if the terminal is known to re-wrap old lines when it gets narrower:
 * iTerm2, and Terminal.app from OS X 10.9 (build 326) on. Others may cut
 * lines instead (xterm, older Terminal.app), and counting re-wrapped rows
 * there would go up past the box and erase the output above it.
 */
static int le_rewraps(void)
{
    const char *p = getenv("TERM_PROGRAM");
    const char *v = getenv("TERM_PROGRAM_VERSION");
    int n = v != NULL ? atoi(v) : 0;

    if (p == NULL) return 0;
    return strcmp(p, "iTerm.app") == 0 ? n >= 2 : strcmp(p, "Apple_Terminal") == 0 && n >= 326;
}

/*
 * The terminal changed size. The box's top rule is e->up rows up as
 * drawn; nothing above it may be erased. If the terminal got narrower and
 * is known to re-wrap old lines, each line of the box (the rules are full
 * width) now takes more rows: count the way up again from the last
 * drawing, at the width it was drawn at. Elsewhere the distance stays as
 * drawn: a terminal that re-wraps unannounced keeps a stale piece of the
 * old box above the new one, but nothing else is lost.
 */
static void le_resized(le_t *e)
{
    int w = le_width();
    int r;
    int up;

    g_winch = 0;
    e->drawn_vis = 0;               /* the terminal may have cut the box: draw it whole */
    if (e->up == 0) return;                             /* not on screen */
    e->up = e->drawn_up;
    if (w >= e->drawn_w || !le_rewraps()) return;
    up = le_reflowed(e->drawn_w, w);                    /* the top rule */
    for (r = e->drawn_top; r < e->drawn_crow && r < e->nrows; r++) {
        up += le_reflowed(e->rows[r].w, w);
    }
    up += e->drawn_ccol / w;
    if (up > e->up) e->up = up;
}

static void le_erase(le_t *e)
{
    strbuf_t o;

    strbuf_init(&o);
    le_home(e, &o);
    le_write(&o);
}

void (*lineedit_clear)(void);

/* Ctrl-L: the box erased, then the screen cleared as /clear does it. */
static void le_clear(le_t *e)
{
    le_erase(e);
    if (lineedit_clear != NULL) lineedit_clear();
}

/* The box gives way to the message in grey, every row of it. */
static void le_submit(le_t *e)
{
    strbuf_t o;
    int r;

    strbuf_init(&o);
    le_home(e, &o);
    if (le_layout(e, le_width()) == 0) {
        for (r = 0; r < e->nrows; r++) {
            le_row(e, &o, r, 1);
            strbuf_appends(&o, "\n");
        }
    }
    le_write(&o);
}

/* ------------------------------------------------------------------ */
/* Editing                                                             */
/* ------------------------------------------------------------------ */

static int le_is_cont(const le_t *e, size_t i)
{
    return i < e->b->len && ((unsigned char)e->b->data[i] & 0xC0) == 0x80;
}

/* 1 if the character at i takes no column (an accent on the one before). */
static int le_zero(const le_t *e, size_t i)
{
    int len;

    if (i >= e->b->len) return 0;
    return term_cp_width(term_utf8_next(e->b->data + i, e->b->len - i, &len)) == 0;
}

/* 1 if there is a byte to step over from i in direction d (-1 or 1). */
static int le_more(const le_t *e, size_t i, int d)
{
    return d < 0 ? i > 0 : i < e->b->len;
}

/*
 * Start of the character before i (d = -1), or after the one at i (d = 1);
 * the text is valid UTF-8. Marks that take no column go with the letter
 * before them.
 */
static size_t le_char(const le_t *e, size_t i, int d)
{
    do {
        if (le_more(e, i, d)) i += d;
        while (i > 0 && le_is_cont(e, i)) i += d;
    } while (i > 0 && le_zero(e, i));
    return i;
}

static int le_space(const le_t *e, size_t i)
{
    char c = e->b->data[i];
    return c == ' ' || c == '\t' || c == '\n';
}

/* The start of the word before i, or the end of the one after it. */
static size_t le_word(const le_t *e, size_t i, int d)
{
    int k;

    for (k = 0; k < 2; k++) {           /* the spaces, then the word */
        while (le_more(e, i, d) && le_space(e, i - (d < 0)) == !k) i += d;
    }
    return i;
}

/* Start (d = -1) or end (d = 1) of the line (between newlines) the cursor is on. */
static size_t le_line(const le_t *e, int d)
{
    size_t i = e->cur;
    while (le_more(e, i, d) && e->b->data[i - (d < 0)] != '\n') i += d;
    return i;
}

#define le_prev(e, i)       le_char(e, i, -1)
#define le_next(e, i)       le_char(e, i, 1)
#define le_word_left(e, i)  le_word(e, i, -1)
#define le_word_right(e, i) le_word(e, i, 1)
#define le_bol(e)           le_line(e, -1)
#define le_eol(e)           le_line(e, 1)

static void le_insert(le_t *e, const char *s, size_t n)
{
    size_t tail = e->b->len - e->cur;

    if (strbuf_append(e->b, s, n) != 0) return;
    memmove(e->b->data + e->cur + n, e->b->data + e->cur, tail);
    memcpy(e->b->data + e->cur, s, n);
    e->cur += n;
}

/* Delete bytes [from, to). The cursor goes to from. */
static void le_delete(le_t *e, size_t from, size_t to)
{
    if (to <= from) return;
    memmove(e->b->data + from, e->b->data + to, e->b->len - to + 1);
    e->b->len -= to - from;
    e->cur = from;
}

/*
 * Insert the character that starts with byte c (the rest of a UTF-8
 * sequence is read here). Bytes that are not UTF-8 go in as '?'.
 */
static void le_insert_char(le_t *e, int c)
{
    char seq[4];
    int need;
    int k;
    int len;
    unsigned long cp;

    seq[0] = (char)c;
    if (c < 0x80) {
        if (c == '\t' || (c >= 32 && c != 127)) le_insert(e, seq, 1);
        return;
    }
    need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC2 ? 2 : 0;
    for (k = 1; k < need; k++) {
        c = le_getc(ESC_MS);
        if (c < 0x80 || c > 0xBF) break;
        seq[k] = (char)c;
    }
    if (need > 0 && k == need) {
        cp = term_utf8_next(seq, (size_t)need, &len);
        if (len == need && cp != 0xFFFD) {
            le_insert(e, seq, (size_t)need);
            return;
        }
    }
    le_insert(e, "?", 1);
    if (need > 0 && k < need && c >= 0) le_insert_char(e, c);  /* the byte that broke it */
}

static void le_set(le_t *e, const char *s)
{
    le_delete(e, 0, e->b->len);
    if (s != NULL) strbuf_appends(e->b, s);
    e->cur = e->b->len;
}

/* Up or down one row, at the same column if the row is long enough. */
static void le_row_move(le_t *e, int r)
{
    size_t i;
    size_t end;
    int wrapped;
    int col = PROMPT_W;
    int cw;
    int len;

    i = e->rows[r].at;
    end = le_row_end(e, r, &wrapped);
    while (i < end) {
        cw = le_cw(e->b->data + i, e->b->len - i, &len);
        if (col + cw > e->ccol) break;
        col += cw;
        i += (size_t)len;
    }
    if (wrapped && i >= end) i = le_prev(e, end);     /* end is the next row's */
    e->cur = i;
}

static void le_history(le_t *e, int dir)
{
    if (dir < 0) {
        if (e->hpos == 0) return;
        if (e->hpos == g_hist_n) {
            free(e->draft);
            e->draft = util_strdup(e->b->data != NULL ? e->b->data : "");
            if (e->draft == NULL) return;
        }
        e->hpos--;
        le_set(e, g_hist[e->hpos]);
    } else {
        if (e->hpos >= g_hist_n) return;
        e->hpos++;
        le_set(e, e->hpos == g_hist_n ? e->draft : g_hist[e->hpos]);
    }
}

static void le_hist_add(const char *s)
{
    char *copy;

    if (g_hist_n > 0 && strcmp(g_hist[g_hist_n - 1], s) == 0) return;
    copy = util_strdup(s);
    if (copy == NULL) return;
    if (g_hist_n == HIST_MAX) {
        free(g_hist[0]);
        memmove(g_hist, g_hist + 1, sizeof(g_hist[0]) * (HIST_MAX - 1));
        g_hist_n--;
    }
    g_hist[g_hist_n++] = copy;
}

static void le_vertical(le_t *e, int dir)
{
    if (le_layout(e, le_width()) != 0) return;
    if (dir < 0 && e->crow > 0) {
        le_row_move(e, e->crow - 1);
    } else if (dir > 0 && e->crow + 1 < e->nrows) {
        le_row_move(e, e->crow + 1);
    } else {
        le_history(e, dir);
    }
}

/* A paste, up to ESC [ 201 ~: newlines (\r, \n or \r\n) kept as \n. */
static void le_paste(le_t *e)
{
    static const char END[] = "[201~";
    int c;
    int cr = 0;
    int k;

    for (;;) {
        c = le_getc(-1);
        if (c < 0) return;
        if (c == 27) {
            for (k = 0; END[k] != '\0' && le_getc(ESC_MS) == (unsigned char)END[k]; k++) {
            }
            if (END[k] == '\0') return;
            continue;                   /* some other sequence: dropped */
        }
        if (c == '\n' && cr) {
            cr = 0;
            continue;
        }
        cr = c == '\r';
        if (c == '\r' || c == '\n') {
            le_insert(e, "\n", 1);
        } else {
            le_insert_char(e, c);
        }
    }
}

/* After ESC: Alt-key, or a CSI / SS3 sequence (arrows, Home, paste...). */
static void le_escape(le_t *e)
{
    int c = le_getc(ESC_MS);
    int p[2];
    int np = 0;
    int word;
    int alt = 0;

    if (c == 27) {                      /* Esc as Alt, then a sequence */
        alt = 1;
        c = le_getc(ESC_MS);
    }
    if (c == '\r' || c == '\n') {
        le_insert(e, "\n", 1);          /* Alt-Enter */
    } else if (c == 'b' || c == 'B') {
        e->cur = le_word_left(e, e->cur);
    } else if (c == 'f' || c == 'F') {
        e->cur = le_word_right(e, e->cur);
    } else if (c == 127 || c == 8) {
        le_delete(e, le_word_left(e, e->cur), e->cur);
    } else if (c == '[' || c == 'O') {
        p[0] = p[1] = 0;
        for (;;) {
            c = le_getc(ESC_MS);
            if (c >= '0' && c <= '9') {
                if (p[np] < 1000) p[np] = p[np] * 10 + (c - '0');
            } else if (c == ';') {
                if (np == 0) np = 1;
            } else if (c < 0x20 || c > 0x3f) {
                break;                  /* the final byte (or none came) */
            }
        }
        /* Modifier 1 + Shift 1 | Alt 2 | Ctrl 4 | Meta 8: all but Shift by word */
        word = alt || (p[1] > 1 && ((p[1] - 1) & 14) != 0);
        switch (c) {
        case 'A': le_vertical(e, -1); break;
        case 'B': le_vertical(e, 1); break;
        case 'C':
            e->cur = word ? le_word_right(e, e->cur) : le_next(e, e->cur);
            break;
        case 'D':
            e->cur = word ? le_word_left(e, e->cur) : le_prev(e, e->cur);
            break;
        case 'H': e->cur = le_bol(e); break;
        case 'F': e->cur = le_eol(e); break;
        case '~':
            if (p[0] == 1 || p[0] == 7) e->cur = le_bol(e);
            else if (p[0] == 4 || p[0] == 8) e->cur = le_eol(e);
            else if (p[0] == 3) le_delete(e, e->cur, le_next(e, e->cur));
            else if (p[0] == 200) le_paste(e);
            break;
        default:
            break;
        }
    }
}

/* Suspend (Ctrl-Z): the terminal as it was, then the box again. */
static void le_suspend(le_t *e)
{
    le_erase(e);
    le_raw_off();
    kill(getpid(), SIGTSTP);
    le_raw_on();
}

/*
 * Before sending: drop blank lines at the start and white space at the
 * end. Returns 0 (and leaves the text alone) if nothing else is left.
 */
static int le_trim(le_t *e)
{
    char *s = e->b->data;
    size_t start = 0;
    size_t i;
    size_t end = e->b->len;

    for (i = 0; i < end && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n'); i++) {
        if (s[i] == '\n') start = i + 1;
    }
    if (i == end) return 0;
    while (end > i && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\n')) end--;
    s[end] = '\0';
    e->b->len = end;
    le_delete(e, 0, start);
    e->cur = e->b->len;
    return 1;
}

/* One key. Returns an LE_* result, or -1 to keep reading. */
static int le_key(le_t *e, int c)
{
    switch (c) {
    case K_EOF:
        le_erase(e);
        return LE_EOF;
    case 1: e->cur = le_bol(e); break;                      /* Ctrl-A */
    case 2: e->cur = le_prev(e, e->cur); break;             /* Ctrl-B */
    case 3:                                                 /* Ctrl-C */
        if (e->b->len > 0) {
            le_set(e, NULL);
            e->hpos = g_hist_n;
            break;
        }
        if (e->hint == NULL && e->hint0 != NULL) {
            e->hint = e->hint0;         /* the hint had gone: show it again */
            break;
        }
        le_erase(e);
        return LE_INTR;
    case 4:                                                 /* Ctrl-D */
        if (e->b->len == 0) {
            le_erase(e);
            return LE_EOF;
        }
        le_delete(e, e->cur, le_next(e, e->cur));
        break;
    case 5: e->cur = le_eol(e); break;                      /* Ctrl-E */
    case 6: e->cur = le_next(e, e->cur); break;             /* Ctrl-F */
    case 8:
    case 127:                                               /* Backspace */
        le_delete(e, le_prev(e, e->cur), e->cur);
        break;
    case 10: le_insert(e, "\n", 1); break;                  /* Ctrl-J */
    case 11: le_delete(e, e->cur, le_eol(e)); break;        /* Ctrl-K */
    case 12:                                                /* Ctrl-L */
        le_clear(e);
        break;
    case 14: le_vertical(e, 1); break;                      /* Ctrl-N */
    case 16: le_vertical(e, -1); break;                     /* Ctrl-P */
    case 13:                                                /* Enter */
        if (e->cur > 0 && e->b->data[e->cur - 1] == '\\') {
            e->b->data[e->cur - 1] = '\n';
        } else if (!g_was_ahead && le_ready(0)) {
            le_insert(e, "\n", 1);      /* more right behind: a paste */
        } else if (le_trim(e)) {
            le_submit(e);
            le_hist_add(e->b->data);
            return LE_OK;
        }
        break;
    case 21: le_delete(e, le_bol(e), e->cur); break;        /* Ctrl-U */
    case 23: le_delete(e, le_word_left(e, e->cur), e->cur); break; /* Ctrl-W */
    case 26: le_suspend(e); break;                          /* Ctrl-Z */
    case 27: le_escape(e); break;
    case K_RESIZE: le_resized(e); break;
    default:
        if (c >= 0) le_insert_char(e, c);
        break;
    }
    return -1;
}

int lineedit_read(strbuf_t *out, const char *hint)
{
    le_t e;
    int rc = -1;
    int c;

    strbuf_init(out);
    memset(&e, 0, sizeof(e));
    e.b = out;
    e.hint = e.hint0 = hint;
    e.hpos = g_hist_n;
    if (le_raw_on() != 0) return LE_FAIL;
    g_winch = 0;
    le_signals(1);
    le_draw(&e);
    while (rc < 0) {
        if (e.hint != NULL && !le_ready(HINT_MS)) {
            e.hint = NULL;              /* shown long enough */
            le_draw(&e);
            continue;
        }
        if (g_winch) {                  /* came while a key was handled */
            le_resized(&e);
            le_draw(&e);
        }
        g_resize_ok = 1;
        c = le_getc(-1);
        g_resize_ok = 0;
        if (c != 3 && c != K_RESIZE) e.hint = NULL;
        rc = le_key(&e, c);
        if (rc < 0 && !le_ready(0)) le_draw(&e);
    }
    le_signals(0);
    le_raw_off();
    free(e.rows);
    free(e.draft);
    if (out->oom) rc = LE_OK;           /* the caller reports it */
    return rc;
}
