/*
 * ui_dropdown.c - Dropdown/select widget for CodeOSX UI library
 *
 * Provides expandable dropdown selection
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_dropdown.h"
#include "../ui_text.h"
#include <string.h>

/* ============================================================================
 * Dropdown Functions
 * ============================================================================
 */

void ui_dropdown_init(ui_dropdown_t *dropdown)
{
    if (!dropdown) return;

    memset(dropdown, 0, sizeof(ui_dropdown_t));
    dropdown->option_count = 0;
    dropdown->label[0] = '\0';
    strcpy(dropdown->placeholder, "Select...");
    dropdown->label_style = UI_STYLE_DEFAULT;
    dropdown->normal_style = UI_STYLE_DEFAULT;
    dropdown->selected_style = UI_STYLE_BOLD;
    dropdown->highlight_style = UI_STYLE_HIGHLIGHT;
    dropdown->disabled_style = UI_STYLE_DIM;
    dropdown->max_visible = 0;  /* Show all */
    dropdown->expand_char = 'v';
}

void ui_dropdown_state_init(ui_dropdown_state_t *state)
{
    if (!state) return;

    state->selected = -1;
    state->highlighted = 0;
    state->expanded = 0;
    state->scroll_offset = 0;
    state->focused = 1;
}

void ui_dropdown_clear(ui_dropdown_t *dropdown)
{
    if (dropdown) dropdown->option_count = 0;
}

int ui_dropdown_add_option(ui_dropdown_t *dropdown, const char *text)
{
    return ui_dropdown_add_option_ex(dropdown, text, 1, NULL);
}

int ui_dropdown_add_option_ex(ui_dropdown_t *dropdown, const char *text, int enabled, void *user_data)
{
    int index;

    if (!dropdown || dropdown->option_count >= UI_DROPDOWN_MAX_OPTIONS) {
        return -1;
    }

    index = dropdown->option_count;

    if (text) {
        ui_text_copy(dropdown->options[index].text, text, UI_DROPDOWN_MAX_OPTION_LEN);
    } else {
        dropdown->options[index].text[0] = '\0';
    }

    dropdown->options[index].enabled = enabled;
    dropdown->options[index].user_data = user_data;
    dropdown->option_count++;

    return index;
}

void ui_dropdown_set_label(ui_dropdown_t *dropdown, const char *label)
{
    if (!dropdown) return;

    if (label) {
        ui_text_copy(dropdown->label, label, sizeof(dropdown->label));
    } else {
        dropdown->label[0] = '\0';
    }
}

void ui_dropdown_set_placeholder(ui_dropdown_t *dropdown, const char *placeholder)
{
    if (!dropdown) return;

    if (placeholder) {
        ui_text_copy(dropdown->placeholder, placeholder, sizeof(dropdown->placeholder));
    } else {
        dropdown->placeholder[0] = '\0';
    }
}

void ui_dropdown_render(const ui_dropdown_t *dropdown, const ui_dropdown_state_t *state,
                        ui_buffer_t *buf, ui_rect_t area)
{
    int x, y;
    int label_len;
    int dropdown_width;
    const char *display_text;
    char truncated[UI_DROPDOWN_MAX_OPTION_LEN];
    int i;
    int visible_count;
    ui_style_t style;

    if (!dropdown || !state || !buf) return;
    if (area.width <= 0 || area.height <= 0) return;

    x = area.x;
    y = area.y;

    /* Draw label if present */
    label_len = ui_text_width(dropdown->label);
    if (label_len > 0) {
        ui_buffer_draw_str_styled(buf, x, y, dropdown->label, dropdown->label_style);
        x += label_len + 1;
    }

    /* Calculate dropdown display width */
    dropdown_width = area.width - (x - area.x);
    if (dropdown_width < 3) dropdown_width = 3;

    /* Draw selected/placeholder text */
    if (state->selected >= 0 && state->selected < dropdown->option_count) {
        display_text = dropdown->options[state->selected].text;
        style = dropdown->selected_style;
    } else {
        display_text = dropdown->placeholder;
        style = dropdown->normal_style;
    }

    /* Truncate text to fit (leave room for expand char) */
    ui_text_truncate(display_text, dropdown_width - 2, UI_TRUNCATE_END,
                    truncated, sizeof(truncated));

    /* Draw collapsed header */
    if (state->focused && !state->expanded) {
        style = ui_style_add_reverse(style);
    }
    ui_buffer_draw_str_styled(buf, x, y, truncated, style);

    /* Draw expand indicator */
    ui_buffer_set_cell_styled(buf, x + dropdown_width - 1, y,
                              state->expanded ? '^' : dropdown->expand_char,
                              dropdown->label_style);

    /* If expanded, draw options below */
    if (state->expanded && area.height > 1) {
        visible_count = dropdown->option_count;
        if (dropdown->max_visible > 0 && visible_count > dropdown->max_visible) {
            visible_count = dropdown->max_visible;
        }
        if (visible_count > area.height - 1) {
            visible_count = area.height - 1;
        }

        for (i = 0; i < visible_count; i++) {
            int opt_idx = state->scroll_offset + i;
            if (opt_idx >= dropdown->option_count) break;

            y++;

            /* Determine style */
            if (!dropdown->options[opt_idx].enabled) {
                style = dropdown->disabled_style;
            } else if (opt_idx == state->highlighted) {
                style = dropdown->highlight_style;
            } else if (opt_idx == state->selected) {
                style = dropdown->selected_style;
            } else {
                style = dropdown->normal_style;
            }

            /* Draw option */
            ui_text_truncate(dropdown->options[opt_idx].text, dropdown_width,
                            UI_TRUNCATE_END, truncated, sizeof(truncated));

            /* Highlight full line */
            if (opt_idx == state->highlighted) {
                int j;
                for (j = 0; j < dropdown_width; j++) {
                    ui_buffer_set_cell_styled(buf, x + j, y, ' ', style);
                }
            }

            ui_buffer_draw_str_styled(buf, x, y, truncated, style);
        }
    }
}

int ui_dropdown_expanded_height(const ui_dropdown_t *dropdown)
{
    int height;

    if (!dropdown) return 1;

    height = 1 + dropdown->option_count;  /* Header + options */

    if (dropdown->max_visible > 0 && dropdown->option_count > dropdown->max_visible) {
        height = 1 + dropdown->max_visible;
    }

    return height;
}

/* ============================================================================
 * Dropdown State Management
 * ============================================================================
 */

void ui_dropdown_expand(ui_dropdown_state_t *state)
{
    if (state) {
        state->expanded = 1;
        /* Highlight current selection or first item */
        if (state->selected >= 0) {
            state->highlighted = state->selected;
        }
    }
}

void ui_dropdown_collapse(ui_dropdown_state_t *state)
{
    if (state) state->expanded = 0;
}

void ui_dropdown_toggle(ui_dropdown_state_t *state)
{
    if (state) {
        if (state->expanded) {
            ui_dropdown_collapse(state);
        } else {
            ui_dropdown_expand(state);
        }
    }
}

void ui_dropdown_highlight_previous(const ui_dropdown_t *dropdown, ui_dropdown_state_t *state)
{
    int i;

    if (!dropdown || !state || dropdown->option_count == 0) return;

    /* Find previous enabled option */
    for (i = state->highlighted - 1; i >= 0; i--) {
        if (dropdown->options[i].enabled) {
            state->highlighted = i;

            /* Adjust scroll */
            if (state->highlighted < state->scroll_offset) {
                state->scroll_offset = state->highlighted;
            }
            return;
        }
    }
}

void ui_dropdown_highlight_next(const ui_dropdown_t *dropdown, ui_dropdown_state_t *state)
{
    int i;
    int max_visible;

    if (!dropdown || !state || dropdown->option_count == 0) return;

    /* Find next enabled option */
    for (i = state->highlighted + 1; i < dropdown->option_count; i++) {
        if (dropdown->options[i].enabled) {
            state->highlighted = i;

            /* Adjust scroll */
            max_visible = dropdown->max_visible > 0 ? dropdown->max_visible : dropdown->option_count;
            if (state->highlighted >= state->scroll_offset + max_visible) {
                state->scroll_offset = state->highlighted - max_visible + 1;
            }
            return;
        }
    }
}

void ui_dropdown_select_highlighted(const ui_dropdown_t *dropdown, ui_dropdown_state_t *state)
{
    if (!dropdown || !state) return;

    if (state->highlighted >= 0 && state->highlighted < dropdown->option_count) {
        if (dropdown->options[state->highlighted].enabled) {
            state->selected = state->highlighted;
            ui_dropdown_collapse(state);
        }
    }
}

const ui_dropdown_option_t* ui_dropdown_get_selected(const ui_dropdown_t *dropdown,
                                                      const ui_dropdown_state_t *state)
{
    if (!dropdown || !state) return NULL;
    if (state->selected < 0 || state->selected >= dropdown->option_count) return NULL;
    return &dropdown->options[state->selected];
}

const char* ui_dropdown_get_selected_text(const ui_dropdown_t *dropdown,
                                          const ui_dropdown_state_t *state)
{
    const ui_dropdown_option_t *opt = ui_dropdown_get_selected(dropdown, state);
    return opt ? opt->text : "";
}
