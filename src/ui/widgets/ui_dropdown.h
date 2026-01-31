/*
 * ui_dropdown.h - Dropdown/select widget for CodeOSX UI library
 *
 * Provides expandable dropdown selection
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_DROPDOWN_H
#define UI_DROPDOWN_H

#include "../ui_types.h"
#include "../ui_style.h"
#include "../ui_buffer.h"

/* Maximum options in a dropdown */
#define UI_DROPDOWN_MAX_OPTIONS 64

/* Maximum option text length */
#define UI_DROPDOWN_MAX_OPTION_LEN 128

/* ============================================================================
 * Dropdown Option
 * ============================================================================
 */

typedef struct {
    char text[UI_DROPDOWN_MAX_OPTION_LEN];
    int enabled;
    void *user_data;
} ui_dropdown_option_t;

/* ============================================================================
 * Dropdown State (external, managed by caller)
 * ============================================================================
 */

typedef struct {
    int selected;         /* Currently selected option (-1 for none) */
    int highlighted;      /* Highlighted option when expanded */
    int expanded;         /* Whether dropdown is expanded */
    int scroll_offset;    /* For scrolling in expanded view */
    int focused;          /* Has focus */
} ui_dropdown_state_t;

/* ============================================================================
 * Dropdown Widget
 * ============================================================================
 */

typedef struct {
    /* Options */
    ui_dropdown_option_t options[UI_DROPDOWN_MAX_OPTIONS];
    int option_count;

    /* Label/placeholder */
    char label[128];
    char placeholder[128];

    /* Styles */
    ui_style_t label_style;
    ui_style_t normal_style;
    ui_style_t selected_style;
    ui_style_t highlight_style;
    ui_style_t disabled_style;

    /* Display options */
    int max_visible;      /* Max visible options when expanded (0 = all) */
    char expand_char;     /* Character to show dropdown indicator */
} ui_dropdown_t;

/* ============================================================================
 * Dropdown Functions
 * ============================================================================
 */

/*
 * Initialize dropdown with defaults
 */
void ui_dropdown_init(ui_dropdown_t *dropdown);

/*
 * Initialize dropdown state
 */
void ui_dropdown_state_init(ui_dropdown_state_t *state);

/*
 * Clear all options
 */
void ui_dropdown_clear(ui_dropdown_t *dropdown);

/*
 * Add option
 * Returns index of added option, or -1 if full
 */
int ui_dropdown_add_option(ui_dropdown_t *dropdown, const char *text);

/*
 * Add option with enabled flag
 */
int ui_dropdown_add_option_ex(ui_dropdown_t *dropdown, const char *text, int enabled, void *user_data);

/*
 * Set label
 */
void ui_dropdown_set_label(ui_dropdown_t *dropdown, const char *label);

/*
 * Set placeholder (shown when no selection)
 */
void ui_dropdown_set_placeholder(ui_dropdown_t *dropdown, const char *placeholder);

/*
 * Render dropdown (collapsed state shows selected item, expanded shows list)
 */
void ui_dropdown_render(const ui_dropdown_t *dropdown, const ui_dropdown_state_t *state,
                        ui_buffer_t *buf, ui_rect_t area);

/*
 * Get height needed when expanded
 */
int ui_dropdown_expanded_height(const ui_dropdown_t *dropdown);

/* ============================================================================
 * Dropdown State Management
 * ============================================================================
 */

/*
 * Expand dropdown (show options)
 */
void ui_dropdown_expand(ui_dropdown_state_t *state);

/*
 * Collapse dropdown (hide options)
 */
void ui_dropdown_collapse(ui_dropdown_state_t *state);

/*
 * Toggle expanded state
 */
void ui_dropdown_toggle(ui_dropdown_state_t *state);

/*
 * Move highlight up
 */
void ui_dropdown_highlight_previous(const ui_dropdown_t *dropdown, ui_dropdown_state_t *state);

/*
 * Move highlight down
 */
void ui_dropdown_highlight_next(const ui_dropdown_t *dropdown, ui_dropdown_state_t *state);

/*
 * Select highlighted option
 */
void ui_dropdown_select_highlighted(const ui_dropdown_t *dropdown, ui_dropdown_state_t *state);

/*
 * Get selected option
 */
const ui_dropdown_option_t* ui_dropdown_get_selected(const ui_dropdown_t *dropdown,
                                                      const ui_dropdown_state_t *state);

/*
 * Get selected text
 */
const char* ui_dropdown_get_selected_text(const ui_dropdown_t *dropdown,
                                          const ui_dropdown_state_t *state);

#endif /* UI_DROPDOWN_H */
