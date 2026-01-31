/*
 * ui_message.h - Message box widget for CodeOSX UI library
 *
 * Provides styled message boxes for info/warning/error/success
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_MESSAGE_H
#define UI_MESSAGE_H

#include "../ui_types.h"
#include "../ui_style.h"
#include "../ui_buffer.h"

/* ============================================================================
 * Message Types
 * ============================================================================
 */

typedef enum {
    UI_MESSAGE_INFO,      /* Informational message (cyan) */
    UI_MESSAGE_SUCCESS,   /* Success message (green) */
    UI_MESSAGE_WARNING,   /* Warning message (yellow) */
    UI_MESSAGE_ERROR      /* Error message (red) */
} ui_message_type_t;

/* ============================================================================
 * Message Widget
 * ============================================================================
 */

typedef struct {
    /* Content */
    char title[128];
    char text[1024];

    /* Type determines colors */
    ui_message_type_t type;

    /* Custom styles (override type defaults if set) */
    int use_custom_style;
    ui_style_t title_style;
    ui_style_t text_style;
    ui_style_t border_style;

    /* Display options */
    ui_border_type_t border_type;
    int show_icon;        /* Show icon prefix based on type */
    int word_wrap;        /* Wrap long text */
} ui_message_t;

/* ============================================================================
 * Message Functions
 * ============================================================================
 */

/*
 * Initialize message with defaults
 */
void ui_message_init(ui_message_t *message);

/*
 * Initialize message with type
 */
void ui_message_init_type(ui_message_t *message, ui_message_type_t type);

/*
 * Set message type
 */
void ui_message_set_type(ui_message_t *message, ui_message_type_t type);

/*
 * Set title
 */
void ui_message_set_title(ui_message_t *message, const char *title);

/*
 * Set text
 */
void ui_message_set_text(ui_message_t *message, const char *text);

/*
 * Set border type
 */
void ui_message_set_border(ui_message_t *message, ui_border_type_t border_type);

/*
 * Set custom styles
 */
void ui_message_set_custom_style(ui_message_t *message,
                                  ui_style_t title_style,
                                  ui_style_t text_style,
                                  ui_style_t border_style);

/*
 * Clear custom styles (use type defaults)
 */
void ui_message_use_default_style(ui_message_t *message);

/*
 * Enable/disable icon
 */
void ui_message_show_icon(ui_message_t *message, int show);

/*
 * Enable/disable word wrap
 */
void ui_message_enable_wrap(ui_message_t *message, int enable);

/*
 * Render message to buffer
 */
void ui_message_render(const ui_message_t *message, ui_buffer_t *buf, ui_rect_t area);

/*
 * Render message as inline text (no border)
 */
void ui_message_render_inline(const ui_message_t *message, ui_buffer_t *buf, int x, int y, int width);

/*
 * Get required height for message (including border if present)
 */
int ui_message_required_height(const ui_message_t *message, int width);

/* ============================================================================
 * Convenience Builders
 * ============================================================================
 */

/*
 * Create info message
 */
ui_message_t ui_message_info(const char *text);

/*
 * Create info message with title
 */
ui_message_t ui_message_info_titled(const char *title, const char *text);

/*
 * Create success message
 */
ui_message_t ui_message_success(const char *text);

/*
 * Create warning message
 */
ui_message_t ui_message_warning(const char *text);

/*
 * Create error message
 */
ui_message_t ui_message_error(const char *text);

/*
 * Create error message with title
 */
ui_message_t ui_message_error_titled(const char *title, const char *text);

#endif /* UI_MESSAGE_H */
