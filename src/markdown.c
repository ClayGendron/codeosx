/*
 * markdown.c - Markdown output, streamed line by line, with syntax highlighting
 *
 * Text is rendered one complete line at a time, whether it arrives whole
 * (md_print) or in pieces (md_stream_*): both go through md_line, so they
 * print the same thing. Nothing waits for a block to end: each line of a
 * fenced code block is highlighted as it arrives (syntax.c keeps the lexer
 * state between lines). A table is the exception: its rows are kept until
 * the line after it, then it is printed once, its columns as wide as their
 * widest cell (output is never redrawn).
 *
 * Prose is word-wrapped at MD_WRAP columns (or the terminal width if that
 * is narrower; it is read again for each output line). Code blocks and
 * tables are never wrapped, and a word too long for a line (a URL) is kept
 * whole. A paragraph that comes as one long line is not held back until it
 * ends: each output line is printed as soon as the next word does not fit
 * on it.
 *
 * Until the first line is printed the spinner keeps running; the first
 * line takes its place, so the cursor never moves back and forth.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "markdown.h"
#include "spinner.h"
#include "term.h"
#include "util.h"
#include "syntax.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Wrap prose at this many columns, margin included */
#define MD_WRAP 90

/* AI message prefix and continuation margin */
#define AI_PREFIX    "* "
#define AI_MARGIN    "  "
#define MARGIN_W     2

/* Tables: rows and columns rendered as one table, bytes shown per cell */
#define TABLE_ROWS 100
#define TABLE_COLS 20
#define CELL_MAX   255

/* Inline formatting that is open */
typedef struct {
    char code;          /* `code` */
    char bold;          /* **bold** */
    char italic;        /* *italic* */
} md_fmt_t;

typedef struct {
    md_fmt_t fmt;
    int width;          /* wrap prose here */
    int col;            /* columns printed on the current line */
    int first_line;     /* the next line starts with the AI prefix */
    int started;        /* something visible was printed */
    int gap;            /* print a blank line before the first output */
    int blank;          /* a blank line is pending (printed before the next) */

    /* Continuation of wrapped lines: after the margin, cont_w columns */
    const char *cont;   /* NULL: spaces; else this (a dim "| ") */
    int cont_w;

    /* Prose line being built: printed an output line at a time */
    strbuf_t out;       /* the output line so far */
    int prose;          /* a prose line has begun and not ended */
    int pgap;           /* its blank line above is not printed yet */
    int base;           /* column of its first word (no wrap before it) */
    int done;           /* bytes of the source line already laid out */
    int scan;           /* bytes of it looked at for a word break */

    /* Fenced code block */
    int in_fence;
    int fence_indent;
    int fence_known;    /* the language is known: highlight */
    syntax_state_t syn;

    /* Table being received */
    strbuf_t tbl;       /* its rows as received, '\n'-terminated */
    int tbl_rows;
} md_state_t;

/* ------------------------------------------------------------------ */
/* Columns and inline formatting                                       */
/* ------------------------------------------------------------------ */

/*
 * If t[i] is an inline marker (` code, ** bold, * italic), toggle it, set
 * *n to its length and return the escape codes to print; else NULL. Inside
 * `code` only another backtick counts. Closing bold or italic resets all
 * attributes, so the other one is turned back on.
 */
static const char *md_mark(md_fmt_t *f, const char *t, int i, int len, int *n)
{
    *n = 1;
    if (t[i] == '`') {
        f->code = !f->code;
        return f->code ? C_CYAN : C_RESET;
    }
    if (f->code || t[i] != '*') {
        return NULL;
    }
    if (i + 1 < len && t[i + 1] == '*') {
        *n = 2;
        f->bold = !f->bold;
        if (f->bold) return C_BOLD;
        return f->italic ? C_RESET C_ITALIC : C_RESET;
    }
    f->italic = !f->italic;
    if (f->italic) return C_ITALIC;
    return f->bold ? C_RESET C_BOLD : C_RESET;
}

/*
 * Inline text t[0..len) with formatting state *f: append it to out (NULL
 * to only measure) and return its width in columns, markers excluded.
 */
static int md_inline(md_fmt_t *f, strbuf_t *out, const char *t, int len)
{
    const char *code;
    unsigned long cp;
    int i = 0;
    int n;
    int width = 0;

    while (i < len) {
        code = md_mark(f, t, i, len, &n);
        if (code != NULL) {
            if (out != NULL) strbuf_appends(out, code);
            i += n;
            continue;
        }
        cp = term_utf8_next(t + i, (size_t)(len - i), &n);
        if (out != NULL) strbuf_append(out, t + i, n);
        width += term_cp_width(cp);
        i += n;
    }
    return width;
}

/* Turn off inline formatting left open (a stray * should not run on). */
static void md_reset_fmt(md_state_t *st)
{
    if (st->fmt.code || st->fmt.bold || st->fmt.italic) fputs(C_RESET, stdout);
    memset(&st->fmt, 0, sizeof(st->fmt));
}

/* ------------------------------------------------------------------ */
/* Lines                                                               */
/* ------------------------------------------------------------------ */

/*
 * Before a visible line: the blank line above it, if one is due. The
 * first one takes the spinner's place, which is already a line down.
 */
static void md_gap(md_state_t *st)
{
    if (!st->started) {
        st->started = 1;
        if (!spinner_clear() && !spinner_blank() && st->gap) putchar('\n');
    } else if (st->blank) {
        putchar('\n');
    }
    st->blank = 0;
}

/* Every line is built in st->out and printed whole (prose: an output line). */
static void md_put_spaces(md_state_t *st, int n)
{
    if (n > 0) strbuf_appendf(&st->out, "%*s", n, "");
}

static void md_flush(md_state_t *st)
{
    if (st->pgap) {
        st->pgap = 0;
        md_gap(st);
    }
    if (st->out.len > 0) {
        fwrite(st->out.data, 1, st->out.len, stdout);
        st->out.len = 0;
        st->out.data[0] = '\0';
    }
}

static void md_endline(md_state_t *st)
{
    md_flush(st);
    putchar('\n');
    st->col = 0;
}

/* Prose wraps at the terminal's width now (it may have changed), at most MD_WRAP. */
static void md_width(md_state_t *st)
{
    st->width = term_width();
    if (st->width > MD_WRAP) st->width = MD_WRAP;
}

/* The margin (or the AI prefix on the first line), into st->out. */
static void md_put_margin(md_state_t *st)
{
    md_width(st);
    strbuf_appends(&st->out, st->first_line ? AI_PREFIX : AI_MARGIN);
    st->first_line = 0;
    st->col = MARGIN_W;
}

/* Wrap: print the full line, start the next with the continuation indent. */
static void md_wrap(md_state_t *st)
{
    md_endline(st);
    md_put_margin(st);
    if (st->cont != NULL) {
        strbuf_appends(&st->out, st->cont);
    } else {
        md_put_spaces(st, st->cont_w);
    }
    st->col += st->cont_w;
}

/*
 * Prose t[0..len), word-wrapped from the current column. With partial,
 * t is the start of a line still arriving: a last word with nothing after
 * it may not be whole yet, so it waits. Returns the bytes laid out (up to
 * the end of the last word taken).
 */
static int md_words(md_state_t *st, const char *t, int len, int partial)
{
    md_fmt_t f;
    int i = 0;
    int j;
    int k;
    int w;

    while (i < len) {
        for (j = i; j < len && (t[j] == ' ' || t[j] == '\t'); j++) {
        }
        if (j >= len) break;
        for (k = j; k < len && t[k] != ' ' && t[k] != '\t'; k++) {
        }
        if (partial && k == len) break;
        f = st->fmt;
        w = md_inline(&f, NULL, t + j, k - j);
        if (st->col > st->base && st->col + (j - i) + w > st->width) {
            md_wrap(st);
        } else {
            md_put_spaces(st, j - i);
            st->col += j - i;
        }
        md_inline(&st->fmt, &st->out, t + j, k - j);
        st->col += w;
        i = k;
    }
    return i;
}

/* 1 if t[0..len) opens or closes a fence: ``` or ~~~ after the indent. */
static int md_is_fence(const char *t, int len)
{
    int i = 0;

    while (i < len && i < 8 && t[i] == ' ') i++;
    return len - i >= 3 && (t[i] == '`' || t[i] == '~') && t[i + 1] == t[i]
           && t[i + 2] == t[i];
}

static void md_fence_open(md_state_t *st, const char *t, int len)
{
    char info[64];
    int i = 0;
    int n;

    while (i < len && t[i] == ' ') i++;
    st->fence_indent = i;
    i += 3;
    while (i < len && (t[i] == '`' || t[i] == '~')) i++;
    n = len - i < (int)sizeof(info) - 1 ? len - i : (int)sizeof(info) - 1;
    memcpy(info, t + i, n);
    info[n] = '\0';
    st->fence_known = syntax_begin(&st->syn, info);
    st->in_fence = 1;
    md_reset_fmt(st);
}

/* One line of a code block: highlighted, never wrapped. */
static void md_code_line(md_state_t *st, const char *t, int len)
{
    int i = 0;

    while (i < len && i < st->fence_indent && t[i] == ' ') i++;
    md_gap(st);
    md_put_margin(st);
    if (st->fence_known) {
        syntax_line(&st->syn, t + i, (size_t)(len - i), &st->out);
    } else {
        strbuf_appends(&st->out, C_DIM);
        strbuf_append(&st->out, t + i, (size_t)(len - i));
        strbuf_appends(&st->out, C_RESET);
    }
    md_endline(st);
}

/* A # header: bold (and underlined for # and ##), markers dropped. */
static void md_header(md_state_t *st, const char *t, int len, int level)
{
    int i = (int)strspn(t, " \t") + level;

    while (i < len && t[i] == ' ') i++;
    md_gap(st);
    md_reset_fmt(st);
    md_put_margin(st);
    strbuf_appends(&st->out, level <= 2 ? C_BOLD C_UNDERLINE : C_BOLD);
    for (; i < len; i++) {
        if (t[i] != '*' && t[i] != '`') strbuf_append(&st->out, t + i, 1);
    }
    strbuf_appends(&st->out, C_RESET);
    md_endline(st);
}

/* ------------------------------------------------------------------ */
/* Tables                                                              */
/* ------------------------------------------------------------------ */

/* The cells of one table row (trimmed, at most CELL_MAX bytes each). */
typedef struct {
    int start[TABLE_COLS];
    int len[TABLE_COLS];
    int n;
    int is_sep;         /* only -, : and spaces: a separator row */
} md_row_t;

/* Parse the row t[0..len) (it starts with '|' after the indent). */
static void md_table_row(const char *t, int len, md_row_t *row)
{
    int ci;
    int cell;
    int cs;
    int ce;
    int k;

    row->n = 0;
    row->is_sep = 1;
    for (ci = 0; ci < len && t[ci] != '|'; ci++) {
    }
    cell = ci + 1;
    for (ci = cell; ci <= len && row->n < TABLE_COLS; ci++) {
        if (ci < len && t[ci] != '|') continue;
        cs = cell;
        while (cs < ci && t[cs] == ' ') cs++;
        ce = ci - 1;
        while (ce >= cs && t[ce] == ' ') ce--;
        if (ci == len && ce < cs) break;        /* nothing after the last | */
        row->start[row->n] = cs;
        row->len[row->n] = ce - cs + 1 > CELL_MAX ? CELL_MAX : ce - cs + 1;
        for (k = cs; k < cs + row->len[row->n]; k++) {
            if (t[k] != '-' && t[k] != ':' && t[k] != ' ') row->is_sep = 0;
        }
        row->n++;
        cell = ci + 1;
    }
}

/* Row r of the stored table: *len gets its length. */
static const char *md_tbl_line(md_state_t *st, int r, int *len)
{
    const char *p = st->tbl.data;
    const char *nl;

    for (;;) {
        nl = strchr(p, '\n');
        if (r-- == 0) break;
        p = nl + 1;
    }
    *len = (int)(nl - p);
    return p;
}

static void md_table_widths(md_state_t *st, int *w, int *ncols)
{
    md_row_t row;
    md_fmt_t f;
    const char *t;
    int len;
    int r;
    int c;
    int cw;

    memset(w, 0, sizeof(int) * TABLE_COLS);
    *ncols = 0;
    for (r = 0; r < st->tbl_rows; r++) {
        t = md_tbl_line(st, r, &len);
        md_table_row(t, len, &row);
        if (row.n > *ncols) *ncols = row.n;
        if (row.is_sep) continue;
        for (c = 0; c < row.n; c++) {
            memset(&f, 0, sizeof(f));
            cw = md_inline(&f, NULL, t + row.start[c], row.len[c]);
            if (cw > w[c]) w[c] = cw;
        }
    }
    for (c = 0; c < *ncols; c++) {
        if (w[c] < 3) w[c] = 3;
    }
}

/* Row r of the stored table, or a +-----+---+ border if r < 0. */
static void md_table_line(md_state_t *st, int r, const int *w, int ncols)
{
    md_row_t row;
    md_fmt_t f;
    const char *t = NULL;
    int len;
    int c;
    int k;
    int cw;

    if (r >= 0) {
        t = md_tbl_line(st, r, &len);
        md_table_row(t, len, &row);
        if (row.is_sep) r = -1;
    }
    md_put_margin(st);
    strbuf_appends(&st->out, r < 0 ? C_DIM "+" : C_DIM "|" C_RESET);
    for (c = 0; c < ncols; c++) {
        if (r < 0) {
            for (k = 0; k < w[c] + 2; k++) strbuf_append(&st->out, "-", 1);
            strbuf_append(&st->out, "+", 1);
            continue;
        }
        strbuf_append(&st->out, " ", 1);
        memset(&f, 0, sizeof(f));
        cw = c < row.n ? md_inline(&f, &st->out, t + row.start[c], row.len[c]) : 0;
        md_put_spaces(st, w[c] - cw + 1);
        strbuf_appends(&st->out, C_RESET C_DIM "|" C_RESET);
    }
    if (r < 0) strbuf_appends(&st->out, C_RESET);
    md_endline(st);
}

/* The table received, printed whole between two borders. */
static void md_table_end(md_state_t *st)
{
    int w[TABLE_COLS];
    int ncols;
    int r;

    if (st->tbl_rows == 0 || st->tbl.oom) {     /* out of memory: dropped */
        strbuf_free(&st->tbl);
        st->tbl_rows = 0;
        return;
    }
    md_table_widths(st, w, &ncols);
    md_gap(st);
    for (r = -1; r <= st->tbl_rows; r++) {
        md_table_line(st, r < st->tbl_rows ? r : -1, w, ncols);
    }
    st->tbl.len = 0;
    st->tbl.data[0] = '\0';
    st->tbl_rows = 0;
}

static void md_table_add(md_state_t *st, const char *t, int len)
{
    if (st->tbl_rows == TABLE_ROWS) md_table_end(st);
    if (st->tbl_rows == 0) md_reset_fmt(st);
    strbuf_append(&st->tbl, t, len);
    strbuf_appends(&st->tbl, "\n");
    st->tbl_rows++;
}

/* ------------------------------------------------------------------ */
/* One line of Markdown                                                */
/* ------------------------------------------------------------------ */

/*
 * A list marker at t[i]: "- ", "* ", "+ " or "12. ". Puts the bullet or
 * number in st->out and returns the index after the marker, or i if none.
 */
static int md_list_marker(md_state_t *st, const char *t, int len, int i)
{
    int p = i;
    int m = 0;              /* digits and the . or ), 0 for a bullet */

    if (t[p] != '-' && t[p] != '*' && t[p] != '+') {
        while (p < len && t[p] >= '0' && t[p] <= '9') p++;
        if (p == i || p - i >= 10 || p + 1 >= len || (t[p] != '.' && t[p] != ')')) {
            return i;
        }
        m = p - i + 1;
    }
    if (p + 1 >= len || t[p + 1] != ' ') return i;
    strbuf_appendf(&st->out, m ? "%*s%.*s " : "%*s" C_BOLD "*" C_RESET " ", i + 2, "",
                   m, t + i);
    st->cont_w = i + 2 + (m ? m + 1 : 2);
    st->col += st->cont_w;
    return p + 2;
}

/*
 * Begin a prose line (a paragraph, quote or list item): its margin and
 * marker go in st->out. Returns the index of its first word.
 */
static int md_prose_begin(md_state_t *st, const char *t, int len)
{
    int lead;
    int i;

    lead = (int)strspn(t, " \t");      /* t[len] is a newline or the NUL */
    if (st->tbl_rows > 0) md_table_end(st);
    st->prose = 1;
    st->pgap = 1;
    md_put_margin(st);
    st->cont = NULL;
    st->cont_w = 0;
    if (t[lead] == '>' && (lead + 1 == len || t[lead + 1] == ' ')) {
        st->cont = C_DIM "|" C_RESET " ";
        st->cont_w = 2;
        strbuf_appends(&st->out, st->cont);
        st->col += 2;
        i = lead + 1 < len ? lead + 2 : lead + 1;
    } else {
        i = md_list_marker(st, t, len, lead);
        if (i == lead) {                /* plain text: keep its indent */
            md_put_spaces(st, lead);
            st->col += lead;
            st->cont_w = lead;
        }
    }
    st->base = st->col;
    return i;
}

/* The rest of the prose line t[0..len) (it has ended), from st->done. */
static void md_prose_end(md_state_t *st, const char *t, int len)
{
    md_words(st, t + st->done, len - st->done, 0);
    md_endline(st);
    st->prose = 0;
    st->done = 0;
    st->scan = 0;
}

/* What a line is (md_kind) */
#define K_PROSE  0
#define K_BLANK  1
#define K_FENCE  2
#define K_TABLE  3
#define K_RULE   4
#define K_WAIT   5      /* unfinished: cannot tell yet */
#define K_HEADER 10     /* plus the level */

/*
 * What the line t[0..len) is. With partial it is still arriving: it is
 * K_PROSE only if its first word is whole and it cannot become a header,
 * rule, fence or table row.
 */
static int md_kind(const char *t, int len, int partial)
{
    int lead = (int)strspn(t, " \t");   /* t[len] is a newline or the NUL */
    int i;
    int n;

    if (partial) {
        for (i = lead; i < len && t[i] != ' ' && t[i] != '\t'; i++) {
        }
        if (i == len) return K_WAIT;                    /* first word unfinished */
    } else if (lead == len) {
        return K_BLANK;
    }
    if (md_is_fence(t, len)) return K_FENCE;
    if (lead < 4 && t[lead] == '|') return K_TABLE;
    /* --- *** ___ : a rule */
    if (t[lead] == '-' || t[lead] == '*' || t[lead] == '_') {
        for (i = lead, n = 0; i < len && (t[i] == t[lead] || t[i] == ' '); i++) {
            if (t[i] == t[lead]) n++;
        }
        if (i == len && (partial || n >= 3)) return K_RULE;
    }
    /* # header */
    for (n = 0; lead + n < len && t[lead + n] == '#'; n++) {
    }
    if (n >= 1 && n <= 6 && (lead + n == len || t[lead + n] == ' ')) return K_HEADER + n;
    return K_PROSE;
}

/*
 * A line that has not ended: if it is prose and long enough, print the
 * output lines it has filled. The rest is laid out when more arrives.
 */
static void md_partial(md_state_t *st, const char *t, int len)
{
    int k;

    if (st->in_fence) return;
    /* Only something new with a space in it can complete a word. */
    for (k = st->scan; k < len && t[k] != ' ' && t[k] != '\t'; k++) {
    }
    st->scan = len;
    if (k == len) return;
    if (!st->prose) {
        /* Margin and markers add at most 4 columns to the bytes. */
        if (len + 4 <= st->width || md_kind(t, len, 1) != K_PROSE) return;
        st->done = md_prose_begin(st, t, len);
    }
    st->done += md_words(st, t + st->done, len - st->done, 1);
}

static void md_line(md_state_t *st, const char *t, int len)
{
    int k;

    if (st->prose) {
        md_prose_end(st, t, len);
        return;
    }
    st->scan = 0;
    if (st->in_fence) {
        if (md_is_fence(t, len)) {
            st->in_fence = 0;
        } else {
            md_code_line(st, t, len);
        }
        return;
    }
    k = md_kind(t, len, 0);
    if (st->tbl_rows > 0 && k != K_TABLE) md_table_end(st);
    if (k == K_BLANK || k == K_RULE) {  /* a rule is not drawn: a blank line */
        if (st->started) st->blank = 1;
        if (k == K_BLANK) md_reset_fmt(st);
    } else if (k == K_FENCE) {
        md_gap(st);
        md_fence_open(st, t, len);
    } else if (k == K_TABLE) {
        md_table_add(st, t, len);
    } else if (k > K_HEADER) {
        md_header(st, t, len, k - K_HEADER);
    } else {
        st->done = md_prose_begin(st, t, len);
        md_prose_end(st, t, len);
    }
}

/* ------------------------------------------------------------------ */
/* Streaming                                                           */
/* ------------------------------------------------------------------ */

static struct {
    md_state_t st;
    strbuf_t pend;          /* received, not yet rendered (no complete line) */
    int open;
    int color;
    int plain_col;          /* plain mode: the last byte out was not a newline */
} g_md;

/* Append text without control characters other than newline and tab. */
static void md_append_clean(strbuf_t *sb, const char *text, size_t len)
{
    size_t i;
    unsigned char c;

    while (len > 0) {
        for (i = 0; i < len; i++) {
            c = (unsigned char)text[i];
            if (!((c >= 0x20 && c != 0x7f) || c == '\n' || c == '\t')) break;
        }
        strbuf_append(sb, text, i);
        if (i < len) i++;           /* drop the control character */
        text += i;
        len -= i;
    }
}

/* Plain mode: the raw text, a line at a time, control characters as ^X. */
static void md_plain_out(const char *s, size_t n)
{
    if (n == 0) return;
    md_gap(&g_md.st);
    term_safe_n(s, n);
    g_md.plain_col = s[n - 1] != '\n';
}

/*
 * Plain mode: of a long line still arriving, print what fills the
 * terminal's width, up to a space (the terminal wraps it).
 */
static void md_plain_partial(void)
{
    const char *p = g_md.pend.data;
    size_t n = g_md.pend.len;

    if (n < (size_t)g_md.st.width) return;
    while (n > 0 && p[n - 1] != ' ' && p[n - 1] != '\t') n--;
    if (n == 0) return;
    md_plain_out(p, n);
    memmove(g_md.pend.data, p + n, g_md.pend.len - n + 1);
    g_md.pend.len -= n;
}

/* Render (or print) every complete line received. */
static void md_stream_pump(void)
{
    char *p = g_md.pend.data;
    char *nl;
    size_t done = 0;

    if (p == NULL) return;
    while ((nl = (char *)memchr(p + done, '\n', g_md.pend.len - done)) != NULL) {
        size_t n = (size_t)(nl - (p + done));
        if (g_md.color) {
            md_line(&g_md.st, p + done, (int)n);
        } else {
            md_plain_out(p + done, n + 1);
        }
        done += n + 1;
    }
    if (done > 0) {
        memmove(p, p + done, g_md.pend.len - done + 1);
        g_md.pend.len -= done;
    }
    /* A long line still arriving: the output lines it has filled */
    if (g_md.pend.len > 0) {
        if (g_md.color) {
            md_partial(&g_md.st, p, (int)g_md.pend.len);
        } else {
            md_plain_partial();
        }
    }
}

void md_stream_begin(void)
{
    if (g_md.open) md_stream_end();
    memset(&g_md, 0, sizeof(g_md));
    g_md.color = term_color();
    g_md.open = 1;
    g_md.st.gap = isatty(STDOUT_FILENO);
    md_width(&g_md.st);
    g_md.st.first_line = 1;
}

void md_stream_feed(const char *text, size_t len)
{
    if (!g_md.open) md_stream_begin();
    if (g_md.color) {
        md_append_clean(&g_md.pend, text, len);
    } else {
        strbuf_append(&g_md.pend, text, len);
    }
    md_stream_pump();
    fflush(stdout);
}

void md_stream_end(void)
{
    if (!g_md.open) return;
    if (g_md.color) {
        if (g_md.pend.len > 0) md_line(&g_md.st, g_md.pend.data, (int)g_md.pend.len);
        md_table_end(&g_md.st);
        md_reset_fmt(&g_md.st);
        printf("%s", C_RESET);
    } else {
        md_plain_out(g_md.pend.data, g_md.pend.len);
        if (g_md.plain_col) putchar('\n');
    }
    fflush(stdout);
    strbuf_free(&g_md.pend);
    strbuf_free(&g_md.st.tbl);
    strbuf_free(&g_md.st.out);
    g_md.open = 0;
}

int md_stream_active(void)
{
    return g_md.open;
}

/* A whole text: the same renderer, fed at once. */
void md_print(const char *text)
{
    if (text == NULL) return;
    md_stream_begin();
    md_stream_feed(text, strlen(text));
    md_stream_end();
}
