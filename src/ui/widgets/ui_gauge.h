/*
 * ui_gauge.h - Gauge (progress bar) widget for CodeOSX UI library
 *
 * Provides horizontal progress bar with optional percentage display
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_GAUGE_H
#define UI_GAUGE_H

#include "../ui_types.h"
#include "../ui_style.h"
#include "../ui_buffer.h"

/* ============================================================================
 * Gauge Widget
 * ============================================================================
 */

typedef struct {
    /* Progress (0-100 or 0.0-1.0 depending on use_percent) */
    int progress;       /* 0-100 if use_percent, else ratio based on max */
    int max;            /* Maximum value (for non-percent mode) */
    int use_percent;    /* If true, progress is 0-100 */

    /* Display options */
    int show_percent;   /* Show percentage text (e.g., "50%") */
    int show_label;     /* Show label text */
    char label[64];     /* Label text */

    /* Styles */
    ui_style_t filled_style;   /* Style for filled portion */
    ui_style_t empty_style;    /* Style for empty portion */
    ui_style_t label_style;    /* Style for percentage/label text */

    /* Characters */
    char filled_char;   /* Character for filled portion (e.g., '=' or '#') */
    char empty_char;    /* Character for empty portion (e.g., ' ' or '-') */
    char tip_char;      /* Character at the tip (e.g., '>' or '\0' for none) */
} ui_gauge_t;

/* ============================================================================
 * Gauge Functions
 * ============================================================================
 */

/*
 * Initialize gauge with defaults
 */
void ui_gauge_init(ui_gauge_t *gauge);

/*
 * Set progress (0-100)
 */
void ui_gauge_set_progress(ui_gauge_t *gauge, int percent);

/*
 * Set progress from ratio (0.0 - 1.0)
 */
void ui_gauge_set_ratio(ui_gauge_t *gauge, double ratio);

/*
 * Set progress from value and max
 */
void ui_gauge_set_value(ui_gauge_t *gauge, int value, int max);

/*
 * Set label
 */
void ui_gauge_set_label(ui_gauge_t *gauge, const char *label);

/*
 * Set filled style
 */
void ui_gauge_set_filled_style(ui_gauge_t *gauge, ui_style_t style);

/*
 * Set empty style
 */
void ui_gauge_set_empty_style(ui_gauge_t *gauge, ui_style_t style);

/*
 * Set fill characters
 */
void ui_gauge_set_chars(ui_gauge_t *gauge, char filled, char empty, char tip);

/*
 * Render gauge to buffer
 */
void ui_gauge_render(const ui_gauge_t *gauge, ui_buffer_t *buf, ui_rect_t area);

/*
 * Render gauge as a single line (common case)
 */
void ui_gauge_render_line(const ui_gauge_t *gauge, ui_buffer_t *buf, int x, int y, int width);

/* ============================================================================
 * Convenience Builders
 * ============================================================================
 */

/*
 * Create a simple percentage gauge
 */
ui_gauge_t ui_gauge_percent(int percent);

/*
 * Create a gauge with label
 */
ui_gauge_t ui_gauge_labeled(const char *label, int percent);

/*
 * Create a styled gauge (for errors, warnings, etc.)
 */
ui_gauge_t ui_gauge_styled(int percent, ui_style_t filled_style);

#endif /* UI_GAUGE_H */
