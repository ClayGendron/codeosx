/*
 * test_ui_interactive.c - Tests for UI interactive widgets
 *
 * Tests Phase 4: Interactive Widgets
 * - Input widget (text input with cursor)
 * - Confirm widget (yes/no with Tab)
 * - Dropdown widget (expandable options)
 * - Message widget (styled message boxes)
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
 * Input Widget Tests
 * ============================================================================
 */

static void test_input_init(void)
{
    ui_input_t input;
    ui_input_state_t state;

    TEST("input init");

    ui_input_init(&input);
    ASSERT(input.cursor_char == '_', "cursor char should be _");
    ASSERT(input.show_cursor == 1, "should show cursor");
    ASSERT(input.password_mode == 0, "password mode should be off");

    ui_input_state_init(&state);
    ASSERT(state.cursor == 0, "cursor should be 0");
    ASSERT(state.length == 0, "length should be 0");
    ASSERT(state.buffer[0] == '\0', "buffer should be empty");

    PASS();
}

static void test_input_insert(void)
{
    ui_input_state_t state;

    TEST("input insert");

    ui_input_state_init(&state);

    ui_input_insert_char(&state, 'H');
    ASSERT(state.length == 1, "length should be 1");
    ASSERT(state.cursor == 1, "cursor should be 1");
    ASSERT(strcmp(state.buffer, "H") == 0, "buffer should be H");

    ui_input_insert_char(&state, 'i');
    ASSERT(state.length == 2, "length should be 2");
    ASSERT(strcmp(state.buffer, "Hi") == 0, "buffer should be Hi");

    PASS();
}

static void test_input_cursor_movement(void)
{
    ui_input_state_t state;

    TEST("input cursor movement");

    ui_input_state_init(&state);
    ui_input_set_text(&state, "Hello");

    ASSERT(state.cursor == 5, "cursor should be at end");

    ui_input_cursor_left(&state);
    ASSERT(state.cursor == 4, "cursor should move left");

    ui_input_cursor_home(&state);
    ASSERT(state.cursor == 0, "cursor should go home");

    ui_input_cursor_end(&state);
    ASSERT(state.cursor == 5, "cursor should go to end");

    ui_input_cursor_right(&state);
    ASSERT(state.cursor == 5, "cursor should not go past end");

    PASS();
}

static void test_input_backspace(void)
{
    ui_input_state_t state;

    TEST("input backspace");

    ui_input_state_init(&state);
    ui_input_set_text(&state, "Hello");

    ui_input_backspace(&state);
    ASSERT(strcmp(state.buffer, "Hell") == 0, "should delete last char");
    ASSERT(state.cursor == 4, "cursor should be at end");

    ui_input_cursor_home(&state);
    ui_input_backspace(&state);
    ASSERT(strcmp(state.buffer, "Hell") == 0, "should not delete at start");

    PASS();
}

static void test_input_delete(void)
{
    ui_input_state_t state;

    TEST("input delete");

    ui_input_state_init(&state);
    ui_input_set_text(&state, "Hello");
    ui_input_cursor_home(&state);

    ui_input_delete(&state);
    ASSERT(strcmp(state.buffer, "ello") == 0, "should delete at cursor");
    ASSERT(state.cursor == 0, "cursor should stay");

    PASS();
}

static void test_input_render(void)
{
    ui_input_t input;
    ui_input_state_t state;
    ui_buffer_t buf;
    ui_rect_t area;
    const ui_cell_t *cell;

    TEST("input render");

    ui_buffer_init(&buf, 40, 5);
    ui_input_init(&input);
    ui_input_state_init(&state);
    ui_input_set_text(&state, "Test");

    area = ui_rect_new(0, 0, 20, 1);
    ui_input_render(&input, &state, &buf, area);

    cell = ui_buffer_get_cell_const(&buf, 0, 0);
    ASSERT(cell && cell->ch == 'T', "should render text");

    ui_buffer_free(&buf);
    PASS();
}

/* ============================================================================
 * Confirm Widget Tests
 * ============================================================================
 */

static void test_confirm_init(void)
{
    ui_confirm_t confirm;
    ui_confirm_state_t state;

    TEST("confirm init");

    ui_confirm_init(&confirm);
    ASSERT(strcmp(confirm.yes_label, "Yes") == 0, "yes label should be Yes");
    ASSERT(strcmp(confirm.no_label, "No") == 0, "no label should be No");

    ui_confirm_state_init(&state, 0);
    ASSERT(state.selected == 0, "should select yes by default");

    ui_confirm_state_init(&state, 1);
    ASSERT(state.selected == 1, "should select no when default_no");

    PASS();
}

static void test_confirm_toggle(void)
{
    ui_confirm_state_t state;

    TEST("confirm toggle");

    ui_confirm_state_init(&state, 0);
    ASSERT(ui_confirm_is_yes(&state), "should be yes initially");

    ui_confirm_toggle(&state);
    ASSERT(ui_confirm_is_no(&state), "should be no after toggle");

    ui_confirm_toggle(&state);
    ASSERT(ui_confirm_is_yes(&state), "should be yes after second toggle");

    PASS();
}

static void test_confirm_select(void)
{
    ui_confirm_state_t state;

    TEST("confirm select");

    ui_confirm_state_init(&state, 0);

    ui_confirm_select_no(&state);
    ASSERT(state.selected == 1, "should select no");
    ASSERT(ui_confirm_get_result(&state) == UI_CONFIRM_NO, "result should be no");

    ui_confirm_select_yes(&state);
    ASSERT(state.selected == 0, "should select yes");
    ASSERT(ui_confirm_get_result(&state) == UI_CONFIRM_YES, "result should be yes");

    PASS();
}

static void test_confirm_render(void)
{
    ui_confirm_t confirm;
    ui_confirm_state_t state;
    ui_buffer_t buf;
    ui_rect_t area;

    TEST("confirm render");

    ui_buffer_init(&buf, 40, 5);
    ui_confirm_init(&confirm);
    ui_confirm_set_message(&confirm, "Proceed?");
    ui_confirm_state_init(&state, 0);

    area = ui_rect_new(0, 0, 40, 3);
    ui_confirm_render(&confirm, &state, &buf, area);

    /* Just verify it doesn't crash and renders something */
    ASSERT(buf.cells != NULL, "should have buffer");

    ui_buffer_free(&buf);
    PASS();
}

static void test_confirm_builders(void)
{
    ui_confirm_t confirm;

    TEST("confirm builders");

    confirm = ui_confirm_simple("Are you sure?");
    ASSERT(strcmp(confirm.message, "Are you sure?") == 0, "message should be set");

    confirm = ui_confirm_custom("Delete?", "Delete", "Cancel");
    ASSERT(strcmp(confirm.yes_label, "Delete") == 0, "yes label should be Delete");
    ASSERT(strcmp(confirm.no_label, "Cancel") == 0, "no label should be Cancel");

    confirm = ui_confirm_danger("This is dangerous!");
    ASSERT(confirm.default_no == 1, "danger confirm should default to no");

    PASS();
}

/* ============================================================================
 * Dropdown Widget Tests
 * ============================================================================
 */

static void test_dropdown_init(void)
{
    ui_dropdown_t dropdown;
    ui_dropdown_state_t state;

    TEST("dropdown init");

    ui_dropdown_init(&dropdown);
    ASSERT(dropdown.option_count == 0, "should have no options");
    ASSERT(strcmp(dropdown.placeholder, "Select...") == 0, "placeholder should be set");

    ui_dropdown_state_init(&state);
    ASSERT(state.selected == -1, "should have no selection");
    ASSERT(state.expanded == 0, "should be collapsed");

    PASS();
}

static void test_dropdown_options(void)
{
    ui_dropdown_t dropdown;
    int idx;

    TEST("dropdown options");

    ui_dropdown_init(&dropdown);

    idx = ui_dropdown_add_option(&dropdown, "Option 1");
    ASSERT(idx == 0, "first option should be 0");

    idx = ui_dropdown_add_option(&dropdown, "Option 2");
    ASSERT(idx == 1, "second option should be 1");

    idx = ui_dropdown_add_option_ex(&dropdown, "Disabled", 0, NULL);
    ASSERT(idx == 2, "third option should be 2");

    ASSERT(dropdown.option_count == 3, "should have 3 options");
    ASSERT(dropdown.options[2].enabled == 0, "third should be disabled");

    PASS();
}

static void test_dropdown_expand_collapse(void)
{
    ui_dropdown_state_t state;

    TEST("dropdown expand/collapse");

    ui_dropdown_state_init(&state);
    ASSERT(state.expanded == 0, "should start collapsed");

    ui_dropdown_expand(&state);
    ASSERT(state.expanded == 1, "should be expanded");

    ui_dropdown_collapse(&state);
    ASSERT(state.expanded == 0, "should be collapsed");

    ui_dropdown_toggle(&state);
    ASSERT(state.expanded == 1, "toggle should expand");

    ui_dropdown_toggle(&state);
    ASSERT(state.expanded == 0, "toggle should collapse");

    PASS();
}

static void test_dropdown_navigation(void)
{
    ui_dropdown_t dropdown;
    ui_dropdown_state_t state;

    TEST("dropdown navigation");

    ui_dropdown_init(&dropdown);
    ui_dropdown_add_option(&dropdown, "One");
    ui_dropdown_add_option(&dropdown, "Two");
    ui_dropdown_add_option(&dropdown, "Three");

    ui_dropdown_state_init(&state);
    ui_dropdown_expand(&state);
    state.highlighted = 0;

    ui_dropdown_highlight_next(&dropdown, &state);
    ASSERT(state.highlighted == 1, "should highlight next");

    ui_dropdown_highlight_next(&dropdown, &state);
    ASSERT(state.highlighted == 2, "should highlight third");

    ui_dropdown_highlight_previous(&dropdown, &state);
    ASSERT(state.highlighted == 1, "should highlight previous");

    PASS();
}

static void test_dropdown_selection(void)
{
    ui_dropdown_t dropdown;
    ui_dropdown_state_t state;
    const char *text;

    TEST("dropdown selection");

    ui_dropdown_init(&dropdown);
    ui_dropdown_add_option(&dropdown, "Apple");
    ui_dropdown_add_option(&dropdown, "Banana");
    ui_dropdown_add_option(&dropdown, "Cherry");

    ui_dropdown_state_init(&state);
    ui_dropdown_expand(&state);
    state.highlighted = 1;

    ui_dropdown_select_highlighted(&dropdown, &state);
    ASSERT(state.selected == 1, "should select highlighted");
    ASSERT(state.expanded == 0, "should collapse after selection");

    text = ui_dropdown_get_selected_text(&dropdown, &state);
    ASSERT(strcmp(text, "Banana") == 0, "selected text should be Banana");

    PASS();
}

/* ============================================================================
 * Message Widget Tests
 * ============================================================================
 */

static void test_message_init(void)
{
    ui_message_t msg;

    TEST("message init");

    ui_message_init(&msg);
    ASSERT(msg.type == UI_MESSAGE_INFO, "default type should be info");
    ASSERT(msg.show_icon == 1, "should show icon");
    ASSERT(msg.word_wrap == 1, "should word wrap");

    ui_message_init_type(&msg, UI_MESSAGE_ERROR);
    ASSERT(msg.type == UI_MESSAGE_ERROR, "type should be error");

    PASS();
}

static void test_message_content(void)
{
    ui_message_t msg;

    TEST("message content");

    ui_message_init(&msg);
    ui_message_set_title(&msg, "Title");
    ui_message_set_text(&msg, "This is the message text.");

    ASSERT(strcmp(msg.title, "Title") == 0, "title should be set");
    ASSERT(strcmp(msg.text, "This is the message text.") == 0, "text should be set");

    PASS();
}

static void test_message_types(void)
{
    ui_message_t msg;

    TEST("message types");

    ui_message_init_type(&msg, UI_MESSAGE_SUCCESS);
    ASSERT(msg.type == UI_MESSAGE_SUCCESS, "type should be success");

    ui_message_set_type(&msg, UI_MESSAGE_WARNING);
    ASSERT(msg.type == UI_MESSAGE_WARNING, "type should change to warning");

    PASS();
}

static void test_message_render(void)
{
    ui_message_t msg;
    ui_buffer_t buf;
    ui_rect_t area;

    TEST("message render");

    ui_buffer_init(&buf, 40, 10);
    msg = ui_message_error("Error occurred!");

    area = ui_rect_new(0, 0, 30, 3);
    ui_message_render(&msg, &buf, area);

    /* Verify render doesn't crash */
    ASSERT(buf.cells != NULL, "should have buffer");

    ui_buffer_free(&buf);
    PASS();
}

static void test_message_height(void)
{
    ui_message_t msg;
    int height;

    TEST("message height");

    msg = ui_message_info("Short message");
    height = ui_message_required_height(&msg, 40);
    ASSERT(height >= 1, "should need at least 1 line");

    ui_message_set_title(&msg, "Title");
    height = ui_message_required_height(&msg, 40);
    ASSERT(height >= 2, "should need at least 2 lines with title");

    ui_message_set_border(&msg, UI_BORDER_ASCII);
    height = ui_message_required_height(&msg, 40);
    ASSERT(height >= 4, "should need more with border");

    PASS();
}

static void test_message_builders(void)
{
    ui_message_t msg;

    TEST("message builders");

    msg = ui_message_info("Info text");
    ASSERT(msg.type == UI_MESSAGE_INFO, "should be info type");

    msg = ui_message_success("Success!");
    ASSERT(msg.type == UI_MESSAGE_SUCCESS, "should be success type");

    msg = ui_message_warning("Warning!");
    ASSERT(msg.type == UI_MESSAGE_WARNING, "should be warning type");

    msg = ui_message_error("Error!");
    ASSERT(msg.type == UI_MESSAGE_ERROR, "should be error type");

    msg = ui_message_error_titled("Fatal", "Something went wrong");
    ASSERT(strcmp(msg.title, "Fatal") == 0, "should have title");
    ASSERT(msg.type == UI_MESSAGE_ERROR, "should be error type");

    PASS();
}

/* ============================================================================
 * Main
 * ============================================================================
 */

int main(void)
{
    printf("========================================\n");
    printf("UI Interactive Tests (Phase 4)\n");
    printf("========================================\n\n");

    /* Input widget */
    printf("Input Widget:\n");
    test_input_init();
    test_input_insert();
    test_input_cursor_movement();
    test_input_backspace();
    test_input_delete();
    test_input_render();

    /* Confirm widget */
    printf("\nConfirm Widget:\n");
    test_confirm_init();
    test_confirm_toggle();
    test_confirm_select();
    test_confirm_render();
    test_confirm_builders();

    /* Dropdown widget */
    printf("\nDropdown Widget:\n");
    test_dropdown_init();
    test_dropdown_options();
    test_dropdown_expand_collapse();
    test_dropdown_navigation();
    test_dropdown_selection();

    /* Message widget */
    printf("\nMessage Widget:\n");
    test_message_init();
    test_message_content();
    test_message_types();
    test_message_render();
    test_message_height();
    test_message_builders();

    /* Summary */
    printf("\n========================================\n");
    printf("Results: %d/%d tests passed\n", tests_passed, tests_run);
    printf("========================================\n");

    return tests_passed == tests_run ? 0 : 1;
}
