/*
 * ui_buffer.c - Buffer management for CodeOSX UI library
 *
 * Provides double-buffered rendering with diff-based terminal updates
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_buffer.h"
#include "ui_caps.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ============================================================================
 * Internal Helpers
 * ============================================================================
 */

/* Initialize a cell to default state */
static void init_cell(ui_cell_t *cell)
{
    cell->ch = ' ';
    cell->bold = 0;
    cell->dim = 0;
    cell->underline = 0;
    cell->reverse = 0;
    cell->fg_color = UI_COLOR_DEFAULT;
    cell->bg_color = UI_COLOR_DEFAULT;
}

/* Compare two cells for equality */
static int cells_equal(const ui_cell_t *a, const ui_cell_t *b)
{
    return a->ch == b->ch &&
           a->bold == b->bold &&
           a->dim == b->dim &&
           a->underline == b->underline &&
           a->reverse == b->reverse &&
           a->fg_color == b->fg_color &&
           a->bg_color == b->bg_color;
}

/* Copy cell data */
static void copy_cell(ui_cell_t *dst, const ui_cell_t *src)
{
    *dst = *src;
}

/* Get index into cell array */
static int cell_index(const ui_buffer_t *buf, int x, int y)
{
    return y * buf->width + x;
}

/* ============================================================================
 * Buffer Lifecycle
 * ============================================================================
 */

int ui_buffer_init(ui_buffer_t *buf, int width, int height)
{
    int i;
    int total;

    if (!buf || width <= 0 || height <= 0) {
        return -1;
    }

    total = width * height;

    /* Allocate cell arrays */
    buf->cells = (ui_cell_t *)malloc(total * sizeof(ui_cell_t));
    if (!buf->cells) {
        return -1;
    }

    buf->previous = (ui_cell_t *)malloc(total * sizeof(ui_cell_t));
    if (!buf->previous) {
        free(buf->cells);
        buf->cells = NULL;
        return -1;
    }

    buf->width = width;
    buf->height = height;
    buf->cursor_x = 0;
    buf->cursor_y = 0;
    buf->cursor_visible = 1;
    ui_style_init(&buf->current_style);

    /* Initialize all cells */
    for (i = 0; i < total; i++) {
        init_cell(&buf->cells[i]);
        init_cell(&buf->previous[i]);
    }

    /* Mark previous buffer as "dirty" so first flush draws everything */
    for (i = 0; i < total; i++) {
        buf->previous[i].ch = '\0';
    }

    return 0;
}

void ui_buffer_free(ui_buffer_t *buf)
{
    if (buf) {
        free(buf->cells);
        free(buf->previous);
        buf->cells = NULL;
        buf->previous = NULL;
        buf->width = 0;
        buf->height = 0;
    }
}

int ui_buffer_resize(ui_buffer_t *buf, int width, int height)
{
    ui_cell_t *new_cells;
    ui_cell_t *new_previous;
    int total;
    int i;
    int x, y;
    int old_width, old_height;

    if (!buf || width <= 0 || height <= 0) {
        return -1;
    }

    /* No change needed */
    if (width == buf->width && height == buf->height) {
        return 0;
    }

    total = width * height;

    /* Allocate new buffers */
    new_cells = (ui_cell_t *)malloc(total * sizeof(ui_cell_t));
    if (!new_cells) {
        return -1;
    }

    new_previous = (ui_cell_t *)malloc(total * sizeof(ui_cell_t));
    if (!new_previous) {
        free(new_cells);
        return -1;
    }

    /* Initialize new cells */
    for (i = 0; i < total; i++) {
        init_cell(&new_cells[i]);
        new_previous[i].ch = '\0'; /* Mark as dirty */
    }

    /* Copy existing content that fits */
    old_width = buf->width;
    old_height = buf->height;
    for (y = 0; y < height && y < old_height; y++) {
        for (x = 0; x < width && x < old_width; x++) {
            new_cells[y * width + x] = buf->cells[y * old_width + x];
        }
    }

    /* Free old buffers */
    free(buf->cells);
    free(buf->previous);

    /* Install new buffers */
    buf->cells = new_cells;
    buf->previous = new_previous;
    buf->width = width;
    buf->height = height;

    /* Clamp cursor to new bounds */
    if (buf->cursor_x >= width) buf->cursor_x = width - 1;
    if (buf->cursor_y >= height) buf->cursor_y = height - 1;

    return 0;
}

void ui_buffer_clear(ui_buffer_t *buf)
{
    int i;
    int total;

    if (!buf || !buf->cells) return;

    total = buf->width * buf->height;
    for (i = 0; i < total; i++) {
        init_cell(&buf->cells[i]);
    }
}

void ui_buffer_clear_rect(ui_buffer_t *buf, ui_rect_t rect)
{
    int x, y;
    ui_cell_t *cell;

    if (!buf || !buf->cells) return;

    /* Clip rectangle to buffer bounds */
    rect = ui_buffer_clip_rect(buf, rect);

    for (y = rect.y; y < rect.y + rect.height; y++) {
        for (x = rect.x; x < rect.x + rect.width; x++) {
            cell = ui_buffer_get_cell(buf, x, y);
            if (cell) {
                init_cell(cell);
            }
        }
    }
}

/* ============================================================================
 * Cell Access
 * ============================================================================
 */

ui_cell_t* ui_buffer_get_cell(ui_buffer_t *buf, int x, int y)
{
    if (!buf || !buf->cells) return NULL;
    if (x < 0 || x >= buf->width || y < 0 || y >= buf->height) return NULL;
    return &buf->cells[cell_index(buf, x, y)];
}

const ui_cell_t* ui_buffer_get_cell_const(const ui_buffer_t *buf, int x, int y)
{
    if (!buf || !buf->cells) return NULL;
    if (x < 0 || x >= buf->width || y < 0 || y >= buf->height) return NULL;
    return &buf->cells[cell_index(buf, x, y)];
}

int ui_buffer_set_cell(ui_buffer_t *buf, int x, int y, char ch)
{
    ui_cell_t *cell = ui_buffer_get_cell(buf, x, y);
    if (!cell) return -1;

    cell->ch = ch;
    ui_style_apply_to_cell(cell, &buf->current_style);
    return 0;
}

int ui_buffer_set_cell_styled(ui_buffer_t *buf, int x, int y, char ch, ui_style_t style)
{
    ui_cell_t *cell = ui_buffer_get_cell(buf, x, y);
    if (!cell) return -1;

    cell->ch = ch;
    ui_style_apply_to_cell(cell, &style);
    return 0;
}

int ui_buffer_copy_cell(ui_buffer_t *buf, int src_x, int src_y, int dst_x, int dst_y)
{
    const ui_cell_t *src;
    ui_cell_t *dst;

    src = ui_buffer_get_cell_const(buf, src_x, src_y);
    dst = ui_buffer_get_cell(buf, dst_x, dst_y);

    if (!src || !dst) return -1;

    copy_cell(dst, src);
    return 0;
}

/* ============================================================================
 * Drawing Operations
 * ============================================================================
 */

void ui_buffer_set_style(ui_buffer_t *buf, ui_style_t style)
{
    if (buf) {
        buf->current_style = style;
    }
}

ui_style_t ui_buffer_get_style(const ui_buffer_t *buf)
{
    if (buf) {
        return buf->current_style;
    }
    return UI_STYLE_DEFAULT;
}

int ui_buffer_draw_str(ui_buffer_t *buf, int x, int y, const char *str)
{
    int count = 0;

    if (!buf || !str) return 0;

    while (*str && x < buf->width) {
        if (x >= 0 && y >= 0 && y < buf->height) {
            ui_buffer_set_cell(buf, x, y, *str);
            count++;
        }
        str++;
        x++;
    }

    return count;
}

int ui_buffer_draw_str_styled(ui_buffer_t *buf, int x, int y, const char *str, ui_style_t style)
{
    int count = 0;

    if (!buf || !str) return 0;

    while (*str && x < buf->width) {
        if (x >= 0 && y >= 0 && y < buf->height) {
            ui_buffer_set_cell_styled(buf, x, y, *str, style);
            count++;
        }
        str++;
        x++;
    }

    return count;
}

int ui_buffer_draw_str_in_rect(ui_buffer_t *buf, ui_rect_t rect, const char *str)
{
    int x, y;
    int count = 0;

    if (!buf || !str) return 0;

    /* Clip rectangle */
    rect = ui_buffer_clip_rect(buf, rect);
    if (rect.width <= 0 || rect.height <= 0) return 0;

    x = rect.x;
    y = rect.y;

    while (*str) {
        if (*str == '\n') {
            /* Move to next line */
            x = rect.x;
            y++;
            if (y >= rect.y + rect.height) break;
        } else {
            if (x < rect.x + rect.width) {
                ui_buffer_set_cell(buf, x, y, *str);
                count++;
                x++;
            }
        }
        str++;
    }

    return count;
}

void ui_buffer_fill_rect(ui_buffer_t *buf, ui_rect_t rect, char ch, ui_style_t style)
{
    int x, y;

    if (!buf) return;

    rect = ui_buffer_clip_rect(buf, rect);

    for (y = rect.y; y < rect.y + rect.height; y++) {
        for (x = rect.x; x < rect.x + rect.width; x++) {
            ui_buffer_set_cell_styled(buf, x, y, ch, style);
        }
    }
}

void ui_buffer_draw_hline(ui_buffer_t *buf, int x, int y, int width, char ch)
{
    int i;

    if (!buf) return;

    for (i = 0; i < width; i++) {
        ui_buffer_set_cell(buf, x + i, y, ch);
    }
}

void ui_buffer_draw_vline(ui_buffer_t *buf, int x, int y, int height, char ch)
{
    int i;

    if (!buf) return;

    for (i = 0; i < height; i++) {
        ui_buffer_set_cell(buf, x, y + i, ch);
    }
}

void ui_buffer_draw_border(ui_buffer_t *buf, ui_rect_t rect, ui_border_type_t border_type)
{
    const ui_border_set_t *border;

    border = ui_get_border_set_safe(border_type, ui_caps_has_unicode());
    if (border) {
        ui_buffer_draw_border_set(buf, rect, border);
    }
}

void ui_buffer_draw_border_set(ui_buffer_t *buf, ui_rect_t rect, const ui_border_set_t *border)
{
    int x, y;

    if (!buf || !border) return;
    if (rect.width < 2 || rect.height < 2) return;

    rect = ui_buffer_clip_rect(buf, rect);
    if (rect.width < 2 || rect.height < 2) return;

    /* Corners (use first byte of UTF-8 or ASCII char) */
    ui_buffer_set_cell(buf, rect.x, rect.y, border->top_left[0]);
    ui_buffer_set_cell(buf, rect.x + rect.width - 1, rect.y, border->top_right[0]);
    ui_buffer_set_cell(buf, rect.x, rect.y + rect.height - 1, border->bottom_left[0]);
    ui_buffer_set_cell(buf, rect.x + rect.width - 1, rect.y + rect.height - 1, border->bottom_right[0]);

    /* Horizontal lines */
    for (x = rect.x + 1; x < rect.x + rect.width - 1; x++) {
        ui_buffer_set_cell(buf, x, rect.y, border->horizontal[0]);
        ui_buffer_set_cell(buf, x, rect.y + rect.height - 1, border->horizontal[0]);
    }

    /* Vertical lines */
    for (y = rect.y + 1; y < rect.y + rect.height - 1; y++) {
        ui_buffer_set_cell(buf, rect.x, y, border->vertical[0]);
        ui_buffer_set_cell(buf, rect.x + rect.width - 1, y, border->vertical[0]);
    }
}

/* ============================================================================
 * Cursor Control
 * ============================================================================
 */

void ui_buffer_set_cursor(ui_buffer_t *buf, int x, int y)
{
    if (buf) {
        buf->cursor_x = x;
        buf->cursor_y = y;
    }
}

void ui_buffer_show_cursor(ui_buffer_t *buf, int visible)
{
    if (buf) {
        buf->cursor_visible = visible ? 1 : 0;
    }
}

/* ============================================================================
 * Rendering
 * ============================================================================
 */

int ui_buffer_flush(ui_buffer_t *buf)
{
    int x, y;
    int count = 0;
    int last_x = -2;
    int last_y = -2;
    ui_style_t current_style;
    ui_style_t cell_style;
    char ansi_buf[64];
    char pos_buf[32];
    const ui_cell_t *cell;
    const ui_cell_t *prev;

    if (!buf || !buf->cells || !buf->previous) return 0;

    ui_style_init(&current_style);

    /* Hide cursor during update */
    write(STDOUT_FILENO, "\033[?25l", 6);

    /* Scan for changes */
    for (y = 0; y < buf->height; y++) {
        for (x = 0; x < buf->width; x++) {
            cell = ui_buffer_get_cell_const(buf, x, y);
            prev = &buf->previous[cell_index(buf, x, y)];

            if (!cells_equal(cell, prev)) {
                /* Move cursor if not sequential */
                if (x != last_x + 1 || y != last_y) {
                    snprintf(pos_buf, sizeof(pos_buf), "\033[%d;%dH", y + 1, x + 1);
                    write(STDOUT_FILENO, pos_buf, strlen(pos_buf));
                }

                /* Apply style if changed */
                cell_style = ui_style_from_cell(cell);
                if (!ui_style_equals(&cell_style, &current_style)) {
                    ui_style_transition(&current_style, &cell_style, ansi_buf, sizeof(ansi_buf));
                    write(STDOUT_FILENO, ansi_buf, strlen(ansi_buf));
                    current_style = cell_style;
                }

                /* Write character */
                write(STDOUT_FILENO, &cell->ch, 1);

                /* Update previous buffer */
                copy_cell(&buf->previous[cell_index(buf, x, y)], cell);

                last_x = x;
                last_y = y;
                count++;
            }
        }
    }

    /* Reset style */
    ui_style_reset_ansi(ansi_buf, sizeof(ansi_buf));
    write(STDOUT_FILENO, ansi_buf, strlen(ansi_buf));

    /* Position cursor */
    if (buf->cursor_x >= 0 && buf->cursor_x < buf->width &&
        buf->cursor_y >= 0 && buf->cursor_y < buf->height) {
        snprintf(pos_buf, sizeof(pos_buf), "\033[%d;%dH", buf->cursor_y + 1, buf->cursor_x + 1);
        write(STDOUT_FILENO, pos_buf, strlen(pos_buf));
    }

    /* Show/hide cursor */
    if (buf->cursor_visible) {
        write(STDOUT_FILENO, "\033[?25h", 6);
    }

    return count;
}

int ui_buffer_flush_full(ui_buffer_t *buf)
{
    int x, y;
    int count = 0;
    ui_style_t current_style;
    ui_style_t cell_style;
    char ansi_buf[64];
    char pos_buf[32];
    const ui_cell_t *cell;

    if (!buf || !buf->cells) return 0;

    ui_style_init(&current_style);

    /* Hide cursor during redraw */
    write(STDOUT_FILENO, "\033[?25l", 6);

    /*
     * NOTE: We deliberately do NOT clear screen (\033[2J) here.
     * Clearing causes visible flicker during resize, especially when shrinking.
     * Since we redraw every cell position, we overwrite everything anyway.
     * This is the Ratatui approach - just draw the new frame over the old one.
     */

    /* Draw all cells line by line */
    for (y = 0; y < buf->height; y++) {
        /* Move to start of line */
        snprintf(pos_buf, sizeof(pos_buf), "\033[%d;1H", y + 1);
        write(STDOUT_FILENO, pos_buf, strlen(pos_buf));

        for (x = 0; x < buf->width; x++) {
            cell = ui_buffer_get_cell_const(buf, x, y);

            /* Apply style if changed */
            cell_style = ui_style_from_cell(cell);
            if (!ui_style_equals(&cell_style, &current_style)) {
                ui_style_transition(&current_style, &cell_style, ansi_buf, sizeof(ansi_buf));
                write(STDOUT_FILENO, ansi_buf, strlen(ansi_buf));
                current_style = cell_style;
            }

            /* Write character */
            write(STDOUT_FILENO, &cell->ch, 1);
            count++;
        }
    }

    /* Reset style */
    ui_style_reset_ansi(ansi_buf, sizeof(ansi_buf));
    write(STDOUT_FILENO, ansi_buf, strlen(ansi_buf));

    /* Sync buffers */
    ui_buffer_sync(buf);

    /* Position cursor */
    if (buf->cursor_x >= 0 && buf->cursor_x < buf->width &&
        buf->cursor_y >= 0 && buf->cursor_y < buf->height) {
        snprintf(pos_buf, sizeof(pos_buf), "\033[%d;%dH", buf->cursor_y + 1, buf->cursor_x + 1);
        write(STDOUT_FILENO, pos_buf, strlen(pos_buf));
    }

    /* Show/hide cursor */
    if (buf->cursor_visible) {
        write(STDOUT_FILENO, "\033[?25h", 6);
    }

    return count;
}

void ui_buffer_sync(ui_buffer_t *buf)
{
    int total;

    if (!buf || !buf->cells || !buf->previous) return;

    total = buf->width * buf->height;
    memcpy(buf->previous, buf->cells, total * sizeof(ui_cell_t));
}

int ui_buffer_flush_at(ui_buffer_t *buf, int terminal_row)
{
    int x, y;
    int count = 0;
    ui_style_t current_style;
    ui_style_t cell_style;
    char ansi_buf[64];
    char pos_buf[32];
    const ui_cell_t *cell;

    if (!buf || !buf->cells) return 0;
    if (terminal_row < 1) terminal_row = 1;

    ui_style_init(&current_style);

    /* Hide cursor during redraw */
    write(STDOUT_FILENO, "\033[?25l", 6);

    /* Draw buffer at specified terminal row offset */
    for (y = 0; y < buf->height; y++) {
        /* Move to start of line at terminal_row + y */
        snprintf(pos_buf, sizeof(pos_buf), "\033[%d;1H", terminal_row + y);
        write(STDOUT_FILENO, pos_buf, strlen(pos_buf));

        for (x = 0; x < buf->width; x++) {
            cell = ui_buffer_get_cell_const(buf, x, y);

            /* Apply style if changed */
            cell_style = ui_style_from_cell(cell);
            if (!ui_style_equals(&cell_style, &current_style)) {
                ui_style_transition(&current_style, &cell_style, ansi_buf, sizeof(ansi_buf));
                write(STDOUT_FILENO, ansi_buf, strlen(ansi_buf));
                current_style = cell_style;
            }

            /* Write character */
            write(STDOUT_FILENO, &cell->ch, 1);
            count++;
        }
    }

    /* Reset style */
    ui_style_reset_ansi(ansi_buf, sizeof(ansi_buf));
    write(STDOUT_FILENO, ansi_buf, strlen(ansi_buf));

    /* Sync buffers */
    ui_buffer_sync(buf);

    /* Show cursor (caller positions it) */
    write(STDOUT_FILENO, "\033[?25h", 6);

    return count;
}

/* ============================================================================
 * Utility Functions
 * ============================================================================
 */

int ui_buffer_in_bounds(const ui_buffer_t *buf, int x, int y)
{
    if (!buf) return 0;
    return x >= 0 && x < buf->width && y >= 0 && y < buf->height;
}

int ui_buffer_rect_in_bounds(const ui_buffer_t *buf, ui_rect_t rect)
{
    if (!buf) return 0;
    return rect.x >= 0 && rect.y >= 0 &&
           rect.x + rect.width <= buf->width &&
           rect.y + rect.height <= buf->height;
}

ui_rect_t ui_buffer_clip_rect(const ui_buffer_t *buf, ui_rect_t rect)
{
    ui_rect_t result = rect;

    if (!buf) {
        result.width = 0;
        result.height = 0;
        return result;
    }

    /* Clip left edge */
    if (result.x < 0) {
        result.width += result.x;
        result.x = 0;
    }

    /* Clip top edge */
    if (result.y < 0) {
        result.height += result.y;
        result.y = 0;
    }

    /* Clip right edge */
    if (result.x + result.width > buf->width) {
        result.width = buf->width - result.x;
    }

    /* Clip bottom edge */
    if (result.y + result.height > buf->height) {
        result.height = buf->height - result.y;
    }

    /* Ensure non-negative dimensions */
    if (result.width < 0) result.width = 0;
    if (result.height < 0) result.height = 0;

    return result;
}

ui_rect_t ui_buffer_rect(const ui_buffer_t *buf)
{
    ui_rect_t rect = {0, 0, 0, 0};
    if (buf) {
        rect.width = buf->width;
        rect.height = buf->height;
    }
    return rect;
}
