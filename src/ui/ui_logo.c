/*
 * ui_logo.c - Animated logo display component
 *
 * Displays the CodeOSX ASCII logo with a scramble-to-reveal animation.
 * Uses ui_viewport internally to preserve terminal scrollback.
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_logo.h"
#include "../config.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

/* Logo lines */
static const char *LOGO_LINES[] = {
    "   ______          __     ____  ______  __",
    "  / ____/___  ____/ /__  / __ \\/ ___/ |/ /",
    " / /   / __ \\/ __  / _ \\/ / / /\\__ \\|   /",
    "/ /___/ /_/ / /_/ /  __/ /_/ /___/ /   |",
    "\\____/\\____/\\__,_/\\___/\\____//____/_/|_|"
};

/* Characters for scrambling effect */
static const char SCRAMBLE_CHARS[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!@#$%^&*()_+-=[]{}|;':\",./<>?`~";

/* Version and help text */
static const char *VERSION_TEXT = "CodeOSX v" CODEOSX_VERSION " - a coding agent for Mac OS X";
static const char *HELP_TEXT = "Type /help for commands, /quit to exit.";

/*
 * Simple random number generator (LCG)
 */
static int logo_random(ui_logo_t *logo, int max)
{
    if (max <= 0) {
        return 0;
    }
    logo->seed = logo->seed * 1103515245 + 12345;
    return (logo->seed / 65536) % max;
}

/*
 * Get a random scramble character
 */
static char get_scramble_char(ui_logo_t *logo)
{
    return SCRAMBLE_CHARS[logo_random(logo, sizeof(SCRAMBLE_CHARS) - 1)];
}

/*
 * Initialize logo component with default settings
 */
void ui_logo_init(ui_logo_t *logo)
{
    if (logo == NULL) {
        return;
    }

    ui_viewport_init(&logo->viewport, UI_LOGO_TOTAL_LINES);
    logo->frame = 0;
    logo->total_frames = UI_LOGO_DEFAULT_DURATION_MS / UI_LOGO_DEFAULT_FRAME_DELAY_MS;
    logo->animation_delay_ms = UI_LOGO_DEFAULT_FRAME_DELAY_MS;
    logo->running = 0;
    logo->seed = (unsigned int)time(NULL);
}

/*
 * Configure animation timing
 */
void ui_logo_set_duration(ui_logo_t *logo, int duration_ms, int frame_delay_ms)
{
    if (logo == NULL || duration_ms <= 0 || frame_delay_ms <= 0) {
        return;
    }

    logo->animation_delay_ms = frame_delay_ms;
    logo->total_frames = duration_ms / frame_delay_ms;
    if (logo->total_frames < 1) {
        logo->total_frames = 1;
    }
}

/*
 * Start the animation (reserves viewport space)
 */
void ui_logo_start(ui_logo_t *logo)
{
    if (logo == NULL) {
        return;
    }

    ui_viewport_begin(&logo->viewport);
    logo->frame = 0;
    logo->running = 1;
}

/*
 * Render current animation frame
 */
void ui_logo_render(ui_logo_t *logo)
{
    int row, col, len;
    char display[UI_LOGO_HEIGHT][UI_LOGO_WIDTH + 1];
    double correct_probability;

    if (logo == NULL) {
        return;
    }

    /* Calculate probability of showing correct character (0.0 to 1.0) */
    if (logo->total_frames > 0) {
        correct_probability = (double)logo->frame / (double)logo->total_frames;
    } else {
        correct_probability = 1.0;
    }

    /* Build the display buffer for logo */
    for (row = 0; row < UI_LOGO_HEIGHT; row++) {
        len = (int)strlen(LOGO_LINES[row]);
        for (col = 0; col < UI_LOGO_WIDTH; col++) {
            /* Random chance to show correct character based on current frame */
            if ((double)logo_random(logo, 10000) / 10000.0 < correct_probability) {
                /* Show the actual character */
                if (col < len) {
                    display[row][col] = LOGO_LINES[row][col];
                } else {
                    display[row][col] = ' ';
                }
            } else {
                /* Show a random scrambled character */
                display[row][col] = get_scramble_char(logo);
            }
        }
        display[row][UI_LOGO_WIDTH] = '\0';
    }

    /* Reset viewport to top for redraw */
    ui_viewport_reset(&logo->viewport);

    /* Draw logo lines */
    for (row = 0; row < UI_LOGO_HEIGHT; row++) {
        ui_viewport_print(&logo->viewport, display[row]);
    }

    /* Draw blank line */
    ui_viewport_print(&logo->viewport, "");

    /* Draw version and help text */
    ui_viewport_print(&logo->viewport, VERSION_TEXT);
    ui_viewport_print(&logo->viewport, HELP_TEXT);
}

/*
 * Advance to next frame
 */
void ui_logo_tick(ui_logo_t *logo)
{
    if (logo == NULL) {
        return;
    }

    if (logo->frame < logo->total_frames) {
        logo->frame++;
    }
}

/*
 * Check if animation is complete
 */
int ui_logo_is_done(ui_logo_t *logo)
{
    if (logo == NULL) {
        return 1;
    }

    return logo->frame >= logo->total_frames;
}

/*
 * Stop animation and finalize (shows clean logo)
 */
void ui_logo_finish(ui_logo_t *logo)
{
    int row;

    if (logo == NULL) {
        return;
    }

    /* Reset to top */
    ui_viewport_reset(&logo->viewport);

    /* Draw clean logo */
    for (row = 0; row < UI_LOGO_HEIGHT; row++) {
        ui_viewport_print(&logo->viewport, LOGO_LINES[row]);
    }

    /* Draw blank line */
    ui_viewport_print(&logo->viewport, "");

    /* Draw version and help text */
    ui_viewport_print(&logo->viewport, VERSION_TEXT);
    ui_viewport_print(&logo->viewport, HELP_TEXT);

    /* End viewport (move cursor past it) */
    ui_viewport_end(&logo->viewport);

    logo->running = 0;
}

/*
 * Render static logo without animation (for dumb terminals)
 */
void ui_logo_render_static(void)
{
    int row;

    printf("\n");
    for (row = 0; row < UI_LOGO_HEIGHT; row++) {
        printf("%s\n", LOGO_LINES[row]);
    }
    printf("\n");
    printf("%s\n", VERSION_TEXT);
    printf("%s\n", HELP_TEXT);
}

/*
 * Get the frame delay in milliseconds
 */
int ui_logo_get_delay(ui_logo_t *logo)
{
    if (logo == NULL) {
        return UI_LOGO_DEFAULT_FRAME_DELAY_MS;
    }
    return logo->animation_delay_ms;
}
