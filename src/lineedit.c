/*
 * lineedit.c - The input line: a small line editor after "> "
 *
 * The message being typed follows "> ", wrapped at spaces to the
 * terminal's width, the rows after the first indented under it. After
 * each key its rows are drawn again, in one write, with the cursor
 * hidden: it knows how many rows it takes, so it can go back up to its
 * first. Nothing above that row is ever touched. Only a space that ends a
 * row reaches the last column, so the cursor always has a place after
 * the text. A message taller than the screen shows the rows around the
 * cursor. When the terminal gets narrower, terminals that re-wrap old
 * lines (Terminal.app, iTerm2) make it taller; the way back up counts
 * that only where the terminal is known to do it, so it never goes above
 * the first row. On Enter the message is drawn again in grey, where it
 * was typed, and the cursor goes to the line below. A "!" typed first
 * (a shell command) becomes the prompt in place of ">"; Backspace at the
 * start, or Ctrl-C, takes it back. The prompt shown decides: text after
 * ">" is a message even if it starts with a "!".
 *
 * While a turn runs (lineedit_turn) the prompt stays: the spinner, a blank
 * row, the messages sent meanwhile in grey, and the text being typed are one
 * block at the bottom, drawn and taken away by le_bottom. What is sent waits
 * in g_sent for lineedit_take. The text and the cursor in it live on from one
 * reading to the next (g_e), so a turn may end in the middle of a word.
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
#include "spinner.h"
#include "term.h"
#include "util.h"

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
#define CHAR_MS   500       /* and of a character (no key is a part of one) */
#define HIST_MAX  50
#define IDLE_MS   300       /* how often lineedit_idle is asked */
#define HEAD_MAX  40        /* rows above the text, in the block at the bottom */

#define K_EOF     (-2)      /* le_getc: stdin closed */
#define K_RESIZE  (-3)      /* le_getc: the terminal changed size */

typedef struct {
    size_t at;              /* byte offset where the row starts */
    int w;                  /* columns it takes, prompt included */
} le_row_t;

typedef struct {
    strbuf_t *b;            /* the text (without the "!" of a shell command) */
    size_t cur;             /* cursor: a byte offset in it */
    int bash;               /* 1: a shell command: "!" is the prompt */
    const char *lead;       /* lineedit_answer: its prompt; NULL: "> " or "! " */
    int lead_w;             /* the columns of lead */
    int shown;              /* 1: drawn, and up says where its first row is */
    int up;                 /* rows from the first row shown down to the cursor */
    int top;                /* first row shown (taller than the screen) */
    int hpos;               /* history entry shown; g_hist_n: what was typed */
    char *draft;            /* what was typed, while going through history */

    /* Above the text while a turn runs (le_head) */
    char spin[SPINNER_ROW]; /* the spinner's row */
    int spin_w;
    int gap;                /* a blank row above it */
    int head;               /* rows above the text, as drawn, and their columns */
    int head_w[HEAD_MAX];

    /* Layout at the last width (le_layout) */
    le_row_t *rows;         /* where each row starts, and its columns */
    int nrows;
    int rows_cap;
    int crow;               /* cursor row and column */
    int ccol;

    /* The last drawing: the way back up after a resize, and its shape */
    int drawn_w;
    int drawn_lines;        /* rows shown */
    int stale;              /* resized: the screen may not match it */
    int drawn_top;
    int drawn_crow;
    int drawn_ccol;
    int drawn_up;
} le_t;

static strbuf_t g_text;
static le_t g_e;
static strbuf_t g_sent;                 /* sent, not taken yet: as le_save has them, each with its NUL */
static strbuf_t g_rows;                 /* its last rows as drawn (a long text takes time to lay out), */
static int g_rows_w[HEAD_MAX];          /* their columns, */
static int g_rows_n = -1;               /* how many (-1: g_sent changed), */
static int g_rows_width;                /* and what they were made for */
static int g_rows_room;
static double g_key_ms = 0;             /* when a key was typed while a turn runs */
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

static long g_ahead;         /* bytes typed before the input opened, unread */
static int g_was_ahead;     /* the last byte read was one of them */
static int g_paste;         /* in a paste (it can come in parts); 2: right after a \r */

/* An Enter typed before the input opened sends, it is no paste. */
static void le_count_ahead(void)
{
    int queued = 0;

    if (ioctl(STDIN_FILENO, FIONREAD, &queued) != 0 || queued < 0) queued = 0;
    g_ahead = queued;
}

/*
 * Keys one at a time, no echo, Ctrl-C and Ctrl-Z as bytes. Output is
 * left as it is ("\n" still starts a new line). TCSANOW keeps whatever
 * was typed ahead. Returns 1 if echo was off (term_echo), 0 if not, or -1.
 */
static int le_raw_on(void)
{
    struct termios t;
    int quiet = term_echo_handoff(&g_saved);

    if (quiet < 0) return -1;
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
    le_count_ahead();
    fputs("\033[?2004h", stdout);           /* bracketed paste on */
    return quiet;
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

/* Killed while reading: the terminal as it was, then die. */
static void on_fatal(int sig)
{
    static const char reset[] = "\033[?2004l\033[?25h";

    tcsetattr(STDIN_FILENO, TCSANOW, &g_saved);
    if (write(STDOUT_FILENO, reset, sizeof(reset) - 1) < 0) {
        /* nothing to do */
    }
    util_die(sig);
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

/* 1 if more input is waiting (or arrives within ms). A signal ends only the wait for a key. */
static int le_ready(long ms)
{
    fd_set fds;
    struct timeval tv;
    int r;

    do {
        FD_ZERO(&fds);
        FD_SET(STDIN_FILENO, &fds);
        tv.tv_sec = ms / 1000;
        tv.tv_usec = (ms % 1000) * 1000;
        r = select(STDIN_FILENO + 1, &fds, NULL, NULL, &tv);
    } while (r < 0 && errno == EINTR && !g_resize_ok);
    return r > 0;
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
            if (util_interrupted() == UTIL_CTRL_C) return 3;    /* a SIGINT from outside */
            continue;
        }
        return K_EOF;
    }
}

static int le_width(void)
{
    int w = term_width();
    return w < PROMPT_W + 2 ? PROMPT_W + 2 : w;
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
    int col = e->lead != NULL ? e->lead_w : PROMPT_W;
    int cw;
    int len;
    int brk;
    char c;

    e->nrows = 0;
    if (le_addrow(e, 0, 0) != 0) return -1;
    e->crow = 0;
    e->ccol = col;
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
            }
            if (col + cw > w - 1) {     /* no space, or still too long: here */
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

/* Row r with its prompt or indent; grey: the whole of it dimmed. */
static void le_row(const le_t *e, strbuf_t *o, int r, int grey)
{
    const char *s = e->b->data;
    size_t i = e->rows[r].at;
    size_t end;
    int wrapped;

    end = le_row_end(e, r, &wrapped);
    /* grey: all dim; else row 0's ">" bold */
    strbuf_appends(o, term_c(grey ? C_DIM : r || e->lead != NULL ? "" : C_BOLD));
    strbuf_appends(o, r ? " " : e->lead != NULL ? e->lead : e->bash ? "!" : ">");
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

/*
 * Back to the first row. Nothing is erased here: what is drawn next
 * overwrites each line and clears the rest of it (ESC[K), and le_wipe
 * clears the lines left over. Terminal.app before OS X 10.9 often did not
 * show a line written right after ESC[J (erase below) until something
 * else redrew it. After a resize the old rows may have been re-wrapped
 * onto other lines: erase below.
 */
static void le_home(le_t *e, strbuf_t *o)
{
    strbuf_appends(o, "\r");
    le_csi(o, e->up, 'A');
    if (e->stale) {
        strbuf_appends(o, "\033[J");
        e->drawn_lines = 0;
        e->stale = 0;
    }
    e->up = 0;
}

/*
 * The cursor at the start of row `from` (0: the first shown): clear the
 * rows from there to the end of the last drawing, and come back.
 */
static void le_wipe(le_t *e, strbuf_t *o, int from)
{
    int k;

    for (k = from; k < e->drawn_lines; k++) {
        if (k > from) strbuf_appends(o, "\n");
        strbuf_appends(o, "\033[K");
    }
    le_csi(o, e->drawn_lines - 1 - from, 'A');
    e->drawn_lines = 0;
}

/* Not flushed: what is erased goes out together with what replaces it. */
static void le_write(strbuf_t *o)
{
    if (o->data != NULL) fwrite(o->data, 1, o->len, stdout);
    strbuf_free(o);
}

/*
 * The messages in the first end bytes of g_sent, grey: their rows from row
 * skip on, each with its newline, into o (NULL: none), and their columns into
 * ws (NULL: nowhere). Returns how many rows they have.
 */
static int le_sent(strbuf_t *o, size_t end, int skip, int *ws)
{
    le_t t;
    strbuf_t b;
    size_t i;
    int n = 0;
    int r;

    memset(&t, 0, sizeof(t));
    memset(&b, 0, sizeof(b));
    t.b = &b;
    for (i = 0; i < end; i += b.len + 2) {
        t.bash = g_sent.data[i] == '!';
        b.data = g_sent.data + i + 1;
        b.len = strlen(b.data);
        if (le_layout(&t, le_width()) != 0) break;
        for (r = 0; r < t.nrows; r++) {
            if (n++ < skip || o == NULL) continue;
            if (ws != NULL) *ws++ = t.rows[r].w;
            le_row(&t, o, r, 1);
            strbuf_appends(o, "\033[K\n");
        }
    }
    free(t.rows);
    return n;
}

/*
 * The rows above the text while a turn runs, into o: a blank one, the
 * spinner, a blank one, the last of what was sent. None in a tiny window.
 */
static void le_head(le_t *e, strbuf_t *o)
{
    int room = term_height() - 5;       /* those three, one of text, one of output */
    int n = 0;
    int w = le_width();
    int all;

    e->head = 0;
    if (spinner_bottom == NULL || room < 0 || w < PROMPT_W + 8) return;
    if (e->gap) {
        e->head_w[n++] = 0;
        strbuf_appends(o, "\033[K\n");
    }
    e->head_w[n++] = e->spin_w;
    strbuf_appends(o, e->spin);
    e->head_w[n++] = 0;
    strbuf_appends(o, "\033[K\n\033[K\n");
    room = (room + 1) / 2 < HEAD_MAX - 3 ? (room + 1) / 2 : HEAD_MAX - 3;
    if (g_rows_n < 0 || w != g_rows_width || room != g_rows_room) {
        all = le_sent(NULL, g_sent.len, 0, NULL);
        g_rows.len = 0;
        g_rows_n = all < room ? all : room;
        le_sent(&g_rows, g_sent.len, all - g_rows_n, g_rows_w);
        g_rows_width = w;
        g_rows_room = room;
    }
    if (g_rows_n > 0) {
        strbuf_append(o, g_rows.data, g_rows.len);
        memcpy(e->head_w + n, g_rows_w, sizeof(int) * (size_t)g_rows_n);
    }
    e->head = n + g_rows_n;
}

/*
 * Draw the rows, each over the one drawn before (ESC[K clears the rest
 * of it), and clear the rows left over when there are fewer now.
 */
static void le_draw(le_t *e)
{
    strbuf_t o;
    int w = le_width();
    int all;
    int vis;
    int line;
    int r;

    if (le_layout(e, w) != 0) return;
    strbuf_init(&o);
    /* The cursor hidden while drawing; not ten times a second in a turn: it would not blink */
    if (spinner_bottom == NULL) strbuf_appends(&o, "\033[?25l");
    le_home(e, &o);
    le_head(e, &o);
    /* Rows that fit on the screen, with the blank line above */
    vis = term_height() - 1 - e->head;
    if (vis < 1) vis = 1;
    if (e->nrows <= vis) {
        vis = e->nrows;
        e->top = 0;
    } else {
        if (e->crow < e->top) e->top = e->crow;
        if (e->crow >= e->top + vis) e->top = e->crow - vis + 1;
        if (e->top > e->nrows - vis) e->top = e->nrows - vis;
    }

    for (r = e->top; r < e->top + vis; r++) {
        if (r > e->top) strbuf_appends(&o, "\n");
        le_row(e, &o, r, 0);
        strbuf_appends(&o, "\033[K");          /* the rest of the old row */
    }
    all = e->head + vis;
    if (e->drawn_lines > all) {                 /* there were more rows */
        strbuf_appends(&o, "\n");
        le_wipe(e, &o, all);
        le_csi(&o, 1, 'A');
    }
    e->drawn_lines = all;
    line = e->crow - e->top;
    le_csi(&o, vis - 1 - line, 'A');
    strbuf_appends(&o, "\r");
    le_csi(&o, e->ccol, 'C');
    if (spinner_bottom == NULL) strbuf_appends(&o, "\033[?25h");
    e->shown = 1;
    e->up = e->drawn_up = e->head + line;
    e->drawn_w = w;
    e->drawn_top = e->top;
    e->drawn_crow = e->crow;
    e->drawn_ccol = e->ccol;
    le_write(&o);
    fflush(stdout);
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
 * there would go up past the first row and erase the output above it.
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
 * The terminal changed size. The first row shown is e->up rows up as
 * drawn; nothing above it may be erased. If the terminal got narrower and
 * is known to re-wrap old lines, each row may now take more lines: count
 * the way up again from the last drawing, at the width it was drawn at.
 * Elsewhere the distance stays as drawn: a terminal that re-wraps
 * unannounced keeps a stale piece of the old rows above the new ones,
 * but nothing else is lost.
 */
static void le_resized(le_t *e)
{
    int w = le_width();
    int r;
    int up;

    g_winch = 0;
    if (!e->shown) return;
    e->stale = 1;                   /* the terminal may have cut the rows */
    e->up = e->drawn_up;
    if (w >= e->drawn_w || !le_rewraps()) return;
    up = 0;
    for (r = 0; r < e->head; r++) up += le_reflowed(e->head_w[r], w);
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
    le_wipe(e, &o, 0);
    e->shown = 0;
    le_write(&o);
}

void (*lineedit_clear)(void);

/* Ctrl-L: erased, then the screen cleared as /clear does it. */
static void le_clear(le_t *e)
{
    le_erase(e);
    if (lineedit_clear != NULL) lineedit_clear();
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

/* Insert text at the cursor; a "!" typed (or pasted) first is the prompt. */
static void le_insert(le_t *e, const char *s, size_t n)
{
    size_t tail = e->b->len - e->cur;

    if (e->cur == 0 && !e->bash && e->lead == NULL && n == 1 && *s == '!') {
        e->bash = 1;
        return;
    }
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
        c = le_getc(CHAR_MS);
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

/* A copy of the input for the history: its prompt (">" or "!"), then the text. */
static char *le_save(const le_t *e)
{
    char *s = (char *)malloc(e->b->len + 2);

    if (s == NULL) return NULL;
    s[0] = e->bash ? '!' : '>';
    if (e->b->len > 0) memcpy(s + 1, e->b->data, e->b->len);
    s[e->b->len + 1] = '\0';
    return s;
}

/* The input as le_save kept it (NULL: empty). */
static void le_set(le_t *e, const char *s)
{
    le_delete(e, 0, e->b->len);
    e->bash = s != NULL && s[0] == '!';
    if (s != NULL) strbuf_appends(e->b, s + 1);
    e->cur = e->b->len;
}

/* Up or down one row, at the same column if the row is long enough. */
static void le_row_move(le_t *e, int r)
{
    size_t i;
    size_t end;
    int wrapped;
    int col = r == 0 && e->lead != NULL ? e->lead_w : PROMPT_W;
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
            e->draft = le_save(e);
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

static void le_hist_add(char *copy)
{
    if (g_hist_n > 0 && strcmp(g_hist[g_hist_n - 1], copy) == 0) {
        free(copy);
        return;
    }
    if (g_hist_n == HIST_MAX) {
        free(g_hist[0]);
        memmove(g_hist, g_hist + 1, sizeof(g_hist[0]) * (HIST_MAX - 1));
        g_hist_n--;
    }
    g_hist[g_hist_n++] = copy;
}

/* Enter: the text goes to g_sent, and into the history unless it is a "!" alone. */
static void le_send(le_t *e)
{
    char *s = le_save(e);

    if (s != NULL) {
        strbuf_append(&g_sent, s, strlen(s) + 1);
        g_rows_n = -1;
        if (s[1] != '\0') le_hist_add(s);
        else free(s);
    }
    le_set(e, NULL);
    e->hpos = g_hist_n;
}

static void le_vertical(le_t *e, int dir)
{
    if (le_layout(e, le_width()) != 0) return;
    if (dir < 0 && e->crow > 0) {
        le_row_move(e, e->crow - 1);
    } else if (dir > 0 && e->crow + 1 < e->nrows) {
        le_row_move(e, e->crow + 1);
    } else if (e->lead == NULL) {
        le_history(e, dir);
    }
}

/* After ESC [ or ESC O: its first two numbers into p; returns the byte that ends it. */
static int le_sequence(int *p, long ms)
{
    int np = 0;
    int c;

    p[0] = p[1] = 0;
    for (;;) {
        c = le_getc(ms);
        if (c >= '0' && c <= '9') {
            if (p[np] < 1000) p[np] = p[np] * 10 + (c - '0');
        } else if (c == ';') {
            np = 1;
        } else if (c < 0x20 || c > 0x3f) {
            return c;                   /* the final byte (or none came) */
        }
    }
}

/*
 * In a paste, which ends with ESC [ 201 ~: c and what is there already.
 * Newlines (\r, \n or \r\n) are kept as \n, other sequences (colours) are
 * dropped. The rest may come later.
 */
static void le_paste(le_t *e, int c)
{
    int p[2];

    for (; c >= 0 && g_paste; c = g_paste ? le_getc(0) : -1) {
        if (c == 27) {
            if (le_getc(1000) == '[' && le_sequence(p, 1000) == '~' && p[0] == 201) g_paste = 0;
        } else if (c != '\n' || g_paste != 2) {
            g_paste = c == '\r' ? 2 : 1;
            if (c == '\r' || c == '\n') le_insert(e, "\n", 1);
            else le_insert_char(e, c);
        } else {
            g_paste = 1;
        }
    }
}

/* After ESC: Alt-key, or a CSI / SS3 sequence (arrows, Home, paste...). */
static void le_escape(le_t *e)
{
    int c = le_getc(ESC_MS);
    int p[2];
    int word;
    int alt = 0;

    if (c == 27) {                      /* Esc as Alt, then a sequence */
        alt = 1;
        c = le_getc(ESC_MS);
    }
    if (c == -1 || c == 27) {           /* Esc alone, or pressed again and again */
        if (spinner_bottom != NULL || e->lead != NULL) util_esc = UTIL_ESC;
    } else if (c == '\r' || c == '\n') {
        le_insert(e, "\n", 1);          /* Alt-Enter */
    } else if (c == 'b' || c == 'B') {
        e->cur = le_word_left(e, e->cur);
    } else if (c == 'f' || c == 'F') {
        e->cur = le_word_right(e, e->cur);
    } else if (c == 127 || c == 8) {
        le_delete(e, le_word_left(e, e->cur), e->cur);
    } else if (c == '[' || c == 'O') {
        c = le_sequence(p, ESC_MS);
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
            else if (p[0] == 200) g_paste = 1;
            break;
        default:
            break;
        }
    }
}

/* Suspend (Ctrl-Z): the terminal as it was, then the input again. */
static void le_suspend(le_t *e)
{
    le_erase(e);
    le_raw_off();
    kill(getpid(), SIGTSTP);
    le_raw_on();
    putchar('\n');                 /* below the shell's lines after fg */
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

int lineedit_typed;
int lineedit_shell;
int (*lineedit_idle)(void);

/* One key. Returns an LE_* result, or -1 to keep reading. */
static int le_key(le_t *e, int c)
{
    if (c == 3) g_paste = 0;            /* its end got lost */
    if (g_paste && c >= 0) {
        le_paste(e, c);
        return -1;
    }
    switch (c) {
    case K_EOF:
        le_erase(e);
        return LE_EOF;
    case 1: e->cur = le_bol(e); break;                      /* Ctrl-A */
    case 2: e->cur = le_prev(e, e->cur); break;             /* Ctrl-B */
    case 3:                                                 /* Ctrl-C */
        if (e->lead == NULL && (e->b->len > 0 || e->bash)) {
            le_set(e, NULL);
            e->hpos = g_hist_n;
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
        if (e->cur == 0) e->bash = 0;   /* the "!" before the text */
        le_delete(e, le_prev(e, e->cur), e->cur);
        break;
    case 11: le_delete(e, e->cur, le_eol(e)); break;        /* Ctrl-K */
    case 12:                                                /* Ctrl-L */
        if (spinner_bottom == NULL && e->lead == NULL) le_clear(e);
        break;
    case 14: le_vertical(e, 1); break;                      /* Ctrl-N */
    case 16: le_vertical(e, -1); break;                     /* Ctrl-P */
    case 10:                                                /* Ctrl-J */
        if (e->lead == NULL) {
            le_insert(e, "\n", 1);
            break;
        }
        /* fall through */
    case 13:                                                /* Enter */
        if (e->cur > 0 && e->b->data[e->cur - 1] == '\\') {
            e->b->data[e->cur - 1] = '\n';
        } else if (e->lead == NULL && !g_was_ahead && le_ready(0)) {
            le_insert(e, "\n", 1);      /* more right behind: a paste */
        } else if ((c = le_trim(e)) || e->bash || e->lead != NULL) {
            if (!c) le_delete(e, 0, e->b->len);     /* "!" alone: the caller explains */
            if (e->lead == NULL) le_send(e);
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

/*
 * The block at the bottom while a turn runs (see spinner_bottom): the keys
 * typed since the last call, then what changed is drawn.
 */
static void le_bottom(const char *row, int w, int gap)
{
    static double last;
    double now = util_now_ms();
    le_t *e = &g_e;
    strbuf_t o;
    int all;
    int c;

    if (now - last > 200) {
        le_count_ahead();           /* typed while the program was busy, */
        if (g_ahead > (now - last) / 20) g_ahead = 0;   /* or too fast for that: a paste */
    }
    last = now;
    if (term_resumed) {             /* the shell wrote below it: a new one from here */
        term_resumed = 0;
        e->shown = e->up = e->drawn_lines = 0;
        if (!gap) putchar('\n');    /* the blank line above is not there */
    }
    if (g_winch || (e->shown && le_width() != e->drawn_w)) {
        le_resized(e);              /* (the size can be there before its signal) */
    }
    if (row == NULL) {
        if (e->shown) le_erase(e);
        return;
    }
    all = !e->shown || e->stale || gap != e->gap;
    while (util_key_fd >= 0 && le_ready(0)) {
        c = le_getc(0);
        if (c == K_EOF) {
            util_key_fd = -1;       /* the next reading sees it too */
            break;
        }
        le_key(e, c);
        g_key_ms = util_now_ms();
        all = 1;
    }
    if (!all && strcmp(row, e->spin) == 0) return;
    util_strncpy_safe(e->spin, row, sizeof(e->spin));
    e->spin_w = w;
    e->gap = gap;
    if (all) {
        le_draw(e);
    } else if (e->head > 0) {       /* the spinner's row alone */
        strbuf_init(&o);
        le_csi(&o, e->up - gap, 'A');
        strbuf_appendf(&o, "\r%s\033[K", row);
        le_csi(&o, e->up - gap, 'B');
        strbuf_appends(&o, "\r");
        le_csi(&o, e->drawn_ccol, 'C');
        e->head_w[gap] = w;
        le_write(&o);
        fflush(stdout);
    }
}

int lineedit_turn(int on)
{
    struct sigaction sa;
    int was = spinner_bottom != NULL;

    if (on == was) return was;
    g_e.b = &g_text;
    if (on) {
        memset(&sa, 0, sizeof(sa));
        sigemptyset(&sa.sa_mask);
        sa.sa_handler = on_winch;
        sa.sa_flags = SA_RESTART;       /* a write cut short would lose output */
        sigaction(SIGWINCH, &sa, &g_old_sig[0]);
        g_winch = 0;
        le_count_ahead();
        util_key_fd = STDIN_FILENO;
        spinner_bottom = le_bottom;
    } else {
        /* A "/" command runs next, and may ask: not in the middle of a word */
        if (g_sent.len > 0 && g_sent.data[1] == '/') lineedit_settle();
        spinner_lift();
        spinner_bottom = NULL;
        util_key_fd = -1;
        sigaction(SIGWINCH, &g_old_sig[0], NULL);
    }
    return was;
}

void lineedit_settle(void)
{
    while (spinner_bottom != NULL && util_now_ms() - g_key_ms < (g_paste ? 10000.0 : 1000.0)
           && util_sleep_ms(100) == 0) {
    }
    g_paste = 0;
}

int lineedit_waiting(void)
{
    size_t i;

    for (i = 0; i < g_sent.len; i += strlen(g_sent.data + i) + 1) {
        if (g_sent.data[i] != '!' && g_sent.data[i + 1] != '/') return 1;
    }
    return 0;
}

int lineedit_take(strbuf_t *out, int all)
{
    const char *p = g_sent.data;
    size_t i = 0;
    strbuf_t o;
    int n;

    while (i < g_sent.len) {
        int shell = p[i] == '!';
        int command = shell || p[i + 1] == '/';

        if (command && (i > 0 || !all)) break;
        if (i > 0) strbuf_append(out, "\n", 1);
        strbuf_appends(out, p + i + !shell);        /* the caller sees the "!" */
        lineedit_shell = shell;
        i += strlen(p + i) + 1;
        if (command) break;
    }
    if (i == 0) return 0;
    if (!all) {                         /* below the output, after a blank line */
        spinner_stop();
        if (!spinner_blank()) putchar('\n');
    }
    strbuf_init(&o);
    le_home(&g_e, &o);                  /* typed just now: where it was typed */
    n = le_sent(&o, i, 0, NULL);
    le_wipe(&g_e, &o, n);
    g_e.shown = 0;
    le_write(&o);
    fflush(stdout);
    g_rows_n = -1;
    g_sent.len -= i;
    memmove(g_sent.data, g_sent.data + i, g_sent.len + 1);
    return 1;
}

/* The keys, until one ends it. */
static int le_loop(le_t *e)
{
    int rc = -1;
    int idle;
    int c;

    g_winch = 0;
    le_signals(1);
    while (rc < 0) {
        idle = -1;
        if (lineedit_idle != NULL && e->lead == NULL && !g_paste && !le_ready(0)) {
            idle = lineedit_idle();
        }
        if (idle > 0) {
            if (e->shown) le_erase(e);
            rc = LE_WAKE;
            break;
        }
        if (g_winch) le_resized(e);     /* came while a key was handled */
        if (!e->shown || e->stale) le_draw(e);
        g_resize_ok = 1;
        c = le_getc(idle < 0 ? -1 : IDLE_MS);
        g_resize_ok = 0;
        if (c == -1) {                  /* no key */
            if (!util_interrupted()) continue;
            util_clear_interrupt();
            c = 3;
        }
        if (c != 3 && c != K_RESIZE) lineedit_typed = 1;
        rc = le_key(e, c);
        if (e->lead != NULL && util_esc) rc = LE_INTR;
        if (rc < 0 && !le_ready(0)) le_draw(e);
    }
    le_signals(0);
    return rc;
}

int lineedit_read(strbuf_t *out)
{
    int rc;

    g_e.b = &g_text;
    strbuf_init(out);
    lineedit_typed = 0;
    if (lineedit_take(out, 1)) {    /* sent while the last turn ran */
        term_echo(1);
        return LE_OK;
    }
    if (le_raw_on() < 0) return LE_FAIL;
    rc = le_loop(&g_e);
    if (rc == LE_OK && !lineedit_take(out, 1)) out->oom = 1;    /* the caller reports it */
    le_raw_off();
    return rc;
}

int lineedit_answer(const char *lead, int w, strbuf_t *out)
{
    le_t e;
    int quiet;
    int rc;

    memset(&e, 0, sizeof(e));
    strbuf_init(out);
    strbuf_appends(out, "");
    e.b = out;
    e.lead = lead;
    e.lead_w = w;
    quiet = le_raw_on();
    if (quiet < 0) return LE_FAIL;
    rc = le_loop(&e);
    e.cur = out->len;
    le_draw(&e);                    /* it stays, and the output goes on below */
    putchar('\n');
    le_raw_off();
    if (quiet) term_echo(0);
    if (rc == LE_INTR && !util_interrupted()) raise(SIGINT);    /* Ctrl-C came as a key */
    free(e.rows);
    return rc;
}
