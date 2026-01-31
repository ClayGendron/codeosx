/*
 * ui_input.c - Text input widget for CodeOSX UI library
 *
 * Provides single-line text input with cursor support
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_input.h"
#include "../ui_text.h"
#include <string.h>

/* ============================================================================
 * Input Functions
 * ============================================================================
 */

void ui_input_init(ui_input_t *input)
{
    if (!input) return;

    memset(input, 0, sizeof(ui_input_t));
    input->placeholder[0] = '\0';
    input->label[0] = '\0';
    input->text_style = UI_STYLE_DEFAULT;
    input->placeholder_style = UI_STYLE_DIM;
    input->cursor_style = UI_STYLE_HIGHLIGHT;
    input->label_style = UI_STYLE_DEFAULT;
    input->show_cursor = 1;
    input->cursor_char = '_';
    input->password_mode = 0;
}

void ui_input_state_init(ui_input_state_t *state)
{
    if (!state) return;

    memset(state, 0, sizeof(ui_input_state_t));
    state->buffer[0] = '\0';
    state->cursor = 0;
    state->length = 0;
    state->scroll_offset = 0;
    state->focused = 1;
}

void ui_input_set_placeholder(ui_input_t *input, const char *placeholder)
{
    if (!input) return;

    if (placeholder) {
        ui_text_copy(input->placeholder, placeholder, sizeof(input->placeholder));
    } else {
        input->placeholder[0] = '\0';
    }
}

void ui_input_set_label(ui_input_t *input, const char *label)
{
    if (!input) return;

    if (label) {
        ui_text_copy(input->label, label, sizeof(input->label));
    } else {
        input->label[0] = '\0';
    }
}

void ui_input_set_password_mode(ui_input_t *input, int enabled)
{
    if (input) input->password_mode = enabled ? 1 : 0;
}

void ui_input_render(const ui_input_t *input, const ui_input_state_t *state,
                     ui_buffer_t *buf, ui_rect_t area)
{
    int x;
    int label_len;
    int input_width;
    int visible_chars;
    int i;
    int display_cursor;
    const char *text;
    char ch;

    if (!input || !state || !buf) return;
    if (area.width <= 0 || area.height <= 0) return;

    x = area.x;

    /* Draw label if present */
    label_len = ui_text_width(input->label);
    if (label_len > 0) {
        ui_buffer_draw_str_styled(buf, x, area.y, input->label, input->label_style);
        x += label_len + 1;
    }

    /* Calculate input area */
    input_width = area.width - (x - area.x);
    if (input_width <= 0) return;

    /* Determine what to display */
    text = state->buffer;
    visible_chars = input_width;
    if (input->show_cursor && state->focused) {
        visible_chars--;  /* Reserve space for cursor */
    }
    if (visible_chars <= 0) visible_chars = 1;

    if (state->length == 0 && input->placeholder[0] != '\0') {
        /* Show placeholder */
        char truncated[256];
        ui_text_truncate(input->placeholder, visible_chars, UI_TRUNCATE_END,
                        truncated, sizeof(truncated));
        ui_buffer_draw_str_styled(buf, x, area.y, truncated, input->placeholder_style);
    } else if (state->length > 0) {
        /* Show text */
        display_cursor = state->cursor - state->scroll_offset;

        for (i = 0; i < visible_chars && (state->scroll_offset + i) < state->length; i++) {
            if (input->password_mode) {
                ch = '*';
            } else {
                ch = text[state->scroll_offset + i];
            }
            ui_buffer_set_cell_styled(buf, x + i, area.y, ch, input->text_style);
        }
    }

    /* Show cursor if focused */
    if (input->show_cursor && state->focused) {
        display_cursor = state->cursor - state->scroll_offset;
        if (display_cursor >= 0 && display_cursor <= visible_chars) {
            ui_buffer_set_cell_styled(buf, x + display_cursor, area.y,
                                     input->cursor_char, input->cursor_style);
        }
    }
}

/* ============================================================================
 * Input State Management
 * ============================================================================
 */

void ui_input_set_text(ui_input_state_t *state, const char *text)
{
    if (!state) return;

    if (text) {
        state->length = ui_text_copy(state->buffer, text, UI_INPUT_MAX_LEN);
    } else {
        state->buffer[0] = '\0';
        state->length = 0;
    }
    state->cursor = state->length;
    state->scroll_offset = 0;
}

const char* ui_input_get_text(const ui_input_state_t *state)
{
    return state ? state->buffer : "";
}

int ui_input_insert_char(ui_input_state_t *state, char ch)
{
    int i;

    if (!state) return -1;
    if (state->length >= UI_INPUT_MAX_LEN - 1) return -1;
    if (ch < 32 || ch > 126) return -1;  /* Printable ASCII only */

    /* Shift characters after cursor */
    for (i = state->length; i > state->cursor; i--) {
        state->buffer[i] = state->buffer[i - 1];
    }

    /* Insert character */
    state->buffer[state->cursor] = ch;
    state->cursor++;
    state->length++;
    state->buffer[state->length] = '\0';

    return 0;
}

int ui_input_backspace(ui_input_state_t *state)
{
    int i;

    if (!state || state->cursor <= 0) return -1;

    /* Shift characters after cursor */
    for (i = state->cursor - 1; i < state->length - 1; i++) {
        state->buffer[i] = state->buffer[i + 1];
    }

    state->cursor--;
    state->length--;
    state->buffer[state->length] = '\0';

    return 0;
}

int ui_input_delete(ui_input_state_t *state)
{
    int i;

    if (!state || state->cursor >= state->length) return -1;

    /* Shift characters after cursor */
    for (i = state->cursor; i < state->length - 1; i++) {
        state->buffer[i] = state->buffer[i + 1];
    }

    state->length--;
    state->buffer[state->length] = '\0';

    return 0;
}

void ui_input_cursor_left(ui_input_state_t *state)
{
    if (state && state->cursor > 0) {
        state->cursor--;
    }
}

void ui_input_cursor_right(ui_input_state_t *state)
{
    if (state && state->cursor < state->length) {
        state->cursor++;
    }
}

void ui_input_cursor_home(ui_input_state_t *state)
{
    if (state) {
        state->cursor = 0;
        state->scroll_offset = 0;
    }
}

void ui_input_cursor_end(ui_input_state_t *state)
{
    if (state) {
        state->cursor = state->length;
    }
}

void ui_input_clear(ui_input_state_t *state)
{
    if (state) {
        state->buffer[0] = '\0';
        state->length = 0;
        state->cursor = 0;
        state->scroll_offset = 0;
    }
}

void ui_input_ensure_cursor_visible(ui_input_state_t *state, int visible_width)
{
    if (!state || visible_width <= 0) return;

    /* Scroll left if cursor before visible area */
    if (state->cursor < state->scroll_offset) {
        state->scroll_offset = state->cursor;
    }

    /* Scroll right if cursor after visible area */
    if (state->cursor >= state->scroll_offset + visible_width) {
        state->scroll_offset = state->cursor - visible_width + 1;
    }
}
