/*
 * ui_list.c - List widget for CodeOSX UI library
 *
 * Provides scrollable list of items with selection support
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_list.h"
#include "../ui_text.h"
#include <string.h>

/* ============================================================================
 * List Functions
 * ============================================================================
 */

void ui_list_init(ui_list_t *list)
{
    if (!list) return;

    memset(list, 0, sizeof(ui_list_t));
    list->item_count = 0;
    list->normal_style = UI_STYLE_DEFAULT;
    list->selected_style = UI_STYLE_HIGHLIGHT;
    list->disabled_style = UI_STYLE_DIM;
    strcpy(list->select_marker, "> ");
    strcpy(list->unselect_marker, "  ");
    list->highlight_full_line = 1;
    list->show_selection_marker = 1;
}

void ui_list_state_init(ui_list_state_t *state)
{
    if (!state) return;

    state->selected = 0;
    state->scroll_offset = 0;
    state->focused = 1;
}

void ui_list_clear(ui_list_t *list)
{
    if (!list) return;
    list->item_count = 0;
}

int ui_list_add_item(ui_list_t *list, const char *text)
{
    return ui_list_add_item_ex(list, text, 1, NULL);
}

int ui_list_add_item_ex(ui_list_t *list, const char *text, int enabled, void *user_data)
{
    int index;

    if (!list || list->item_count >= UI_LIST_MAX_ITEMS) {
        return -1;
    }

    index = list->item_count;

    if (text) {
        ui_text_copy(list->items[index].text, text, UI_LIST_MAX_ITEM_LEN);
    } else {
        list->items[index].text[0] = '\0';
    }

    list->items[index].enabled = enabled;
    list->items[index].user_data = user_data;
    list->item_count++;

    return index;
}

ui_list_item_t* ui_list_get_item(ui_list_t *list, int index)
{
    if (!list || index < 0 || index >= list->item_count) {
        return NULL;
    }
    return &list->items[index];
}

void ui_list_set_item_text(ui_list_t *list, int index, const char *text)
{
    ui_list_item_t *item = ui_list_get_item(list, index);
    if (item && text) {
        ui_text_copy(item->text, text, UI_LIST_MAX_ITEM_LEN);
    }
}

void ui_list_set_item_enabled(ui_list_t *list, int index, int enabled)
{
    ui_list_item_t *item = ui_list_get_item(list, index);
    if (item) {
        item->enabled = enabled;
    }
}

void ui_list_set_normal_style(ui_list_t *list, ui_style_t style)
{
    if (list) list->normal_style = style;
}

void ui_list_set_selected_style(ui_list_t *list, ui_style_t style)
{
    if (list) list->selected_style = style;
}

void ui_list_set_disabled_style(ui_list_t *list, ui_style_t style)
{
    if (list) list->disabled_style = style;
}

void ui_list_set_markers(ui_list_t *list, const char *selected, const char *unselected)
{
    if (!list) return;

    if (selected) {
        ui_text_copy(list->select_marker, selected, sizeof(list->select_marker));
    }
    if (unselected) {
        ui_text_copy(list->unselect_marker, unselected, sizeof(list->unselect_marker));
    }
}

void ui_list_render(const ui_list_t *list, const ui_list_state_t *state,
                    ui_buffer_t *buf, ui_rect_t area)
{
    int y;
    int item_idx;
    int visible_count;
    int x;
    int marker_len;
    int text_width;
    const ui_list_item_t *item;
    ui_style_t style;
    const char *marker;
    char truncated[UI_LIST_MAX_ITEM_LEN];

    if (!list || !state || !buf) return;
    if (area.width <= 0 || area.height <= 0) return;

    visible_count = area.height;
    marker_len = ui_text_width(list->select_marker);
    text_width = area.width - marker_len;
    if (text_width <= 0) text_width = 1;

    for (y = 0; y < visible_count; y++) {
        item_idx = state->scroll_offset + y;

        if (item_idx >= list->item_count) {
            /* Clear remaining lines */
            break;
        }

        item = &list->items[item_idx];

        /* Determine style */
        if (!item->enabled) {
            style = list->disabled_style;
        } else if (item_idx == state->selected && state->focused) {
            style = list->selected_style;
        } else {
            style = list->normal_style;
        }

        /* Determine marker */
        if (list->show_selection_marker && item_idx == state->selected) {
            marker = list->select_marker;
        } else if (list->show_selection_marker) {
            marker = list->unselect_marker;
        } else {
            marker = "";
        }

        /* Highlight full line if enabled */
        if (list->highlight_full_line && item_idx == state->selected && state->focused) {
            for (x = 0; x < area.width; x++) {
                ui_buffer_set_cell_styled(buf, area.x + x, area.y + y, ' ', style);
            }
        }

        /* Draw marker */
        x = area.x;
        if (list->show_selection_marker) {
            ui_buffer_draw_str_styled(buf, x, area.y + y, marker, style);
            x += marker_len;
        }

        /* Draw text (truncated if needed) */
        ui_text_truncate(item->text, text_width, UI_TRUNCATE_END, truncated, sizeof(truncated));
        ui_buffer_draw_str_styled(buf, x, area.y + y, truncated, style);
    }
}

int ui_list_visible_count(int height)
{
    return height > 0 ? height : 0;
}

/* ============================================================================
 * State Management Helpers
 * ============================================================================
 */

void ui_list_select_previous(const ui_list_t *list, ui_list_state_t *state, int visible_height)
{
    int start;
    int i;

    if (!list || !state || list->item_count == 0) return;

    start = state->selected;
    if (start < 0) start = list->item_count;

    /* Find previous enabled item */
    for (i = start - 1; i >= 0; i--) {
        if (list->items[i].enabled) {
            state->selected = i;
            ui_list_ensure_visible(list, state, visible_height);
            return;
        }
    }

    /* Wrap to end or stay at current */
}

void ui_list_select_next(const ui_list_t *list, ui_list_state_t *state, int visible_height)
{
    int start;
    int i;

    if (!list || !state || list->item_count == 0) return;

    start = state->selected;

    /* Find next enabled item */
    for (i = start + 1; i < list->item_count; i++) {
        if (list->items[i].enabled) {
            state->selected = i;
            ui_list_ensure_visible(list, state, visible_height);
            return;
        }
    }

    /* Wrap to beginning or stay at current */
}

void ui_list_select_first(const ui_list_t *list, ui_list_state_t *state)
{
    int i;

    if (!list || !state || list->item_count == 0) return;

    /* Find first enabled item */
    for (i = 0; i < list->item_count; i++) {
        if (list->items[i].enabled) {
            state->selected = i;
            state->scroll_offset = 0;
            return;
        }
    }
}

void ui_list_select_last(const ui_list_t *list, ui_list_state_t *state, int visible_height)
{
    int i;

    if (!list || !state || list->item_count == 0) return;

    /* Find last enabled item */
    for (i = list->item_count - 1; i >= 0; i--) {
        if (list->items[i].enabled) {
            state->selected = i;
            ui_list_ensure_visible(list, state, visible_height);
            return;
        }
    }
}

void ui_list_ensure_visible(const ui_list_t *list, ui_list_state_t *state, int visible_height)
{
    if (!list || !state || visible_height <= 0) return;

    /* Scroll up if selected is above viewport */
    if (state->selected < state->scroll_offset) {
        state->scroll_offset = state->selected;
    }

    /* Scroll down if selected is below viewport */
    if (state->selected >= state->scroll_offset + visible_height) {
        state->scroll_offset = state->selected - visible_height + 1;
    }

    /* Clamp scroll offset */
    if (state->scroll_offset > list->item_count - visible_height) {
        state->scroll_offset = list->item_count - visible_height;
    }
    if (state->scroll_offset < 0) {
        state->scroll_offset = 0;
    }
}

const ui_list_item_t* ui_list_get_selected(const ui_list_t *list, const ui_list_state_t *state)
{
    if (!list || !state) return NULL;
    if (state->selected < 0 || state->selected >= list->item_count) return NULL;
    return &list->items[state->selected];
}
