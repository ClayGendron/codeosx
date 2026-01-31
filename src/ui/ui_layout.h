/*
 * ui_layout.h - Layout utilities for CodeOSX UI library
 *
 * Provides rectangle operations and constraint-based layout splits
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_LAYOUT_H
#define UI_LAYOUT_H

#include "ui_types.h"

/* Maximum constraints in a split */
#define UI_LAYOUT_MAX_CONSTRAINTS 16

/* ============================================================================
 * Rectangle Operations
 * ============================================================================
 */

/*
 * Create a rectangle
 */
ui_rect_t ui_rect_new(int x, int y, int width, int height);

/*
 * Get the inner rectangle (with margin on all sides)
 */
ui_rect_t ui_rect_inner(ui_rect_t rect, int margin);

/*
 * Get inner rectangle with different margins per side
 */
ui_rect_t ui_rect_inner_margins(ui_rect_t rect, int top, int right, int bottom, int left);

/*
 * Check if a point is inside a rectangle
 */
int ui_rect_contains(ui_rect_t rect, int x, int y);

/*
 * Check if two rectangles intersect
 */
int ui_rect_intersects(ui_rect_t a, ui_rect_t b);

/*
 * Get the intersection of two rectangles
 * Returns a rectangle with width/height of 0 if no intersection
 */
ui_rect_t ui_rect_intersection(ui_rect_t a, ui_rect_t b);

/*
 * Get the union (bounding box) of two rectangles
 */
ui_rect_t ui_rect_union(ui_rect_t a, ui_rect_t b);

/*
 * Calculate area of rectangle
 */
int ui_rect_area(ui_rect_t rect);

/*
 * Check if rectangle is empty (zero or negative dimensions)
 */
int ui_rect_is_empty(ui_rect_t rect);

/*
 * Get left edge x coordinate
 */
int ui_rect_left(ui_rect_t rect);

/*
 * Get right edge x coordinate
 */
int ui_rect_right(ui_rect_t rect);

/*
 * Get top edge y coordinate
 */
int ui_rect_top(ui_rect_t rect);

/*
 * Get bottom edge y coordinate
 */
int ui_rect_bottom(ui_rect_t rect);

/*
 * Get center x coordinate
 */
int ui_rect_center_x(ui_rect_t rect);

/*
 * Get center y coordinate
 */
int ui_rect_center_y(ui_rect_t rect);

/* ============================================================================
 * Layout Splitting
 * ============================================================================
 */

/*
 * Layout split result
 */
typedef struct {
    ui_rect_t rects[UI_LAYOUT_MAX_CONSTRAINTS];
    int count;
} ui_layout_result_t;

/*
 * Split a rectangle horizontally according to constraints
 * Fills result with split rectangles
 * Returns number of rectangles created
 */
int ui_layout_split_horizontal(ui_rect_t area,
                               const ui_constraint_t *constraints,
                               int num_constraints,
                               ui_layout_result_t *result);

/*
 * Split a rectangle vertically according to constraints
 * Fills result with split rectangles
 * Returns number of rectangles created
 */
int ui_layout_split_vertical(ui_rect_t area,
                             const ui_constraint_t *constraints,
                             int num_constraints,
                             ui_layout_result_t *result);

/*
 * Generic split function using direction enum
 */
int ui_layout_split(ui_rect_t area,
                    ui_direction_t direction,
                    const ui_constraint_t *constraints,
                    int num_constraints,
                    ui_layout_result_t *result);

/* ============================================================================
 * Alignment Helpers
 * ============================================================================
 */

/*
 * Align a smaller rectangle within a larger one horizontally
 */
int ui_layout_align_horizontal(ui_rect_t outer, int inner_width, ui_align_t align);

/*
 * Align a smaller rectangle within a larger one vertically
 */
int ui_layout_align_vertical(ui_rect_t outer, int inner_height, ui_valign_t align);

/*
 * Center a rectangle within another rectangle
 */
ui_rect_t ui_layout_center(ui_rect_t outer, int inner_width, int inner_height);

/*
 * Create a centered rectangle of given size within parent
 */
ui_rect_t ui_layout_center_size(ui_rect_t parent, int width, int height);

#endif /* UI_LAYOUT_H */
