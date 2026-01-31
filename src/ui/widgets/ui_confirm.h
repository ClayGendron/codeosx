/*
 * ui_confirm.h - Confirmation dialog widget for CodeOSX UI library
 *
 * Provides yes/no confirmation with Tab navigation
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_CONFIRM_H
#define UI_CONFIRM_H

#include "../ui_types.h"
#include "../ui_style.h"
#include "../ui_buffer.h"

/* ============================================================================
 * Confirm Result
 * ============================================================================
 */

typedef enum {
    UI_CONFIRM_NONE,      /* No selection yet */
    UI_CONFIRM_YES,       /* User selected yes */
    UI_CONFIRM_NO,        /* User selected no */
    UI_CONFIRM_CANCEL     /* User cancelled (e.g., Escape) */
} ui_confirm_result_t;

/* ============================================================================
 * Confirm State (external, managed by caller)
 * ============================================================================
 */

typedef struct {
    int selected;         /* 0 = yes, 1 = no (default depends on default_no) */
    int focused;          /* Has focus */
} ui_confirm_state_t;

/* ============================================================================
 * Confirm Widget
 * ============================================================================
 */

typedef struct {
    /* Message/prompt */
    char message[256];

    /* Button labels */
    char yes_label[32];
    char no_label[32];

    /* Styles */
    ui_style_t message_style;
    ui_style_t button_style;
    ui_style_t selected_style;

    /* Options */
    int default_no;       /* If true, "No" is initially selected */
} ui_confirm_t;

/* ============================================================================
 * Confirm Functions
 * ============================================================================
 */

/*
 * Initialize confirm with defaults
 */
void ui_confirm_init(ui_confirm_t *confirm);

/*
 * Initialize confirm state
 */
void ui_confirm_state_init(ui_confirm_state_t *state, int default_no);

/*
 * Set message
 */
void ui_confirm_set_message(ui_confirm_t *confirm, const char *message);

/*
 * Set button labels
 */
void ui_confirm_set_labels(ui_confirm_t *confirm, const char *yes_label, const char *no_label);

/*
 * Set styles
 */
void ui_confirm_set_message_style(ui_confirm_t *confirm, ui_style_t style);
void ui_confirm_set_button_style(ui_confirm_t *confirm, ui_style_t style);
void ui_confirm_set_selected_style(ui_confirm_t *confirm, ui_style_t style);

/*
 * Render confirm to buffer
 */
void ui_confirm_render(const ui_confirm_t *confirm, const ui_confirm_state_t *state,
                       ui_buffer_t *buf, ui_rect_t area);

/*
 * Render confirm as single line: "Message [Yes] [No]"
 */
void ui_confirm_render_inline(const ui_confirm_t *confirm, const ui_confirm_state_t *state,
                              ui_buffer_t *buf, int x, int y, int width);

/* ============================================================================
 * Confirm State Management
 * ============================================================================
 */

/*
 * Toggle selection (Tab key)
 */
void ui_confirm_toggle(ui_confirm_state_t *state);

/*
 * Select yes
 */
void ui_confirm_select_yes(ui_confirm_state_t *state);

/*
 * Select no
 */
void ui_confirm_select_no(ui_confirm_state_t *state);

/*
 * Get current selection as result
 */
ui_confirm_result_t ui_confirm_get_result(const ui_confirm_state_t *state);

/*
 * Check if yes is selected
 */
int ui_confirm_is_yes(const ui_confirm_state_t *state);

/*
 * Check if no is selected
 */
int ui_confirm_is_no(const ui_confirm_state_t *state);

/* ============================================================================
 * Convenience Builders
 * ============================================================================
 */

/*
 * Create a simple yes/no confirm
 */
ui_confirm_t ui_confirm_simple(const char *message);

/*
 * Create a confirm with custom labels
 */
ui_confirm_t ui_confirm_custom(const char *message, const char *yes_label, const char *no_label);

/*
 * Create a danger confirm (defaults to No)
 */
ui_confirm_t ui_confirm_danger(const char *message);

#endif /* UI_CONFIRM_H */
