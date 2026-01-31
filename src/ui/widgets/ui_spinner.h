/*
 * ui_spinner.h - Spinner widget for CodeOSX UI library
 *
 * Provides animated spinner for indicating activity
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_SPINNER_H
#define UI_SPINNER_H

#include "../ui_types.h"
#include "../ui_style.h"
#include "../ui_buffer.h"

/* Maximum frames in a spinner animation */
#define UI_SPINNER_MAX_FRAMES 32

/* Maximum frame length */
#define UI_SPINNER_MAX_FRAME_LEN 8

/* ============================================================================
 * Predefined Spinner Types
 * ============================================================================
 */

typedef enum {
    UI_SPINNER_LINE,      /* |/-\ */
    UI_SPINNER_DOTS,      /* .oOo */
    UI_SPINNER_BRAILLE,   /* Unicode braille pattern */
    UI_SPINNER_CLOCK,     /* Clock hands (unicode) */
    UI_SPINNER_BOUNCE,    /* [=   ] -> [  =] */
    UI_SPINNER_ARROW,     /* <- -> */
    UI_SPINNER_CUSTOM     /* User-defined frames */
} ui_spinner_type_t;

/* ============================================================================
 * Spinner Widget
 * ============================================================================
 */

typedef struct {
    /* Animation frames */
    char frames[UI_SPINNER_MAX_FRAMES][UI_SPINNER_MAX_FRAME_LEN];
    int frame_count;
    int current_frame;

    /* Label */
    char label[128];
    int label_position;  /* 0 = after spinner, 1 = before spinner */

    /* Style */
    ui_style_t spinner_style;
    ui_style_t label_style;

    /* State */
    int running;
} ui_spinner_t;

/* ============================================================================
 * Spinner Functions
 * ============================================================================
 */

/*
 * Initialize spinner with a predefined type
 */
void ui_spinner_init(ui_spinner_t *spinner, ui_spinner_type_t type);

/*
 * Initialize spinner with custom frames
 * frames is an array of strings, NULL-terminated
 */
void ui_spinner_init_custom(ui_spinner_t *spinner, const char **frames, int count);

/*
 * Set spinner label
 */
void ui_spinner_set_label(ui_spinner_t *spinner, const char *label);

/*
 * Set spinner style
 */
void ui_spinner_set_style(ui_spinner_t *spinner, ui_style_t style);

/*
 * Set label style
 */
void ui_spinner_set_label_style(ui_spinner_t *spinner, ui_style_t style);

/*
 * Set label position (0 = after, 1 = before)
 */
void ui_spinner_set_label_position(ui_spinner_t *spinner, int before);

/*
 * Advance to next frame
 * Call this periodically to animate
 */
void ui_spinner_tick(ui_spinner_t *spinner);

/*
 * Reset to first frame
 */
void ui_spinner_reset(ui_spinner_t *spinner);

/*
 * Start spinner (set running flag)
 */
void ui_spinner_start(ui_spinner_t *spinner);

/*
 * Stop spinner (clear running flag)
 */
void ui_spinner_stop(ui_spinner_t *spinner);

/*
 * Check if spinner is running
 */
int ui_spinner_is_running(const ui_spinner_t *spinner);

/*
 * Get current frame as string
 */
const char* ui_spinner_get_frame(const ui_spinner_t *spinner);

/*
 * Render spinner to buffer at position
 */
void ui_spinner_render(const ui_spinner_t *spinner, ui_buffer_t *buf, int x, int y);

/*
 * Render spinner with area constraint
 */
void ui_spinner_render_in_rect(const ui_spinner_t *spinner, ui_buffer_t *buf, ui_rect_t area);

/*
 * Get width of spinner (including label)
 */
int ui_spinner_width(const ui_spinner_t *spinner);

/* ============================================================================
 * Convenience Functions
 * ============================================================================
 */

/*
 * Create a labeled spinner with default animation
 */
ui_spinner_t ui_spinner_labeled(const char *label);

/*
 * Create a spinner with specific type and label
 */
ui_spinner_t ui_spinner_with_type(ui_spinner_type_t type, const char *label);

#endif /* UI_SPINNER_H */
