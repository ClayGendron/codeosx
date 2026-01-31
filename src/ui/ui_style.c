/*
 * ui_style.c - Style management for CodeOSX UI library
 *
 * Provides style presets and ANSI escape code generation
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_style.h"
#include <stdio.h>
#include <string.h>

/* ============================================================================
 * Style Presets
 * ============================================================================
 */

/* Default style - no formatting */
const ui_style_t UI_STYLE_DEFAULT = {
    UI_COLOR_DEFAULT, UI_COLOR_DEFAULT, 0, 0, 0, 0, 0
};

/* Text emphasis */
const ui_style_t UI_STYLE_BOLD = {
    UI_COLOR_DEFAULT, UI_COLOR_DEFAULT, 1, 0, 0, 0, 0
};

const ui_style_t UI_STYLE_DIM = {
    UI_COLOR_DEFAULT, UI_COLOR_DEFAULT, 0, 1, 0, 0, 0
};

const ui_style_t UI_STYLE_UNDERLINE = {
    UI_COLOR_DEFAULT, UI_COLOR_DEFAULT, 0, 0, 1, 0, 0
};

const ui_style_t UI_STYLE_ITALIC = {
    UI_COLOR_DEFAULT, UI_COLOR_DEFAULT, 0, 0, 0, 0, 1
};

/* Semantic colors */
const ui_style_t UI_STYLE_ERROR = {
    UI_COLOR_RED, UI_COLOR_DEFAULT, 0, 0, 0, 0, 0
};

const ui_style_t UI_STYLE_WARNING = {
    UI_COLOR_YELLOW, UI_COLOR_DEFAULT, 0, 0, 0, 0, 0
};

const ui_style_t UI_STYLE_SUCCESS = {
    UI_COLOR_GREEN, UI_COLOR_DEFAULT, 0, 0, 0, 0, 0
};

const ui_style_t UI_STYLE_INFO = {
    UI_COLOR_CYAN, UI_COLOR_DEFAULT, 0, 0, 0, 0, 0
};

/* UI elements */
const ui_style_t UI_STYLE_HIGHLIGHT = {
    UI_COLOR_DEFAULT, UI_COLOR_DEFAULT, 0, 0, 0, 1, 0
};

const ui_style_t UI_STYLE_SELECTED = {
    UI_COLOR_DEFAULT, UI_COLOR_DEFAULT, 1, 0, 0, 1, 0
};

const ui_style_t UI_STYLE_MUTED = {
    UI_COLOR_DEFAULT, UI_COLOR_DEFAULT, 0, 1, 0, 0, 0
};

const ui_style_t UI_STYLE_BORDER = {
    UI_COLOR_DEFAULT, UI_COLOR_DEFAULT, 0, 1, 0, 0, 0
};

/* ============================================================================
 * Border Sets
 * ============================================================================
 */

/* ASCII border set: +--+ |  | +--+ */
static const ui_border_set_t BORDER_ASCII = {
    "+", "+", "+", "+", "-", "|"
};

/* Plain unicode box drawing */
static const ui_border_set_t BORDER_PLAIN = {
    "\xe2\x94\x8c", /* U+250C: Box Drawings Light Down and Right */
    "\xe2\x94\x90", /* U+2510: Box Drawings Light Down and Left */
    "\xe2\x94\x94", /* U+2514: Box Drawings Light Up and Right */
    "\xe2\x94\x98", /* U+2518: Box Drawings Light Up and Left */
    "\xe2\x94\x80", /* U+2500: Box Drawings Light Horizontal */
    "\xe2\x94\x82"  /* U+2502: Box Drawings Light Vertical */
};

/* Rounded corners */
static const ui_border_set_t BORDER_ROUNDED = {
    "\xe2\x95\xad", /* U+256D: Box Drawings Light Arc Down and Right */
    "\xe2\x95\xae", /* U+256E: Box Drawings Light Arc Down and Left */
    "\xe2\x95\xb0", /* U+2570: Box Drawings Light Arc Up and Right */
    "\xe2\x95\xaf", /* U+256F: Box Drawings Light Arc Up and Left */
    "\xe2\x94\x80", /* U+2500: Box Drawings Light Horizontal */
    "\xe2\x94\x82"  /* U+2502: Box Drawings Light Vertical */
};

/* Double line border */
static const ui_border_set_t BORDER_DOUBLE = {
    "\xe2\x95\x94", /* U+2554: Box Drawings Double Down and Right */
    "\xe2\x95\x97", /* U+2557: Box Drawings Double Down and Left */
    "\xe2\x95\x9a", /* U+255A: Box Drawings Double Up and Right */
    "\xe2\x95\x9d", /* U+255D: Box Drawings Double Up and Left */
    "\xe2\x95\x90", /* U+2550: Box Drawings Double Horizontal */
    "\xe2\x95\x91"  /* U+2551: Box Drawings Double Vertical */
};

/* Thick border */
static const ui_border_set_t BORDER_THICK = {
    "\xe2\x94\x8f", /* U+250F: Box Drawings Heavy Down and Right */
    "\xe2\x94\x93", /* U+2513: Box Drawings Heavy Down and Left */
    "\xe2\x94\x97", /* U+2517: Box Drawings Heavy Up and Right */
    "\xe2\x94\x9b", /* U+251B: Box Drawings Heavy Up and Left */
    "\xe2\x94\x81", /* U+2501: Box Drawings Heavy Horizontal */
    "\xe2\x94\x83"  /* U+2503: Box Drawings Heavy Vertical */
};

/* ============================================================================
 * Style Functions
 * ============================================================================
 */

void ui_style_init(ui_style_t *style)
{
    if (style) {
        style->fg = UI_COLOR_DEFAULT;
        style->bg = UI_COLOR_DEFAULT;
        style->bold = 0;
        style->dim = 0;
        style->underline = 0;
        style->reverse = 0;
        style->italic = 0;
    }
}

ui_style_t ui_style_fg(int color)
{
    ui_style_t style;
    ui_style_init(&style);
    style.fg = color;
    return style;
}

ui_style_t ui_style_bg(int color)
{
    ui_style_t style;
    ui_style_init(&style);
    style.bg = color;
    return style;
}

ui_style_t ui_style_colors(int fg, int bg)
{
    ui_style_t style;
    ui_style_init(&style);
    style.fg = fg;
    style.bg = bg;
    return style;
}

ui_style_t ui_style_merge(ui_style_t base, ui_style_t overlay)
{
    ui_style_t result = base;

    /* Overlay non-default values */
    if (overlay.fg != UI_COLOR_DEFAULT) {
        result.fg = overlay.fg;
    }
    if (overlay.bg != UI_COLOR_DEFAULT) {
        result.bg = overlay.bg;
    }
    if (overlay.bold) {
        result.bold = 1;
    }
    if (overlay.dim) {
        result.dim = 1;
    }
    if (overlay.underline) {
        result.underline = 1;
    }
    if (overlay.reverse) {
        result.reverse = 1;
    }
    if (overlay.italic) {
        result.italic = 1;
    }

    return result;
}

ui_style_t ui_style_add_bold(ui_style_t style)
{
    style.bold = 1;
    return style;
}

ui_style_t ui_style_add_underline(ui_style_t style)
{
    style.underline = 1;
    return style;
}

ui_style_t ui_style_add_reverse(ui_style_t style)
{
    style.reverse = 1;
    return style;
}

int ui_style_equals(const ui_style_t *a, const ui_style_t *b)
{
    if (!a || !b) return 0;
    return a->fg == b->fg &&
           a->bg == b->bg &&
           a->bold == b->bold &&
           a->dim == b->dim &&
           a->underline == b->underline &&
           a->reverse == b->reverse &&
           a->italic == b->italic;
}

/* ============================================================================
 * ANSI Code Generation
 * ============================================================================
 */

int ui_style_to_ansi(const ui_style_t *style, char *buffer, int buffer_size)
{
    char *p = buffer;
    int remaining = buffer_size;
    int first = 1;
    int n;

    if (!style || !buffer || buffer_size < 8) {
        if (buffer && buffer_size > 0) buffer[0] = '\0';
        return 0;
    }

    /* Start escape sequence */
    n = snprintf(p, remaining, "\033[");
    p += n;
    remaining -= n;

    /* Attributes */
    if (style->bold) {
        n = snprintf(p, remaining, "%s1", first ? "" : ";");
        p += n;
        remaining -= n;
        first = 0;
    }
    if (style->dim) {
        n = snprintf(p, remaining, "%s2", first ? "" : ";");
        p += n;
        remaining -= n;
        first = 0;
    }
    if (style->italic) {
        n = snprintf(p, remaining, "%s3", first ? "" : ";");
        p += n;
        remaining -= n;
        first = 0;
    }
    if (style->underline) {
        n = snprintf(p, remaining, "%s4", first ? "" : ";");
        p += n;
        remaining -= n;
        first = 0;
    }
    if (style->reverse) {
        n = snprintf(p, remaining, "%s7", first ? "" : ";");
        p += n;
        remaining -= n;
        first = 0;
    }

    /* Foreground color */
    if (style->fg >= 0 && style->fg <= 7) {
        n = snprintf(p, remaining, "%s%d", first ? "" : ";", 30 + style->fg);
        p += n;
        remaining -= n;
        first = 0;
    } else if (style->fg >= 8 && style->fg <= 15) {
        n = snprintf(p, remaining, "%s%d", first ? "" : ";", 90 + (style->fg - 8));
        p += n;
        remaining -= n;
        first = 0;
    }

    /* Background color */
    if (style->bg >= 0 && style->bg <= 7) {
        n = snprintf(p, remaining, "%s%d", first ? "" : ";", 40 + style->bg);
        p += n;
        remaining -= n;
        first = 0;
    } else if (style->bg >= 8 && style->bg <= 15) {
        n = snprintf(p, remaining, "%s%d", first ? "" : ";", 100 + (style->bg - 8));
        p += n;
        remaining -= n;
        first = 0;
    }

    /* If no attributes set, reset */
    if (first) {
        n = snprintf(p, remaining, "0");
        p += n;
        remaining -= n;
    }

    /* End sequence */
    n = snprintf(p, remaining, "m");
    p += n;

    return (int)(p - buffer);
}

int ui_style_transition(const ui_style_t *from, const ui_style_t *to,
                        char *buffer, int buffer_size)
{
    /* For simplicity, just reset and apply new style if different */
    /* A more sophisticated implementation would only change what differs */

    if (!to || !buffer || buffer_size < 8) {
        if (buffer && buffer_size > 0) buffer[0] = '\0';
        return 0;
    }

    /* If styles are equal, no transition needed */
    if (from && ui_style_equals(from, to)) {
        buffer[0] = '\0';
        return 0;
    }

    /* Check if we need to reset first (going from styled to less styled) */
    if (from && (
        (from->bold && !to->bold) ||
        (from->dim && !to->dim) ||
        (from->underline && !to->underline) ||
        (from->reverse && !to->reverse) ||
        (from->italic && !to->italic) ||
        (from->fg != UI_COLOR_DEFAULT && to->fg == UI_COLOR_DEFAULT) ||
        (from->bg != UI_COLOR_DEFAULT && to->bg == UI_COLOR_DEFAULT)
    )) {
        /* Need to reset first, then apply new style */
        int n = snprintf(buffer, buffer_size, "\033[0m");
        return n + ui_style_to_ansi(to, buffer + n, buffer_size - n);
    }

    /* Can just apply new style */
    return ui_style_to_ansi(to, buffer, buffer_size);
}

int ui_style_reset_ansi(char *buffer, int buffer_size)
{
    if (!buffer || buffer_size < 5) {
        if (buffer && buffer_size > 0) buffer[0] = '\0';
        return 0;
    }
    return snprintf(buffer, buffer_size, "\033[0m");
}

void ui_style_apply_to_cell(ui_cell_t *cell, const ui_style_t *style)
{
    if (!cell || !style) return;

    cell->bold = style->bold;
    cell->dim = style->dim;
    cell->underline = style->underline;
    cell->reverse = style->reverse;
    cell->fg_color = style->fg;
    cell->bg_color = style->bg;
}

ui_style_t ui_style_from_cell(const ui_cell_t *cell)
{
    ui_style_t style;
    ui_style_init(&style);

    if (cell) {
        style.bold = cell->bold;
        style.dim = cell->dim;
        style.underline = cell->underline;
        style.reverse = cell->reverse;
        style.fg = cell->fg_color;
        style.bg = cell->bg_color;
    }

    return style;
}

/* ============================================================================
 * Border Set Functions
 * ============================================================================
 */

const ui_border_set_t* ui_get_border_set(ui_border_type_t type)
{
    switch (type) {
        case UI_BORDER_ASCII:   return &BORDER_ASCII;
        case UI_BORDER_PLAIN:   return &BORDER_PLAIN;
        case UI_BORDER_ROUNDED: return &BORDER_ROUNDED;
        case UI_BORDER_DOUBLE:  return &BORDER_DOUBLE;
        case UI_BORDER_THICK:   return &BORDER_THICK;
        case UI_BORDER_NONE:
        default:                return NULL;
    }
}

const ui_border_set_t* ui_get_border_set_safe(ui_border_type_t type, int unicode_supported)
{
    if (!unicode_supported) {
        /* Fall back to ASCII for all non-ASCII border types */
        if (type != UI_BORDER_NONE && type != UI_BORDER_ASCII) {
            return &BORDER_ASCII;
        }
    }
    return ui_get_border_set(type);
}
