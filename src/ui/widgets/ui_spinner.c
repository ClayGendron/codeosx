/*
 * ui_spinner.c - Spinner widget for CodeOSX UI library
 *
 * Provides animated spinner for indicating activity
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_spinner.h"
#include "../ui_text.h"
#include "../ui_caps.h"
#include <string.h>

/* Predefined frame sets */
static const char *FRAMES_LINE[] = { "|", "/", "-", "\\", NULL };
static const char *FRAMES_DOTS[] = { ".", "..", "...", "..", NULL };
static const char *FRAMES_BOUNCE[] = { "[=   ]", "[ =  ]", "[  = ]", "[   =]",
                                       "[  = ]", "[ =  ]", NULL };
static const char *FRAMES_ARROW[] = { "<-", "->", NULL };

/* Unicode frames (only used if unicode is supported) */
static const char *FRAMES_BRAILLE[] = {
    "\xe2\xa0\x8b", "\xe2\xa0\x99", "\xe2\xa0\xb9", "\xe2\xa0\xb8",
    "\xe2\xa0\xbc", "\xe2\xa0\xb4", "\xe2\xa0\xa6", "\xe2\xa0\xa7",
    "\xe2\xa0\x87", "\xe2\xa0\x8f", NULL
};

static const char *FRAMES_CLOCK[] = {
    "\xe2\x95\xb2", "\xe2\x95\xb1", "\xe2\x94\x80", "\xe2\x95\xb2",
    "\xe2\x95\xb1", "\xe2\x94\x80", NULL
};

/* ============================================================================
 * Internal Helpers
 * ============================================================================
 */

static void set_frames(ui_spinner_t *spinner, const char **frames)
{
    int i;

    spinner->frame_count = 0;
    for (i = 0; frames[i] != NULL && i < UI_SPINNER_MAX_FRAMES; i++) {
        ui_text_copy(spinner->frames[i], frames[i], UI_SPINNER_MAX_FRAME_LEN);
        spinner->frame_count++;
    }
}

/* ============================================================================
 * Spinner Functions
 * ============================================================================
 */

void ui_spinner_init(ui_spinner_t *spinner, ui_spinner_type_t type)
{
    if (!spinner) return;

    memset(spinner, 0, sizeof(ui_spinner_t));
    spinner->current_frame = 0;
    spinner->label[0] = '\0';
    spinner->label_position = 0;
    spinner->spinner_style = UI_STYLE_DEFAULT;
    spinner->label_style = UI_STYLE_DEFAULT;
    spinner->running = 0;

    switch (type) {
        case UI_SPINNER_LINE:
            set_frames(spinner, FRAMES_LINE);
            break;

        case UI_SPINNER_DOTS:
            set_frames(spinner, FRAMES_DOTS);
            break;

        case UI_SPINNER_BRAILLE:
            if (ui_caps_has_unicode()) {
                set_frames(spinner, FRAMES_BRAILLE);
            } else {
                set_frames(spinner, FRAMES_LINE);
            }
            break;

        case UI_SPINNER_CLOCK:
            if (ui_caps_has_unicode()) {
                set_frames(spinner, FRAMES_CLOCK);
            } else {
                set_frames(spinner, FRAMES_LINE);
            }
            break;

        case UI_SPINNER_BOUNCE:
            set_frames(spinner, FRAMES_BOUNCE);
            break;

        case UI_SPINNER_ARROW:
            set_frames(spinner, FRAMES_ARROW);
            break;

        case UI_SPINNER_CUSTOM:
        default:
            /* No frames set - caller should use ui_spinner_init_custom */
            set_frames(spinner, FRAMES_LINE);
            break;
    }
}

void ui_spinner_init_custom(ui_spinner_t *spinner, const char **frames, int count)
{
    int i;

    if (!spinner) return;

    memset(spinner, 0, sizeof(ui_spinner_t));
    spinner->current_frame = 0;
    spinner->label[0] = '\0';
    spinner->label_position = 0;
    spinner->spinner_style = UI_STYLE_DEFAULT;
    spinner->label_style = UI_STYLE_DEFAULT;
    spinner->running = 0;

    if (frames && count > 0) {
        spinner->frame_count = 0;
        for (i = 0; i < count && i < UI_SPINNER_MAX_FRAMES; i++) {
            if (frames[i]) {
                ui_text_copy(spinner->frames[i], frames[i], UI_SPINNER_MAX_FRAME_LEN);
                spinner->frame_count++;
            }
        }
    } else {
        set_frames(spinner, FRAMES_LINE);
    }
}

void ui_spinner_set_label(ui_spinner_t *spinner, const char *label)
{
    if (!spinner) return;

    if (label) {
        ui_text_copy(spinner->label, label, sizeof(spinner->label));
    } else {
        spinner->label[0] = '\0';
    }
}

void ui_spinner_set_style(ui_spinner_t *spinner, ui_style_t style)
{
    if (spinner) spinner->spinner_style = style;
}

void ui_spinner_set_label_style(ui_spinner_t *spinner, ui_style_t style)
{
    if (spinner) spinner->label_style = style;
}

void ui_spinner_set_label_position(ui_spinner_t *spinner, int before)
{
    if (spinner) spinner->label_position = before ? 1 : 0;
}

void ui_spinner_tick(ui_spinner_t *spinner)
{
    if (!spinner || spinner->frame_count <= 0) return;

    spinner->current_frame = (spinner->current_frame + 1) % spinner->frame_count;
}

void ui_spinner_reset(ui_spinner_t *spinner)
{
    if (spinner) spinner->current_frame = 0;
}

void ui_spinner_start(ui_spinner_t *spinner)
{
    if (spinner) {
        spinner->running = 1;
        spinner->current_frame = 0;
    }
}

void ui_spinner_stop(ui_spinner_t *spinner)
{
    if (spinner) spinner->running = 0;
}

int ui_spinner_is_running(const ui_spinner_t *spinner)
{
    return spinner ? spinner->running : 0;
}

const char* ui_spinner_get_frame(const ui_spinner_t *spinner)
{
    if (!spinner || spinner->frame_count <= 0) return "";
    return spinner->frames[spinner->current_frame];
}

void ui_spinner_render(const ui_spinner_t *spinner, ui_buffer_t *buf, int x, int y)
{
    const char *frame;
    int label_len;

    if (!spinner || !buf) return;

    frame = ui_spinner_get_frame(spinner);
    label_len = ui_text_width(spinner->label);

    if (spinner->label_position == 1 && label_len > 0) {
        /* Label before spinner */
        ui_buffer_draw_str_styled(buf, x, y, spinner->label, spinner->label_style);
        x += label_len + 1;
        ui_buffer_draw_str_styled(buf, x, y, frame, spinner->spinner_style);
    } else {
        /* Spinner before label (default) */
        ui_buffer_draw_str_styled(buf, x, y, frame, spinner->spinner_style);
        if (label_len > 0) {
            x += ui_text_width(frame) + 1;
            ui_buffer_draw_str_styled(buf, x, y, spinner->label, spinner->label_style);
        }
    }
}

void ui_spinner_render_in_rect(const ui_spinner_t *spinner, ui_buffer_t *buf, ui_rect_t area)
{
    if (!spinner || !buf) return;
    if (area.width <= 0 || area.height <= 0) return;

    ui_spinner_render(spinner, buf, area.x, area.y);
}

int ui_spinner_width(const ui_spinner_t *spinner)
{
    int frame_width;
    int label_len;

    if (!spinner) return 0;

    frame_width = ui_text_width(ui_spinner_get_frame(spinner));
    label_len = ui_text_width(spinner->label);

    if (label_len > 0) {
        return frame_width + 1 + label_len;  /* spinner + space + label */
    }
    return frame_width;
}

/* ============================================================================
 * Convenience Functions
 * ============================================================================
 */

ui_spinner_t ui_spinner_labeled(const char *label)
{
    ui_spinner_t spinner;
    ui_spinner_init(&spinner, UI_SPINNER_LINE);
    ui_spinner_set_label(&spinner, label);
    return spinner;
}

ui_spinner_t ui_spinner_with_type(ui_spinner_type_t type, const char *label)
{
    ui_spinner_t spinner;
    ui_spinner_init(&spinner, type);
    ui_spinner_set_label(&spinner, label);
    return spinner;
}
