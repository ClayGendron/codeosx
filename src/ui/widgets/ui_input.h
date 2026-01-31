/*
 * ui_input.h - Text input widget for CodeOSX UI library
 *
 * Provides single-line text input with cursor support
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_INPUT_H
#define UI_INPUT_H

#include "../ui_types.h"
#include "../ui_style.h"
#include "../ui_buffer.h"

/* Maximum input length */
#define UI_INPUT_MAX_LEN 1024

/* ============================================================================
 * Input State (external, managed by caller)
 * ============================================================================
 */

typedef struct {
    char buffer[UI_INPUT_MAX_LEN];  /* Input text buffer */
    int cursor;                      /* Cursor position (0-based) */
    int length;                      /* Current text length */
    int scroll_offset;               /* For long text, first visible char */
    int focused;                     /* Has input focus */
} ui_input_state_t;

/* ============================================================================
 * Input Widget
 * ============================================================================
 */

typedef struct {
    /* Placeholder text */
    char placeholder[256];

    /* Label */
    char label[128];

    /* Styles */
    ui_style_t text_style;
    ui_style_t placeholder_style;
    ui_style_t cursor_style;
    ui_style_t label_style;

    /* Display options */
    int show_cursor;        /* Show cursor character */
    char cursor_char;       /* Cursor character (e.g., '_' or '|') */
    int password_mode;      /* Show asterisks instead of text */
} ui_input_t;

/* ============================================================================
 * Input Functions
 * ============================================================================
 */

/*
 * Initialize input with defaults
 */
void ui_input_init(ui_input_t *input);

/*
 * Initialize input state
 */
void ui_input_state_init(ui_input_state_t *state);

/*
 * Set placeholder text
 */
void ui_input_set_placeholder(ui_input_t *input, const char *placeholder);

/*
 * Set label
 */
void ui_input_set_label(ui_input_t *input, const char *label);

/*
 * Enable/disable password mode
 */
void ui_input_set_password_mode(ui_input_t *input, int enabled);

/*
 * Render input to buffer
 */
void ui_input_render(const ui_input_t *input, const ui_input_state_t *state,
                     ui_buffer_t *buf, ui_rect_t area);

/* ============================================================================
 * Input State Management
 * ============================================================================
 */

/*
 * Set input text
 */
void ui_input_set_text(ui_input_state_t *state, const char *text);

/*
 * Get input text
 */
const char* ui_input_get_text(const ui_input_state_t *state);

/*
 * Insert character at cursor
 */
int ui_input_insert_char(ui_input_state_t *state, char ch);

/*
 * Delete character before cursor (backspace)
 */
int ui_input_backspace(ui_input_state_t *state);

/*
 * Delete character at cursor (delete key)
 */
int ui_input_delete(ui_input_state_t *state);

/*
 * Move cursor left
 */
void ui_input_cursor_left(ui_input_state_t *state);

/*
 * Move cursor right
 */
void ui_input_cursor_right(ui_input_state_t *state);

/*
 * Move cursor to start
 */
void ui_input_cursor_home(ui_input_state_t *state);

/*
 * Move cursor to end
 */
void ui_input_cursor_end(ui_input_state_t *state);

/*
 * Clear input
 */
void ui_input_clear(ui_input_state_t *state);

/*
 * Ensure cursor is visible (adjust scroll)
 */
void ui_input_ensure_cursor_visible(ui_input_state_t *state, int visible_width);

#endif /* UI_INPUT_H */
