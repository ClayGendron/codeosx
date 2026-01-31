/*
 * ui_list.h - List widget for CodeOSX UI library
 *
 * Provides scrollable list of items with selection support
 * State is external (caller manages selection index)
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_LIST_H
#define UI_LIST_H

#include "../ui_types.h"
#include "../ui_style.h"
#include "../ui_buffer.h"

/* Maximum items in a list */
#define UI_LIST_MAX_ITEMS 256

/* Maximum item text length */
#define UI_LIST_MAX_ITEM_LEN 256

/* ============================================================================
 * List Item
 * ============================================================================
 */

typedef struct {
    char text[UI_LIST_MAX_ITEM_LEN];
    int enabled;      /* 0 = disabled/grayed out */
    void *user_data;  /* Optional user data pointer */
} ui_list_item_t;

/* ============================================================================
 * List State (external, managed by caller)
 * ============================================================================
 */

typedef struct {
    int selected;     /* Currently selected index (-1 for none) */
    int scroll_offset;/* First visible item index */
    int focused;      /* Whether list has focus */
} ui_list_state_t;

/* ============================================================================
 * List Widget
 * ============================================================================
 */

typedef struct {
    /* Items */
    ui_list_item_t items[UI_LIST_MAX_ITEMS];
    int item_count;

    /* Styles */
    ui_style_t normal_style;
    ui_style_t selected_style;
    ui_style_t disabled_style;

    /* Selection markers */
    char select_marker[8];      /* e.g., ">" or "* " */
    char unselect_marker[8];    /* e.g., " " or "  " */

    /* Display options */
    int highlight_full_line;    /* Highlight entire line or just text */
    int show_selection_marker;  /* Show marker before selected item */
} ui_list_t;

/* ============================================================================
 * List Functions
 * ============================================================================
 */

/*
 * Initialize list with defaults
 */
void ui_list_init(ui_list_t *list);

/*
 * Initialize list state
 */
void ui_list_state_init(ui_list_state_t *state);

/*
 * Clear all items from list
 */
void ui_list_clear(ui_list_t *list);

/*
 * Add item to list
 * Returns index of added item, or -1 if list is full
 */
int ui_list_add_item(ui_list_t *list, const char *text);

/*
 * Add item with enabled flag
 */
int ui_list_add_item_ex(ui_list_t *list, const char *text, int enabled, void *user_data);

/*
 * Get item at index
 * Returns NULL if out of bounds
 */
ui_list_item_t* ui_list_get_item(ui_list_t *list, int index);

/*
 * Set item text
 */
void ui_list_set_item_text(ui_list_t *list, int index, const char *text);

/*
 * Set item enabled state
 */
void ui_list_set_item_enabled(ui_list_t *list, int index, int enabled);

/*
 * Set styles
 */
void ui_list_set_normal_style(ui_list_t *list, ui_style_t style);
void ui_list_set_selected_style(ui_list_t *list, ui_style_t style);
void ui_list_set_disabled_style(ui_list_t *list, ui_style_t style);

/*
 * Set selection markers
 */
void ui_list_set_markers(ui_list_t *list, const char *selected, const char *unselected);

/*
 * Render list to buffer
 */
void ui_list_render(const ui_list_t *list, const ui_list_state_t *state,
                    ui_buffer_t *buf, ui_rect_t area);

/*
 * Calculate visible item count for given height
 */
int ui_list_visible_count(int height);

/* ============================================================================
 * State Management Helpers
 * ============================================================================
 */

/*
 * Move selection up
 * Skips disabled items
 * Handles scrolling
 */
void ui_list_select_previous(const ui_list_t *list, ui_list_state_t *state, int visible_height);

/*
 * Move selection down
 * Skips disabled items
 * Handles scrolling
 */
void ui_list_select_next(const ui_list_t *list, ui_list_state_t *state, int visible_height);

/*
 * Select first item
 */
void ui_list_select_first(const ui_list_t *list, ui_list_state_t *state);

/*
 * Select last item
 */
void ui_list_select_last(const ui_list_t *list, ui_list_state_t *state, int visible_height);

/*
 * Ensure selected item is visible (adjust scroll if needed)
 */
void ui_list_ensure_visible(const ui_list_t *list, ui_list_state_t *state, int visible_height);

/*
 * Get currently selected item
 * Returns NULL if no selection
 */
const ui_list_item_t* ui_list_get_selected(const ui_list_t *list, const ui_list_state_t *state);

#endif /* UI_LIST_H */
