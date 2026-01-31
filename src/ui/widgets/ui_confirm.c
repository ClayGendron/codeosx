/*
 * ui_confirm.c - Confirmation dialog widget for CodeOSX UI library
 *
 * Provides yes/no confirmation with Tab navigation
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_confirm.h"
#include "../ui_text.h"
#include <string.h>

/* ============================================================================
 * Confirm Functions
 * ============================================================================
 */

void ui_confirm_init(ui_confirm_t *confirm)
{
    if (!confirm) return;

    memset(confirm, 0, sizeof(ui_confirm_t));
    confirm->message[0] = '\0';
    strcpy(confirm->yes_label, "Yes");
    strcpy(confirm->no_label, "No");
    confirm->message_style = UI_STYLE_DEFAULT;
    confirm->button_style = UI_STYLE_DEFAULT;
    confirm->selected_style = UI_STYLE_HIGHLIGHT;
    confirm->default_no = 0;
}

void ui_confirm_state_init(ui_confirm_state_t *state, int default_no)
{
    if (!state) return;

    state->selected = default_no ? 1 : 0;
    state->focused = 1;
}

void ui_confirm_set_message(ui_confirm_t *confirm, const char *message)
{
    if (!confirm) return;

    if (message) {
        ui_text_copy(confirm->message, message, sizeof(confirm->message));
    } else {
        confirm->message[0] = '\0';
    }
}

void ui_confirm_set_labels(ui_confirm_t *confirm, const char *yes_label, const char *no_label)
{
    if (!confirm) return;

    if (yes_label) {
        ui_text_copy(confirm->yes_label, yes_label, sizeof(confirm->yes_label));
    }
    if (no_label) {
        ui_text_copy(confirm->no_label, no_label, sizeof(confirm->no_label));
    }
}

void ui_confirm_set_message_style(ui_confirm_t *confirm, ui_style_t style)
{
    if (confirm) confirm->message_style = style;
}

void ui_confirm_set_button_style(ui_confirm_t *confirm, ui_style_t style)
{
    if (confirm) confirm->button_style = style;
}

void ui_confirm_set_selected_style(ui_confirm_t *confirm, ui_style_t style)
{
    if (confirm) confirm->selected_style = style;
}

void ui_confirm_render(const ui_confirm_t *confirm, const ui_confirm_state_t *state,
                       ui_buffer_t *buf, ui_rect_t area)
{
    int message_len;
    int yes_len;
    int no_len;
    int buttons_width;
    int x, y;
    ui_style_t yes_style;
    ui_style_t no_style;

    if (!confirm || !state || !buf) return;
    if (area.width <= 0 || area.height <= 0) return;

    /* Draw message on first line */
    message_len = ui_text_width(confirm->message);
    if (message_len > 0) {
        char truncated[256];
        ui_text_truncate(confirm->message, area.width, UI_TRUNCATE_END,
                        truncated, sizeof(truncated));
        ui_buffer_draw_str_styled(buf, area.x, area.y, truncated, confirm->message_style);
    }

    /* Draw buttons on second line (or same line if height is 1) */
    y = area.height > 1 ? area.y + 1 : area.y;
    if (area.height > 1) {
        y = area.y + area.height - 1;  /* Bottom of area */
    }

    yes_len = ui_text_width(confirm->yes_label) + 2;  /* [Yes] */
    no_len = ui_text_width(confirm->no_label) + 2;    /* [No] */
    buttons_width = yes_len + 1 + no_len;

    /* Center buttons or right-align if area is small */
    if (buttons_width <= area.width) {
        x = area.x + (area.width - buttons_width) / 2;
    } else {
        x = area.x;
    }

    /* Determine styles */
    yes_style = (state->selected == 0 && state->focused) ? confirm->selected_style : confirm->button_style;
    no_style = (state->selected == 1 && state->focused) ? confirm->selected_style : confirm->button_style;

    /* Draw Yes button */
    ui_buffer_set_cell_styled(buf, x, y, '[', yes_style);
    ui_buffer_draw_str_styled(buf, x + 1, y, confirm->yes_label, yes_style);
    ui_buffer_set_cell_styled(buf, x + 1 + ui_text_width(confirm->yes_label), y, ']', yes_style);
    x += yes_len + 1;

    /* Draw No button */
    ui_buffer_set_cell_styled(buf, x, y, '[', no_style);
    ui_buffer_draw_str_styled(buf, x + 1, y, confirm->no_label, no_style);
    ui_buffer_set_cell_styled(buf, x + 1 + ui_text_width(confirm->no_label), y, ']', no_style);
}

void ui_confirm_render_inline(const ui_confirm_t *confirm, const ui_confirm_state_t *state,
                              ui_buffer_t *buf, int x, int y, int width)
{
    int message_len;
    int yes_len;
    int no_len;
    int buttons_width;
    int text_width;
    char truncated[256];
    ui_style_t yes_style;
    ui_style_t no_style;

    if (!confirm || !state || !buf || width <= 0) return;

    yes_len = ui_text_width(confirm->yes_label) + 2;  /* [Yes] */
    no_len = ui_text_width(confirm->no_label) + 2;    /* [No] */
    buttons_width = yes_len + 1 + no_len;

    /* Determine styles */
    yes_style = (state->selected == 0 && state->focused) ? confirm->selected_style : confirm->button_style;
    no_style = (state->selected == 1 && state->focused) ? confirm->selected_style : confirm->button_style;

    /* Draw message */
    text_width = width - buttons_width - 1;
    if (text_width > 0) {
        message_len = ui_text_width(confirm->message);
        if (message_len > text_width) {
            ui_text_truncate(confirm->message, text_width, UI_TRUNCATE_END,
                            truncated, sizeof(truncated));
            ui_buffer_draw_str_styled(buf, x, y, truncated, confirm->message_style);
        } else {
            ui_buffer_draw_str_styled(buf, x, y, confirm->message, confirm->message_style);
        }
        x += text_width + 1;
    }

    /* Draw Yes button */
    ui_buffer_set_cell_styled(buf, x, y, '[', yes_style);
    ui_buffer_draw_str_styled(buf, x + 1, y, confirm->yes_label, yes_style);
    ui_buffer_set_cell_styled(buf, x + 1 + ui_text_width(confirm->yes_label), y, ']', yes_style);
    x += yes_len + 1;

    /* Draw No button */
    ui_buffer_set_cell_styled(buf, x, y, '[', no_style);
    ui_buffer_draw_str_styled(buf, x + 1, y, confirm->no_label, no_style);
    ui_buffer_set_cell_styled(buf, x + 1 + ui_text_width(confirm->no_label), y, ']', no_style);
}

/* ============================================================================
 * Confirm State Management
 * ============================================================================
 */

void ui_confirm_toggle(ui_confirm_state_t *state)
{
    if (state) {
        state->selected = state->selected == 0 ? 1 : 0;
    }
}

void ui_confirm_select_yes(ui_confirm_state_t *state)
{
    if (state) state->selected = 0;
}

void ui_confirm_select_no(ui_confirm_state_t *state)
{
    if (state) state->selected = 1;
}

ui_confirm_result_t ui_confirm_get_result(const ui_confirm_state_t *state)
{
    if (!state) return UI_CONFIRM_NONE;
    return state->selected == 0 ? UI_CONFIRM_YES : UI_CONFIRM_NO;
}

int ui_confirm_is_yes(const ui_confirm_state_t *state)
{
    return state && state->selected == 0;
}

int ui_confirm_is_no(const ui_confirm_state_t *state)
{
    return state && state->selected == 1;
}

/* ============================================================================
 * Convenience Builders
 * ============================================================================
 */

ui_confirm_t ui_confirm_simple(const char *message)
{
    ui_confirm_t confirm;
    ui_confirm_init(&confirm);
    ui_confirm_set_message(&confirm, message);
    return confirm;
}

ui_confirm_t ui_confirm_custom(const char *message, const char *yes_label, const char *no_label)
{
    ui_confirm_t confirm;
    ui_confirm_init(&confirm);
    ui_confirm_set_message(&confirm, message);
    ui_confirm_set_labels(&confirm, yes_label, no_label);
    return confirm;
}

ui_confirm_t ui_confirm_danger(const char *message)
{
    ui_confirm_t confirm;
    ui_confirm_init(&confirm);
    ui_confirm_set_message(&confirm, message);
    confirm.message_style = UI_STYLE_ERROR;
    confirm.default_no = 1;
    return confirm;
}
