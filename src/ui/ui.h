/*
 * ui.h - Master include for CodeOSX UI library
 *
 * Ratatui-inspired terminal UI component library
 * Buffer-based rendering with diff-based updates
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 *
 * Usage:
 *   #include "ui/ui.h"
 *
 *   ui_buffer_t buf;
 *   ui_buffer_init(&buf, ui_caps_width(), ui_caps_height());
 *
 *   // Draw widgets
 *   ui_buffer_set_style(&buf, UI_STYLE_BOLD);
 *   ui_buffer_draw_str(&buf, 0, 0, "Hello, World!");
 *
 *   // Render to terminal
 *   ui_buffer_flush(&buf);
 *
 *   ui_buffer_free(&buf);
 */

#ifndef UI_H
#define UI_H

/* Core types: rect, cell, style, colors */
#include "ui_types.h"

/* Style management and ANSI code generation */
#include "ui_style.h"

/* Terminal capability detection */
#include "ui_caps.h"

/* Buffer management and rendering */
#include "ui_buffer.h"

/* Terminal abstraction with autoresize */
#include "ui_terminal.h"

/* Frame/rendering context */
#include "ui_frame.h"

/* Layout and text utilities (Phase 2) */
#include "ui_layout.h"
#include "ui_text.h"

/* Basic Widgets (Phase 3) */
#include "widgets/ui_block.h"
#include "widgets/ui_list.h"
#include "widgets/ui_gauge.h"
#include "widgets/ui_spinner.h"

/* Interactive Widgets (Phase 4) */
#include "widgets/ui_input.h"
#include "widgets/ui_confirm.h"
#include "widgets/ui_dropdown.h"
#include "widgets/ui_message.h"

#endif /* UI_H */
