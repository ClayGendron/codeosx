/*
 * markdown.c - Markdown output, streamed line by line, with syntax highlighting
 *
 * Text is rendered one complete line at a time, whether it arrives whole
 * (md_print) or in pieces (md_stream_*): both go through md_line, so they
 * print the same thing. Nothing waits for a block to end: each line of a
 * fenced code block is highlighted as it arrives (syntax.c keeps the lexer
 * state between lines). A table is the exception: its rows are kept until
 * the line after it, then it is printed once (output is never redrawn), its
 * columns as wide as their widest cell if that fits, else narrower with the
 * text wrapped inside the cells.
 *
 * Prose is word-wrapped at TERM_TEXT columns (or the terminal width if that
 * is narrower; it is read again for each output line), and tables are no
 * wider than that. Code blocks are never wrapped, and in prose a word too
 * long for a line (a URL) is kept whole. A paragraph that comes as one long line is not held back until it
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

/* AI message prefix and continuation margin */
#define AI_PREFIX    "* "
#define AI_MARGIN    "  "
#define MARGIN_W     2

/* Tables: rows and columns rendered as one table */
#define TABLE_ROWS 100
#define TABLE_COLS 20
#define CELL_WORD  12       /* narrower columns only break words longer than this */
#define CELL_PIECE 1024     /* bytes of a word laid out at a time */
#define PIPE       '\001'   /* an escaped \| in a stored row (model text has no such byte) */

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
 * `code` only another backtick counts, and stars before a space open nothing
 * ("2 * 3"). Closing bold or italic resets all attributes, so the other one
 * is turned back on.
 */
static const char *md_mark(md_fmt_t *f, const char *t, int i, int len, int *n)
{
    int two;
    int end;

    *n = 1;
    if (t[i] == '`') {
        f->code = !f->code;
        return f->code ? C_CYAN : C_RESET;
    }
    if (f->code || t[i] != '*') {
        return NULL;
    }
    two = i + 1 < len && t[i + 1] == '*';
    end = i + 1 + two;
    if ((end >= len || t[end] == ' ')
        && (!(two ? f->bold : f->italic) || i == 0 || t[i - 1] == ' ')) {
        return NULL;
    }
    if (two) {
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
        if (out != NULL) strbuf_append(out, t[i] == PIPE ? "|" : t + i, n);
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
    } else {
        spinner_lift();
        if (st->blank) putchar('\n');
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
    spinner_lift();             /* (above the first line md_gap did it) */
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

/* Prose wraps at the terminal's width now (it may have changed), at most TERM_TEXT. */
static void md_width(md_state_t *st)
{
    st->width = term_text_width();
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

/* The cells of one table row (trimmed). */
typedef struct {
    int start[TABLE_COLS];
    int len[TABLE_COLS];
    int n;
    int is_sep;         /* a separator row: |---|:-:| */
} md_row_t;

/*
 * Parse row r, t[0..len) (it starts with '|' after the indent). A separator
 * has only -, : and spaces, and 3 or more in each cell unless it is below
 * the header (| - | is a cell with a dash).
 */
static void md_table_row(const char *t, int len, md_row_t *row, int r)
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
        row->len[row->n] = ce - cs + 1;
        for (k = cs; k < cs + row->len[row->n]; k++) {
            if (t[k] != '-' && t[k] != ':' && t[k] != ' ') row->is_sep = 0;
        }
        if (r != 1 && row->len[row->n] < 3) row->is_sep = 0;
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

/* A cell being printed: its text, how far it is, the formatting open there. */
typedef struct {
    const char *t;
    int len;
    int pos;
    md_fmt_t f;
} md_cell_t;

/* Column widths that show t[0..len) on one line (*w), and without breaking a word (*lng). */
static void md_measure(const char *t, int len, int *w, int *lng)
{
    md_fmt_t f;
    int i = 0;
    int k;
    int n;

    memset(&f, 0, sizeof(f));
    n = md_inline(&f, NULL, t, len);
    if (n > *w) *w = n;
    memset(&f, 0, sizeof(f));
    while (i < len) {
        for (k = i; k < len && t[k] != ' ' && t[k] != '\t'; k++) {
        }
        n = md_inline(&f, NULL, t + i, k - i);
        if (n > *lng) *lng = n;
        i = k + 1;
    }
}

/*
 * Make n columns fit in room, the widest first. Returns 0 if they do as
 * they are, 1 if the text must wrap, 2 if words of up to CELL_WORD columns
 * must be broken.
 */
static int md_fit(int *w, const int *lng, int n, int room)
{
    int sum = 0;
    int pass = 0;
    int best;
    int least;
    int c;

    for (c = 0; c < n; c++) {
        if (w[c] > room + 1) w[c] = room > 0 ? room + 1 : 1;
        sum += w[c];
    }
    if (sum <= room) return 0;
    while (sum > room && pass < 3) {
        best = -1;
        for (c = 0; c < n; c++) {
            least = pass == 2 ? 1 : pass == 1 && lng[c] > CELL_WORD ? CELL_WORD : lng[c];
            if (w[c] > least && (best < 0 || w[c] > w[best])) best = c;
        }
        if (best < 0) {
            pass++;
        } else {
            w[best]--;
            sum--;
        }
    }
    return pass < 2 ? 1 : 2;
}

/* The next words of the cell that fit in w columns, into st->out; their width. */
static int md_cell(md_state_t *st, md_cell_t *c, int w)
{
    const char *t = c->t;
    const char *code;
    md_fmt_t f;
    int used = 0;
    int j;
    int k;
    int n;
    int cw;

    if (c->pos > 0) {           /* on from the line above */
        if (c->f.bold) strbuf_appends(&st->out, C_BOLD);
        if (c->f.italic) strbuf_appends(&st->out, C_ITALIC);
        if (c->f.code) strbuf_appends(&st->out, C_CYAN);
    }
    while (c->pos < c->len) {
        for (j = c->pos; j < c->len && (t[j] == ' ' || t[j] == '\t'); j++) {
        }
        for (k = j; k < c->len && k < j + CELL_PIECE && t[k] != ' ' && t[k] != '\t'; k++) {
        }
        if (k == j + CELL_PIECE) {      /* not inside a character or a ** */
            while (k > j + 1 && ((t[k] & 0xC0) == 0x80 || t[k] == '*')) k--;
        }
        f = c->f;
        cw = md_inline(&f, NULL, t + j, k - j);
        n = used > 0 ? j - c->pos : 0;
        if (used + n + cw <= w) {
            md_put_spaces(st, n);
            md_inline(&c->f, &st->out, t + j, k - j);
            used += n + cw;
            c->pos = k;
            continue;
        }
        if (used > 0) break;
        /* A word longer than the column: as much of it as fits */
        for (c->pos = j; c->pos < k; c->pos += n) {
            code = md_mark(&c->f, t, c->pos, k, &n);
            if (code != NULL) {
                strbuf_appends(&st->out, code);
                continue;
            }
            cw = term_cp_width(term_utf8_next(t + c->pos, (size_t)(k - c->pos), &n));
            if (used > 0 && used + cw > w) break;
            strbuf_append(&st->out, t[c->pos] == PIPE ? "|" : t + c->pos, n);
            used += cw;
        }
        break;
    }
    return used;
}

/* A row of n cells: as many output lines as its longest cell needs. */
static void md_table_line(md_state_t *st, md_cell_t *cell, const int *w, int n)
{
    int more;
    int c;

    do {
        more = 0;
        md_put_margin(st);
        strbuf_appends(&st->out, C_DIM "|" C_RESET);
        for (c = 0; c < n; c++) {
            strbuf_append(&st->out, " ", 1);
            md_put_spaces(st, w[c] - md_cell(st, &cell[c], w[c]) + 1);
            strbuf_appends(&st->out, C_RESET C_DIM "|" C_RESET);
            if (cell[c].pos < cell[c].len) more = 1;
        }
        md_endline(st);
    } while (more);
}

/* A +-----+---+ border. */
static void md_table_border(md_state_t *st, const int *w, int n)
{
    int c;
    int k;

    md_put_margin(st);
    strbuf_appends(&st->out, C_DIM "+");
    for (c = 0; c < n; c++) {
        for (k = 0; k < w[c] + 2; k++) strbuf_append(&st->out, "-", 1);
        strbuf_append(&st->out, "+", 1);
    }
    strbuf_appends(&st->out, C_RESET);
    md_endline(st);
}

static void md_set_cell(md_cell_t *cell, const char *t, const md_row_t *row, int c)
{
    memset(cell, 0, sizeof(*cell));
    if (c < row->n) {
        cell->t = t + row->start[c];
        cell->len = row->len[c];
    }
}

/*
 * The table received, printed whole between two borders, no wider than
 * prose. If its cells must wrap, a border goes below every row. With too
 * many columns for that, each row becomes a block of "header | cell" lines
 * (just the cells if it has no header). more: its next rows follow, below
 * the header again.
 */
static void md_table_end(md_state_t *st, int more)
{
    md_row_t head;
    md_row_t row;
    md_cell_t cell[TABLE_COLS];
    int w[TABLE_COLS];
    int lng[TABLE_COLS];
    const char *ht;
    const char *t;
    int len;
    int has;                /* it has a header, and rows below */
    int n = 0;              /* columns printed */
    int flip = 0;           /* 1: a block for each row */
    int fit;
    int r;
    int c;
    int k;

    if (st->tbl_rows == 0 || st->tbl.oom) {     /* out of memory: dropped */
        strbuf_free(&st->tbl);
        st->tbl_rows = 0;
        return;
    }
    md_width(st);
    row.is_sep = 0;
    if (st->tbl_rows > 2) {
        t = md_tbl_line(st, 1, &len);
        md_table_row(t, len, &row, 1);
    }
    has = row.is_sep;
    ht = md_tbl_line(st, 0, &len);
    md_table_row(ht, len, &head, 0);
    for (;;) {
        for (c = 0; c < TABLE_COLS; c++) w[c] = lng[c] = 3;
        for (r = 0; r < st->tbl_rows; r++) {
            t = md_tbl_line(st, r, &len);
            md_table_row(t, len, &row, r);
            if (!flip && row.n > n) n = row.n;
            if (row.is_sep) continue;
            for (c = 0; c < row.n; c++) {
                k = flip ? has && r > 0 : c;
                md_measure(t + row.start[c], row.len[c], &w[k], &lng[k]);
            }
        }
        fit = md_fit(w, lng, n, st->width - MARGIN_W - 1 - 3 * n);
        if (flip || fit < 2 || n < 3
            || (!has && MARGIN_W + 1 + 4 * n <= st->width)) break;
        flip = 1;
        n = 1 + has;
    }
    md_gap(st);
    md_table_border(st, w, n);
    for (r = flip && has; r < st->tbl_rows; r++) {
        t = md_tbl_line(st, r, &len);
        md_table_row(t, len, &row, r);
        if (row.is_sep) {
            if (fit == 0 && !flip) md_table_border(st, w, n);
            continue;
        }
        if (flip) {
            for (c = 0; c < row.n || (has && c < head.n); c++) {
                if (has) md_set_cell(&cell[0], ht, &head, c);
                md_set_cell(&cell[has], t, &row, c);
                md_table_line(st, cell, w, n);
            }
        } else {
            for (c = 0; c < n; c++) md_set_cell(&cell[c], t, &row, c);
            md_table_line(st, cell, w, n);
        }
        if (fit > 0 || flip) md_table_border(st, w, n);
    }
    if (fit == 0 && !flip) md_table_border(st, w, n);
    st->blank = more;
    st->tbl_rows = more && has ? 2 : 0;
    st->tbl.len = more && has ? (size_t)(md_tbl_line(st, 2, &len) - st->tbl.data) : 0;
    st->tbl.data[st->tbl.len] = '\0';
}

static void md_table_add(md_state_t *st, const char *t, int len)
{
    int i;
    int k;

    if (st->tbl_rows == TABLE_ROWS) md_table_end(st, 1);
    if (st->tbl_rows == 0) md_reset_fmt(st);
    for (i = 0; i < len; i = k + 2) {
        for (k = i; k < len && !(t[k] == '\\' && k + 1 < len && t[k + 1] == '|'); k++) {
        }
        strbuf_append(&st->tbl, t + i, k - i);
        if (k < len) strbuf_append(&st->tbl, "\001", 1);        /* PIPE */
    }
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
    if (st->tbl_rows > 0) md_table_end(st, 0);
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
    if (st->tbl_rows > 0 && k != K_TABLE) md_table_end(st, 0);
    if (k == K_BLANK || k == K_RULE) {  /* a rule is not drawn: a blank line */
        if (st->started) st->blank = 1;
        if (k == K_BLANK) md_reset_fmt(st);
    } else if (k == K_FENCE) {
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
    int plain_nl;           /* blank lines not printed yet: the next text does it */
    int plain_rows;         /* rows of a line still arriving were printed, each on its own */
} g_md;

/*
 * Append text without control characters other than newline and tab: C0,
 * DEL, and C1 (U+0080 to U+009F, 0xC2 and a byte below 0xA0). A 0xC2 without
 * its second byte goes too: with the markup after it gone, it could meet one.
 */
static void md_append_clean(strbuf_t *sb, const char *text, size_t len)
{
    size_t i;
    unsigned char c = 0;
    int lead;                       /* the byte before is 0xC2 */
    int ctl = 0;

    while (len > 0) {
        lead = sb->len > 0 && sb->data[sb->len - 1] == '\xc2';
        for (i = 0; i < len; i++) {
            c = (unsigned char)text[i];
            ctl = c < 0x20 ? c != '\n' && c != '\t' : c == 0x7f;
            if (ctl || (lead && (c < 0xA0 || c > 0xBF))) break;
            lead = c == 0xC2;
        }
        strbuf_append(sb, text, i);
        if (i < len) {
            if (!ctl && sb->len > 0) sb->data[--sb->len] = '\0';    /* the 0xC2 */
            if (ctl || (c & 0xE0) == 0x80) i++;     /* else look at c again */
        }
        text += i;
        len -= i;
    }
}

/* Plain mode: the raw text, a line at a time, control characters as ^X. */
static void md_plain_out(const char *s, size_t n)
{
    if (n == 0) return;
    if (n == 1 && *s == '\n' && !g_md.plain_col) {
        g_md.plain_nl++;
        return;
    }
    md_gap(&g_md.st);
    for (; g_md.plain_nl > 0; g_md.plain_nl--) putchar('\n');
    term_safe_n(s, n);
    g_md.plain_col = s[n - 1] != '\n';
}

/*
 * The spinner and the prompt below need a line of their own, so the rows that
 * the line p[0..n) fills are printed as lines, broken at a space if there is
 * one. Returns the bytes used: what is left is shorter than a row.
 */
static size_t md_plain_rows(const char *p, size_t n)
{
    size_t done = 0;
    size_t cut;
    size_t i;
    int w = term_width();
    int col;
    int len;

    for (;; done = cut) {
        for (i = cut = done, col = 0; i < n; i += (size_t)len) {
            if (p[i] == ' ' && i > done && p[i - 1] != ' ') cut = i;
            col += term_cp_width(term_utf8_next(p + i, n - i, &len));
            if (p[i] == '\t') col += 8;
            if (col > w && i > done) break;
        }
        if (i >= n) return done;
        i = cut > done ? cut : i;
        md_plain_out(p + done, i - done);
        md_plain_out("\n", 1);
        g_md.plain_rows = 1;
        cut = i + (cut > done);
    }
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
    if (spinner_bottom != NULL) {
        n = md_plain_rows(p, n);
    } else {
        while (n > 0 && p[n - 1] != ' ' && p[n - 1] != '\t') n--;
        md_plain_out(p, n);
    }
    if (n == 0) return;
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
            size_t k = g_md.plain_rows ? md_plain_rows(p + done, n) : 0;

            if (k < n || !g_md.plain_rows) md_plain_out(p + done + k, n + 1 - k);
            g_md.plain_rows = 0;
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
    spinner_tick();             /* below the new lines again, in the same write */
    fflush(stdout);
}

void md_stream_end(void)
{
    if (!g_md.open) return;
    if (g_md.color) {
        if (g_md.pend.len > 0) md_line(&g_md.st, g_md.pend.data, (int)g_md.pend.len);
        md_table_end(&g_md.st, 0);
        md_reset_fmt(&g_md.st);
        printf("%s", C_RESET);
    } else {
        md_plain_out(g_md.pend.data, g_md.pend.len);
        if (g_md.plain_col) putchar('\n');
        if (g_md.plain_nl > 0) md_gap(&g_md.st);
        for (; g_md.plain_nl > 0; g_md.plain_nl--) putchar('\n');
    }
    spinner_tick();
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
