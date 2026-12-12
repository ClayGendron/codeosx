/*
 * ui_caps.h - Terminal capability detection for CodeOSX UI library
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef UI_CAPS_H
#define UI_CAPS_H

/*
 * Check if terminal is "dumb" (no capabilities): TERM unset, empty or "dumb"
 */
int ui_caps_is_dumb(void);

#endif /* UI_CAPS_H */
