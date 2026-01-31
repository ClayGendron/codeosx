/*
 * ui_message.c - Message box widget for CodeOSX UI library
 *
 * Provides styled message boxes for info/warning/error/success
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_message.h"
#include "../ui_text.h"
#include "../ui_layout.h"
#include "../ui_caps.h"
#include <string.h>

/* Icon prefixes for each message type */
static const char *MESSAGE_ICONS[] = {
    "[i] ",   /* INFO */
    "[+] ",   /* SUCCESS */
    "[!] ",   /* WARNING */
    "[X] "    /* ERROR */
};

/* Default styles for each message type */
static void get_type_styles(ui_message_type_t type,
                            ui_style_t *title_style,
                            ui_style_t *text_style,
                            ui_style_t *border_style)
{
    switch (type) {
        case UI_MESSAGE_INFO:
            *title_style = ui_style_add_bold(ui_style_fg(UI_COLOR_CYAN));
            *text_style = UI_STYLE_DEFAULT;
            *border_style = ui_style_fg(UI_COLOR_CYAN);
            break;

        case UI_MESSAGE_SUCCESS:
            *title_style = ui_style_add_bold(ui_style_fg(UI_COLOR_GREEN));
            *text_style = UI_STYLE_DEFAULT;
            *border_style = ui_style_fg(UI_COLOR_GREEN);
            break;

        case UI_MESSAGE_WARNING:
            *title_style = ui_style_add_bold(ui_style_fg(UI_COLOR_YELLOW));
            *text_style = UI_STYLE_DEFAULT;
            *border_style = ui_style_fg(UI_COLOR_YELLOW);
            break;

        case UI_MESSAGE_ERROR:
            *title_style = ui_style_add_bold(ui_style_fg(UI_COLOR_RED));
            *text_style = UI_STYLE_DEFAULT;
            *border_style = ui_style_fg(UI_COLOR_RED);
            break;

        default:
            *title_style = UI_STYLE_BOLD;
            *text_style = UI_STYLE_DEFAULT;
            *border_style = UI_STYLE_DIM;
    }
}

/* ============================================================================
 * Message Functions
 * ============================================================================
 */

void ui_message_init(ui_message_t *message)
{
    ui_message_init_type(message, UI_MESSAGE_INFO);
}

void ui_message_init_type(ui_message_t *message, ui_message_type_t type)
{
    if (!message) return;

    memset(message, 0, sizeof(ui_message_t));
    message->title[0] = '\0';
    message->text[0] = '\0';
    message->type = type;
    message->use_custom_style = 0;
    message->border_type = UI_BORDER_NONE;
    message->show_icon = 1;
    message->word_wrap = 1;

    /* Set default styles based on type */
    get_type_styles(type, &message->title_style, &message->text_style, &message->border_style);
}

void ui_message_set_type(ui_message_t *message, ui_message_type_t type)
{
    if (!message) return;

    message->type = type;

    if (!message->use_custom_style) {
        get_type_styles(type, &message->title_style, &message->text_style, &message->border_style);
    }
}

void ui_message_set_title(ui_message_t *message, const char *title)
{
    if (!message) return;

    if (title) {
        ui_text_copy(message->title, title, sizeof(message->title));
    } else {
        message->title[0] = '\0';
    }
}

void ui_message_set_text(ui_message_t *message, const char *text)
{
    if (!message) return;

    if (text) {
        ui_text_copy(message->text, text, sizeof(message->text));
    } else {
        message->text[0] = '\0';
    }
}

void ui_message_set_border(ui_message_t *message, ui_border_type_t border_type)
{
    if (message) message->border_type = border_type;
}

void ui_message_set_custom_style(ui_message_t *message,
                                  ui_style_t title_style,
                                  ui_style_t text_style,
                                  ui_style_t border_style)
{
    if (!message) return;

    message->use_custom_style = 1;
    message->title_style = title_style;
    message->text_style = text_style;
    message->border_style = border_style;
}

void ui_message_use_default_style(ui_message_t *message)
{
    if (!message) return;

    message->use_custom_style = 0;
    get_type_styles(message->type, &message->title_style, &message->text_style, &message->border_style);
}

void ui_message_show_icon(ui_message_t *message, int show)
{
    if (message) message->show_icon = show ? 1 : 0;
}

void ui_message_enable_wrap(ui_message_t *message, int enable)
{
    if (message) message->word_wrap = enable ? 1 : 0;
}

void ui_message_render(const ui_message_t *message, ui_buffer_t *buf, ui_rect_t area)
{
    ui_rect_t content_area;
    int y;
    int title_len;
    int icon_len;
    const ui_border_set_t *border;
    char line_buffer[256];
    ui_line_iter_t iter;
    const char *line;
    int line_len;
    int x;

    if (!message || !buf) return;
    if (area.width <= 0 || area.height <= 0) return;

    /* Draw border if specified */
    if (message->border_type != UI_BORDER_NONE) {
        border = ui_get_border_set_safe(message->border_type, ui_caps_has_unicode());
        if (border) {
            ui_buffer_set_style(buf, message->border_style);
            ui_buffer_draw_border_set(buf, area, border);
        }
        content_area = ui_rect_inner(area, 1);
    } else {
        content_area = area;
    }

    if (content_area.width <= 0 || content_area.height <= 0) return;

    y = content_area.y;

    /* Draw title if present */
    title_len = ui_text_width(message->title);
    if (title_len > 0) {
        icon_len = 0;
        x = content_area.x;

        /* Draw icon */
        if (message->show_icon && message->type < 4) {
            icon_len = ui_text_width(MESSAGE_ICONS[message->type]);
            ui_buffer_draw_str_styled(buf, x, y, MESSAGE_ICONS[message->type], message->title_style);
            x += icon_len;
        }

        /* Draw title */
        ui_text_truncate(message->title, content_area.width - icon_len, UI_TRUNCATE_END,
                        line_buffer, sizeof(line_buffer));
        ui_buffer_draw_str_styled(buf, x, y, line_buffer, message->title_style);
        y++;
    }

    /* Draw text */
    if (message->text[0] != '\0' && y < content_area.y + content_area.height) {
        if (message->word_wrap) {
            /* Wrap and draw each line */
            ui_line_iter_init(&iter, message->text, content_area.width);
            while ((line = ui_line_iter_next(&iter, &line_len)) != NULL) {
                if (y >= content_area.y + content_area.height) break;

                /* Copy line to buffer for truncation */
                if (line_len >= (int)sizeof(line_buffer)) {
                    line_len = sizeof(line_buffer) - 1;
                }
                memcpy(line_buffer, line, line_len);
                line_buffer[line_len] = '\0';

                ui_buffer_draw_str_styled(buf, content_area.x, y, line_buffer, message->text_style);
                y++;
            }
        } else {
            /* Single line, truncate */
            ui_text_truncate(message->text, content_area.width, UI_TRUNCATE_END,
                            line_buffer, sizeof(line_buffer));
            ui_buffer_draw_str_styled(buf, content_area.x, y, line_buffer, message->text_style);
        }
    }
}

void ui_message_render_inline(const ui_message_t *message, ui_buffer_t *buf, int x, int y, int width)
{
    int icon_len = 0;
    char truncated[256];
    int text_width;

    if (!message || !buf || width <= 0) return;

    /* Draw icon */
    if (message->show_icon && message->type < 4) {
        icon_len = ui_text_width(MESSAGE_ICONS[message->type]);
        ui_buffer_draw_str_styled(buf, x, y, MESSAGE_ICONS[message->type], message->title_style);
        x += icon_len;
    }

    /* Draw text */
    text_width = width - icon_len;
    if (text_width > 0 && message->text[0] != '\0') {
        ui_text_truncate(message->text, text_width, UI_TRUNCATE_END,
                        truncated, sizeof(truncated));
        ui_buffer_draw_str_styled(buf, x, y, truncated, message->text_style);
    }
}

int ui_message_required_height(const ui_message_t *message, int width)
{
    int height = 0;
    int content_width;
    int text_lines;

    if (!message || width <= 0) return 0;

    /* Account for border */
    content_width = width;
    if (message->border_type != UI_BORDER_NONE) {
        content_width -= 2;
        height += 2;  /* Top and bottom border */
    }

    if (content_width <= 0) return height;

    /* Title line */
    if (message->title[0] != '\0') {
        height++;
    }

    /* Text lines */
    if (message->text[0] != '\0') {
        if (message->word_wrap) {
            text_lines = ui_text_wrap_height(message->text, content_width);
            height += text_lines;
        } else {
            height++;
        }
    }

    return height > 0 ? height : 1;
}

/* ============================================================================
 * Convenience Builders
 * ============================================================================
 */

ui_message_t ui_message_info(const char *text)
{
    ui_message_t msg;
    ui_message_init_type(&msg, UI_MESSAGE_INFO);
    ui_message_set_text(&msg, text);
    return msg;
}

ui_message_t ui_message_info_titled(const char *title, const char *text)
{
    ui_message_t msg;
    ui_message_init_type(&msg, UI_MESSAGE_INFO);
    ui_message_set_title(&msg, title);
    ui_message_set_text(&msg, text);
    return msg;
}

ui_message_t ui_message_success(const char *text)
{
    ui_message_t msg;
    ui_message_init_type(&msg, UI_MESSAGE_SUCCESS);
    ui_message_set_text(&msg, text);
    return msg;
}

ui_message_t ui_message_warning(const char *text)
{
    ui_message_t msg;
    ui_message_init_type(&msg, UI_MESSAGE_WARNING);
    ui_message_set_text(&msg, text);
    return msg;
}

ui_message_t ui_message_error(const char *text)
{
    ui_message_t msg;
    ui_message_init_type(&msg, UI_MESSAGE_ERROR);
    ui_message_set_text(&msg, text);
    return msg;
}

ui_message_t ui_message_error_titled(const char *title, const char *text)
{
    ui_message_t msg;
    ui_message_init_type(&msg, UI_MESSAGE_ERROR);
    ui_message_set_title(&msg, title);
    ui_message_set_text(&msg, text);
    return msg;
}
