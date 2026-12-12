/*
 * markdown.c - Markdown output, whole or streamed, with syntax highlighting
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "markdown.h"
#include "term.h"
#include "util.h"
#include "syntax.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Markdown                                                            */
/* ------------------------------------------------------------------ */

/* Inline formatting that is open */
typedef struct {
    int code;           /* `code` */
    int bold;           /* **bold** */
    int italic;         /* *italic* */
} md_fmt_t;

/* Markdown rendering state */
typedef struct {
    md_fmt_t fmt;
    int line_start;
    int width;
    int col;
    int first_line;     /* First line of output (for AI prefix) */
    int needs_margin;   /* Whether to print margin before next char */
} md_state_t;

/* AI message prefix and continuation margin */
#define AI_PREFIX    "* "
#define AI_MARGIN    "  "

/* Tables: rows and columns rendered as one table, bytes shown per cell */
#define TABLE_ROWS 100
#define TABLE_COLS 20
#define CELL_MAX   255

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
 * Format t[0..len) on its own (a table cell) into out, which may be NULL
 * to only measure. Returns the visible width: the bytes that are not markers.
 */
static int md_inline(strbuf_t *out, const char *t, int len)
{
    md_fmt_t f;
    const char *code;
    int i = 0;
    int n;
    int width = 0;

    memset(&f, 0, sizeof(f));
    while (i < len) {
        code = md_mark(&f, t, i, len, &n);
        if (code != NULL) {
            if (out != NULL) strbuf_appends(out, code);
            i += n;
        } else {
            if (out != NULL) strbuf_append(out, t + i, 1);
            width++;
            i++;
        }
    }
    return width;
}

/* Print margin/prefix if needed at start of line */
static void md_ensure_margin(md_state_t *state) {
    if (state->needs_margin) {
        if (state->first_line) {
            printf("%s", AI_PREFIX);
            state->first_line = 0;
        } else {
            printf("%s", AI_MARGIN);
        }
        state->needs_margin = 0;
        state->col = 2;  /* Margin is 2 chars wide */
    }
}

/* The next output starts a new line (after the margin). */
static void md_newline_state(md_state_t *st)
{
    st->col = 0;
    st->line_start = 1;
    st->needs_margin = 1;
}

static void md_putchar(md_state_t *state, char c) {
    if (c == '\n') {
        putchar('\n');
        md_newline_state(state);
    } else {
        md_ensure_margin(state);
        putchar(c);
        state->col++;
        state->line_start = 0;
    }
}

/* Print multi-line content with margins (for code blocks, etc.) */
static void md_print_with_margin(md_state_t *state, const char *content) {
    const char *p;

    for (p = content; *p; p++) {
        md_putchar(state, *p);
    }
}

/* Index just past the end of the line holding t[i]. */
static int md_skip_line(const char *t, int len, int i)
{
    while (i < len && t[i] != '\n') i++;
    return i < len ? i + 1 : i;
}

/* 1 if p[0..n) starts with ``` */
static int md_is_fence(const char *p, size_t n)
{
    return n >= 3 && p[0] == '`' && p[1] == '`' && p[2] == '`';
}

/*
 * A ``` fenced block starting at t[i]: syntax-highlighted as a whole.
 * Returns the index after the closing fence's line (or the end).
 */
static int md_fence(md_state_t *st, const char *t, int len, int i)
{
    char lang[64];
    int lang_start;
    int lang_end;
    int code_start;
    int code_end;
    char *code;
    char *highlighted;

    /* The language name after the opening fence */
    lang_start = i + 3;
    lang_end = lang_start;
    while (lang_end < len && t[lang_end] != '\n') lang_end++;
    lang[0] = '\0';
    if (lang_end > lang_start && lang_end - lang_start < 63) {
        memcpy(lang, t + lang_start, lang_end - lang_start);
        lang[lang_end - lang_start] = '\0';
    }
    i = lang_end < len ? lang_end + 1 : lang_end;

    /* The closing ``` at a line start */
    code_start = i;
    for (code_end = code_start; code_end < len; code_end++) {
        if ((code_end == 0 || t[code_end - 1] == '\n')
            && md_is_fence(t + code_end, len - code_end)) {
            break;
        }
    }

    if (code_end > code_start) {
        code = (char *)malloc(code_end - code_start + 1);
        if (code != NULL) {
            memcpy(code, t + code_start, code_end - code_start);
            code[code_end - code_start] = '\0';
            highlighted = syntax_highlight(code, syntax_detect_language(lang));
            printf("%s", C_DIM);
            md_print_with_margin(st, highlighted != NULL ? highlighted : code);
            printf("%s", C_RESET);
            free(highlighted);
            free(code);
        }
    }

    i = code_end;
    if (i < len && t[i] == '`') {
        i = md_skip_line(t, len, i + 3);
    }
    md_newline_state(st);
    return i;
}

/* A # header line at t[i]: bold (and underlined for # and ##), no markers. */
static int md_header(md_state_t *st, const char *t, int len, int i)
{
    int level = 0;

    while (i < len && t[i] == '#') {
        level++;
        i++;
    }
    if (i < len && t[i] == ' ') i++;
    md_ensure_margin(st);
    printf("%s%s", C_BOLD, level <= 2 ? C_UNDERLINE : "");
    for (; i < len && t[i] != '\n'; i++) {
        if (t[i] != '*' && t[i] != '`') putchar(t[i]);
    }
    printf("%s\n", C_RESET);
    md_newline_state(st);
    return i < len ? i + 1 : i;
}

/* The cells of one table row (trimmed, at most CELL_MAX bytes each). */
typedef struct {
    int start[TABLE_COLS];
    int len[TABLE_COLS];
    int n;
    int is_sep;         /* only -, : and spaces: a separator row */
} md_row_t;

/* Parse the table row starting at t[i]; returns where the next line starts. */
static int md_table_row(const char *t, int len, int i, md_row_t *row)
{
    int ci;
    int cell;
    int cs;
    int ce;
    int k;

    row->n = 0;
    row->is_sep = 1;
    cell = i + 1;
    for (ci = i + 1; ci < len && t[ci] != '\n' && row->n < TABLE_COLS; ci++) {
        if (t[ci] != '|') continue;
        cs = cell;
        while (cs < ci && t[cs] == ' ') cs++;
        ce = ci - 1;
        while (ce > cs && t[ce] == ' ') ce--;
        row->start[row->n] = cs;
        row->len[row->n] = ce - cs + 1 > CELL_MAX ? CELL_MAX : ce - cs + 1;
        for (k = cs; k < cs + row->len[row->n]; k++) {
            if (t[k] != '-' && t[k] != ':' && t[k] != ' ') row->is_sep = 0;
        }
        row->n++;
        cell = ci + 1;
    }
    return md_skip_line(t, len, i);
}

/* +-----+---+ */
static void md_table_border(md_state_t *st, const int *widths, int ncols)
{
    int c;
    int k;

    md_ensure_margin(st);
    printf("%s+", C_DIM);
    for (c = 0; c < ncols; c++) {
        for (k = 0; k < widths[c] + 2; k++) putchar('-');
        putchar('+');
    }
    printf("%s\n", C_RESET);
    st->needs_margin = 1;
}

/*
 * The table (lines starting with |) at t[i], in boxes. Two passes over
 * the text: measure the columns, then render. Returns the index after it.
 */
static int md_table(md_state_t *st, const char *t, int len, int i)
{
    int widths[TABLE_COLS];
    md_row_t row;
    strbuf_t cell;
    int ncols = 0;
    int nrows = 0;
    int end = i;
    int r;
    int c;
    int w;

    memset(widths, 0, sizeof(widths));
    while (end < len && nrows < TABLE_ROWS && t[end] == '|') {
        end = md_table_row(t, len, end, &row);
        for (c = 0; c < row.n; c++) {
            w = md_inline(NULL, t + row.start[c], row.len[c]);
            if (w > widths[c]) widths[c] = w;
        }
        if (row.n > ncols) ncols = row.n;
        nrows++;
    }
    for (c = 0; c < ncols; c++) {
        if (widths[c] < 3) widths[c] = 3;
    }

    md_table_border(st, widths, ncols);
    for (r = 0; r < nrows; r++) {
        i = md_table_row(t, len, i, &row);
        if (row.is_sep) {
            md_table_border(st, widths, ncols);
            continue;
        }
        md_ensure_margin(st);
        printf("%s|%s", C_DIM, C_RESET);
        for (c = 0; c < ncols; c++) {
            strbuf_init(&cell);
            w = c < row.n ? md_inline(&cell, t + row.start[c], row.len[c]) : 0;
            printf(" %s%*s%s%s|%s", cell.data != NULL ? cell.data : "",
                   widths[c] - w + 1, "", C_RESET, C_DIM, C_RESET);
            strbuf_free(&cell);
        }
        putchar('\n');
        st->needs_margin = 1;
    }
    md_table_border(st, widths, ncols);
    md_newline_state(st);
    return end;
}

/*
 * A list marker at a line start (t[i]): "- ", "* ", indented ones, or
 * "12. ". Prints the bullet or number and returns the index after the
 * marker, or i if there is none.
 */
static int md_list_marker(md_state_t *st, const char *t, int len, int i)
{
    int p = i;
    int j;

    if (t[i] == '-' || t[i] == '*' || t[i] == ' ') {
        while (p < len && t[p] == ' ') p++;
        if (p + 1 < len && (t[p] == '-' || t[p] == '*') && t[p + 1] == ' ') {
            md_ensure_margin(st);
            for (j = 0; j < (p - i) / 2 + 1; j++) printf("  ");
            printf("%s*%s ", C_BOLD, C_RESET);
            st->line_start = 0;
            return p + 2;
        }
    } else if (t[i] >= '1' && t[i] <= '9') {
        while (p < len && t[p] >= '0' && t[p] <= '9') p++;
        if (p + 1 < len && t[p] == '.' && t[p + 1] == ' ') {
            md_ensure_margin(st);
            printf("  %.*s. ", p - i, t + i);
            st->line_start = 0;
            return p + 2;
        }
    }
    return i;
}

/*
 * Render text, continuing from *st. Callers that render a text in pieces
 * must cut it where no construct spans the cut (see the stream below).
 */
static void md_render_part(md_state_t *st, const char *t, int len)
{
    const char *code;
    int i = 0;
    int n;

    while (i < len) {
        if (st->line_start && md_is_fence(t + i, len - i)) {
            i = md_fence(st, t, len, i);
            continue;
        }
        if (t[i] == '`' && !md_is_fence(t + i, len - i)) {
            printf("%s", md_mark(&st->fmt, t, i, len, &n));
            st->line_start = 0;
            i += n;
            continue;
        }
        if (st->fmt.code) {
            md_putchar(st, t[i++]);     /* verbatim */
            continue;
        }
        if (st->line_start) {
            if (t[i] == '#') {
                i = md_header(st, t, len, i);
                continue;
            }
            if (i + 2 < len && (t[i] == '-' || t[i] == '*' || t[i] == '_')
                && t[i + 1] == t[i] && t[i + 2] == t[i]) {
                i = md_skip_line(t, len, i);        /* --- *** ___: no rule */
                md_newline_state(st);
                continue;
            }
            if (t[i] == '>' && i + 1 < len && t[i + 1] == ' ') {
                md_ensure_margin(st);
                printf("%s|%s ", C_DIM, C_RESET);
                i += 2;
                st->line_start = 0;
                st->col += 2;
                continue;
            }
            if (t[i] == '|') {
                i = md_table(st, t, len, i);
                continue;
            }
            n = md_list_marker(st, t, len, i);
            if (n != i) {
                i = n;
                continue;
            }
        }
        code = t[i] == '*' ? md_mark(&st->fmt, t, i, len, &n) : NULL;
        if (code != NULL) {
            printf("%s", code);
            st->line_start = 0;
            i += n;
            continue;
        }
        /* Word wrapping */
        if (t[i] != '\n' && st->col >= st->width - 1 && t[i] != ' ') {
            putchar('\n');
            st->col = 0;
            st->needs_margin = 1;
        }
        md_putchar(st, t[i++]);
    }
}

static void md_init(md_state_t *st)
{
    memset(st, 0, sizeof(*st));
    st->width = term_width();
    st->line_start = 1;
    st->first_line = 1;
    st->needs_margin = 1;
}

/* End a rendered text: reset formatting, finish the line. */
static void md_finish(md_state_t *st)
{
    printf("%s", C_RESET);
    if (st->col > 0) putchar('\n');
    fflush(stdout);
}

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

/*
 * Model text can echo escape sequences from files it read; strip control
 * characters before they reach the terminal. Without a colour terminal,
 * print the text as-is (it is Markdown already), control characters as ^X.
 */
void md_print(const char *text)
{
    strbuf_t clean;
    md_state_t st;

    if (text == NULL) return;
    if (!term_color()) {
        term_safe(text, 0);
        printf("\n");
        fflush(stdout);
        return;
    }
    strbuf_init(&clean);
    md_append_clean(&clean, text, strlen(text));
    if (!clean.oom) {
        md_init(&st);
        md_render_part(&st, clean.data != NULL ? clean.data : "", (int)clean.len);
        md_finish(&st);
    }
    strbuf_free(&clean);
}

/* ------------------------------------------------------------------ */
/* Streaming Markdown                                                  */
/* ------------------------------------------------------------------ */

/*
 * Text arrives in deltas cut anywhere. We render as soon as a piece can be
 * rendered on its own and look the same as in a whole-text render:
 *   - complete lines, except
 *   - a ``` fenced block is held until its closing fence (it is
 *     syntax-highlighted as a whole), and a table (lines starting with '|')
 *     until the first line after it (column widths need every row);
 *   - inside an ordinary line, everything up to the last space, unless the
 *     line starts with a character that may open a construct (#, -, *, 1.,
 *     >, |, `, indentation): those lines wait for their newline.
 * Cutting just after a space is safe: the renderer only looks one character
 * ahead, and never past a space.
 */
static struct {
    md_state_t st;
    strbuf_t pend;          /* received, not yet rendered */
    size_t scan;            /* pend[0..scan) is held (fence or table) */
    int open;
    int color;
    int in_fence;
    int in_table;
    int mid_line;           /* part of the current line is already out */
} g_md;

static void md_stream_render(size_t n)
{
    if (n == 0) return;
    md_render_part(&g_md.st, g_md.pend.data, (int)n);
    g_md.mid_line = g_md.pend.data[n - 1] != '\n';
    memmove(g_md.pend.data, g_md.pend.data + n, g_md.pend.len - n + 1);
    g_md.pend.len -= n;
    g_md.scan = g_md.scan > n ? g_md.scan - n : 0;
}

static void md_stream_pump(void)
{
    char *p;
    char *nl;
    size_t ls;
    size_t k;
    int at_start;

    for (;;) {
        ls = g_md.scan;
        p = g_md.pend.data + ls;
        nl = (char *)memchr(p, '\n', g_md.pend.len - ls);
        if (nl == NULL) break;
        at_start = ls > 0 || !g_md.mid_line;
        g_md.scan = (size_t)(nl - g_md.pend.data) + 1;
        if (g_md.in_fence) {
            if (at_start && md_is_fence(p, (size_t)(nl - p))) {
                g_md.in_fence = 0;
                md_stream_render(g_md.scan);
            }
            continue;
        }
        if (at_start && md_is_fence(p, (size_t)(nl - p))) {
            md_stream_render(ls);
            g_md.in_fence = 1;
            continue;
        }
        if (at_start && *p == '|') {
            g_md.in_table = 1;
            continue;
        }
        g_md.in_table = 0;
        md_stream_render(g_md.scan);
    }
    /* The unfinished last line. */
    if (g_md.in_fence || g_md.in_table || g_md.scan != 0 || g_md.pend.len == 0) {
        return;
    }
    p = g_md.pend.data;
    if (!g_md.mid_line && strchr("#|`>-*_+ \t0123456789", p[0]) != NULL) {
        return;
    }
    for (k = g_md.pend.len; k > 0 && p[k - 1] != ' '; k--) {
    }
    if (k > 0) md_stream_render(k);
}

void md_stream_begin(void)
{
    if (g_md.open) md_stream_end();
    memset(&g_md, 0, sizeof(g_md));
    strbuf_init(&g_md.pend);
    g_md.color = term_color();
    g_md.open = 1;
    if (g_md.color) md_init(&g_md.st);
}

void md_stream_feed(const char *text, size_t len)
{
    if (!g_md.open) md_stream_begin();
    if (!g_md.color) {
        term_safe_n(text, len);
        fflush(stdout);
        return;
    }
    md_append_clean(&g_md.pend, text, len);
    md_stream_pump();
    fflush(stdout);
}

void md_stream_end(void)
{
    if (!g_md.open) return;
    if (g_md.color) {
        md_stream_render(g_md.pend.len);
        md_finish(&g_md.st);
    } else {
        printf("\n");
        fflush(stdout);
    }
    strbuf_free(&g_md.pend);
    g_md.open = 0;
}

int md_stream_active(void)
{
    return g_md.open;
}
