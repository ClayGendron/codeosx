/*
 * spinner.c - A spinner with a label and elapsed seconds
 *
 * Starts at the beginning of a line and draws on that line, the one right
 * after the last output; spinner_start_below leaves a blank line first (the
 * first spinner after the user's message). The cursor never goes up:
 * spinner_stop erases it and leaves the cursor on its line, and says (once,
 * via spinner_blank) whether a blank line is above it. Output that wants a
 * blank line above it calls spinner_clear instead, which makes one if the
 * spinner had none (its own line becomes the blank one).
 *
 * spinner_line puts the frame in column 0 of a line drawn by the caller
 * (a tool call's header), so the line itself is the spinner.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "spinner.h"
#include "term.h"
#include "util.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* ------------------------------------------------------------------ */
/* Spinner                                                             */
/* ------------------------------------------------------------------ */

/* One string, not a table of pointers (each pointer costs 8 bytes and a fixup). */
static const char ACTIONS[] =
    "Consulting Finder\0Asking Sherlock\0Brewing in Aqua\0Beachballing\0"
    "Spotlighting\0Querying Rosetta\0Indexing\0Thinking Different\0"
    "Consulting Genie\0Thinking\0Reasoning\0Analyzing\0Pondering";
#define NUM_ACTIONS 13
static const char SPIN_FRAMES[] = "|/-\\";

static int g_spin_on = 0;
static const char *g_spin_label = "";
static double g_spin_t0 = 0;
static double g_spin_last = 0;
static int g_spin_frame = 0;
static const char *g_spin_pre = NULL;   /* line mode: before the frame */
static int g_spin_gap = 0;      /* a blank line above the spinner */
static int g_spin_blank = 0;    /* stopped below a blank line (spinner_blank) */
static int g_spin_w = 0;        /* line mode: the width its line was made for */

/* In the terminal's normal text colour (not dimmed), so it stands out. */
static void spinner_draw(void)
{
    long secs = (long)((util_now_ms() - g_spin_t0) / 1000.0);
    char tail[32];
    int room;

    tail[0] = '\0';
    if (secs >= 2) sprintf(tail, " %lds", secs);
    if (g_spin_pre != NULL) {   /* the caller's line fits, with room for tail */
        /* Narrower now: the line wraps and \r would stack copies of it */
        if (term_width() < g_spin_w) return;
        printf("\r%s%c %s%s %s%s\033[K", g_spin_pre, SPIN_FRAMES[g_spin_frame & 3],
               g_spin_label, term_c(C_DIM), tail, term_c(C_RESET));
        fflush(stdout);
        return;
    }
    /* One row only (a wrapped spinner could not be erased): cut the label */
    room = term_width() - 1 - 2 - 2 - (int)strlen(tail);
    if (room < 0) room = 0;
    printf("\r  %s%.*s %c%s\033[K", term_c(C_RESET), room, g_spin_label,
           SPIN_FRAMES[g_spin_frame & 3], tail);
    fflush(stdout);
}

int spinner_usable(void)
{
    return isatty(1) && !term_is_dumb();
}

static void spinner_go(const char *pre, const char *label)
{
    g_spin_blank = 0;
    g_spin_pre = pre;
    g_spin_label = label;
    g_spin_on = 1;
    g_spin_t0 = g_spin_last = util_now_ms();
    g_spin_frame = 0;
    spinner_draw();
}

static void spinner_begin(const char *label, int gap)
{
    if (g_spin_on) {            /* already up: a new label, if one is given */
        if (label != NULL && label != g_spin_label && g_spin_pre == NULL) {
            g_spin_label = label;
            g_spin_t0 = util_now_ms();
            spinner_draw();
        }
        return;
    }
    if (!spinner_usable()) return;
    if (label == NULL) {
        unsigned long k = (unsigned long)time(NULL) % NUM_ACTIONS;
        for (label = ACTIONS; k > 0; k--) label += strlen(label) + 1;
    }
    if (gap) putchar('\n');
    g_spin_gap = gap;
    spinner_go(NULL, label);
}

void spinner_start(const char *label)
{
    spinner_begin(label, 0);
}

void spinner_start_below(const char *label)
{
    spinner_begin(label, 1);
}

void spinner_line(const char *pre, const char *text)
{
    spinner_stop();
    if (!spinner_usable()) return;
    g_spin_gap = 0;
    g_spin_w = term_width();
    spinner_go(pre != NULL ? pre : "", text);
}

void spinner_stop(void)
{
    if (!g_spin_on) return;
    g_spin_on = 0;
    g_spin_pre = NULL;
    g_spin_blank = g_spin_gap;
    printf("\r\033[K");         /* erase it, and stay on its line */
    fflush(stdout);
}

int spinner_clear(void)
{
    if (!g_spin_on) return 0;
    spinner_stop();
    if (!spinner_blank()) {
        putchar('\n');          /* its line is the blank one; output goes below */
        fflush(stdout);
    }
    return 1;
}

int spinner_blank(void)
{
    int b = g_spin_blank;
    g_spin_blank = 0;
    return b;
}

void spinner_tick(void)
{
    double now;
    if (!g_spin_on) return;
    now = util_now_ms();
    if (now - g_spin_last < 100.0) return;
    g_spin_last = now;
    g_spin_frame++;
    spinner_draw();
}
