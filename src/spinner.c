/*
 * spinner.c - A spinner with a label and elapsed seconds on the current line
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "spinner.h"
#include "tool_display.h"
#include "util.h"
#include "ui/ui_caps.h"

#include <stdio.h>
#include <time.h>
#include <unistd.h>

/* ------------------------------------------------------------------ */
/* Spinner                                                             */
/* ------------------------------------------------------------------ */

static const char *ACTIONS[] = {
    "Consulting Finder", "Asking Sherlock", "Brewing in Aqua", "Beachballing",
    "Spotlighting", "Querying Rosetta", "Indexing", "Thinking Different",
    "Consulting Genie", "Thinking", "Reasoning", "Analyzing", "Pondering"
};
#define NUM_ACTIONS ((int)(sizeof(ACTIONS) / sizeof(ACTIONS[0])))
static const char SPIN_FRAMES[] = "|/-\\";

static int g_spin_on = 0;
static const char *g_spin_label = "";
static double g_spin_t0 = 0;
static double g_spin_last = 0;
static int g_spin_frame = 0;

static void spinner_draw(void)
{
    long secs = (long)((util_now_ms() - g_spin_t0) / 1000.0);
    printf("\r  %s%s %c%s", display_c(C_DIM), g_spin_label,
           SPIN_FRAMES[g_spin_frame & 3], display_c(C_RESET));
    if (secs >= 2) printf(" %s%lds%s", display_c(C_DIM), secs, display_c(C_RESET));
    printf("\033[K");
    fflush(stdout);
}

void spinner_start(const char *label)
{
    if (g_spin_on || !isatty(1) || ui_caps_is_dumb()) return;
    if (label == NULL) {
        label = ACTIONS[(unsigned long)time(NULL) % (unsigned long)NUM_ACTIONS];
    }
    g_spin_label = label;
    g_spin_on = 1;
    g_spin_t0 = g_spin_last = util_now_ms();
    g_spin_frame = 0;
    spinner_draw();
}

void spinner_stop(void)
{
    if (!g_spin_on) return;
    g_spin_on = 0;
    printf("\r\033[K");
    fflush(stdout);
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
