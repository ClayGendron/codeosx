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
 * While a turn runs in a chat, the prompt is below the spinner
 * (spinner_bottom, set by lineedit.c) and the two are one block of rows,
 * its first a blank one. Output lifts the block off (spinner_stop, or
 * spinner_lift for the next line of a reply), and the next tick puts it
 * back below: the spinner is up all the time.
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
static int g_spin_gap = 0;      /* a blank line above the spinner (that is not part of the block) */
static int g_spin_blank = 0;    /* stopped below a blank line (spinner_blank) */

void (*spinner_bottom)(const char *row, int w, int gap);

/* In the terminal's normal text colour (not dimmed), so it stands out. */
static void spinner_draw(void)
{
    char row[SPINNER_ROW];
    int w = (int)strlen(g_spin_label);
    int room;

    /* One row only (a wrapped spinner could not be erased): cut the label */
    room = term_width() - 1 - 2 - 2;
    if (room < 0) room = 0;
    if (w > room) w = room;
    snprintf(row, sizeof(row), "* %s%.*s %c", term_c(C_RESET), w, g_spin_label,
             SPIN_FRAMES[g_spin_frame & 3]);
    if (spinner_bottom != NULL) {
        spinner_bottom(row, w + 4, !g_spin_gap);
        return;
    }
    printf("\r%s\033[K", row);
    fflush(stdout);
}

int spinner_usable(void)
{
    return isatty(1) && !term_is_dumb();
}

/* have: a blank line is above already; else make one (with the block, it has its own). */
static void spinner_go(const char *label, int have)
{
    if (!have && spinner_bottom == NULL) {
        putchar('\n');
        have = 1;
    }
    g_spin_gap = have;
    g_spin_blank = 0;
    g_spin_label = label;
    g_spin_on = 1;
    spinner_draw();
}

void spinner_start(const char *label)
{
    if (g_spin_on) {            /* already up: a new label, if one is given */
        if (label != NULL && label != g_spin_label) {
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
    spinner_go(label, spinner_bottom != NULL && g_spin_blank);
}

void spinner_again(void)
{
    if (!g_spin_on) return;
    g_spin_label = g_spin_phrase;
    spinner_draw();
}

void spinner_wait(void)
{
    if (g_spin_on || !spinner_usable()) return;
    spinner_go(g_spin_phrase, g_spin_blank);
}

void spinner_lift(void)
{
    if (spinner_bottom == NULL || !g_spin_on) return;
    g_spin_on = 0;
    g_spin_blank = g_spin_gap;
    spinner_bottom(NULL, 0, 0);
}

void spinner_stop(void)
{
    if (!g_spin_on) return;
    if (spinner_bottom != NULL) {
        spinner_lift();
        if (!g_spin_blank) putchar('\n');
        g_spin_blank = 1;
        return;
    }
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

int spinner_blank(void)
{
    int b = g_spin_blank;
    g_spin_blank = 0;
    return b;
}

void spinner_tick(void)
{
    double now = util_now_ms();
    int due = now - g_spin_last >= 100.0;

    if (spinner_bottom == NULL && (!g_spin_on || !due)) return;
    if (due) {
        g_spin_last = now;
        g_spin_frame++;
    }
    if (g_spin_on) spinner_draw();
    else spinner_go(g_spin_label, g_spin_blank);    /* output went out: below it again */
}
