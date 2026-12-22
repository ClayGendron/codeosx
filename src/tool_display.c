/*
 * tool_display.c - How tool calls look in the terminal
 *
 * One header line per call: a status glyph in column 0 (• done, x failed,
 * ? asks you something), the tool, its target and a short summary, cut to fit and
 * never wrapped. While the tool runs, the glyph is a dim · and a spinner is
 * at the end of that same line, which is redrawn in place when the call
 * ends: the cursor never goes up.
 * Under the header, a block behind a dim "|" shows what it did: a
 * command's output, the diff of an edit or an overwritten file, the start
 * of a new file, or the error. What is long is cut in the middle, and
 * nothing printed is ever expanded later, so the limits are generous, and
 * the whole block of the last call is kept for /show. One blank line goes
 * above every call, as between all other blocks of output.
 *
 * Every state is a glyph or a word as well as a colour (NO_COLOR). Glyphs
 * are ASCII or in Mac Roman, which every Mac OS X font has (• …), so it
 * looks the same on 10.0 as on a new Mac; without UTF-8, • is "o".
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "tool_display.h"
#include "spinner.h"
#include "term.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Blocks: whole up to this many lines, else the first ones (HEAD) and the last */
#define OUT_ROWS     20     /* a command's output */
#define OUT_HEAD     5
#define FAIL_ROWS    50     /* ...if it failed, or is the user's !COMMAND */
#define FAIL_HEAD    10
#define DIFF_ROWS    60
#define DIFF_HEAD    40
#define NEW_ROWS     40     /* a new file: the first ones only */
#define DIFF_CTX     3      /* unchanged lines around a change */
#define DIFF_MAX     800    /* changed lines searched for at once */
#define SHOW_MAX     (512 * 1024)   /* bytes kept for /show */
#define SHOW_COLS    100000         /* columns of one line there */

#define PUT_CTRL  0         /* control characters as ^X (commands, names) */
#define PUT_STRIP 1         /* escape sequences dropped (command output) */

#define G_OK   0
#define G_FAIL 1
#define G_TALK 2
#define G_WAIT 3

static int g_after_tool = 0;    /* the last line out was a tool's */
int tool_display_top = 0;
static int g_talk = 0;          /* the current call talks to the terminal */
static strbuf_t g_live;         /* the live header the spinner draws */
static int g_written = 0;       /* it is a call just written, not yet running */
static int g_listed = 0;        /* calls of this reply are listed above */
static strbuf_t g_show;         /* the last call, uncut (/show) */
static int g_full = 0;          /* 1: building g_show, nothing is cut */
static int g_cut = 0;           /* g_show reached SHOW_MAX */

typedef struct {
    const char *p;
    size_t n;
} td_line_t;

/* ------------------------------------------------------------------ */
/* Text that fits                                                      */
/* ------------------------------------------------------------------ */

typedef struct {
    const char *s;
    size_t n;
    size_t i;
    int col;
    int mode;
    char buf[8];
} td_it_t;

static void it_init(td_it_t *it, const char *s, size_t n, int mode)
{
    it->s = s;
    it->n = n;
    it->i = 0;
    it->col = 0;
    it->mode = mode;
}

/*
 * The next character as it is shown: *p and *len get the bytes to print,
 * the return value its columns (-1 at the end). Tabs become spaces, other
 * control characters ^X (or nothing, with PUT_STRIP, which also drops
 * escape sequences), and without UTF-8 every other character is a "?".
 */
static int it_next(td_it_t *it, const char **p, size_t *len)
{
    for (;;) {
        size_t i = it->i;
        unsigned char c;
        unsigned long cp;
        int l = 1;
        int w = 1;

        if (i >= it->n) return -1;
        c = (unsigned char)it->s[i];
        *p = it->buf;
        *len = 1;
        if (c == 27 && it->mode == PUT_STRIP) {
            size_t j = i + 1;
            if (j < it->n && it->s[j] == '[') {             /* CSI: to its letter */
                for (j++; j < it->n && ((unsigned char)it->s[j] < 0x40 ||
                                        (unsigned char)it->s[j] > 0x7e); j++) {
                    /* parameters */
                }
            } else if (j < it->n && it->s[j] == ']') {      /* OSC: to BEL or ESC \ */
                for (j++; j < it->n && it->s[j] != 7 && it->s[j] != 27; j++) {
                    /* title text */
                }
                if (j < it->n && it->s[j] == 27) j++;
            } else {                    /* others, as ESC ( B: to the last byte */
                while (j < it->n && it->s[j] >= 0x20 && it->s[j] < 0x30) j++;
            }
            it->i = j < it->n ? j + 1 : j;
            continue;
        }
        if (c == '\t') {
            w = 8 - it->col % 8;
            memset(it->buf, ' ', (size_t)w);
            *len = (size_t)w;
        } else if (c < 0x20 || c == 0x7f) {
            if (it->mode == PUT_STRIP) {
                it->i++;
                continue;
            }
            it->buf[0] = '^';
            it->buf[1] = c == 0x7f ? '?' : (char)(c + 64);
            *len = w = 2;
        } else if (c < 0x80) {
            *p = it->s + i;
        } else {
            cp = term_utf8_next(it->s + i, it->n - i, &l);
            w = term_cp_width(cp);
            if (!term_utf8() || (cp == 0xFFFD && l < 3) || cp < 0xA0 || w < 0) {
                it->buf[0] = '?';
                w = 1;
            } else {
                *p = it->s + i;
                *len = (size_t)l;
            }
        }
        it->i = i + (size_t)l;
        it->col += w;
        return w;
    }
}

static int td_cols(const char *s, size_t n, int mode)
{
    td_it_t it;
    const char *p;
    size_t len;
    int w;
    int total = 0;

    it_init(&it, s, n, mode);
    while ((w = it_next(&it, &p, &len)) >= 0) total += w;
    return total;
}

static const char *td_ell(void)
{
    return term_utf8() ? "\xe2\x80\xa6" : "...";
}

static int td_ell_w(void)
{
    return term_utf8() ? 1 : 3;
}

/*
 * Append s[0..n) in at most cols columns, cut with "…" on the right, or on
 * the left (a path: the end matters). Returns the columns used.
 */
static int td_put(strbuf_t *o, const char *s, size_t n, int cols, int left, int mode)
{
    td_it_t it;
    const char *p;
    size_t len;
    int w;
    int used = 0;
    int total = td_cols(s, n, mode);
    int ell = td_ell_w();

    it_init(&it, s, n, mode);
    if (total <= cols) {
        while ((w = it_next(&it, &p, &len)) >= 0) strbuf_append(o, p, len);
        return total;
    }
    if (cols < ell) return 0;
    if (!left) {
        while ((w = it_next(&it, &p, &len)) >= 0 && used + w <= cols - ell) {
            strbuf_append(o, p, len);
            used += w;
        }
        strbuf_appends(o, td_ell());
        return used + ell;
    }
    {
        int drop = total - (cols - ell);
        int gone = 0;
        while (gone < drop && (w = it_next(&it, &p, &len)) >= 0) gone += w;
    }
    strbuf_appends(o, td_ell());
    used = ell;
    while ((w = it_next(&it, &p, &len)) >= 0) {
        strbuf_append(o, p, len);
        used += w;
    }
    return used;
}

static int td_width(void)
{
    int w = g_full ? SHOW_COLS : term_width() - 1;
    if (w < 8) w = 8;
    return w;
}

static void td_flush(strbuf_t *o)
{
    if (o->data != NULL) fwrite(o->data, 1, o->len, stdout);
    fflush(stdout);
    strbuf_free(o);
}

/* A path under the working directory, without it. */
static const char *td_rel(const char *path)
{
    static char cwd[1024];
    static int cwd_len = -1;

    if (cwd_len < 0) {
        if (getcwd(cwd, sizeof(cwd)) == NULL) cwd[0] = '\0';
        cwd_len = (int)strlen(cwd);
    }
    if (cwd_len > 1 && strncmp(path, cwd, (size_t)cwd_len) == 0 &&
        path[cwd_len] == '/' && path[cwd_len + 1] != '\0') {
        return path + cwd_len + 1;
    }
    return path;
}

/* Split text into lines (a last newline ends a line, it does not start one). */
static int td_split(const char *s, size_t len, td_line_t **out)
{
    const char *end = s + len;
    const char *p;
    int n = 0;
    int k;

    *out = NULL;
    if (len == 0) return 0;
    for (p = s; p < end; p++) {
        if (*p == '\n') n++;
    }
    if (end[-1] != '\n') n++;
    *out = (td_line_t *)malloc((size_t)n * sizeof(td_line_t));
    if (*out == NULL) return -1;
    for (k = 0; k < n; k++) {
        p = (const char *)memchr(s, '\n', (size_t)(end - s));
        if (p == NULL) p = end;
        (*out)[k].p = s;
        (*out)[k].n = (size_t)(p - s);
        s = p + 1;
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* Pieces of a call                                                    */
/* ------------------------------------------------------------------ */

/*
 * Only characters every Mac OS X font has (Mac Roman: • … ·) or ASCII, so it
 * looks the same on 10.0 as now; without UTF-8, "o" and "." for the dots.
 */
static void td_glyph(strbuf_t *o, int g)
{
    static const char *const uni[] = { "\xe2\x80\xa2", "x", "?", "\xc2\xb7" };
    static const char *const ascii[] = { "o", "x", "?", "." };
    static const char *const color[] = { C_GREEN, C_RED, C_YELLOW, C_DIM };

    strbuf_appendf(o, "%s%s%s ", term_c(color[g]), term_utf8() ? uni[g] : ascii[g],
                   term_c(C_RESET));
}

/*
 * One block row: a dim "|" under the header's glyph (box drawing like "└"
 * is not in the fonts of early Mac OS X: plain ASCII looks the same
 * everywhere), then lead (ASCII) and s[0..n) in color, cut to fit.
 */
static void td_row(strbuf_t *o, const char *color, const char *lead, const char *s,
                   size_t n, int mode)
{
    strbuf_appendf(o, "  %s|%s %s%s", term_c(C_DIM), term_c(C_RESET), term_c(color), lead);
    td_put(o, s, n, td_width() - 4 - (int)strlen(lead), 0, mode);
    strbuf_appendf(o, "%s\n", term_c(C_RESET));
}

static void td_more(strbuf_t *o, int n)
{
    char s[40];

    sprintf(s, "%s +%d line%s", td_ell(), n, n == 1 ? "" : "s");
    td_row(o, C_DIM, "", s, strlen(s), PUT_CTRL);
}

/*
 * 1 if row r of a block's n is shown: up to all rows whole (or one more:
 * "+1 line" would take its place), else the first head and the last ones.
 * Says how many are left out where they would be. For /show: all of them,
 * up to SHOW_MAX bytes.
 */
static int td_shown(strbuf_t *o, int r, int n, int all, int head)
{
    if (g_full) {
        if (g_cut) return 0;
        if (o->len < SHOW_MAX) return 1;
        g_cut = 1;
        td_more(o, n - r);
        return 0;
    }
    if (n <= all + 1 || r < head || r >= n - (all - head)) return 1;
    if (r == head) td_more(o, n - all);
    return 0;
}

const char *tool_display_name(const char *tool)
{
    const char *p;

    for (p = "Read\0Write\0Edit\0Bash\0Ask\0"; *p != '\0'; p += strlen(p) + 1) {
        if (tool[0] == (*p | 0x20) && strcmp(p + 1, tool + 1) == 0) return p;
    }
    return tool;
}

/*
 * The header after the glyph, in cols columns: "Name target  summary
 * elapsed". The elapsed time goes first, then the summary, then the target
 * is cut (a command on the right, a path on the left). sum may hold colour
 * codes; sum_w is its width. For /show, nothing is cut, and the other lines
 * of a command follow.
 */
static void td_header(strbuf_t *o, const char *tool, const cJSON *input,
                      const char *sum, int sum_w, double secs, int cols)
{
    const char *name = tool_display_name(tool);
    const char *t = json_str(input, "filePath");
    size_t tn = 0;
    int path = t != NULL;
    int more = 0;
    int tw = 0;
    int sw = sum_w > 0 ? sum_w + 2 : 0;
    int ew = 0;
    int ell;
    int room;
    char el[24];

    if (t != NULL) {
        t = td_rel(t);
        tn = strlen(t);
    } else if ((t = json_str(input, "command")) != NULL) {
        while (*t == ' ' || *t == '\n' || *t == '\t') t++;
        tn = strcspn(t, "\n");
        /* More lines follow (not just blank ones) */
        more = t[tn] != '\0' && t[tn + 1 + strspn(t + tn + 1, " \t\r\n")] != '\0';
    }
    if (tn > 0) tw = td_cols(t, tn, PUT_CTRL) + (more && !g_full ? td_ell_w() : 0);
    el[0] = '\0';
    if (secs >= 1.0) {
        sprintf(el, "%.1fs", secs);
        ew = (int)strlen(el) + 2;
    }
    room = cols - td_cols(name, strlen(name), PUT_CTRL) - 1;
    if (tw + sw + ew > room) ew = 0;
    /* A command is cut for how it ended; a path stays whole without its summary */
    if (tw + sw > room && (path || room - sw < 4)) sw = 0;
    room -= sw;
    ell = more && !g_full ? td_ell_w() : 0;
    if (tw > room && tw - ell <= room) room = tw - ell - 1;     /* cut, to show the "..." */

    strbuf_appends(o, term_c(C_BOLD));
    td_put(o, name, strlen(name), cols, 0, PUT_CTRL);
    strbuf_appends(o, term_c(C_RESET));
    if (tn > 0 && room > 0) {
        strbuf_appends(o, " ");
        td_put(o, t, tn, room, path, PUT_CTRL);
        if (ell > 0 && tw <= room) strbuf_appends(o, td_ell());
    }
    if (sw > 0) strbuf_appendf(o, "  %s%s", sum, term_c(C_RESET));
    if (ew > 0) strbuf_appendf(o, "  %s%s%s", term_c(C_DIM), el, term_c(C_RESET));
    while (more && g_full && t[tn + strspn(t + tn, " \t\r\n")] != '\0') {
        t += tn + 1;
        tn = strcspn(t, "\n");
        strbuf_appends(o, "\n    ");
        td_put(o, t, tn, cols, 0, PUT_CTRL);
    }
}

/*
 * What changed from x to y: dx[i] and dy[j] are set to 1 for each line only
 * in x or only in y, with as few as possible (Myers' greedy algorithm: the
 * furthest point reached with d changes, for each d, then the way back).
 * After DIFF_MAX changes, the way that got furthest is taken and the search
 * starts again from there: a little longer than needed at worst, but a
 * correct diff in little memory. Out of memory: every line is marked.
 */
static void td_compare(const td_line_t *x, int nx, const td_line_t *y, int ny,
                       char *dx, char *dy)
{
    int max = nx + ny < DIFF_MAX ? nx + ny : DIFF_MAX;
    /* Round d has d + 1 points, on the diagonals (i - j) -d, -d + 2, ... d */
    int *v = (int *)malloc(sizeof(int) * (size_t)((max + 1) * (max + 2) / 2));
    int *row;
    int *prev;
    int runs = 0;
    int done;
    int d;
    int k;
    int i;
    int j;
    int ei;
    int ej;

    memset(dx, v == NULL, (size_t)nx);
    memset(dy, v == NULL, (size_t)ny);
    while (v != NULL && nx + ny > 0) {
        if (max > nx + ny) max = nx + ny;
        if (++runs == 500) max = 64;        /* hundreds of thousands: be quick */
        row = v;
        done = 0;
        for (d = 0; ; d++) {
            prev = row - d;
            for (k = 0; k <= d && !done; k++) {
                if (d == 0) i = 0;
                else if (k == 0 || (k < d && prev[k - 1] < prev[k])) i = prev[k];
                else i = prev[k - 1] + 1;
                j = i - (2 * k - d);
                while (i < nx && j < ny && x[i].n == y[j].n &&
                       memcmp(x[i].p, y[j].p, x[i].n) == 0) {
                    i++;
                    j++;
                }
                row[k] = i;
                done = i >= nx && j >= ny;
            }
            if (done || d == max) break;
            row += d + 1;
        }
        ei = nx;
        ej = ny;
        while (!done) {             /* the furthest point inside both */
            ei = ej = -1;
            for (k = 0; k <= d; k++) {
                i = row[k];
                j = i - (2 * k - d);
                if (i <= nx && j <= ny && i + j > ei + ej) {
                    ei = i;
                    ej = j;
                    done = 1;
                }
            }
            if (!done) row -= d--;
        }
        for (i = ei, j = ej; d > 0; d--) {
            prev = row - d;
            k = (i - j + d) / 2;
            if (k == 0 || (k < d && prev[k - 1] < prev[k])) {
                i = prev[k];
                j = i - (2 * k - d) - 1;
                dy[j] = 1;
            } else {
                i = prev[k - 1];
                j = i - (2 * k - d) + 1;
                dx[i] = 1;
            }
            row = prev;
        }
        x += ei;
        dx += ei;
        nx -= ei;
        y += ej;
        dy += ej;
        ny -= ej;
    }
    free(v);
}

typedef struct {
    td_line_t *x;           /* the old lines, the new ones, and what changed */
    td_line_t *y;
    char *dx;
    char *dy;
    int nx;
    int ny;
    long line;              /* number of the first one */
    int nw;                 /* columns for the numbers */
} td_diff_t;

static void td_diff_row(strbuf_t *o, const td_diff_t *f, char mark, int num, const td_line_t *l)
{
    char lead[32];

    sprintf(lead, "%*ld %c ", f->nw, f->line + num, mark);
    td_row(o, mark == '-' ? C_RED : mark == '+' ? C_GREEN : C_DIM, lead, l->p, l->n,
           PUT_CTRL);
}

/*
 * Print the diff's rows, of which there are total, or (o NULL) count them:
 * "-" and "+" lines with DIFF_CTX unchanged ones around them, and "…" for
 * the unchanged ones left out between two changes (not at either end).
 */
static int td_diff_rows(strbuf_t *o, const td_diff_t *f, int total)
{
    int i = 0;
    int j = 0;
    int r = 0;
    int n;
    int k;
    int lead;
    int skip;
    int end;

#define SHOWN() (r++, o != NULL && td_shown(o, r - 1, total, DIFF_ROWS, DIFF_HEAD))
    while (i < f->nx || j < f->ny) {
        if (i < f->nx && f->dx[i]) {
            if (SHOWN()) td_diff_row(o, f, '-', i, &f->x[i]);
            i++;
            continue;
        }
        if (j < f->ny && f->dy[j]) {
            if (SHOWN()) td_diff_row(o, f, '+', j, &f->y[j]);
            j++;
            continue;
        }
        for (n = 0; i + n < f->nx && j + n < f->ny && !f->dx[i + n] && !f->dy[j + n]; n++) {
        }
        if (n == 0) break;          /* (cannot happen: they pair up) */
        lead = i + j > 0 ? DIFF_CTX : 0;
        end = i + n == f->nx && j + n == f->ny;
        skip = n - lead - (end ? 0 : DIFF_CTX);
        for (k = 0; k < n; k++) {
            if (k == lead && (end || (lead == 0 && skip > 0))) {
                k += skip - 1;
            } else if (skip > 1 && k == lead) {
                if (SHOWN()) td_row(o, C_DIM, td_ell(), "", 0, PUT_CTRL);
                k += skip - 1;
            } else if (SHOWN()) {
                td_diff_row(o, f, ' ', j + k, &f->y[j + k]);
            }
        }
        i += n;
        j += n;
    }
#undef SHOWN
    return r;
}

/*
 * The diff from a to b (whole files): *add and *del get the number of
 * lines (0 if only line ends differ), or stay as they are if a is b. What they have in common at either end, but for DIFF_CTX lines,
 * is left out first, so a small change in a large file costs little.
 */
static void td_diff(strbuf_t *o, const char *a, size_t na, const char *b, size_t nb,
                    int *add, int *del)
{
    td_diff_t f;
    size_t p = 0;           /* bytes in common at the start, and the end */
    size_t s = 0;
    size_t q;
    long hi;
    int i;

    while (p < na && p < nb && a[p] == b[p]) p++;
    if (p == na && p == nb) return;
    while (s < na - p && s < nb - p && a[na - 1 - s] == b[nb - 1 - s]) s++;
    for (i = 0; i <= DIFF_CTX && p > 0; i++) {      /* to a line's start, then up */
        if (i > 0) p--;
        while (p > 0 && a[p - 1] != '\n') p--;
    }
    while (s > 0 && ((na > s && a[na - s - 1] != '\n') || (nb > s && b[nb - s - 1] != '\n'))) {
        s--;
    }
    for (i = 0; i < DIFF_CTX && s > 0; i++) {
        do {
            s--;
        } while (s > 0 && a[na - s - 1] != '\n');
    }
    f.line = 1;
    for (q = 0; q < p; q++) {
        if (a[q] == '\n') f.line++;
    }
    f.nx = td_split(a + p, na - s - p, &f.x);
    f.ny = td_split(b + p, nb - s - p, &f.y);
    f.dx = f.nx < 0 || f.ny < 0 ? NULL : (char *)malloc((size_t)f.nx + (size_t)f.ny + 1);
    if (f.dx != NULL) {
        f.dy = f.dx + f.nx;
        td_compare(f.x, f.nx, f.y, f.ny, f.dx, f.dy);
        *add = *del = 0;
        for (i = 0; i < f.nx; i++) *del += f.dx[i];
        for (i = 0; i < f.ny; i++) *add += f.dy[i];
        if (*add + *del > 0) {              /* none: only the last line's end changed */
            hi = f.line + (f.nx > f.ny ? f.nx : f.ny) - 1;
            for (f.nw = 1; hi >= 10; hi /= 10) f.nw++;
            td_diff_rows(o, &f, td_diff_rows(NULL, &f, 0));
        }
    }
    free(f.dx);
    free(f.x);
    free(f.y);
}

/*
 * Lines of text, as many as td_shown lets through; num: numbered.
 */
static void td_lines(strbuf_t *o, const char *color, const td_line_t *l, int n,
                     int all, int head, int num, int mode)
{
    int nw = 1;
    int i;
    char lead[32];

    for (i = g_full || n <= all + 1 ? n : all; i >= 10; i /= 10) nw++;
    lead[0] = '\0';
    for (i = 0; i < n; i++) {
        if (!td_shown(o, i, n, all, head)) continue;
        if (num) sprintf(lead, "%*d ", nw & 15, i + 1);    /* (at most 10) */
        td_row(o, color, lead, l[i].p, l[i].n, mode);
    }
}

static void td_text(strbuf_t *o, const char *color, const char *text, int num)
{
    td_line_t *l;
    int n = td_split(text, strlen(text), &l);

    td_lines(o, color, l, n, NEW_ROWS, NEW_ROWS, num, PUT_CTRL);
    free(l);
}

/*
 * A command's output, as a terminal would show it: a line redrawn with \r is
 * its last state, and there are no empty rows at the end. long_: more of it.
 */
static void td_output(strbuf_t *o, const char *text, int long_)
{
    td_line_t *l;
    size_t k;
    int n;
    int i;

    /* The last line is the tool's note, "[Exit code N]": the header says it (/show has
       where the output of a job goes) */
    if (strchr(text, '\n') == NULL || (n = td_split(text, strlen(text), &l)) < 0) return;
    if (text[strlen(text) - 1] != '\n' && !(g_full && strncmp(l[n - 1].p, "[Still", 6) == 0)) n--;
    if (n == 1 && l[0].n == 11 && memcmp(l[0].p, "(no output)", 11) == 0) n = 0;
    for (i = 0; i < n; i++) {
        while (l[i].n > 0 && l[i].p[l[i].n - 1] == '\r') l[i].n--;
        for (k = l[i].n; k > 0 && l[i].p[k - 1] != '\r'; k--) {
        }
        l[i].p += k;
        l[i].n -= k;
    }
    while (n > 0 && td_cols(l[n - 1].p, l[n - 1].n, PUT_STRIP) == 0) n--;
    td_lines(o, C_DIM, l, n, long_ ? FAIL_ROWS : OUT_ROWS, long_ ? FAIL_HEAD : OUT_HEAD, 0,
             PUT_STRIP);
    free(l);
}

/*
 * An error: its first line, paths under the working directory shortened,
 * wrapped on spaces into at most 3 rows (the last one cut if need be).
 */
static void td_error(strbuf_t *o, const char *msg)
{
    strbuf_t m;
    size_t n = strcspn(msg, "\n");
    size_t i = 0;
    const char *p;
    size_t left;
    int rows;
    int cols = td_width() - 4;

    strbuf_init(&m);
    while (i < n) {
        if (msg[i] == '/') {
            const char *r = td_rel(msg + i);
            if (r != msg + i) {
                i = (size_t)(r - msg);
                continue;
            }
        }
        strbuf_append(&m, msg + i, 1);
        i++;
    }
    p = m.data != NULL ? m.data : "";
    left = m.len;
    for (rows = 0; rows < 3 && (rows == 0 || left > 0); rows++) {
        size_t take = left;
        if (rows < 2 && td_cols(p, left, PUT_CTRL) > cols) {
            size_t k;
            size_t best = 0;
            for (k = 1; k < left && td_cols(p, k, PUT_CTRL) <= cols; k++) {
                if (p[k] == ' ') best = k;
            }
            if (best == 0) {            /* one long word: cut it */
                best = k - 1;
                while (best > 0 && ((unsigned char)p[best] & 0xC0) == 0x80) best--;
                if (best == 0) best = left;
            }
            take = best;
        }
        td_row(o, C_RED, "", p, take, PUT_CTRL);
        p += take;
        left -= take;
        while (left > 0 && *p == ' ') {
            p++;
            left--;
        }
    }
    strbuf_free(&m);
}

/* The summary from the input: how many questions. */
static int td_plan(const char *tool, const cJSON *input, char *sum, size_t size)
{
    int n;

    sum[0] = '\0';
    if (strcmp(tool, "ask") == 0) {
        n = cJSON_GetArraySize(cJSON_GetObjectItem(input, "questions"));
        snprintf(sum, size, "%s%d question%s", term_c(C_DIM), n, n == 1 ? "" : "s");
        return td_cols(sum, strlen(sum), PUT_STRIP);
    }
    return 0;
}

/* The summary after it ran; add and del: the lines its diff has (add < 0: no diff). */
static int td_summary(const tool_result_t *res, int add, int del, char *sum, size_t size)
{
    int edit = res->new_text != NULL;

    sum[0] = '\0';
    if (res->is_error && !res->is_output) return 0;     /* the block says it */
    if (add == 0 && del == 0) {
        snprintf(sum, size, "%s%s%sfinal newline only", term_c(C_DIM), edit ? "" : res->summary,
                 edit ? "" : ", ");
    } else if (add + del > 0) {     /* "+2 -2 in 2 places", "overwrote, 9 lines, +2 -1" */
        snprintf(sum, size, "%s%s%s%s+%d %s-%d%s%s%s", term_c(C_DIM), edit ? "" : res->summary,
                 edit ? "" : ", ", term_c(C_GREEN), add, term_c(C_RED), del, term_c(C_DIM),
                 edit && res->summary[0] != '\0' ? " in " : "", edit ? res->summary : "");
    } else if (res->summary[0] != '\0') {
        snprintf(sum, size, "%s%s", term_c(res->is_error || res->failed ? C_RED : C_DIM),
                 res->summary);
    }
    return td_cols(sum, strlen(sum), PUT_STRIP);
}

/* The block under the header. *add and *del are set if it is a diff. */
static void td_block(strbuf_t *o, const cJSON *input, const tool_result_t *res,
                     int *add, int *del)
{
    const char *text = res->text != NULL ? res->text : "";
    const char *content = json_str(input, "content");

    if (content == NULL) content = "";
    if (res->is_output) {
        td_output(o, text, res->failed || res->by_user);
    } else if (res->is_error) {
        if (g_full) td_text(o, C_RED, text, 0);
        else td_error(o, text);
    } else if (res->old_text != NULL) {
        td_diff(o, res->old_text, res->old_len, res->new_text != NULL ? res->new_text : content,
                res->new_text != NULL ? res->new_len : strlen(content), add, del);
    } else if (res->created) {
        td_text(o, C_DIM, content, 1);
    } else if (g_full) {
        td_text(o, C_DIM, text, 0);         /* what was read */
    }
}

/* ------------------------------------------------------------------ */
/* Public                                                              */
/* ------------------------------------------------------------------ */

void tool_display_reset(void)
{
    g_after_tool = !tool_display_top;
}

void tool_display_text(void)
{
    /* The spinner's line gives the blank line; without a spinner, here */
    if (g_after_tool && !spinner_usable()) putchar('\n');
    g_after_tool = tool_display_top = 0;
}

/* The live header of a call: the spinner's line. */
static void td_live(const char *tool, const cJSON *input)
{
    char sum[96];
    int sw = td_plan(tool, input, sum, sizeof(sum));

    strbuf_free(&g_live);
    td_glyph(&g_live, G_WAIT);
    td_header(&g_live, tool, input, sum, sw, -1.0, td_width() - 2 - SPINNER_COLS);
    if (g_live.data != NULL) spinner_line(g_live.data);
}

/* The call just written, for good, on the line it is on. */
static void td_list(void)
{
    strbuf_t o;

    spinner_stop();
    spinner_blank();                    /* that line is used up */
    strbuf_init(&o);
    if (g_live.data == NULL) {
        ;
    } else if (td_cols(g_live.data, g_live.len, PUT_STRIP) <= td_width()) {
        strbuf_append(&o, g_live.data, g_live.len);
    } else {                            /* the window is narrower now */
        td_put(&o, g_live.data, g_live.len, td_width(), 0, PUT_STRIP);
    }
    strbuf_appends(&o, "\n");
    td_flush(&o);
    g_written = 0;
    g_listed = 1;
}

void tool_display_block(int index)
{
    if (index == 0) {                   /* a new reply (or one tried again) */
        g_written = g_listed = 0;
    } else if (g_written) {
        td_list();
        spinner_again();
    }
}

void tool_display_written(const char *tool, const cJSON *input)
{
    if (!spinner_usable()) return;
    td_live(tool, input);
    g_written = 1;
}

void tool_display_replied(void)
{
    spinner_stop();
    if (g_listed) {
        if (g_written) td_list();
        spinner_space();
    }
    g_written = g_listed = 0;
}

void tool_display_start(const char *tool, const cJSON *input, int talk)
{
    strbuf_t o;
    char sum[96];
    int sw;

    /* Asks only if it can (else it fails at once, and gets an "x") */
    if (talk && (!isatty(0) || !isatty(1) ||
                 cJSON_GetArraySize(cJSON_GetObjectItem(input, "questions")) < 1)) {
        talk = 0;
    }
    spinner_stop();
    /* a blank line above every call, but not above the first line out */
    if (!spinner_blank() && !tool_display_top) putchar('\n');
    g_after_tool = 1;
    tool_display_top = 0;
    g_talk = talk;
    if (!talk) {
        /* If the spinner cannot be drawn, the header comes at the end */
        if (spinner_usable()) td_live(tool, input);
        return;
    }
    /* It draws its own questions below: the header goes first, for good */
    strbuf_init(&o);
    sw = td_plan(tool, input, sum, sizeof(sum));
    td_glyph(&o, G_TALK);
    td_header(&o, tool, input, sum, sw, -1.0, td_width() - 2);
    strbuf_appends(&o, "\n");
    td_flush(&o);
}

void tool_display_end(const char *tool, const cJSON *input, const tool_result_t *res,
                      double elapsed_s)
{
    strbuf_t o;
    strbuf_t block;
    char sum[400];
    int sw;
    int add = -1;
    int del = 0;

    spinner_stop();
    strbuf_init(&o);
    strbuf_init(&block);
    td_block(&block, input, res, &add, &del);
    if (!g_talk) {
        sw = td_summary(res, add, del, sum, sizeof(sum));
        td_glyph(&o, res->is_error || res->failed ? G_FAIL : G_OK);
        td_header(&o, tool, input, sum, sw, elapsed_s, td_width() - 2);
        strbuf_appends(&o, "\n");
        strbuf_free(&g_show);               /* and again uncut, for /show */
        g_full = 1;
        g_cut = 0;
        td_glyph(&g_show, res->is_error || res->failed ? G_FAIL : G_OK);
        td_header(&g_show, tool, input, sum, sw, elapsed_s, td_width());
        strbuf_appends(&g_show, "\n");
        td_block(&g_show, input, res, &add, &del);
        g_full = 0;
    }
    if (block.data != NULL) strbuf_append(&o, block.data, block.len);
    strbuf_free(&block);
    td_flush(&o);
    g_talk = 0;
    g_after_tool = 1;
}

void tool_display_note(const char *text)
{
    spinner_stop();
    if (!spinner_blank() && !tool_display_top) putchar('\n');
    tool_display_top = 0;
    printf("%s", term_c(C_DIM));
    term_wrap(stdout, text, 0);
    printf("%s\n", term_c(C_RESET));
}

int tool_display_show(void)
{
    if (g_show.data == NULL) return 0;
    fwrite(g_show.data, 1, g_show.len, stdout);
    return 1;
}

void tool_display_forget(void)
{
    strbuf_free(&g_show);
}
