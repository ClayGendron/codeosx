/*
 * ui_block.h - Block widget for CodeOSX UI library
 *
 * Provides bordered containers with optional titles and padding
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_BLOCK_H
#define UI_BLOCK_H

#include "../ui_types.h"
#include "../ui_style.h"
#include "../ui_buffer.h"

/* Maximum title length */
#define UI_BLOCK_MAX_TITLE 128

/* ============================================================================
 * Block Widget
 * ============================================================================
 */

typedef struct {
    /* Title (optional) */
    char title[UI_BLOCK_MAX_TITLE];
    ui_align_t title_align;
    ui_style_t title_style;

    /* Border */
    ui_border_type_t border_type;
    ui_style_t border_style;

    /* Padding (inside border) */
    int padding_top;
    int padding_right;
    int padding_bottom;
    int padding_left;

    /* Background style */
    ui_style_t background_style;
} ui_block_t;

/* ============================================================================
 * Block Functions
 * ============================================================================
 */

/*
 * Initialize block with defaults
 */
void ui_block_init(ui_block_t *block);

/*
 * Set block title
 */
void ui_block_set_title(ui_block_t *block, const char *title);

/*
 * Set title with alignment
 */
void ui_block_set_title_aligned(ui_block_t *block, const char *title, ui_align_t align);

/*
 * Set border type
 */
void ui_block_set_border(ui_block_t *block, ui_border_type_t type);

/*
 * Set border style
 */
void ui_block_set_border_style(ui_block_t *block, ui_style_t style);

/*
 * Set uniform padding
 */
void ui_block_set_padding(ui_block_t *block, int padding);

/*
 * Set padding for each side
 */
void ui_block_set_padding_sides(ui_block_t *block, int top, int right, int bottom, int left);

/*
 * Set background style
 */
void ui_block_set_background(ui_block_t *block, ui_style_t style);

/*
 * Render block to buffer
 */
void ui_block_render(const ui_block_t *block, ui_buffer_t *buf, ui_rect_t area);

/*
 * Get inner area (content area inside padding and border)
 */
ui_rect_t ui_block_inner(const ui_block_t *block, ui_rect_t area);

/* ============================================================================
 * Convenience Builders
 * ============================================================================
 */

/*
 * Create a simple titled block with default border
 */
ui_block_t ui_block_titled(const char *title);

/*
 * Create a block with specific border type
 */
ui_block_t ui_block_bordered(ui_border_type_t border_type);

/*
 * Create a block for dialog/popup style
 */
ui_block_t ui_block_popup(const char *title);

#endif /* UI_BLOCK_H */
