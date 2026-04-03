/*
 * test_cli_render.c - Test CLI rendering with ui_terminal framework
 *
 * Investigates logo preservation issue after initial animation
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ui/ui.h"
#include "ui/ui_logo.h"
#include "terminal.h"

/* Prompt border character */
#define PROMPT_BORDER_CHAR '-'

/* Render state for CLI prompt area */
typedef struct {
    char current_input[256];
    int input_pos;
    int input_len;
} test_prompt_state_t;

/* Render callback for prompt area */
static void render_prompt(ui_frame_t *frame, void *context)
{
    test_prompt_state_t *state;
    ui_rect_t area;
    ui_buffer_t *buf;
    ui_style_t dim_style;
    int i;

    state = (test_prompt_state_t *)context;
    area = ui_frame_area(frame);
    buf = ui_frame_buffer(frame);

    /* Dim style for borders */
    ui_style_init(&dim_style);
    dim_style.dim = 1;

    /* Top border */
    for (i = 0; i < area.width; i++) {
        ui_buffer_set_cell_styled(buf, area.x + i, area.y, PROMPT_BORDER_CHAR, dim_style);
    }

    /* Prompt line */
    ui_buffer_draw_str(buf, area.x, area.y + 1, "> ");
    if (state->input_len > 0) {
        ui_buffer_draw_str(buf, area.x + 2, area.y + 1, state->current_input);
    }

    /* Bottom border */
    for (i = 0; i < area.width; i++) {
        ui_buffer_set_cell_styled(buf, area.x + i, area.y + 2, PROMPT_BORDER_CHAR, dim_style);
    }

    /* Position cursor */
    ui_frame_set_cursor(frame, area.x + 2 + state->input_pos, area.y + 1);
}

int main(void)
{
    ui_terminal_t term;
    test_prompt_state_t prompt_state;
    int width, height;

    printf("=== Test: CLI Rendering with Logo ===\n\n");

    /* Step 1: Show logo animation (simulated - just print static) */
    printf("Step 1: Rendering logo...\n");
    ui_logo_render_static();
    printf("\n[Logo rendered above]\n\n");

    /* Step 2: Get terminal dimensions */
    ui_caps_update_size();
    width = ui_caps_width();
    height = ui_caps_height();
    printf("Step 2: Terminal size: %d x %d\n\n", width, height);

    /* Step 3: Initialize ui_terminal with INLINE viewport */
    printf("Step 3: Initializing ui_terminal with UI_VIEWPORT_INLINE...\n");
    if (ui_terminal_init(&term, UI_VIEWPORT_INLINE) != 0) {
        fprintf(stderr, "Failed to init terminal\n");
        return 1;
    }
    ui_terminal_set_inline_height(&term, 3);

    printf("  term.viewport_area: x=%d y=%d w=%d h=%d\n",
           term.viewport_area.x, term.viewport_area.y,
           term.viewport_area.width, term.viewport_area.height);
    printf("  term.buffer dimensions: %d x %d\n",
           term.buffer.width, term.buffer.height);
    printf("\n");

    /* Step 4: Draw prompt using ui_terminal_draw */
    printf("Step 4: Calling ui_terminal_draw()...\n");
    memset(&prompt_state, 0, sizeof(prompt_state));
    strcpy(prompt_state.current_input, "test input");
    prompt_state.input_len = 10;
    prompt_state.input_pos = 10;

    ui_terminal_draw(&term, render_prompt, &prompt_state);

    printf("\n[Prompt should be at bottom, logo should be above]\n");
    printf("\nPress Enter to continue...\n");
    getchar();

    /* Step 5: Draw again to see what happens */
    printf("\nStep 5: Drawing again...\n");
    ui_terminal_draw(&term, render_prompt, &prompt_state);

    printf("\nPress Enter to exit...\n");
    getchar();

    /* Cleanup */
    ui_terminal_cleanup(&term);

    printf("\n=== Test Complete ===\n");
    return 0;
}
