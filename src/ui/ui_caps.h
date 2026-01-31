/*
 * ui_caps.h - Terminal capability detection for CodeOSX UI library
 *
 * Detects terminal features like color support, unicode, size
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_CAPS_H
#define UI_CAPS_H

/* ============================================================================
 * Terminal Capabilities
 * ============================================================================
 * Cached terminal feature information
 */

typedef struct {
    int width;           /* Terminal width in columns */
    int height;          /* Terminal height in rows */
    int colors;          /* Number of colors (0, 8, 16, 256) */
    int unicode;         /* Unicode/UTF-8 support (0 or 1) */
    int truecolor;       /* 24-bit color support (0 or 1) */
    int mouse;           /* Mouse support (0 or 1) */
    int title;           /* Title setting support (0 or 1) */
    int cursor_shape;    /* Cursor shape control (0 or 1) */
    int alternate_screen;/* Alternate screen buffer (0 or 1) */
    int bracketed_paste; /* Bracketed paste mode (0 or 1) */
    char term_name[64];  /* TERM environment variable */
} ui_caps_t;

/* ============================================================================
 * Color Support Levels
 * ============================================================================
 */

#define UI_CAPS_NO_COLOR    0
#define UI_CAPS_8_COLORS    8
#define UI_CAPS_16_COLORS   16
#define UI_CAPS_256_COLORS  256

/* ============================================================================
 * Global Capabilities
 * ============================================================================
 */

/*
 * Get terminal capabilities (detects on first call, caches result)
 * Returns pointer to global capabilities struct
 */
const ui_caps_t* ui_caps_get(void);

/*
 * Force re-detection of terminal capabilities
 * Call after SIGWINCH or when terminal changes
 */
void ui_caps_refresh(void);

/*
 * Update terminal size (call from SIGWINCH handler)
 */
void ui_caps_update_size(void);

/* ============================================================================
 * Capability Queries
 * ============================================================================
 */

/*
 * Get terminal width
 */
int ui_caps_width(void);

/*
 * Get terminal height
 */
int ui_caps_height(void);

/*
 * Check if colors are supported
 */
int ui_caps_has_colors(void);

/*
 * Get number of colors supported
 */
int ui_caps_num_colors(void);

/*
 * Check if unicode is supported
 */
int ui_caps_has_unicode(void);

/*
 * Check if 256 colors are supported
 */
int ui_caps_has_256_colors(void);

/*
 * Check if truecolor (24-bit) is supported
 */
int ui_caps_has_truecolor(void);

/*
 * Check if terminal is "dumb" (no capabilities)
 */
int ui_caps_is_dumb(void);

/* ============================================================================
 * Terminal Type Detection
 * ============================================================================
 */

/*
 * Check if running in a specific terminal
 */
int ui_caps_is_xterm(void);
int ui_caps_is_iterm(void);
int ui_caps_is_terminal_app(void);
int ui_caps_is_vt100(void);

/* ============================================================================
 * Feature Enable/Disable
 * ============================================================================
 */

/*
 * Enable alternate screen buffer (saves current screen)
 */
void ui_caps_enable_alternate_screen(void);

/*
 * Disable alternate screen buffer (restores saved screen)
 */
void ui_caps_disable_alternate_screen(void);

/*
 * Enable bracketed paste mode
 */
void ui_caps_enable_bracketed_paste(void);

/*
 * Disable bracketed paste mode
 */
void ui_caps_disable_bracketed_paste(void);

/*
 * Enable mouse tracking
 */
void ui_caps_enable_mouse(void);

/*
 * Disable mouse tracking
 */
void ui_caps_disable_mouse(void);

#endif /* UI_CAPS_H */
