/*
 * ui_layout.c - Layout utilities for CodeOSX UI library
 *
 * Provides rectangle operations and constraint-based layout splits
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_layout.h"

/* ============================================================================
 * Rectangle Operations
 * ============================================================================
 */

ui_rect_t ui_rect_new(int x, int y, int width, int height)
{
    ui_rect_t rect;
    rect.x = x;
    rect.y = y;
    rect.width = width;
    rect.height = height;
    return rect;
}

ui_rect_t ui_rect_inner(ui_rect_t rect, int margin)
{
    return ui_rect_inner_margins(rect, margin, margin, margin, margin);
}

ui_rect_t ui_rect_inner_margins(ui_rect_t rect, int top, int right, int bottom, int left)
{
    ui_rect_t result;

    result.x = rect.x + left;
    result.y = rect.y + top;
    result.width = rect.width - left - right;
    result.height = rect.height - top - bottom;

    /* Ensure non-negative dimensions */
    if (result.width < 0) result.width = 0;
    if (result.height < 0) result.height = 0;

    return result;
}

int ui_rect_contains(ui_rect_t rect, int x, int y)
{
    return x >= rect.x && x < rect.x + rect.width &&
           y >= rect.y && y < rect.y + rect.height;
}

int ui_rect_intersects(ui_rect_t a, ui_rect_t b)
{
    return !(a.x >= b.x + b.width ||
             b.x >= a.x + a.width ||
             a.y >= b.y + b.height ||
             b.y >= a.y + a.height);
}

ui_rect_t ui_rect_intersection(ui_rect_t a, ui_rect_t b)
{
    ui_rect_t result;
    int x1, y1, x2, y2;

    /* Calculate intersection bounds */
    x1 = a.x > b.x ? a.x : b.x;
    y1 = a.y > b.y ? a.y : b.y;
    x2 = (a.x + a.width) < (b.x + b.width) ? (a.x + a.width) : (b.x + b.width);
    y2 = (a.y + a.height) < (b.y + b.height) ? (a.y + a.height) : (b.y + b.height);

    result.x = x1;
    result.y = y1;
    result.width = x2 - x1;
    result.height = y2 - y1;

    /* Handle no intersection */
    if (result.width < 0) result.width = 0;
    if (result.height < 0) result.height = 0;

    return result;
}

ui_rect_t ui_rect_union(ui_rect_t a, ui_rect_t b)
{
    ui_rect_t result;
    int x1, y1, x2, y2;

    /* Calculate union bounds */
    x1 = a.x < b.x ? a.x : b.x;
    y1 = a.y < b.y ? a.y : b.y;
    x2 = (a.x + a.width) > (b.x + b.width) ? (a.x + a.width) : (b.x + b.width);
    y2 = (a.y + a.height) > (b.y + b.height) ? (a.y + a.height) : (b.y + b.height);

    result.x = x1;
    result.y = y1;
    result.width = x2 - x1;
    result.height = y2 - y1;

    return result;
}

int ui_rect_area(ui_rect_t rect)
{
    if (rect.width <= 0 || rect.height <= 0) return 0;
    return rect.width * rect.height;
}

int ui_rect_is_empty(ui_rect_t rect)
{
    return rect.width <= 0 || rect.height <= 0;
}

int ui_rect_left(ui_rect_t rect)
{
    return rect.x;
}

int ui_rect_right(ui_rect_t rect)
{
    return rect.x + rect.width;
}

int ui_rect_top(ui_rect_t rect)
{
    return rect.y;
}

int ui_rect_bottom(ui_rect_t rect)
{
    return rect.y + rect.height;
}

int ui_rect_center_x(ui_rect_t rect)
{
    return rect.x + rect.width / 2;
}

int ui_rect_center_y(ui_rect_t rect)
{
    return rect.y + rect.height / 2;
}

/* ============================================================================
 * Layout Splitting
 * ============================================================================
 */

/*
 * Calculate sizes for constraints
 * Internal helper function
 */
static void calculate_sizes(int total, const ui_constraint_t *constraints,
                           int num_constraints, int *sizes)
{
    int i;
    int fixed_total = 0;
    int percent_total = 0;
    int remaining;
    int ratio_count = 0;
    int ratio_total = 0;

    /* First pass: calculate fixed and percentage allocations */
    for (i = 0; i < num_constraints; i++) {
        switch (constraints[i].type) {
            case UI_CONSTRAINT_FIXED:
                sizes[i] = constraints[i].value;
                fixed_total += sizes[i];
                break;

            case UI_CONSTRAINT_PERCENT:
                sizes[i] = (total * constraints[i].value) / 100;
                percent_total += sizes[i];
                break;

            case UI_CONSTRAINT_MIN:
                /* Will be adjusted later */
                sizes[i] = constraints[i].value;
                ratio_count++;
                break;

            case UI_CONSTRAINT_MAX:
                /* Will be adjusted later */
                sizes[i] = constraints[i].value;
                ratio_count++;
                break;

            case UI_CONSTRAINT_RATIO:
                /* Will be filled with remaining space */
                sizes[i] = 0;
                ratio_count++;
                ratio_total += constraints[i].value;
                break;
        }
    }

    /* Calculate remaining space after fixed and percentage */
    remaining = total - fixed_total - percent_total;
    if (remaining < 0) remaining = 0;

    /* Distribute remaining space to ratio constraints */
    if (ratio_count > 0 && ratio_total > 0) {
        for (i = 0; i < num_constraints; i++) {
            if (constraints[i].type == UI_CONSTRAINT_RATIO) {
                sizes[i] = (remaining * constraints[i].value) / ratio_total;
            }
        }
    } else if (ratio_count > 0) {
        /* Equal distribution if no ratios specified */
        int per_item = remaining / ratio_count;
        for (i = 0; i < num_constraints; i++) {
            if (constraints[i].type == UI_CONSTRAINT_MIN ||
                constraints[i].type == UI_CONSTRAINT_MAX ||
                constraints[i].type == UI_CONSTRAINT_RATIO) {
                sizes[i] = per_item;
            }
        }
    }

    /* Apply min/max constraints */
    for (i = 0; i < num_constraints; i++) {
        if (constraints[i].type == UI_CONSTRAINT_MIN) {
            if (sizes[i] < constraints[i].value) {
                sizes[i] = constraints[i].value;
            }
        } else if (constraints[i].type == UI_CONSTRAINT_MAX) {
            if (sizes[i] > constraints[i].value) {
                sizes[i] = constraints[i].value;
            }
        }
    }
}

int ui_layout_split_horizontal(ui_rect_t area,
                               const ui_constraint_t *constraints,
                               int num_constraints,
                               ui_layout_result_t *result)
{
    int sizes[UI_LAYOUT_MAX_CONSTRAINTS];
    int i;
    int x;

    if (!result || !constraints || num_constraints <= 0) {
        if (result) result->count = 0;
        return 0;
    }

    if (num_constraints > UI_LAYOUT_MAX_CONSTRAINTS) {
        num_constraints = UI_LAYOUT_MAX_CONSTRAINTS;
    }

    /* Calculate sizes */
    calculate_sizes(area.width, constraints, num_constraints, sizes);

    /* Create rectangles */
    x = area.x;
    for (i = 0; i < num_constraints; i++) {
        result->rects[i].x = x;
        result->rects[i].y = area.y;
        result->rects[i].width = sizes[i];
        result->rects[i].height = area.height;
        x += sizes[i];
    }

    result->count = num_constraints;
    return num_constraints;
}

int ui_layout_split_vertical(ui_rect_t area,
                             const ui_constraint_t *constraints,
                             int num_constraints,
                             ui_layout_result_t *result)
{
    int sizes[UI_LAYOUT_MAX_CONSTRAINTS];
    int i;
    int y;

    if (!result || !constraints || num_constraints <= 0) {
        if (result) result->count = 0;
        return 0;
    }

    if (num_constraints > UI_LAYOUT_MAX_CONSTRAINTS) {
        num_constraints = UI_LAYOUT_MAX_CONSTRAINTS;
    }

    /* Calculate sizes */
    calculate_sizes(area.height, constraints, num_constraints, sizes);

    /* Create rectangles */
    y = area.y;
    for (i = 0; i < num_constraints; i++) {
        result->rects[i].x = area.x;
        result->rects[i].y = y;
        result->rects[i].width = area.width;
        result->rects[i].height = sizes[i];
        y += sizes[i];
    }

    result->count = num_constraints;
    return num_constraints;
}

int ui_layout_split(ui_rect_t area,
                    ui_direction_t direction,
                    const ui_constraint_t *constraints,
                    int num_constraints,
                    ui_layout_result_t *result)
{
    if (direction == UI_DIRECTION_HORIZONTAL) {
        return ui_layout_split_horizontal(area, constraints, num_constraints, result);
    } else {
        return ui_layout_split_vertical(area, constraints, num_constraints, result);
    }
}

/* ============================================================================
 * Alignment Helpers
 * ============================================================================
 */

int ui_layout_align_horizontal(ui_rect_t outer, int inner_width, ui_align_t align)
{
    switch (align) {
        case UI_ALIGN_LEFT:
            return outer.x;
        case UI_ALIGN_CENTER:
            return outer.x + (outer.width - inner_width) / 2;
        case UI_ALIGN_RIGHT:
            return outer.x + outer.width - inner_width;
        default:
            return outer.x;
    }
}

int ui_layout_align_vertical(ui_rect_t outer, int inner_height, ui_valign_t align)
{
    switch (align) {
        case UI_VALIGN_TOP:
            return outer.y;
        case UI_VALIGN_MIDDLE:
            return outer.y + (outer.height - inner_height) / 2;
        case UI_VALIGN_BOTTOM:
            return outer.y + outer.height - inner_height;
        default:
            return outer.y;
    }
}

ui_rect_t ui_layout_center(ui_rect_t outer, int inner_width, int inner_height)
{
    ui_rect_t result;
    result.x = outer.x + (outer.width - inner_width) / 2;
    result.y = outer.y + (outer.height - inner_height) / 2;
    result.width = inner_width;
    result.height = inner_height;
    return result;
}

ui_rect_t ui_layout_center_size(ui_rect_t parent, int width, int height)
{
    return ui_layout_center(parent, width, height);
}
