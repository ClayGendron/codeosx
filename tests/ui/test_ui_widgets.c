/*
 * test_ui_widgets.c - Tests for UI basic widgets
 *
 * Tests Phase 3: Basic Widgets
 * - Block widget (borders, titles, padding)
 * - List widget (items, selection, scrolling)
 * - Gauge widget (progress bars)
 * - Spinner widget (animation frames)
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
 * Block Widget Tests
 * ============================================================================
 */

static void test_block_init(void)
{
    ui_block_t block;

    TEST("block init");

    ui_block_init(&block);
    ASSERT(block.title[0] == '\0', "title should be empty");
    ASSERT(block.border_type == UI_BORDER_NONE, "border should be none");
    ASSERT(block.padding_top == 0, "padding should be 0");

    PASS();
}

static void test_block_title(void)
{
    ui_block_t block;

    TEST("block title");

    ui_block_init(&block);
    ui_block_set_title(&block, "Test Title");
    ASSERT(strcmp(block.title, "Test Title") == 0, "title should be set");

    ui_block_set_title_aligned(&block, "Centered", UI_ALIGN_CENTER);
    ASSERT(strcmp(block.title, "Centered") == 0, "title should be set");
    ASSERT(block.title_align == UI_ALIGN_CENTER, "alignment should be center");

    PASS();
}

static void test_block_border(void)
{
    ui_block_t block;

    TEST("block border");

    ui_block_init(&block);
    ui_block_set_border(&block, UI_BORDER_ASCII);
    ASSERT(block.border_type == UI_BORDER_ASCII, "border should be ASCII");

    ui_block_set_border(&block, UI_BORDER_ROUNDED);
    ASSERT(block.border_type == UI_BORDER_ROUNDED, "border should be rounded");

    PASS();
}

static void test_block_padding(void)
{
    ui_block_t block;

    TEST("block padding");

    ui_block_init(&block);
    ui_block_set_padding(&block, 2);
    ASSERT(block.padding_top == 2, "top padding should be 2");
    ASSERT(block.padding_right == 2, "right padding should be 2");
    ASSERT(block.padding_bottom == 2, "bottom padding should be 2");
    ASSERT(block.padding_left == 2, "left padding should be 2");

    ui_block_set_padding_sides(&block, 1, 2, 3, 4);
    ASSERT(block.padding_top == 1, "top should be 1");
    ASSERT(block.padding_right == 2, "right should be 2");
    ASSERT(block.padding_bottom == 3, "bottom should be 3");
    ASSERT(block.padding_left == 4, "left should be 4");

    PASS();
}

static void test_block_inner(void)
{
    ui_block_t block;
    ui_rect_t outer;
    ui_rect_t inner;

    TEST("block inner");

    ui_block_init(&block);
    ui_block_set_border(&block, UI_BORDER_ASCII);
    ui_block_set_padding(&block, 1);

    outer = ui_rect_new(0, 0, 40, 20);
    inner = ui_block_inner(&block, outer);

    /* Border takes 1 on each side, padding takes 1 on each side */
    ASSERT(inner.x == 2, "inner x should be 2");
    ASSERT(inner.y == 2, "inner y should be 2");
    ASSERT(inner.width == 36, "inner width should be 36");
    ASSERT(inner.height == 16, "inner height should be 16");

    PASS();
}

static void test_block_render(void)
{
    ui_block_t block;
    ui_buffer_t buf;
    ui_rect_t area;
    const ui_cell_t *cell;

    TEST("block render");

    ui_buffer_init(&buf, 40, 10);
    ui_block_init(&block);
    ui_block_set_border(&block, UI_BORDER_ASCII);
    ui_block_set_title(&block, "Test");

    area = ui_rect_new(0, 0, 20, 5);
    ui_block_render(&block, &buf, area);

    /* Check corners */
    cell = ui_buffer_get_cell_const(&buf, 0, 0);
    ASSERT(cell && cell->ch == '+', "top-left should be +");

    cell = ui_buffer_get_cell_const(&buf, 19, 0);
    ASSERT(cell && cell->ch == '+', "top-right should be +");

    /* Check title (starts after corner) */
    cell = ui_buffer_get_cell_const(&buf, 2, 0);
    ASSERT(cell && cell->ch == 'T', "title should start at position 2");

    ui_buffer_free(&buf);
    PASS();
}

static void test_block_builders(void)
{
    ui_block_t block;

    TEST("block builders");

    block = ui_block_titled("Title");
    ASSERT(strcmp(block.title, "Title") == 0, "titled block should have title");
    ASSERT(block.border_type == UI_BORDER_PLAIN, "titled block should have plain border");

    block = ui_block_bordered(UI_BORDER_DOUBLE);
    ASSERT(block.border_type == UI_BORDER_DOUBLE, "bordered block should have double border");

    block = ui_block_popup("Popup");
    ASSERT(strcmp(block.title, "Popup") == 0, "popup should have title");
    ASSERT(block.title_align == UI_ALIGN_CENTER, "popup title should be centered");
    ASSERT(block.border_type == UI_BORDER_ROUNDED, "popup should have rounded border");

    PASS();
}

/* ============================================================================
 * List Widget Tests
 * ============================================================================
 */

static void test_list_init(void)
{
    ui_list_t list;
    ui_list_state_t state;

    TEST("list init");

    ui_list_init(&list);
    ASSERT(list.item_count == 0, "item count should be 0");
    ASSERT(list.highlight_full_line == 1, "should highlight full line");

    ui_list_state_init(&state);
    ASSERT(state.selected == 0, "selected should be 0");
    ASSERT(state.scroll_offset == 0, "scroll offset should be 0");

    PASS();
}

static void test_list_add_items(void)
{
    ui_list_t list;
    int idx;
    ui_list_item_t *item;

    TEST("list add items");

    ui_list_init(&list);

    idx = ui_list_add_item(&list, "Item 1");
    ASSERT(idx == 0, "first item should be index 0");

    idx = ui_list_add_item(&list, "Item 2");
    ASSERT(idx == 1, "second item should be index 1");

    idx = ui_list_add_item_ex(&list, "Disabled", 0, NULL);
    ASSERT(idx == 2, "third item should be index 2");

    ASSERT(list.item_count == 3, "should have 3 items");

    item = ui_list_get_item(&list, 0);
    ASSERT(item != NULL, "should get item 0");
    ASSERT(strcmp(item->text, "Item 1") == 0, "item text should match");

    item = ui_list_get_item(&list, 2);
    ASSERT(item != NULL, "should get item 2");
    ASSERT(item->enabled == 0, "item 2 should be disabled");

    PASS();
}

static void test_list_selection(void)
{
    ui_list_t list;
    ui_list_state_t state;

    TEST("list selection");

    ui_list_init(&list);
    ui_list_add_item(&list, "Item 1");
    ui_list_add_item(&list, "Item 2");
    ui_list_add_item(&list, "Item 3");

    ui_list_state_init(&state);

    ui_list_select_next(&list, &state, 10);
    ASSERT(state.selected == 1, "should select next item");

    ui_list_select_next(&list, &state, 10);
    ASSERT(state.selected == 2, "should select next item again");

    ui_list_select_previous(&list, &state, 10);
    ASSERT(state.selected == 1, "should select previous item");

    ui_list_select_first(&list, &state);
    ASSERT(state.selected == 0, "should select first item");

    ui_list_select_last(&list, &state, 10);
    ASSERT(state.selected == 2, "should select last item");

    PASS();
}

static void test_list_skip_disabled(void)
{
    ui_list_t list;
    ui_list_state_t state;

    TEST("list skip disabled");

    ui_list_init(&list);
    ui_list_add_item(&list, "Enabled 1");
    ui_list_add_item_ex(&list, "Disabled", 0, NULL);
    ui_list_add_item(&list, "Enabled 2");

    ui_list_state_init(&state);
    state.selected = 0;

    ui_list_select_next(&list, &state, 10);
    ASSERT(state.selected == 2, "should skip disabled item");

    ui_list_select_previous(&list, &state, 10);
    ASSERT(state.selected == 0, "should skip disabled going back");

    PASS();
}

static void test_list_render(void)
{
    ui_list_t list;
    ui_list_state_t state;
    ui_buffer_t buf;
    ui_rect_t area;
    const ui_cell_t *cell;

    TEST("list render");

    ui_buffer_init(&buf, 40, 10);
    ui_list_init(&list);
    ui_list_add_item(&list, "First Item");
    ui_list_add_item(&list, "Second Item");

    ui_list_state_init(&state);
    state.selected = 0;

    area = ui_rect_new(0, 0, 30, 5);
    ui_list_render(&list, &state, &buf, area);

    /* Check that selection marker is rendered */
    cell = ui_buffer_get_cell_const(&buf, 0, 0);
    ASSERT(cell && cell->ch == '>', "should have selection marker");

    /* Check item text */
    cell = ui_buffer_get_cell_const(&buf, 2, 0);
    ASSERT(cell && cell->ch == 'F', "first item should start with F");

    ui_buffer_free(&buf);
    PASS();
}

/* ============================================================================
 * Gauge Widget Tests
 * ============================================================================
 */

static void test_gauge_init(void)
{
    ui_gauge_t gauge;

    TEST("gauge init");

    ui_gauge_init(&gauge);
    ASSERT(gauge.progress == 0, "progress should be 0");
    ASSERT(gauge.show_percent == 1, "should show percent");
    ASSERT(gauge.filled_char == '=', "filled char should be =");

    PASS();
}

static void test_gauge_progress(void)
{
    ui_gauge_t gauge;

    TEST("gauge progress");

    ui_gauge_init(&gauge);

    ui_gauge_set_progress(&gauge, 50);
    ASSERT(gauge.progress == 50, "progress should be 50");

    ui_gauge_set_progress(&gauge, 150);
    ASSERT(gauge.progress == 100, "progress should clamp to 100");

    ui_gauge_set_progress(&gauge, -10);
    ASSERT(gauge.progress == 0, "progress should clamp to 0");

    ui_gauge_set_ratio(&gauge, 0.75);
    ASSERT(gauge.progress == 75, "ratio 0.75 should be 75%");

    ui_gauge_set_value(&gauge, 3, 10);
    ASSERT(gauge.progress == 3, "value 3/10 stored");
    ASSERT(gauge.max == 10, "max should be 10");

    PASS();
}

static void test_gauge_render(void)
{
    ui_gauge_t gauge;
    ui_buffer_t buf;
    const ui_cell_t *cell;
    int i;
    int filled_count = 0;

    TEST("gauge render");

    ui_buffer_init(&buf, 40, 5);
    ui_gauge_init(&gauge);
    ui_gauge_set_progress(&gauge, 50);
    gauge.show_percent = 0;  /* Simplify test */

    ui_gauge_render_line(&gauge, &buf, 0, 0, 20);

    /* Count filled cells */
    for (i = 0; i < 20; i++) {
        cell = ui_buffer_get_cell_const(&buf, i, 0);
        if (cell && (cell->ch == '=' || cell->ch == '>')) {
            filled_count++;
        }
    }

    /* 50% of 20 = 10 filled */
    ASSERT(filled_count == 10, "should have 10 filled cells");

    ui_buffer_free(&buf);
    PASS();
}

static void test_gauge_builders(void)
{
    ui_gauge_t gauge;

    TEST("gauge builders");

    gauge = ui_gauge_percent(75);
    ASSERT(gauge.progress == 75, "percent gauge should have 75%");

    gauge = ui_gauge_labeled("Progress:", 50);
    ASSERT(gauge.progress == 50, "labeled gauge should have 50%");
    ASSERT(gauge.show_label == 1, "should show label");

    PASS();
}

/* ============================================================================
 * Spinner Widget Tests
 * ============================================================================
 */

static void test_spinner_init(void)
{
    ui_spinner_t spinner;

    TEST("spinner init");

    ui_spinner_init(&spinner, UI_SPINNER_LINE);
    ASSERT(spinner.frame_count > 0, "should have frames");
    ASSERT(spinner.current_frame == 0, "should start at frame 0");
    ASSERT(spinner.running == 0, "should not be running");

    PASS();
}

static void test_spinner_tick(void)
{
    ui_spinner_t spinner;

    TEST("spinner tick");

    ui_spinner_init(&spinner, UI_SPINNER_LINE);
    ASSERT(spinner.current_frame == 0, "should start at 0");

    ui_spinner_tick(&spinner);
    ASSERT(spinner.current_frame == 1, "should advance to 1");

    ui_spinner_tick(&spinner);
    ASSERT(spinner.current_frame == 2, "should advance to 2");

    /* Tick through all frames */
    while (spinner.current_frame != 0) {
        ui_spinner_tick(&spinner);
    }
    ASSERT(spinner.current_frame == 0, "should wrap to 0");

    PASS();
}

static void test_spinner_label(void)
{
    ui_spinner_t spinner;

    TEST("spinner label");

    ui_spinner_init(&spinner, UI_SPINNER_LINE);
    ui_spinner_set_label(&spinner, "Loading...");
    ASSERT(strcmp(spinner.label, "Loading...") == 0, "label should be set");

    PASS();
}

static void test_spinner_start_stop(void)
{
    ui_spinner_t spinner;

    TEST("spinner start/stop");

    ui_spinner_init(&spinner, UI_SPINNER_LINE);
    ASSERT(ui_spinner_is_running(&spinner) == 0, "should not be running initially");

    ui_spinner_start(&spinner);
    ASSERT(ui_spinner_is_running(&spinner) == 1, "should be running after start");

    ui_spinner_stop(&spinner);
    ASSERT(ui_spinner_is_running(&spinner) == 0, "should not be running after stop");

    PASS();
}

static void test_spinner_get_frame(void)
{
    ui_spinner_t spinner;
    const char *frame;

    TEST("spinner get frame");

    ui_spinner_init(&spinner, UI_SPINNER_LINE);

    frame = ui_spinner_get_frame(&spinner);
    ASSERT(frame != NULL, "should get frame");
    ASSERT(strlen(frame) > 0, "frame should not be empty");

    PASS();
}

static void test_spinner_render(void)
{
    ui_spinner_t spinner;
    ui_buffer_t buf;
    const ui_cell_t *cell;

    TEST("spinner render");

    ui_buffer_init(&buf, 40, 5);
    ui_spinner_init(&spinner, UI_SPINNER_LINE);
    ui_spinner_set_label(&spinner, "Test");

    ui_spinner_render(&spinner, &buf, 0, 0);

    /* First char should be spinner frame */
    cell = ui_buffer_get_cell_const(&buf, 0, 0);
    ASSERT(cell != NULL, "should have cell at 0,0");

    ui_buffer_free(&buf);
    PASS();
}

static void test_spinner_width(void)
{
    ui_spinner_t spinner;
    int width;

    TEST("spinner width");

    ui_spinner_init(&spinner, UI_SPINNER_LINE);
    width = ui_spinner_width(&spinner);
    ASSERT(width > 0, "width should be positive");

    ui_spinner_set_label(&spinner, "Loading");
    width = ui_spinner_width(&spinner);
    ASSERT(width > 8, "width should include label");

    PASS();
}

static void test_spinner_builders(void)
{
    ui_spinner_t spinner;

    TEST("spinner builders");

    spinner = ui_spinner_labeled("Working...");
    ASSERT(strcmp(spinner.label, "Working...") == 0, "should have label");

    spinner = ui_spinner_with_type(UI_SPINNER_DOTS, "Loading");
    ASSERT(strcmp(spinner.label, "Loading") == 0, "should have label");

    PASS();
}

/* ============================================================================
 * Main
 * ============================================================================
 */

int main(void)
{
    printf("========================================\n");
    printf("UI Widgets Tests (Phase 3)\n");
    printf("========================================\n\n");

    /* Block widget */
    printf("Block Widget:\n");
    test_block_init();
    test_block_title();
    test_block_border();
    test_block_padding();
    test_block_inner();
    test_block_render();
    test_block_builders();

    /* List widget */
    printf("\nList Widget:\n");
    test_list_init();
    test_list_add_items();
    test_list_selection();
    test_list_skip_disabled();
    test_list_render();

    /* Gauge widget */
    printf("\nGauge Widget:\n");
    test_gauge_init();
    test_gauge_progress();
    test_gauge_render();
    test_gauge_builders();

    /* Spinner widget */
    printf("\nSpinner Widget:\n");
    test_spinner_init();
    test_spinner_tick();
    test_spinner_label();
    test_spinner_start_stop();
    test_spinner_get_frame();
    test_spinner_render();
    test_spinner_width();
    test_spinner_builders();

    /* Summary */
    printf("\n========================================\n");
    printf("Results: %d/%d tests passed\n", tests_passed, tests_run);
    printf("========================================\n");

    return tests_passed == tests_run ? 0 : 1;
}
