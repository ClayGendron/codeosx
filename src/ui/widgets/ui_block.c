/*
 * ui_block.c - Block widget for CodeOSX UI library
 *
 * Provides bordered containers with optional titles and padding
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_block.h"
#include "../ui_layout.h"
#include "../ui_text.h"
#include "../ui_caps.h"
#include <string.h>

/* ============================================================================
 * Block Functions
 * ============================================================================
 */

void ui_block_init(ui_block_t *block)
{
    if (!block) return;

    memset(block, 0, sizeof(ui_block_t));
    block->title[0] = '\0';
    block->title_align = UI_ALIGN_LEFT;
    block->title_style = UI_STYLE_BOLD;
    block->border_type = UI_BORDER_NONE;
    block->border_style = UI_STYLE_DEFAULT;
    block->padding_top = 0;
    block->padding_right = 0;
    block->padding_bottom = 0;
    block->padding_left = 0;
    block->background_style = UI_STYLE_DEFAULT;
}

void ui_block_set_title(ui_block_t *block, const char *title)
{
    if (!block) return;

    if (title) {
        ui_text_copy(block->title, title, UI_BLOCK_MAX_TITLE);
    } else {
        block->title[0] = '\0';
    }
}

void ui_block_set_title_aligned(ui_block_t *block, const char *title, ui_align_t align)
{
    if (!block) return;

    ui_block_set_title(block, title);
    block->title_align = align;
}

void ui_block_set_border(ui_block_t *block, ui_border_type_t type)
{
    if (block) {
        block->border_type = type;
    }
}

void ui_block_set_border_style(ui_block_t *block, ui_style_t style)
{
    if (block) {
        block->border_style = style;
    }
}

void ui_block_set_padding(ui_block_t *block, int padding)
{
    if (block) {
        block->padding_top = padding;
        block->padding_right = padding;
        block->padding_bottom = padding;
        block->padding_left = padding;
    }
}

void ui_block_set_padding_sides(ui_block_t *block, int top, int right, int bottom, int left)
{
    if (block) {
        block->padding_top = top;
        block->padding_right = right;
        block->padding_bottom = bottom;
        block->padding_left = left;
    }
}

void ui_block_set_background(ui_block_t *block, ui_style_t style)
{
    if (block) {
        block->background_style = style;
    }
}

void ui_block_render(const ui_block_t *block, ui_buffer_t *buf, ui_rect_t area)
{
    const ui_border_set_t *border;
    int x, y;
    int title_len;
    int title_x;
    ui_style_t saved_style;

    if (!block || !buf) return;
    if (area.width <= 0 || area.height <= 0) return;

    saved_style = ui_buffer_get_style(buf);

    /* Fill background */
    ui_buffer_fill_rect(buf, area, ' ', block->background_style);

    /* Draw border if any */
    if (block->border_type != UI_BORDER_NONE) {
        border = ui_get_border_set_safe(block->border_type, ui_caps_has_unicode());
        if (border) {
            ui_buffer_set_style(buf, block->border_style);

            /* Top border */
            ui_buffer_set_cell(buf, area.x, area.y, border->top_left[0]);
            for (x = area.x + 1; x < area.x + area.width - 1; x++) {
                ui_buffer_set_cell(buf, x, area.y, border->horizontal[0]);
            }
            ui_buffer_set_cell(buf, area.x + area.width - 1, area.y, border->top_right[0]);

            /* Side borders */
            for (y = area.y + 1; y < area.y + area.height - 1; y++) {
                ui_buffer_set_cell(buf, area.x, y, border->vertical[0]);
                ui_buffer_set_cell(buf, area.x + area.width - 1, y, border->vertical[0]);
            }

            /* Bottom border */
            ui_buffer_set_cell(buf, area.x, area.y + area.height - 1, border->bottom_left[0]);
            for (x = area.x + 1; x < area.x + area.width - 1; x++) {
                ui_buffer_set_cell(buf, x, area.y + area.height - 1, border->horizontal[0]);
            }
            ui_buffer_set_cell(buf, area.x + area.width - 1, area.y + area.height - 1,
                              border->bottom_right[0]);
        }
    }

    /* Draw title if set */
    if (block->title[0] != '\0') {
        title_len = ui_text_width(block->title);

        /* Calculate title position based on alignment */
        switch (block->title_align) {
            case UI_ALIGN_LEFT:
                title_x = area.x + 2;  /* Leave space after corner */
                break;
            case UI_ALIGN_CENTER:
                title_x = area.x + (area.width - title_len) / 2;
                break;
            case UI_ALIGN_RIGHT:
                title_x = area.x + area.width - title_len - 2;  /* Leave space before corner */
                break;
            default:
                title_x = area.x + 2;
        }

        /* Ensure title is within bounds */
        if (title_x < area.x + 1) title_x = area.x + 1;

        /* Draw title with style */
        ui_buffer_draw_str_styled(buf, title_x, area.y, block->title, block->title_style);
    }

    ui_buffer_set_style(buf, saved_style);
}

ui_rect_t ui_block_inner(const ui_block_t *block, ui_rect_t area)
{
    int border_width;

    if (!block) {
        return ui_rect_new(area.x, area.y, 0, 0);
    }

    /* Border takes 1 cell on each side if present */
    border_width = (block->border_type != UI_BORDER_NONE) ? 1 : 0;

    return ui_rect_inner_margins(area,
        border_width + block->padding_top,
        border_width + block->padding_right,
        border_width + block->padding_bottom,
        border_width + block->padding_left);
}

/* ============================================================================
 * Convenience Builders
 * ============================================================================
 */

ui_block_t ui_block_titled(const char *title)
{
    ui_block_t block;
    ui_block_init(&block);
    ui_block_set_title(&block, title);
    ui_block_set_border(&block, UI_BORDER_PLAIN);
    return block;
}

ui_block_t ui_block_bordered(ui_border_type_t border_type)
{
    ui_block_t block;
    ui_block_init(&block);
    ui_block_set_border(&block, border_type);
    return block;
}

ui_block_t ui_block_popup(const char *title)
{
    ui_block_t block;
    ui_block_init(&block);
    ui_block_set_title_aligned(&block, title, UI_ALIGN_CENTER);
    ui_block_set_border(&block, UI_BORDER_ROUNDED);
    ui_block_set_padding(&block, 1);
    return block;
}
