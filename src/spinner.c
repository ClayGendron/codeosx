/*
 * spinner.c - A spinner with a label
 *
 * Starts at the beginning of a line, the one right after the last output,
 * leaves a blank line and draws on the next: where the next block (the
 * reply, a tool line, an error) goes, its "*" in the reply's column. The
 * cursor never goes up:
 * spinner_stop erases it and leaves the cursor on its line, and says (once,
 * via spinner_blank) whether a blank line is above it. Output that wants a
 * blank line above it calls spinner_clear instead, which makes one if the
 * spinner had none (its own line becomes the blank one).
 *
 * spinner_line puts the frame at the end of a line made by the caller (a
 * tool call's header). In both, the first column stands still.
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
static const char *g_spin_phrase = ACTIONS;     /* the last one picked */
static double g_spin_last = 0;
static int g_spin_frame = 0;
static int g_spin_gap = 0;      /* a blank line above the spinner */
static int g_spin_blank = 0;    /* stopped below a blank line (spinner_blank) */
static int g_spin_w = 0;        /* line mode: the width its line was made for; else 0 */

/* In the terminal's normal text colour (not dimmed), so it stands out. */
static void spinner_draw(void)
{
    int room;

    if (g_spin_w > 0) {         /* the caller's line fits */
        /* Narrower now: the line wraps and \r would stack copies of it */
        if (term_width() < g_spin_w) return;
        printf("\r%s  %c\033[K", g_spin_label, SPIN_FRAMES[g_spin_frame & 3]);
        fflush(stdout);
        return;
    }
    /* One row only (a wrapped spinner could not be erased): cut the label */
    room = term_width() - 1 - 2 - 2;
    if (room < 0) room = 0;
    printf("\r* %s%.*s %c\033[K", term_c(C_RESET), room, g_spin_label,
           SPIN_FRAMES[g_spin_frame & 3]);
    fflush(stdout);
}

int spinner_usable(void)
{
    return isatty(1) && !term_is_dumb();
}

static void spinner_go(int width, const char *label)
{
    g_spin_blank = 0;
    g_spin_w = width;
    g_spin_label = label;
    g_spin_on = 1;
    g_spin_last = util_now_ms();
    g_spin_frame = 0;
    spinner_draw();
}

void spinner_start(const char *label)
{
    if (g_spin_on) {            /* already up: a new label, if one is given */
        if (label != NULL && label != g_spin_label && g_spin_w == 0) {
            g_spin_label = label;
            spinner_draw();
        }
        return;
    }
    if (!spinner_usable()) return;
    if (label == NULL) {
        unsigned long k = (unsigned long)time(NULL) % NUM_ACTIONS;
        for (label = ACTIONS; k > 0; k--) label += strlen(label) + 1;
        g_spin_phrase = label;
    }
    putchar('\n');
    g_spin_gap = 1;
    spinner_go(0, label);
}

void spinner_again(void)
{
    spinner_stop();
    if (!spinner_usable()) return;
    g_spin_gap = g_spin_blank;
    spinner_go(0, g_spin_phrase);
}

void spinner_line(const char *text)
{
    spinner_stop();
    if (!spinner_usable()) return;
    g_spin_gap = g_spin_blank;
    spinner_go(term_width(), text);
}

void spinner_stop(void)
{
    if (!g_spin_on) return;
    g_spin_on = 0;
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

void spinner_space(void)
{
    if (!g_spin_blank) putchar('\n');
    g_spin_blank = 1;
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
