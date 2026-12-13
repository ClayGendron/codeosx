/*
 * tool_display.c - How tool calls look in the terminal
 *
 * One header line per call: a status glyph in column 0 (• done, x failed,
 * ? asks you something), the tool, its target and a short summary, cut to fit and
 * never wrapped. While the tool runs, the glyph column is a spinner on
 * that same line, redrawn in place when it ends: the cursor never goes up.
 * Under the header, a block behind a dim "|" shows what is worth seeing:
 * the first and last lines of a command's output, an edit's diff, the
 * start of a new file, or the error. One blank line goes above every
 * call, as between all other blocks of output.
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

#define MAX_W        90     /* like the reply text */
#define OUT_ALL      7      /* output shown whole up to this many lines */
#define OUT_HEAD     2      /* else the first lines... */
#define OUT_TAIL     3      /* ...and the last ones */
#define DIFF_ROWS    10     /* diff lines under an edit */
#define NEW_ROWS     4      /* lines of a new file */
#define LIVE_ROOM    8      /* kept free on a live header for the seconds */

#define PUT_CTRL  0         /* control characters as ^X (commands, names) */
#define PUT_STRIP 1         /* escape sequences dropped (command output) */

#define G_OK   0
#define G_FAIL 1
#define G_TALK 2

static int g_after_tool = 0;    /* the last line out was a tool's */
int tool_display_top = 0;
static int g_talk = 0;          /* the current call talks to the terminal */
static strbuf_t g_live;         /* the live header the spinner draws */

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
    int w = term_width() - 1;
    if (w > MAX_W) w = MAX_W;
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
static int td_split(const char *s, td_line_t **out)
{
    const char *p;
    int n = 0;
    int k = 0;
    size_t len = strlen(s);

    *out = NULL;
    if (len == 0) return 0;
    for (p = s; *p; p++) {
        if (*p == '\n') n++;
    }
    if (s[len - 1] != '\n') n++;
    *out = (td_line_t *)malloc((size_t)n * sizeof(td_line_t));
    if (*out == NULL) return -1;
    for (p = s; *p && k < n; k++) {
        size_t l = strcspn(p, "\n");
        (*out)[k].p = p;
        (*out)[k].n = l;
        p += l;
        if (*p) p++;
    }
    return k;
}

/* ------------------------------------------------------------------ */
/* Pieces of a call                                                    */
/* ------------------------------------------------------------------ */

/*
 * Only characters every Mac OS X font has (Mac Roman: • … ·) or ASCII, so it
 * looks the same on 10.0 as now; without UTF-8, "o" for the dot.
 */
static void td_glyph(strbuf_t *o, int g)
{
    static const char *const uni[] = { "\xe2\x80\xa2", "x", "?" };
    static const char *const ascii[] = { "o", "x", "?" };
    static const char *const color[] = { C_GREEN, C_RED, C_YELLOW };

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
    strbuf_appendf(o, "  %s|%s %s%s +%d line%s%s\n", term_c(C_DIM), term_c(C_RESET),
                   term_c(C_DIM), td_ell(), n, n == 1 ? "" : "s", term_c(C_RESET));
}

static const char NAMES[] =
    "read_file\0Read\0write_file\0Write\0edit_file\0Edit\0bash\0Run\0ask_user\0Ask\0";

const char *tool_display_name(const char *tool)
{
    const char *p;

    for (p = NAMES; *p; p += strlen(p) + 1) {
        const char *d = p + strlen(p) + 1;
        if (strcmp(p, tool) == 0) return d;
        p = d;
    }
    return tool;
}

/*
 * The header after the glyph, in cols columns: "Name target  summary
 * elapsed". The elapsed time goes first, then the summary, then the target
 * is cut (a command on the right, a path on the left). sum may hold colour
 * codes; sum_w is its width.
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
    if (tn > 0) tw = td_cols(t, tn, PUT_CTRL) + (more ? td_ell_w() : 0);
    el[0] = '\0';
    if (secs >= 1.0) {
        sprintf(el, "%.1fs", secs);
        ew = (int)strlen(el) + 2;
    }
    room = cols - td_cols(name, strlen(name), PUT_CTRL) - 1;
    if (tw + sw + ew > room) ew = 0;
    if (tw + sw + ew > room) sw = 0;

    strbuf_appends(o, term_c(C_BOLD));
    td_put(o, name, strlen(name), cols, 0, PUT_CTRL);
    strbuf_appends(o, term_c(C_RESET));
    if (tn > 0 && room > 0) {
        strbuf_appends(o, " ");
        td_put(o, t, tn, room, path, PUT_CTRL);
        if (more && tw <= room) strbuf_appends(o, td_ell());
    }
    if (sw > 0) strbuf_appendf(o, "  %s%s", sum, term_c(C_RESET));
    if (ew > 0) strbuf_appendf(o, "  %s%s%s", term_c(C_DIM), el, term_c(C_RESET));
}

static void td_diff_row(strbuf_t *o, char mark, long num, int nw, const td_line_t *l)
{
    char lead[32];

    if (nw > 0) sprintf(lead, "%*ld %c ", nw, num, mark);
    else sprintf(lead, "%c ", mark);
    td_row(o, mark == '-' ? C_RED : mark == '+' ? C_GREEN : C_DIM, lead, l->p, l->n,
           PUT_CTRL);
}

/*
 * The diff of an edit (whole lines): the lines old and new have in common
 * at either end are trimmed to one line of context each side, then "-" and
 * "+" lines numbered from line (0: no numbers). About max rows: when there
 * are more, each side shows its share and "… +N lines". With o NULL only
 * *add and *del are counted. Returns -1 when out of memory.
 */
static int td_diff(strbuf_t *o, const char *a, const char *b, long line,
                   int max, int *add, int *del)
{
    td_line_t *x;
    td_line_t *y;
    int nx = td_split(a, &x);
    int ny = td_split(b, &y);
    int p = 0;
    int s = 0;
    int i;

    if (nx < 0 || ny < 0) {
        free(x);
        free(y);
        return -1;
    }
    while (p < nx && p < ny && x[p].n == y[p].n && memcmp(x[p].p, y[p].p, x[p].n) == 0) {
        p++;
    }
    while (s < nx - p && s < ny - p && x[nx - 1 - s].n == y[ny - 1 - s].n &&
           memcmp(x[nx - 1 - s].p, y[ny - 1 - s].p, x[nx - 1 - s].n) == 0) {
        s++;
    }
    *del = nx - p - s;
    *add = ny - p - s;
    if (o != NULL && *add + *del > 0) {     /* none: only line ends changed */
        int room = max - (p > 0) - (s > 0);
        int dshow = *del;
        int ashow = *add;
        int nw = 0;
        long hi;

        if (dshow + ashow > room) {     /* both sides get a share */
            dshow = room - *add > room / 2 ? room - *add : room / 2;
            if (dshow > *del) dshow = *del;
            if (dshow < 1 && *del > 0) dshow = 1;
            ashow = room - dshow;
            if (ashow > *add) ashow = *add;
            if (ashow < 1 && *add > 0) ashow = 1;
        }
        if (line > 0) {                 /* as wide as the largest number shown */
            hi = line + p - 1 + (dshow > ashow ? dshow : ashow);
            if (s > 0 && line + ny - s > hi) hi = line + ny - s;
            for (nw = 1; hi >= 10; hi /= 10) nw++;
        }
        if (p > 0) td_diff_row(o, ' ', line + p - 1, nw, &x[p - 1]);
        for (i = p; i < p + dshow; i++) td_diff_row(o, '-', line + i, nw, &x[i]);
        if (*del > dshow) td_more(o, *del - dshow);
        for (i = p; i < p + ashow; i++) td_diff_row(o, '+', line + i, nw, &y[i]);
        if (*add > ashow) td_more(o, *add - ashow);
        if (s > 0) td_diff_row(o, ' ', line + ny - s, nw, &y[ny - s]);
    }
    free(x);
    free(y);
    return 0;
}

/* Numbered lines of a file's text, at most max. */
static void td_text(strbuf_t *o, const char *text, int max)
{
    td_line_t *l;
    int n = td_split(text, &l);
    int nw = 1;
    int i;
    char lead[16];

    if (n < 0) return;
    for (i = (n < max ? n : max); i >= 10; i /= 10) nw++;
    for (i = 0; i < n && i < max; i++) {
        sprintf(lead, "%*d ", nw, i + 1);
        td_row(o, C_DIM, lead, l[i].p, l[i].n, PUT_CTRL);
    }
    if (n > max) td_more(o, n - max);
    free(l);
}

/* A command's output: whole if short, else its first and last lines. */
static void td_output(strbuf_t *o, const char *text)
{
    td_line_t *l;
    int n;
    int i;

    /* The last line is the tool's "[Exit code N]" note: the header says it */
    if (strchr(text, '\n') == NULL || (n = td_split(text, &l)) < 0) return;
    if (text[strlen(text) - 1] != '\n') n--;
    if (n == 1 && l[0].n == 11 && memcmp(l[0].p, "(no output)", 11) == 0) n = 0;
    while (n > 0 && (l[n - 1].n == 0 || (l[n - 1].n == 1 && l[n - 1].p[0] == '\r'))) {
        n--;                            /* no empty rows at the end */
    }
    for (i = 0; i < n; i++) {
        const char *p = l[i].p;
        size_t len = l[i].n;
        size_t k;

        if (n > OUT_ALL && i == OUT_HEAD) {     /* never hides only 1 or 2 */
            td_more(o, n - OUT_HEAD - OUT_TAIL);
            i = n - OUT_TAIL - 1;
            continue;
        }
        /* What a terminal would show of a line redrawn with \r */
        if (len > 0 && p[len - 1] == '\r') len--;
        for (k = len; k > 0; k--) {
            if (p[k - 1] == '\r') {
                p += k;
                len -= k;
                break;
            }
        }
        td_row(o, C_DIM, "", p, len, PUT_STRIP);
    }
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
    if (strcmp(tool, "ask_user") == 0) {
        n = cJSON_GetArraySize(cJSON_GetObjectItem(input, "questions"));
        snprintf(sum, size, "%s%d question%s", term_c(C_DIM), n, n == 1 ? "" : "s");
        return (int)(strlen(sum) - strlen(term_c(C_DIM)));
    }
    return 0;
}

/* The summary after it ran. */
static int td_summary(const char *tool, const cJSON *input, const tool_result_t *res,
                      char *sum, size_t size)
{
    const char *color = res->is_error || res->failed ? C_RED : C_DIM;

    sum[0] = '\0';
    if (res->is_error && !res->is_output) return 0;     /* the block says it */
    if (strcmp(tool, "edit_file") == 0) {
        const char *a = res->old_lines != NULL ? res->old_lines : json_str(input, "oldString");
        const char *b = res->new_lines != NULL ? res->new_lines : json_str(input, "newString");
        int add;
        int del;
        if (a != NULL && b != NULL && td_diff(NULL, a, b, 0, 0, &add, &del) == 0) {
            if (add == 0 && del == 0) {
                snprintf(sum, size, "%sline ends only", term_c(C_DIM));
                return 14;
            }
            sprintf(sum, "%s+%d %s-%d%s", term_c(C_GREEN), add, term_c(C_RED), del,
                    term_c(C_DIM));
            if (res->summary[0] != '\0') {             /* "3 places" */
                strcat(sum, " in ");
                strncat(sum, res->summary, 60);
            }
            return (int)(strlen(sum) - strlen(term_c(C_GREEN)) - strlen(term_c(C_RED)) -
                         strlen(term_c(C_DIM)));
        }
    }
    if (res->summary[0] == '\0') return 0;
    snprintf(sum, size, "%s%s", term_c(color), res->summary);
    return td_cols(res->summary, strlen(res->summary), PUT_CTRL);
}

/* ------------------------------------------------------------------ */
/* Public                                                              */
/* ------------------------------------------------------------------ */

void tool_display_reset(void)
{
    g_after_tool = 0;
}

void tool_display_text(void)
{
    /* On a terminal the spinner's line gives the blank line; else here */
    if (g_after_tool && !isatty(STDOUT_FILENO)) putchar('\n');
    g_after_tool = tool_display_top = 0;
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
        strbuf_free(&g_live);
        if (!spinner_usable()) return;      /* the header comes at the end */
        td_header(&g_live, tool, input, "", 0, -1.0, td_width() - 2 - LIVE_ROOM);
        if (g_live.data != NULL) spinner_line("", g_live.data);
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
    char sum[200];
    int sw = td_summary(tool, input, res, sum, sizeof(sum));

    spinner_stop();
    strbuf_init(&o);
    if (!g_talk) {
        td_glyph(&o, res->is_error || res->failed ? G_FAIL : G_OK);
        td_header(&o, tool, input, sum, sw, elapsed_s, td_width() - 2);
        strbuf_appends(&o, "\n");
    }
    if (res->is_output) {
        td_output(&o, res->text);
    } else if (res->is_error) {
        td_error(&o, res->text != NULL ? res->text : "");
    } else if (!g_talk && strcmp(tool, "edit_file") == 0 && res->line > 0 &&
               res->old_lines != NULL && res->new_lines != NULL) {
        int add;
        int del;
        td_diff(&o, res->old_lines, res->new_lines, res->line, DIFF_ROWS, &add, &del);
    } else if (!g_talk && strcmp(tool, "write_file") == 0 && res->created) {
        const char *c = json_str(input, "content");
        td_text(&o, c != NULL ? c : "", NEW_ROWS);
    }
    td_flush(&o);
    g_talk = 0;
    g_after_tool = 1;
}
