/*
 * ui_caps.c - Terminal capability detection for CodeOSX UI library
 *
 * Detects terminal features like color support, unicode, size
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "ui_caps.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>

/* Global capabilities cache */
static ui_caps_t g_caps;
static int g_caps_initialized = 0;

/* ============================================================================
 * Internal Detection Functions
 * ============================================================================
 */

/* Detect terminal size */
static void detect_size(ui_caps_t *caps)
{
    struct winsize ws;
    char *env_val;

    /* Try ioctl first */
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        caps->width = ws.ws_col;
        caps->height = ws.ws_row;
        return;
    }

    /* Fall back to environment variables */
    env_val = getenv("COLUMNS");
    if (env_val && atoi(env_val) > 0) {
        caps->width = atoi(env_val);
    } else {
        caps->width = 80;
    }

    env_val = getenv("LINES");
    if (env_val && atoi(env_val) > 0) {
        caps->height = atoi(env_val);
    } else {
        caps->height = 24;
    }
}

/* Detect color support */
static void detect_colors(ui_caps_t *caps)
{
    char *term;
    char *colorterm;

    term = caps->term_name;
    colorterm = getenv("COLORTERM");

    /* Check for dumb terminal first */
    if (strcmp(term, "dumb") == 0 || term[0] == '\0') {
        caps->colors = UI_CAPS_NO_COLOR;
        return;
    }

    /* Check for truecolor support */
    if (colorterm && (strcmp(colorterm, "truecolor") == 0 ||
                      strcmp(colorterm, "24bit") == 0)) {
        caps->truecolor = 1;
        caps->colors = UI_CAPS_256_COLORS;
        return;
    }

    /* Check for 256 color support */
    if (strstr(term, "256color") || strstr(term, "256-color")) {
        caps->colors = UI_CAPS_256_COLORS;
        return;
    }

    /* Check for 16 color terminals */
    if (strstr(term, "xterm") || strstr(term, "rxvt") ||
        strstr(term, "vt100") || strstr(term, "linux") ||
        strstr(term, "screen") || strstr(term, "tmux") ||
        strstr(term, "ansi")) {
        caps->colors = UI_CAPS_16_COLORS;
        return;
    }

    /* Default to 8 colors if not dumb */
    caps->colors = UI_CAPS_8_COLORS;
}

/* Detect unicode support */
static void detect_unicode(ui_caps_t *caps)
{
    char *lang;
    char *lc_all;
    char *lc_ctype;

    /* Check locale environment variables for UTF-8 */
    lang = getenv("LANG");
    lc_all = getenv("LC_ALL");
    lc_ctype = getenv("LC_CTYPE");

    caps->unicode = 0;

    if (lc_all && (strstr(lc_all, "UTF-8") || strstr(lc_all, "utf-8") ||
                   strstr(lc_all, "UTF8") || strstr(lc_all, "utf8"))) {
        caps->unicode = 1;
    } else if (lc_ctype && (strstr(lc_ctype, "UTF-8") || strstr(lc_ctype, "utf-8") ||
                           strstr(lc_ctype, "UTF8") || strstr(lc_ctype, "utf8"))) {
        caps->unicode = 1;
    } else if (lang && (strstr(lang, "UTF-8") || strstr(lang, "utf-8") ||
                        strstr(lang, "UTF8") || strstr(lang, "utf8"))) {
        caps->unicode = 1;
    }

    /* Modern macOS terminals typically support UTF-8 */
    if (!caps->unicode && caps->term_name[0] != '\0') {
        if (strstr(caps->term_name, "xterm") ||
            strstr(caps->term_name, "screen") ||
            strstr(caps->term_name, "tmux")) {
            /* Assume UTF-8 for modern terminal emulators */
            caps->unicode = 1;
        }
    }
}

/* Detect terminal features */
static void detect_features(ui_caps_t *caps)
{
    char *term = caps->term_name;

    /* Most modern terminals support these */
    if (strcmp(term, "dumb") != 0 && term[0] != '\0') {
        caps->title = 1;
        caps->alternate_screen = 1;
        caps->cursor_shape = 1;
        caps->bracketed_paste = 1;

        /* Pure vt100/vt102 does not support xterm alternate screen extension */
        if (strcmp(term, "vt100") == 0 || strcmp(term, "vt102") == 0) {
            caps->alternate_screen = 0;
        }

        /* xterm and compatible terminals support mouse */
        if (strstr(term, "xterm") || strstr(term, "rxvt") ||
            strstr(term, "screen") || strstr(term, "tmux")) {
            caps->mouse = 1;
        }
    }
}

/* Initialize all capabilities */
static void detect_all(ui_caps_t *caps)
{
    char *term;

    /* Clear structure */
    memset(caps, 0, sizeof(ui_caps_t));

    /* Get TERM environment variable */
    term = getenv("TERM");
    if (term) {
        strncpy(caps->term_name, term, sizeof(caps->term_name) - 1);
        caps->term_name[sizeof(caps->term_name) - 1] = '\0';
    }

    /* Detect various capabilities */
    detect_size(caps);
    detect_colors(caps);
    detect_unicode(caps);
    detect_features(caps);
}

/* ============================================================================
 * Public API
 * ============================================================================
 */

const ui_caps_t* ui_caps_get(void)
{
    if (!g_caps_initialized) {
        detect_all(&g_caps);
        g_caps_initialized = 1;
    }
    return &g_caps;
}

void ui_caps_refresh(void)
{
    detect_all(&g_caps);
    g_caps_initialized = 1;
}

void ui_caps_update_size(void)
{
    if (!g_caps_initialized) {
        detect_all(&g_caps);
        g_caps_initialized = 1;
    } else {
        detect_size(&g_caps);
    }
}

int ui_caps_width(void)
{
    return ui_caps_get()->width;
}

int ui_caps_height(void)
{
    return ui_caps_get()->height;
}

int ui_caps_has_colors(void)
{
    return ui_caps_get()->colors > 0;
}

int ui_caps_num_colors(void)
{
    return ui_caps_get()->colors;
}

int ui_caps_has_unicode(void)
{
    return ui_caps_get()->unicode;
}

int ui_caps_has_256_colors(void)
{
    return ui_caps_get()->colors >= 256;
}

int ui_caps_has_truecolor(void)
{
    return ui_caps_get()->truecolor;
}

int ui_caps_is_dumb(void)
{
    const ui_caps_t *caps = ui_caps_get();
    return strcmp(caps->term_name, "dumb") == 0 || caps->term_name[0] == '\0';
}

int ui_caps_is_xterm(void)
{
    return strstr(ui_caps_get()->term_name, "xterm") != NULL;
}

int ui_caps_is_iterm(void)
{
    char *term_program = getenv("TERM_PROGRAM");
    return term_program && strcmp(term_program, "iTerm.app") == 0;
}

int ui_caps_is_terminal_app(void)
{
    char *term_program = getenv("TERM_PROGRAM");
    return term_program && strcmp(term_program, "Apple_Terminal") == 0;
}

int ui_caps_is_vt100(void)
{
    return strstr(ui_caps_get()->term_name, "vt100") != NULL;
}

/* ============================================================================
 * Feature Control
 * ============================================================================
 */

void ui_caps_enable_alternate_screen(void)
{
    if (ui_caps_get()->alternate_screen) {
        write(STDOUT_FILENO, "\033[?1049h", 8);
    }
}

void ui_caps_disable_alternate_screen(void)
{
    if (ui_caps_get()->alternate_screen) {
        write(STDOUT_FILENO, "\033[?1049l", 8);
    }
}

void ui_caps_enable_bracketed_paste(void)
{
    if (ui_caps_get()->bracketed_paste) {
        write(STDOUT_FILENO, "\033[?2004h", 8);
    }
}

void ui_caps_disable_bracketed_paste(void)
{
    if (ui_caps_get()->bracketed_paste) {
        write(STDOUT_FILENO, "\033[?2004l", 8);
    }
}

void ui_caps_enable_mouse(void)
{
    if (ui_caps_get()->mouse) {
        /* Enable mouse tracking (X10 + normal tracking + button events) */
        write(STDOUT_FILENO, "\033[?1000h", 8);
        write(STDOUT_FILENO, "\033[?1002h", 8);
    }
}

void ui_caps_disable_mouse(void)
{
    if (ui_caps_get()->mouse) {
        write(STDOUT_FILENO, "\033[?1002l", 8);
        write(STDOUT_FILENO, "\033[?1000l", 8);
    }
}
