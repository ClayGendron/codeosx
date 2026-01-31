/*
 * ui_gauge.c - Gauge (progress bar) widget for CodeOSX UI library
 *
 * Provides horizontal progress bar with optional percentage display
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_gauge.h"
#include "../ui_text.h"
#include <stdio.h>
#include <string.h>

/* ============================================================================
 * Gauge Functions
 * ============================================================================
 */

void ui_gauge_init(ui_gauge_t *gauge)
{
    if (!gauge) return;

    memset(gauge, 0, sizeof(ui_gauge_t));
    gauge->progress = 0;
    gauge->max = 100;
    gauge->use_percent = 1;
    gauge->show_percent = 1;
    gauge->show_label = 0;
    gauge->label[0] = '\0';
    gauge->filled_style = ui_style_fg(UI_COLOR_GREEN);
    gauge->empty_style = UI_STYLE_DIM;
    gauge->label_style = UI_STYLE_DEFAULT;
    gauge->filled_char = '=';
    gauge->empty_char = ' ';
    gauge->tip_char = '>';
}

void ui_gauge_set_progress(ui_gauge_t *gauge, int percent)
{
    if (!gauge) return;

    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;

    gauge->progress = percent;
    gauge->use_percent = 1;
}

void ui_gauge_set_ratio(ui_gauge_t *gauge, double ratio)
{
    int percent;

    if (!gauge) return;

    if (ratio < 0.0) ratio = 0.0;
    if (ratio > 1.0) ratio = 1.0;

    percent = (int)(ratio * 100.0 + 0.5);
    ui_gauge_set_progress(gauge, percent);
}

void ui_gauge_set_value(ui_gauge_t *gauge, int value, int max)
{
    if (!gauge) return;

    if (max <= 0) max = 1;
    if (value < 0) value = 0;
    if (value > max) value = max;

    gauge->progress = value;
    gauge->max = max;
    gauge->use_percent = 0;
}

void ui_gauge_set_label(ui_gauge_t *gauge, const char *label)
{
    if (!gauge) return;

    if (label) {
        ui_text_copy(gauge->label, label, sizeof(gauge->label));
        gauge->show_label = 1;
    } else {
        gauge->label[0] = '\0';
        gauge->show_label = 0;
    }
}

void ui_gauge_set_filled_style(ui_gauge_t *gauge, ui_style_t style)
{
    if (gauge) gauge->filled_style = style;
}

void ui_gauge_set_empty_style(ui_gauge_t *gauge, ui_style_t style)
{
    if (gauge) gauge->empty_style = style;
}

void ui_gauge_set_chars(ui_gauge_t *gauge, char filled, char empty, char tip)
{
    if (!gauge) return;
    gauge->filled_char = filled;
    gauge->empty_char = empty;
    gauge->tip_char = tip;
}

void ui_gauge_render(const ui_gauge_t *gauge, ui_buffer_t *buf, ui_rect_t area)
{
    if (!gauge || !buf) return;
    if (area.height <= 0 || area.width <= 0) return;

    /* Render as single line (using first row of area) */
    ui_gauge_render_line(gauge, buf, area.x, area.y, area.width);
}

void ui_gauge_render_line(const ui_gauge_t *gauge, ui_buffer_t *buf, int x, int y, int width)
{
    int bar_width;
    int filled_width;
    int percent;
    char percent_str[16];
    int percent_len;
    int label_len;
    int i;
    int bar_start;
    int percent_x;

    if (!gauge || !buf || width <= 0) return;

    /* Calculate actual percentage */
    if (gauge->use_percent) {
        percent = gauge->progress;
    } else {
        percent = gauge->max > 0 ? (gauge->progress * 100) / gauge->max : 0;
    }

    /* Format percentage string */
    percent_len = 0;
    if (gauge->show_percent) {
        percent_len = snprintf(percent_str, sizeof(percent_str), "%d%%", percent);
    }

    /* Calculate bar width */
    label_len = gauge->show_label ? ui_text_width(gauge->label) + 1 : 0;
    bar_width = width - label_len - (gauge->show_percent ? percent_len + 1 : 0);
    if (bar_width < 3) bar_width = 3;

    /* Calculate filled portion */
    filled_width = (bar_width * percent) / 100;
    if (filled_width > bar_width) filled_width = bar_width;

    bar_start = x;

    /* Draw label if present */
    if (gauge->show_label && label_len > 0) {
        ui_buffer_draw_str_styled(buf, bar_start, y, gauge->label, gauge->label_style);
        bar_start += label_len;
    }

    /* Draw filled portion */
    for (i = 0; i < filled_width; i++) {
        char ch;
        if (i == filled_width - 1 && gauge->tip_char != '\0' && filled_width < bar_width) {
            ch = gauge->tip_char;
        } else {
            ch = gauge->filled_char;
        }
        ui_buffer_set_cell_styled(buf, bar_start + i, y, ch, gauge->filled_style);
    }

    /* Draw empty portion */
    for (i = filled_width; i < bar_width; i++) {
        ui_buffer_set_cell_styled(buf, bar_start + i, y, gauge->empty_char, gauge->empty_style);
    }

    /* Draw percentage */
    if (gauge->show_percent) {
        percent_x = bar_start + bar_width + 1;
        ui_buffer_draw_str_styled(buf, percent_x, y, percent_str, gauge->label_style);
    }
}

/* ============================================================================
 * Convenience Builders
 * ============================================================================
 */

ui_gauge_t ui_gauge_percent(int percent)
{
    ui_gauge_t gauge;
    ui_gauge_init(&gauge);
    ui_gauge_set_progress(&gauge, percent);
    return gauge;
}

ui_gauge_t ui_gauge_labeled(const char *label, int percent)
{
    ui_gauge_t gauge;
    ui_gauge_init(&gauge);
    ui_gauge_set_label(&gauge, label);
    ui_gauge_set_progress(&gauge, percent);
    return gauge;
}

ui_gauge_t ui_gauge_styled(int percent, ui_style_t filled_style)
{
    ui_gauge_t gauge;
    ui_gauge_init(&gauge);
    ui_gauge_set_progress(&gauge, percent);
    ui_gauge_set_filled_style(&gauge, filled_style);
    return gauge;
}
