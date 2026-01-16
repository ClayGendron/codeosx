/* Visual Testing - ANSI Parser Implementation
 * Parses ANSI escape sequences and builds 2D terminal grid
 * GNU C89 compatible
 */

#include "vt_ansi_parser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Current SGR (Select Graphic Rendition) state */
typedef struct {
    int bold;
    int dim;
    int underline;
    int reverse;
    int fg_color;
    int bg_color;
} vt_sgr_state_t;

/* Initialize screen state */
void vt_screen_init(vt_screen_state_t *state, int width, int height) {
    int i, j;

    memset(state, 0, sizeof(vt_screen_state_t));
    state->width = width;
    state->height = height;
    state->visible_cursor = 1;

    /* Initialize all cells to space with default attributes */
    for (i = 0; i < VT_MAX_LINES; i++) {
        for (j = 0; j < VT_MAX_COLS; j++) {
            state->cells[i][j].ch = ' ';
            state->cells[i][j].fg_color = -1;
            state->cells[i][j].bg_color = -1;
        }
    }
}

/* Reset SGR state to defaults */
static void reset_sgr(vt_sgr_state_t *sgr) {
    sgr->bold = 0;
    sgr->dim = 0;
    sgr->underline = 0;
    sgr->reverse = 0;
    sgr->fg_color = -1;
    sgr->bg_color = -1;
}

/* Parse SGR (Select Graphic Rendition) parameters */
static void parse_sgr(const char *params, vt_sgr_state_t *sgr) {
    char buffer[16];
    int param;
    const char *p;
    char *end;

    p = params;

    /* Handle empty or "0" - reset */
    if (*p == '\0' || (*p == '0' && *(p+1) == '\0')) {
        reset_sgr(sgr);
        return;
    }

    /* Parse semicolon-separated parameters */
    while (*p) {
        /* Skip spaces */
        while (*p == ' ') p++;

        /* Extract number */
        end = buffer;
        while (*p && *p != ';' && end - buffer < 15) {
            *end++ = *p++;
        }
        *end = '\0';

        if (buffer[0] == '\0') break;

        param = atoi(buffer);

        /* Apply SGR parameter */
        switch (param) {
            case 0: reset_sgr(sgr); break;
            case 1: sgr->bold = 1; break;
            case 2: sgr->dim = 1; break;
            case 4: sgr->underline = 1; break;
            case 7: sgr->reverse = 1; break;
            case 22: sgr->bold = 0; sgr->dim = 0; break;
            case 24: sgr->underline = 0; break;
            case 27: sgr->reverse = 0; break;

            /* Foreground colors (30-37, 90-97) */
            case 30: case 31: case 32: case 33:
            case 34: case 35: case 36: case 37:
                sgr->fg_color = param - 30;
                break;
            case 90: case 91: case 92: case 93:
            case 94: case 95: case 96: case 97:
                sgr->fg_color = param - 90 + 8;
                break;
            case 39: sgr->fg_color = -1; break;

            /* Background colors (40-47, 100-107) */
            case 40: case 41: case 42: case 43:
            case 44: case 45: case 46: case 47:
                sgr->bg_color = param - 40;
                break;
            case 100: case 101: case 102: case 103:
            case 104: case 105: case 106: case 107:
                sgr->bg_color = param - 100 + 8;
                break;
            case 49: sgr->bg_color = -1; break;
        }

        /* Skip semicolon */
        if (*p == ';') p++;
    }
}

/* Write character at current cursor position */
static void write_char(vt_screen_state_t *state, char ch, const vt_sgr_state_t *sgr) {
    if (state->cursor_row >= VT_MAX_LINES || state->cursor_col >= VT_MAX_COLS) {
        return;
    }

    state->cells[state->cursor_row][state->cursor_col].ch = ch;
    state->cells[state->cursor_row][state->cursor_col].bold = sgr->bold;
    state->cells[state->cursor_row][state->cursor_col].dim = sgr->dim;
    state->cells[state->cursor_row][state->cursor_col].underline = sgr->underline;
    state->cells[state->cursor_row][state->cursor_col].reverse = sgr->reverse;
    state->cells[state->cursor_row][state->cursor_col].fg_color = sgr->fg_color;
    state->cells[state->cursor_row][state->cursor_col].bg_color = sgr->bg_color;

    /* Advance cursor */
    state->cursor_col++;
    if (state->cursor_col >= state->width) {
        state->cursor_col = 0;
        state->cursor_row++;
    }

    /* Update num_lines */
    if (state->cursor_row >= state->num_lines) {
        state->num_lines = state->cursor_row + 1;
    }
}

/* Parse ANSI text into screen state */
int vt_parse_ansi(const char *input,
                  vt_screen_state_t *state,
                  const vt_parse_options_t *options) {
    const char *p;
    vt_sgr_state_t sgr;
    char params[64];
    char *param_ptr;
    int param_val;

    reset_sgr(&sgr);
    p = input;

    while (*p) {
        /* Handle escape sequences */
        if (*p == '\033') {
            p++;
            if (*p == '[') {
                /* CSI sequence */
                p++;

                /* Extract parameters */
                param_ptr = params;
                while (*p && *p != 'm' && *p != 'A' && *p != 'B' &&
                       *p != 'C' && *p != 'D' && *p != 'H' && *p != 'J' &&
                       *p != 'K' && param_ptr - params < 63) {
                    *param_ptr++ = *p++;
                }
                *param_ptr = '\0';

                if (*p == 'm') {
                    /* SGR - Set Graphics Rendition */
                    parse_sgr(params, &sgr);
                    p++;
                }
                else if (*p == 'A') {
                    /* Cursor Up */
                    param_val = params[0] ? atoi(params) : 1;
                    state->cursor_row -= param_val;
                    if (state->cursor_row < 0) state->cursor_row = 0;
                    p++;
                }
                else if (*p == 'B') {
                    /* Cursor Down */
                    param_val = params[0] ? atoi(params) : 1;
                    state->cursor_row += param_val;
                    p++;
                }
                else if (*p == 'C') {
                    /* Cursor Forward */
                    param_val = params[0] ? atoi(params) : 1;
                    state->cursor_col += param_val;
                    p++;
                }
                else if (*p == 'D') {
                    /* Cursor Back */
                    param_val = params[0] ? atoi(params) : 1;
                    state->cursor_col -= param_val;
                    if (state->cursor_col < 0) state->cursor_col = 0;
                    p++;
                }
                else if (*p == 'H') {
                    /* Cursor Position */
                    /* Format: row;col or just row */
                    char *semicolon = strchr(params, ';');
                    int row = 1, col = 1;
                    if (semicolon) {
                        *semicolon = '\0';
                        row = params[0] ? atoi(params) : 1;
                        col = atoi(semicolon + 1);
                    } else {
                        row = params[0] ? atoi(params) : 1;
                    }
                    state->cursor_row = row - 1;
                    state->cursor_col = col - 1;
                    if (state->cursor_row < 0) state->cursor_row = 0;
                    if (state->cursor_col < 0) state->cursor_col = 0;
                    p++;
                }
                else if (*p == 'J') {
                    /* Erase Display */
                    /* For simplicity, we ignore this */
                    p++;
                }
                else if (*p == 'K') {
                    /* Erase Line */
                    /* For simplicity, we ignore this */
                    p++;
                }
            }
            else {
                /* Other escape sequences - ignore */
                while (*p && !isalpha(*p)) p++;
                if (*p) p++;
            }
        }
        /* Handle newline */
        else if (*p == '\n') {
            state->cursor_row++;
            state->cursor_col = 0;
            if (state->cursor_row >= state->num_lines) {
                state->num_lines = state->cursor_row + 1;
            }
            p++;
        }
        /* Handle carriage return */
        else if (*p == '\r') {
            state->cursor_col = 0;
            p++;
        }
        /* Handle tab */
        else if (*p == '\t') {
            /* Move to next 8-column boundary */
            state->cursor_col = ((state->cursor_col / 8) + 1) * 8;
            if (state->cursor_col >= state->width) {
                state->cursor_col = 0;
                state->cursor_row++;
            }
            p++;
        }
        /* Handle backspace */
        else if (*p == '\b') {
            if (state->cursor_col > 0) {
                state->cursor_col--;
            }
            p++;
        }
        /* Normal character */
        else {
            write_char(state, *p, &sgr);
            p++;
        }
    }

    return 0;
}

/* Extract plain text without ANSI codes */
int vt_extract_text(const char *input, char *output, size_t output_size) {
    const char *p;
    char *out;
    size_t remaining;

    p = input;
    out = output;
    remaining = output_size - 1;

    while (*p && remaining > 0) {
        /* Skip escape sequences */
        if (*p == '\033') {
            p++;
            if (*p == '[') {
                /* CSI sequence - skip until letter */
                p++;
                while (*p && !isalpha(*p)) p++;
                if (*p) p++;
            }
            else {
                /* Other escape - skip until letter */
                while (*p && !isalpha(*p)) p++;
                if (*p) p++;
            }
        }
        /* Copy normal character */
        else {
            *out++ = *p++;
            remaining--;
        }
    }

    *out = '\0';
    return 0;
}

/* Get character at position */
char vt_get_char(const vt_screen_state_t *state, int row, int col) {
    if (row < 0 || row >= VT_MAX_LINES || col < 0 || col >= VT_MAX_COLS) {
        return 0;
    }
    return state->cells[row][col].ch;
}

/* Get cell at position */
const vt_cell_t* vt_get_cell(const vt_screen_state_t *state, int row, int col) {
    if (row < 0 || row >= VT_MAX_LINES || col < 0 || col >= VT_MAX_COLS) {
        return NULL;
    }
    return &state->cells[row][col];
}

/* Get line as string */
int vt_get_line(const vt_screen_state_t *state, int row, char *buffer, size_t buffer_size) {
    int col;
    int len;

    if (row < 0 || row >= state->num_lines || buffer_size == 0) {
        if (buffer_size > 0) buffer[0] = '\0';
        return 0;
    }

    len = 0;
    for (col = 0; col < state->width && col < VT_MAX_COLS && len < (int)buffer_size - 1; col++) {
        buffer[len++] = state->cells[row][col].ch;
    }

    /* Trim trailing spaces */
    while (len > 0 && buffer[len-1] == ' ') {
        len--;
    }

    buffer[len] = '\0';
    return len;
}

/* Export screen state to JSON (simplified) */
int vt_export_json(const vt_screen_state_t *state, char *output, size_t output_size) {
    int row, col;
    int offset = 0;
    char line_buffer[VT_MAX_COLS + 1];
    int len;

    offset += snprintf(output + offset, output_size - offset,
                      "{\"width\":%d,\"height\":%d,\"num_lines\":%d,\"lines\":[",
                      state->width, state->height, state->num_lines);

    for (row = 0; row < state->num_lines && offset < (int)output_size - 100; row++) {
        if (row > 0) {
            offset += snprintf(output + offset, output_size - offset, ",");
        }

        /* Get line text */
        len = vt_get_line(state, row, line_buffer, sizeof(line_buffer));

        /* Escape quotes and backslashes */
        offset += snprintf(output + offset, output_size - offset, "\"");
        for (col = 0; col < len && offset < (int)output_size - 10; col++) {
            if (line_buffer[col] == '"' || line_buffer[col] == '\\') {
                output[offset++] = '\\';
            }
            output[offset++] = line_buffer[col];
        }
        offset += snprintf(output + offset, output_size - offset, "\"");
    }

    offset += snprintf(output + offset, output_size - offset, "]}");

    return 0;
}

/* Import screen state from JSON (simplified - just reads lines) */
int vt_import_json(const char *json, vt_screen_state_t *state) {
    /* This is a simplified implementation */
    /* For full implementation, would need a JSON parser */
    /* For now, just initialize empty state */
    vt_screen_init(state, 80, 24);
    return 0;
}
