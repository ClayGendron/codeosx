/*
 * test_ui_layout.c - Tests for UI layout and text utilities
 *
 * Tests Phase 2: Layout & Text
 * - Rectangle operations
 * - Constraint-based layout splits
 * - Text truncation
 * - Word wrapping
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
 * Rectangle Tests
 * ============================================================================
 */

static void test_rect_new(void)
{
    ui_rect_t rect;

    TEST("rect new");

    rect = ui_rect_new(10, 20, 30, 40);
    ASSERT(rect.x == 10, "x should be 10");
    ASSERT(rect.y == 20, "y should be 20");
    ASSERT(rect.width == 30, "width should be 30");
    ASSERT(rect.height == 40, "height should be 40");

    PASS();
}

static void test_rect_inner(void)
{
    ui_rect_t outer;
    ui_rect_t inner;

    TEST("rect inner");

    outer = ui_rect_new(0, 0, 100, 50);

    /* Uniform margin */
    inner = ui_rect_inner(outer, 5);
    ASSERT(inner.x == 5, "x should be 5");
    ASSERT(inner.y == 5, "y should be 5");
    ASSERT(inner.width == 90, "width should be 90");
    ASSERT(inner.height == 40, "height should be 40");

    /* Different margins */
    inner = ui_rect_inner_margins(outer, 1, 2, 3, 4);
    ASSERT(inner.x == 4, "x should be 4 (left margin)");
    ASSERT(inner.y == 1, "y should be 1 (top margin)");
    ASSERT(inner.width == 94, "width should be 94");
    ASSERT(inner.height == 46, "height should be 46");

    PASS();
}

static void test_rect_contains(void)
{
    ui_rect_t rect;

    TEST("rect contains");

    rect = ui_rect_new(10, 10, 20, 15);

    ASSERT(ui_rect_contains(rect, 10, 10), "should contain top-left corner");
    ASSERT(ui_rect_contains(rect, 15, 15), "should contain center");
    ASSERT(ui_rect_contains(rect, 29, 24), "should contain near bottom-right");
    ASSERT(!ui_rect_contains(rect, 9, 10), "should not contain left of rect");
    ASSERT(!ui_rect_contains(rect, 30, 10), "should not contain right of rect");
    ASSERT(!ui_rect_contains(rect, 10, 25), "should not contain below rect");

    PASS();
}

static void test_rect_intersects(void)
{
    ui_rect_t a, b;

    TEST("rect intersects");

    a = ui_rect_new(0, 0, 20, 20);

    /* Overlapping */
    b = ui_rect_new(10, 10, 20, 20);
    ASSERT(ui_rect_intersects(a, b), "overlapping rects should intersect");

    /* Adjacent (not overlapping) */
    b = ui_rect_new(20, 0, 20, 20);
    ASSERT(!ui_rect_intersects(a, b), "adjacent rects should not intersect");

    /* Completely separate */
    b = ui_rect_new(50, 50, 10, 10);
    ASSERT(!ui_rect_intersects(a, b), "separate rects should not intersect");

    /* Contained */
    b = ui_rect_new(5, 5, 10, 10);
    ASSERT(ui_rect_intersects(a, b), "contained rect should intersect");

    PASS();
}

static void test_rect_intersection(void)
{
    ui_rect_t a, b, result;

    TEST("rect intersection");

    a = ui_rect_new(0, 0, 20, 20);
    b = ui_rect_new(10, 10, 20, 20);

    result = ui_rect_intersection(a, b);
    ASSERT(result.x == 10, "intersection x should be 10");
    ASSERT(result.y == 10, "intersection y should be 10");
    ASSERT(result.width == 10, "intersection width should be 10");
    ASSERT(result.height == 10, "intersection height should be 10");

    /* No intersection */
    b = ui_rect_new(30, 30, 10, 10);
    result = ui_rect_intersection(a, b);
    ASSERT(result.width == 0 || result.height == 0, "no intersection should have zero dimension");

    PASS();
}

static void test_rect_edges(void)
{
    ui_rect_t rect;

    TEST("rect edges");

    rect = ui_rect_new(10, 20, 30, 40);

    ASSERT(ui_rect_left(rect) == 10, "left should be 10");
    ASSERT(ui_rect_right(rect) == 40, "right should be 40");
    ASSERT(ui_rect_top(rect) == 20, "top should be 20");
    ASSERT(ui_rect_bottom(rect) == 60, "bottom should be 60");
    ASSERT(ui_rect_center_x(rect) == 25, "center_x should be 25");
    ASSERT(ui_rect_center_y(rect) == 40, "center_y should be 40");

    PASS();
}

static void test_rect_area(void)
{
    ui_rect_t rect;

    TEST("rect area");

    rect = ui_rect_new(0, 0, 10, 20);
    ASSERT(ui_rect_area(rect) == 200, "area should be 200");

    rect = ui_rect_new(0, 0, 0, 10);
    ASSERT(ui_rect_area(rect) == 0, "zero width area should be 0");

    ASSERT(!ui_rect_is_empty(ui_rect_new(0, 0, 1, 1)), "1x1 rect should not be empty");
    ASSERT(ui_rect_is_empty(ui_rect_new(0, 0, 0, 10)), "0 width rect should be empty");

    PASS();
}

/* ============================================================================
 * Layout Split Tests
 * ============================================================================
 */

static void test_layout_split_fixed(void)
{
    ui_rect_t area;
    ui_constraint_t constraints[3];
    ui_layout_result_t result;
    int count;

    TEST("layout split fixed");

    area = ui_rect_new(0, 0, 100, 50);

    constraints[0].type = UI_CONSTRAINT_FIXED;
    constraints[0].value = 20;
    constraints[1].type = UI_CONSTRAINT_FIXED;
    constraints[1].value = 30;
    constraints[2].type = UI_CONSTRAINT_FIXED;
    constraints[2].value = 50;

    count = ui_layout_split_horizontal(area, constraints, 3, &result);
    ASSERT(count == 3, "should create 3 rectangles");
    ASSERT(result.rects[0].width == 20, "first width should be 20");
    ASSERT(result.rects[1].width == 30, "second width should be 30");
    ASSERT(result.rects[2].width == 50, "third width should be 50");
    ASSERT(result.rects[0].x == 0, "first x should be 0");
    ASSERT(result.rects[1].x == 20, "second x should be 20");
    ASSERT(result.rects[2].x == 50, "third x should be 50");

    PASS();
}

static void test_layout_split_percent(void)
{
    ui_rect_t area;
    ui_constraint_t constraints[3];
    ui_layout_result_t result;

    TEST("layout split percent");

    area = ui_rect_new(0, 0, 100, 50);

    constraints[0].type = UI_CONSTRAINT_PERCENT;
    constraints[0].value = 25;
    constraints[1].type = UI_CONSTRAINT_PERCENT;
    constraints[1].value = 50;
    constraints[2].type = UI_CONSTRAINT_PERCENT;
    constraints[2].value = 25;

    ui_layout_split_horizontal(area, constraints, 3, &result);
    ASSERT(result.rects[0].width == 25, "first width should be 25");
    ASSERT(result.rects[1].width == 50, "second width should be 50");
    ASSERT(result.rects[2].width == 25, "third width should be 25");

    PASS();
}

static void test_layout_split_vertical(void)
{
    ui_rect_t area;
    ui_constraint_t constraints[2];
    ui_layout_result_t result;

    TEST("layout split vertical");

    area = ui_rect_new(0, 0, 80, 40);

    constraints[0].type = UI_CONSTRAINT_FIXED;
    constraints[0].value = 10;
    constraints[1].type = UI_CONSTRAINT_FIXED;
    constraints[1].value = 30;

    ui_layout_split_vertical(area, constraints, 2, &result);
    ASSERT(result.rects[0].height == 10, "first height should be 10");
    ASSERT(result.rects[1].height == 30, "second height should be 30");
    ASSERT(result.rects[0].y == 0, "first y should be 0");
    ASSERT(result.rects[1].y == 10, "second y should be 10");
    ASSERT(result.rects[0].width == 80, "first width should be 80");

    PASS();
}

static void test_layout_split_ratio(void)
{
    ui_rect_t area;
    ui_constraint_t constraints[3];
    ui_layout_result_t result;

    TEST("layout split ratio");

    area = ui_rect_new(0, 0, 100, 50);

    constraints[0].type = UI_CONSTRAINT_FIXED;
    constraints[0].value = 20;
    constraints[1].type = UI_CONSTRAINT_RATIO;
    constraints[1].value = 1;
    constraints[2].type = UI_CONSTRAINT_RATIO;
    constraints[2].value = 1;

    ui_layout_split_horizontal(area, constraints, 3, &result);
    ASSERT(result.rects[0].width == 20, "fixed width should be 20");
    /* Remaining 80 split evenly (1:1) */
    ASSERT(result.rects[1].width == 40, "first ratio should be 40");
    ASSERT(result.rects[2].width == 40, "second ratio should be 40");

    PASS();
}

/* ============================================================================
 * Alignment Tests
 * ============================================================================
 */

static void test_layout_align(void)
{
    ui_rect_t outer;
    int x;

    TEST("layout align");

    outer = ui_rect_new(10, 0, 100, 20);

    x = ui_layout_align_horizontal(outer, 20, UI_ALIGN_LEFT);
    ASSERT(x == 10, "left align should be 10");

    x = ui_layout_align_horizontal(outer, 20, UI_ALIGN_CENTER);
    ASSERT(x == 50, "center align should be 50");

    x = ui_layout_align_horizontal(outer, 20, UI_ALIGN_RIGHT);
    ASSERT(x == 90, "right align should be 90");

    PASS();
}

static void test_layout_center(void)
{
    ui_rect_t outer;
    ui_rect_t centered;

    TEST("layout center");

    outer = ui_rect_new(0, 0, 100, 50);
    centered = ui_layout_center(outer, 20, 10);

    ASSERT(centered.x == 40, "centered x should be 40");
    ASSERT(centered.y == 20, "centered y should be 20");
    ASSERT(centered.width == 20, "centered width should be 20");
    ASSERT(centered.height == 10, "centered height should be 10");

    PASS();
}

/* ============================================================================
 * Text Width Tests
 * ============================================================================
 */

static void test_text_width(void)
{
    TEST("text width");

    ASSERT(ui_text_width("Hello") == 5, "Hello should be 5");
    ASSERT(ui_text_width("") == 0, "empty should be 0");
    ASSERT(ui_text_width(NULL) == 0, "null should be 0");
    ASSERT(ui_text_width_n("Hello World", 5) == 5, "first 5 bytes should be 5");

    PASS();
}

static void test_text_bytes_for_width(void)
{
    TEST("text bytes for width");

    ASSERT(ui_text_bytes_for_width("Hello World", 5) == 5, "5 width should give 5 bytes");
    ASSERT(ui_text_bytes_for_width("Hi", 10) == 2, "short string gives actual length");
    ASSERT(ui_text_bytes_for_width(NULL, 10) == 0, "null gives 0");

    PASS();
}

/* ============================================================================
 * Text Truncation Tests
 * ============================================================================
 */

static void test_text_truncate_end(void)
{
    char buffer[32];
    int len;

    TEST("text truncate end");

    len = ui_text_truncate("Hello World", 8, UI_TRUNCATE_END, buffer, sizeof(buffer));
    ASSERT(len > 0, "should return positive length");
    ASSERT(strcmp(buffer, "Hello...") == 0, "should truncate with ellipsis");

    /* No truncation needed */
    len = ui_text_truncate("Hi", 10, UI_TRUNCATE_END, buffer, sizeof(buffer));
    ASSERT(strcmp(buffer, "Hi") == 0, "short text should not be truncated");

    PASS();
}

static void test_text_truncate_start(void)
{
    char buffer[32];

    TEST("text truncate start");

    ui_text_truncate("Hello World", 8, UI_TRUNCATE_START, buffer, sizeof(buffer));
    ASSERT(strcmp(buffer, "...World") == 0, "should truncate from start");

    PASS();
}

static void test_text_truncate_middle(void)
{
    char buffer[32];

    TEST("text truncate middle");

    ui_text_truncate("Hello World", 10, UI_TRUNCATE_MIDDLE, buffer, sizeof(buffer));
    /* "Hel...rld" or similar */
    ASSERT(strstr(buffer, "...") != NULL, "should contain ellipsis");
    ASSERT(buffer[0] == 'H', "should start with H");

    PASS();
}

/* ============================================================================
 * Word Wrap Tests
 * ============================================================================
 */

static void test_text_wrap(void)
{
    char text[64];
    ui_wrap_result_t result;
    int lines;

    TEST("text wrap");

    strcpy(text, "Hello World Foo Bar");
    lines = ui_text_wrap(text, 10, &result);

    ASSERT(lines >= 2, "should wrap to multiple lines");
    ASSERT(result.count >= 2, "result count should match");

    PASS();
}

static void test_text_wrap_height(void)
{
    int height;

    TEST("text wrap height");

    height = ui_text_wrap_height("Hello World Foo Bar Baz", 10);
    ASSERT(height >= 2, "should need multiple lines");

    height = ui_text_wrap_height("Hi", 80);
    ASSERT(height == 1, "short text should be 1 line");

    height = ui_text_wrap_height("Line1\nLine2", 80);
    ASSERT(height == 2, "explicit newlines should count");

    PASS();
}

static void test_line_iter(void)
{
    ui_line_iter_t iter;
    const char *line;
    int length;
    int count = 0;

    TEST("line iterator");

    ui_line_iter_init(&iter, "Hello World Foo Bar", 10);

    while ((line = ui_line_iter_next(&iter, &length)) != NULL) {
        ASSERT(length <= 10, "line should not exceed width");
        count++;
        if (count > 10) break; /* Safety limit */
    }

    ASSERT(count >= 2, "should iterate multiple lines");

    PASS();
}

/* ============================================================================
 * String Utility Tests
 * ============================================================================
 */

static void test_char_is_space(void)
{
    TEST("char is space");

    ASSERT(ui_char_is_space(' '), "space should be space");
    ASSERT(ui_char_is_space('\t'), "tab should be space");
    ASSERT(ui_char_is_space('\n'), "newline should be space");
    ASSERT(!ui_char_is_space('a'), "letter should not be space");

    PASS();
}

static void test_text_skip_space(void)
{
    const char *result;

    TEST("text skip space");

    result = ui_text_skip_space("   Hello");
    ASSERT(strcmp(result, "Hello") == 0, "should skip leading spaces");

    result = ui_text_skip_space("Hello");
    ASSERT(strcmp(result, "Hello") == 0, "no spaces to skip");

    PASS();
}

static void test_text_copy(void)
{
    char buffer[10];
    int len;

    TEST("text copy");

    len = ui_text_copy(buffer, "Hello", sizeof(buffer));
    ASSERT(len == 5, "should copy 5 bytes");
    ASSERT(strcmp(buffer, "Hello") == 0, "should be Hello");

    /* Truncation */
    len = ui_text_copy(buffer, "Hello World", sizeof(buffer));
    ASSERT(len == 9, "should truncate to 9 bytes");
    ASSERT(buffer[9] == '\0', "should be null terminated");

    PASS();
}

static void test_text_pad(void)
{
    char buffer[32];
    int len;

    TEST("text pad");

    len = ui_text_pad(buffer, sizeof(buffer), "Hi", 10, UI_ALIGN_LEFT);
    ASSERT(len == 10, "should be 10 chars");
    ASSERT(strncmp(buffer, "Hi", 2) == 0, "should start with Hi");

    len = ui_text_pad(buffer, sizeof(buffer), "Hi", 10, UI_ALIGN_RIGHT);
    ASSERT(len == 10, "should be 10 chars");
    ASSERT(strcmp(buffer + 8, "Hi") == 0, "should end with Hi");

    len = ui_text_pad(buffer, sizeof(buffer), "Hi", 10, UI_ALIGN_CENTER);
    ASSERT(len == 10, "should be 10 chars");
    ASSERT(buffer[4] == 'H', "H should be centered");

    PASS();
}

/* ============================================================================
 * Main
 * ============================================================================
 */

int main(void)
{
    printf("========================================\n");
    printf("UI Layout & Text Tests (Phase 2)\n");
    printf("========================================\n\n");

    /* Rectangle operations */
    printf("Rectangle Operations:\n");
    test_rect_new();
    test_rect_inner();
    test_rect_contains();
    test_rect_intersects();
    test_rect_intersection();
    test_rect_edges();
    test_rect_area();

    /* Layout splits */
    printf("\nLayout Splits:\n");
    test_layout_split_fixed();
    test_layout_split_percent();
    test_layout_split_vertical();
    test_layout_split_ratio();

    /* Alignment */
    printf("\nAlignment:\n");
    test_layout_align();
    test_layout_center();

    /* Text width */
    printf("\nText Width:\n");
    test_text_width();
    test_text_bytes_for_width();

    /* Text truncation */
    printf("\nText Truncation:\n");
    test_text_truncate_end();
    test_text_truncate_start();
    test_text_truncate_middle();

    /* Word wrapping */
    printf("\nWord Wrapping:\n");
    test_text_wrap();
    test_text_wrap_height();
    test_line_iter();

    /* String utilities */
    printf("\nString Utilities:\n");
    test_char_is_space();
    test_text_skip_space();
    test_text_copy();
    test_text_pad();

    /* Summary */
    printf("\n========================================\n");
    printf("Results: %d/%d tests passed\n", tests_passed, tests_run);
    printf("========================================\n");

    return tests_passed == tests_run ? 0 : 1;
}
