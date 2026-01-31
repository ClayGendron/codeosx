/*
 * test_ui_buffer.c - Tests for UI buffer implementation
 *
 * Tests Phase 1: Core infrastructure
 * - Buffer allocation and lifecycle
 * - Cell access and manipulation
 * - Style application
 * - Diff-based rendering
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "../../src/ui/ui.h"

/* Test counters */
static int tests_run = 0;
static int tests_passed = 0;

/* Test macros */
#define TEST(name) do { \
    printf("  Testing %s... ", name); \
    tests_run++; \
} while(0)

#define PASS() do { \
    printf("PASS\n"); \
    tests_passed++; \
} while(0)

#define FAIL(msg) do { \
    printf("FAIL: %s\n", msg); \
} while(0)

#define ASSERT(cond, msg) do { \
    if (!(cond)) { FAIL(msg); return; } \
} while(0)

/* ============================================================================
 * Buffer Lifecycle Tests
 * ============================================================================
 */

static void test_buffer_init(void)
{
    ui_buffer_t buf;
    int result;

    TEST("buffer init");

    result = ui_buffer_init(&buf, 80, 24);
    ASSERT(result == 0, "init should return 0");
    ASSERT(buf.width == 80, "width should be 80");
    ASSERT(buf.height == 24, "height should be 24");
    ASSERT(buf.cells != NULL, "cells should be allocated");
    ASSERT(buf.previous != NULL, "previous should be allocated");
    ASSERT(buf.cursor_x == 0, "cursor_x should be 0");
    ASSERT(buf.cursor_y == 0, "cursor_y should be 0");
    ASSERT(buf.cursor_visible == 1, "cursor should be visible");

    ui_buffer_free(&buf);
    ASSERT(buf.cells == NULL, "cells should be freed");
    ASSERT(buf.previous == NULL, "previous should be freed");

    PASS();
}

static void test_buffer_init_invalid(void)
{
    ui_buffer_t buf;
    int result;

    TEST("buffer init invalid params");

    /* Null buffer */
    result = ui_buffer_init(NULL, 80, 24);
    ASSERT(result == -1, "null buffer should fail");

    /* Zero width */
    result = ui_buffer_init(&buf, 0, 24);
    ASSERT(result == -1, "zero width should fail");

    /* Negative height */
    result = ui_buffer_init(&buf, 80, -1);
    ASSERT(result == -1, "negative height should fail");

    PASS();
}

static void test_buffer_resize(void)
{
    ui_buffer_t buf;
    int result;

    TEST("buffer resize");

    ui_buffer_init(&buf, 40, 12);

    /* Draw some content */
    ui_buffer_draw_str(&buf, 0, 0, "Hello");

    /* Resize larger */
    result = ui_buffer_resize(&buf, 80, 24);
    ASSERT(result == 0, "resize larger should succeed");
    ASSERT(buf.width == 80, "width should be 80");
    ASSERT(buf.height == 24, "height should be 24");

    /* Content should be preserved */
    ASSERT(ui_buffer_get_cell_const(&buf, 0, 0)->ch == 'H', "content should be preserved");

    /* Resize smaller */
    result = ui_buffer_resize(&buf, 20, 6);
    ASSERT(result == 0, "resize smaller should succeed");
    ASSERT(buf.width == 20, "width should be 20");
    ASSERT(buf.height == 6, "height should be 6");

    ui_buffer_free(&buf);
    PASS();
}

/* ============================================================================
 * Cell Access Tests
 * ============================================================================
 */

static void test_cell_access(void)
{
    ui_buffer_t buf;
    ui_cell_t *cell;
    const ui_cell_t *const_cell;

    TEST("cell access");

    ui_buffer_init(&buf, 80, 24);

    /* Get valid cell */
    cell = ui_buffer_get_cell(&buf, 10, 5);
    ASSERT(cell != NULL, "valid cell should not be null");
    cell->ch = 'X';

    /* Verify with const access */
    const_cell = ui_buffer_get_cell_const(&buf, 10, 5);
    ASSERT(const_cell != NULL, "const cell should not be null");
    ASSERT(const_cell->ch == 'X', "cell should contain X");

    /* Out of bounds access */
    cell = ui_buffer_get_cell(&buf, -1, 0);
    ASSERT(cell == NULL, "negative x should return null");

    cell = ui_buffer_get_cell(&buf, 80, 0);
    ASSERT(cell == NULL, "x >= width should return null");

    cell = ui_buffer_get_cell(&buf, 0, 24);
    ASSERT(cell == NULL, "y >= height should return null");

    ui_buffer_free(&buf);
    PASS();
}

static void test_set_cell(void)
{
    ui_buffer_t buf;
    const ui_cell_t *cell;
    int result;

    TEST("set cell");

    ui_buffer_init(&buf, 80, 24);

    /* Set with current style */
    ui_buffer_set_style(&buf, UI_STYLE_BOLD);
    result = ui_buffer_set_cell(&buf, 5, 3, 'A');
    ASSERT(result == 0, "set cell should succeed");

    cell = ui_buffer_get_cell_const(&buf, 5, 3);
    ASSERT(cell->ch == 'A', "cell should be A");
    ASSERT(cell->bold == 1, "cell should be bold");

    /* Set with explicit style */
    result = ui_buffer_set_cell_styled(&buf, 6, 3, 'B', UI_STYLE_ERROR);
    ASSERT(result == 0, "set styled should succeed");

    cell = ui_buffer_get_cell_const(&buf, 6, 3);
    ASSERT(cell->ch == 'B', "cell should be B");
    ASSERT(cell->fg_color == UI_COLOR_RED, "cell should be red");

    /* Out of bounds */
    result = ui_buffer_set_cell(&buf, 100, 0, 'Z');
    ASSERT(result == -1, "out of bounds should fail");

    ui_buffer_free(&buf);
    PASS();
}

/* ============================================================================
 * Drawing Tests
 * ============================================================================
 */

static void test_draw_string(void)
{
    ui_buffer_t buf;
    const ui_cell_t *cell;
    int count;

    TEST("draw string");

    ui_buffer_init(&buf, 80, 24);

    count = ui_buffer_draw_str(&buf, 0, 0, "Hello");
    ASSERT(count == 5, "should draw 5 chars");

    cell = ui_buffer_get_cell_const(&buf, 0, 0);
    ASSERT(cell->ch == 'H', "first char should be H");

    cell = ui_buffer_get_cell_const(&buf, 4, 0);
    ASSERT(cell->ch == 'o', "fifth char should be o");

    /* Clipping at edge */
    count = ui_buffer_draw_str(&buf, 77, 0, "Hello");
    ASSERT(count == 3, "should clip to 3 chars");

    ui_buffer_free(&buf);
    PASS();
}

static void test_draw_styled_string(void)
{
    ui_buffer_t buf;
    const ui_cell_t *cell;

    TEST("draw styled string");

    ui_buffer_init(&buf, 80, 24);

    ui_buffer_draw_str_styled(&buf, 0, 0, "Error", UI_STYLE_ERROR);

    cell = ui_buffer_get_cell_const(&buf, 0, 0);
    ASSERT(cell->ch == 'E', "first char should be E");
    ASSERT(cell->fg_color == UI_COLOR_RED, "color should be red");

    ui_buffer_free(&buf);
    PASS();
}

static void test_fill_rect(void)
{
    ui_buffer_t buf;
    const ui_cell_t *cell;
    ui_rect_t rect;

    TEST("fill rect");

    ui_buffer_init(&buf, 80, 24);

    rect.x = 5;
    rect.y = 5;
    rect.width = 10;
    rect.height = 5;

    ui_buffer_fill_rect(&buf, rect, '#', UI_STYLE_INFO);

    /* Check corner */
    cell = ui_buffer_get_cell_const(&buf, 5, 5);
    ASSERT(cell->ch == '#', "corner should be #");
    ASSERT(cell->fg_color == UI_COLOR_CYAN, "color should be cyan");

    /* Check middle */
    cell = ui_buffer_get_cell_const(&buf, 10, 7);
    ASSERT(cell->ch == '#', "middle should be #");

    /* Check outside */
    cell = ui_buffer_get_cell_const(&buf, 4, 5);
    ASSERT(cell->ch == ' ', "outside should be space");

    ui_buffer_free(&buf);
    PASS();
}

static void test_draw_border(void)
{
    ui_buffer_t buf;
    const ui_cell_t *cell;
    ui_rect_t rect;

    TEST("draw border");

    ui_buffer_init(&buf, 80, 24);

    rect.x = 0;
    rect.y = 0;
    rect.width = 10;
    rect.height = 5;

    ui_buffer_draw_border(&buf, rect, UI_BORDER_ASCII);

    /* Check corners */
    cell = ui_buffer_get_cell_const(&buf, 0, 0);
    ASSERT(cell->ch == '+', "top-left should be +");

    cell = ui_buffer_get_cell_const(&buf, 9, 0);
    ASSERT(cell->ch == '+', "top-right should be +");

    cell = ui_buffer_get_cell_const(&buf, 0, 4);
    ASSERT(cell->ch == '+', "bottom-left should be +");

    /* Check edges */
    cell = ui_buffer_get_cell_const(&buf, 5, 0);
    ASSERT(cell->ch == '-', "top edge should be -");

    cell = ui_buffer_get_cell_const(&buf, 0, 2);
    ASSERT(cell->ch == '|', "left edge should be |");

    ui_buffer_free(&buf);
    PASS();
}

/* ============================================================================
 * Style Tests
 * ============================================================================
 */

static void test_style_presets(void)
{
    TEST("style presets");

    ASSERT(UI_STYLE_DEFAULT.fg == UI_COLOR_DEFAULT, "default fg should be default");
    ASSERT(UI_STYLE_BOLD.bold == 1, "bold should have bold=1");
    ASSERT(UI_STYLE_ERROR.fg == UI_COLOR_RED, "error should be red");
    ASSERT(UI_STYLE_WARNING.fg == UI_COLOR_YELLOW, "warning should be yellow");
    ASSERT(UI_STYLE_SUCCESS.fg == UI_COLOR_GREEN, "success should be green");
    ASSERT(UI_STYLE_INFO.fg == UI_COLOR_CYAN, "info should be cyan");
    ASSERT(UI_STYLE_HIGHLIGHT.reverse == 1, "highlight should be reverse");

    PASS();
}

static void test_style_merge(void)
{
    ui_style_t base;
    ui_style_t overlay;
    ui_style_t result;

    TEST("style merge");

    base = ui_style_fg(UI_COLOR_BLUE);
    overlay = ui_style_add_bold(UI_STYLE_DEFAULT);

    result = ui_style_merge(base, overlay);
    ASSERT(result.fg == UI_COLOR_BLUE, "merged fg should be blue");
    ASSERT(result.bold == 1, "merged should be bold");

    PASS();
}

static void test_style_ansi_output(void)
{
    ui_style_t style;
    char buffer[64];
    int len;

    TEST("style ANSI output");

    /* Bold style */
    style = UI_STYLE_BOLD;
    len = ui_style_to_ansi(&style, buffer, sizeof(buffer));
    ASSERT(len > 0, "should produce output");
    ASSERT(strstr(buffer, "\033[") != NULL, "should start with escape");
    ASSERT(strstr(buffer, "1") != NULL, "should contain bold code");

    /* Red foreground */
    style = UI_STYLE_ERROR;
    len = ui_style_to_ansi(&style, buffer, sizeof(buffer));
    ASSERT(len > 0, "should produce output");
    ASSERT(strstr(buffer, "31") != NULL, "should contain red code");

    PASS();
}

/* ============================================================================
 * Capability Tests
 * ============================================================================
 */

static void test_capabilities(void)
{
    const ui_caps_t *caps;

    TEST("terminal capabilities");

    caps = ui_caps_get();
    ASSERT(caps != NULL, "caps should not be null");
    ASSERT(caps->width > 0, "width should be positive");
    ASSERT(caps->height > 0, "height should be positive");

    /* These should not crash */
    ui_caps_width();
    ui_caps_height();
    ui_caps_has_colors();
    ui_caps_has_unicode();

    PASS();
}

/* ============================================================================
 * Rect Tests
 * ============================================================================
 */

static void test_rect_clip(void)
{
    ui_buffer_t buf;
    ui_rect_t rect;
    ui_rect_t clipped;

    TEST("rect clipping");

    ui_buffer_init(&buf, 80, 24);

    /* Rect entirely inside */
    rect.x = 10;
    rect.y = 5;
    rect.width = 20;
    rect.height = 10;
    clipped = ui_buffer_clip_rect(&buf, rect);
    ASSERT(clipped.x == 10 && clipped.y == 5, "inside rect unchanged position");
    ASSERT(clipped.width == 20 && clipped.height == 10, "inside rect unchanged size");

    /* Rect extending past right edge */
    rect.x = 70;
    rect.y = 0;
    rect.width = 20;
    rect.height = 5;
    clipped = ui_buffer_clip_rect(&buf, rect);
    ASSERT(clipped.width == 10, "should clip right edge");

    /* Rect extending past bottom edge */
    rect.x = 0;
    rect.y = 20;
    rect.width = 10;
    rect.height = 10;
    clipped = ui_buffer_clip_rect(&buf, rect);
    ASSERT(clipped.height == 4, "should clip bottom edge");

    /* Rect starting outside (negative) */
    rect.x = -5;
    rect.y = -3;
    rect.width = 15;
    rect.height = 10;
    clipped = ui_buffer_clip_rect(&buf, rect);
    ASSERT(clipped.x == 0 && clipped.y == 0, "should clip to origin");
    ASSERT(clipped.width == 10 && clipped.height == 7, "should adjust size");

    ui_buffer_free(&buf);
    PASS();
}

/* ============================================================================
 * Border Set Tests
 * ============================================================================
 */

static void test_border_sets(void)
{
    const ui_border_set_t *border;

    TEST("border sets");

    /* ASCII border */
    border = ui_get_border_set(UI_BORDER_ASCII);
    ASSERT(border != NULL, "ASCII border should exist");
    ASSERT(border->top_left[0] == '+', "ASCII top-left should be +");

    /* Plain border */
    border = ui_get_border_set(UI_BORDER_PLAIN);
    ASSERT(border != NULL, "plain border should exist");

    /* None border */
    border = ui_get_border_set(UI_BORDER_NONE);
    ASSERT(border == NULL, "none border should be null");

    /* Safe fallback */
    border = ui_get_border_set_safe(UI_BORDER_ROUNDED, 0);
    ASSERT(border != NULL, "safe fallback should exist");
    ASSERT(border->top_left[0] == '+', "fallback should be ASCII");

    PASS();
}

/* ============================================================================
 * Main
 * ============================================================================
 */

int main(void)
{
    printf("========================================\n");
    printf("UI Buffer Tests (Phase 1)\n");
    printf("========================================\n\n");

    /* Buffer lifecycle */
    printf("Buffer Lifecycle:\n");
    test_buffer_init();
    test_buffer_init_invalid();
    test_buffer_resize();

    /* Cell access */
    printf("\nCell Access:\n");
    test_cell_access();
    test_set_cell();

    /* Drawing */
    printf("\nDrawing Operations:\n");
    test_draw_string();
    test_draw_styled_string();
    test_fill_rect();
    test_draw_border();

    /* Styles */
    printf("\nStyle Management:\n");
    test_style_presets();
    test_style_merge();
    test_style_ansi_output();

    /* Capabilities */
    printf("\nCapabilities:\n");
    test_capabilities();

    /* Rects */
    printf("\nRectangle Operations:\n");
    test_rect_clip();

    /* Border sets */
    printf("\nBorder Sets:\n");
    test_border_sets();

    /* Summary */
    printf("\n========================================\n");
    printf("Results: %d/%d tests passed\n", tests_passed, tests_run);
    printf("========================================\n");

    return tests_passed == tests_run ? 0 : 1;
}
