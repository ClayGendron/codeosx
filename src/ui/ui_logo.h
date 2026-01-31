/*
 * ui_logo.h - Animated logo display component
 *
 * Displays the CodeOSX ASCII logo with a scramble-to-reveal animation.
 * Uses ui_viewport internally to preserve terminal scrollback.
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_LOGO_H
#define UI_LOGO_H

#include "ui_viewport.h"

/* Logo dimensions */
#define UI_LOGO_HEIGHT 5
#define UI_LOGO_WIDTH 44
#define UI_LOGO_TOTAL_LINES 8  /* logo (5) + blank (1) + version (1) + help (1) */

/* Default animation settings */
#define UI_LOGO_DEFAULT_DURATION_MS 500
#define UI_LOGO_DEFAULT_FRAME_DELAY_MS 50

/*
 * Logo component structure
 */
typedef struct {
    ui_viewport_t viewport;
    int frame;
    int total_frames;
    int animation_delay_ms;
    int running;
    unsigned int seed;  /* RNG state for scramble effect */
} ui_logo_t;

/*
 * Initialize logo component with default settings
 */
void ui_logo_init(ui_logo_t *logo);

/*
 * Configure animation timing
 *
 * duration_ms: Total animation duration in milliseconds
 * frame_delay_ms: Delay between frames in milliseconds
 */
void ui_logo_set_duration(ui_logo_t *logo, int duration_ms, int frame_delay_ms);

/*
 * Start the animation (reserves viewport space)
 */
void ui_logo_start(ui_logo_t *logo);

/*
 * Render current animation frame
 */
void ui_logo_render(ui_logo_t *logo);

/*
 * Advance to next frame
 */
void ui_logo_tick(ui_logo_t *logo);

/*
 * Check if animation is complete
 */
int ui_logo_is_done(ui_logo_t *logo);

/*
 * Stop animation and finalize (shows clean logo)
 */
void ui_logo_finish(ui_logo_t *logo);

/*
 * Render static logo without animation (for dumb terminals)
 */
void ui_logo_render_static(void);

/*
 * Get the frame delay in milliseconds
 */
int ui_logo_get_delay(ui_logo_t *logo);

#endif /* UI_LOGO_H */
