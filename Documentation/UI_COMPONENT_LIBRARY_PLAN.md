# CLI Component Library for CodeOSX

## Summary

Build a Ratatui-inspired terminal UI component library in GNU C89 with:
- Buffer-based rendering with diff-based terminal updates
- Stateless immediate-mode widgets with external state
- Centralized style system replacing scattered ANSI codes
- Graceful degradation for ASCII-only terminals

## Architecture Decisions

### 1. Memory Ownership: Caller-Owned
- Caller allocates structs (stack or heap)
- Builder functions configure in-place
- `_copy` variants for strings that need duplication
- Matches existing patterns (`terminal_state_t`, `ui_state_t`)

### 2. Cell Structure: Aligned with Visual Testing Framework
Align `ui_cell_t` with existing `vt_cell_t` for consistency:
```c
typedef struct {
    char ch;           /* ASCII char (UTF-8 byte 1) */
    int bold;
    int dim;
    int underline;
    int reverse;
    int fg_color;      /* -1 = default, 0-255 */
    int bg_color;
} ui_cell_t;
```

### 3. State Pattern: External (Ratatui StatefulWidget)
- Widgets are stateless render functions
- State structs owned by application
- Enables state persistence, serialization, debugging

### 4. Terminal Capabilities: Config-Based + Runtime Detection
- Check `$TERM` for unicode/color support
- Provide `ui_caps_t` struct for overrides
- ASCII fallback borders when unicode unavailable

### 5. Resize Handling: SIGWINCH + Full Redraw
- Set `volatile sig_atomic_t` flag on SIGWINCH
- Check flag in render loop, resize buffer if needed
- Full redraw (diff handles efficiency)

## File Structure

```
src/ui/
  ui.h                    # Master include
  ui_types.h              # rect_t, cell_t, style_t, color constants
  ui_buffer.c/h           # Buffer allocation, cell access, diff flush
  ui_style.c/h            # Style presets, ANSI code generation
  ui_layout.c/h           # Rect splitting, constraints
  ui_caps.c/h             # Terminal capability detection
  ui_text.c/h             # UTF-8 width, truncation, wrapping
  widgets/
    ui_block.c/h          # Container with borders/padding/title
    ui_list.c/h           # Selectable list with scrolling
    ui_gauge.c/h          # Progress bar
    ui_spinner.c/h        # Animated spinner
    ui_input.c/h          # Text input with cursor
    ui_confirm.c/h        # Yes/No dialog
    ui_dropdown.c/h       # Expandable dropdown
    ui_message.c/h        # Styled message (info/warn/error/success)
```

## Core Types

### ui_rect_t
```c
typedef struct {
    int x, y;
    int width, height;
} ui_rect_t;

ui_rect_t ui_rect_inner(ui_rect_t r, int margin);
```

### ui_style_t
```c
typedef struct {
    int fg;          /* -1 = default */
    int bg;
    int bold;
    int dim;
    int underline;
    int reverse;
} ui_style_t;

/* Presets */
extern const ui_style_t UI_STYLE_DEFAULT;
extern const ui_style_t UI_STYLE_BOLD;
extern const ui_style_t UI_STYLE_ERROR;      /* red */
extern const ui_style_t UI_STYLE_WARNING;    /* yellow */
extern const ui_style_t UI_STYLE_SUCCESS;    /* green */
extern const ui_style_t UI_STYLE_INFO;       /* cyan */
extern const ui_style_t UI_STYLE_HIGHLIGHT;  /* reverse */
```

### ui_buffer_t
```c
typedef struct {
    ui_cell_t *cells;     /* Current frame */
    ui_cell_t *previous;  /* For diff */
    int width, height;
    int cursor_x, cursor_y;
    int cursor_visible;
} ui_buffer_t;

int ui_buffer_init(ui_buffer_t *buf, int w, int h);
void ui_buffer_cleanup(ui_buffer_t *buf);
void ui_buffer_set_string(ui_buffer_t *buf, int x, int y, const char *s, ui_style_t style);
void ui_buffer_flush(ui_buffer_t *buf);  /* Diff-based output */
```

## Implementation Phases

### Phase 1: Core Infrastructure (4-5 days)
**Files**: `ui_types.h`, `ui_buffer.c`, `ui_style.c`, `ui_caps.c`

- [ ] Define types: rect, cell, style, color enums
- [ ] Buffer allocation with `malloc`
- [ ] Cell access with bounds checking
- [ ] Diff-based flush algorithm
- [ ] Style presets replacing `cli.h` ANSI defines
- [ ] Terminal capability detection via `$TERM`
- [ ] SIGWINCH handler skeleton

### Phase 2: Layout & Text (3-4 days)
**Files**: `ui_layout.c`, `ui_text.c`

- [ ] `ui_rect_inner()` for margin/padding
- [ ] `ui_layout_split_h/v()` for horizontal/vertical splits
- [ ] Constraint-based splits (fixed, percent, fill)
- [ ] `ui_text_width()` for display width (ASCII, skip ANSI)
- [ ] `ui_text_truncate()` with ellipsis
- [ ] Basic word wrapping

### Phase 3: Basic Widgets (4-5 days)
**Files**: `widgets/ui_block.c`, `ui_list.c`, `ui_gauge.c`, `ui_spinner.c`

- [ ] **Block**: Borders (ASCII/unicode), title, padding, `inner()` method
- [ ] **List**: Items with labels, selection highlight, scroll offset state
- [ ] **Gauge**: Progress bar with percentage label
- [ ] **Spinner**: Frame animation with configurable speed

### Phase 4: Interactive Widgets (4-5 days)
**Files**: `widgets/ui_input.c`, `ui_confirm.c`, `ui_dropdown.c`, `ui_message.c`

- [ ] **Input**: Text with cursor, backspace, insert, home/end
- [ ] **Confirm**: Yes/No with Tab navigation
- [ ] **Dropdown**: Collapsed shows value, expanded shows options
- [ ] **Message**: Styled box for info/warn/error/success

### Phase 5: Integration & Migration (3-4 days)
**Modify**: `cli.c`, `tool_display.c`, `ask_user_ui.c`, `Makefile`

- [ ] Add `src/ui/` to Makefile
- [ ] Migrate spinner in `cli.c` to `ui_spinner_t`
- [ ] Migrate tool approval to `ui_confirm_t`
- [ ] Begin `ask_user_ui.c` migration to component widgets
- [ ] Update visual tests

## Edge Case Handling

| Case | Strategy |
|------|----------|
| Narrow terminal (<40 cols) | Truncate with ellipsis, reduce padding to 0 |
| No color support | Use reverse video for highlights |
| No unicode | ASCII border fallback: `+--+`, `|` |
| Non-TTY (pipe) | `isatty()` check, plain text output |
| SIGWINCH resize | Flag + full redraw on next frame |
| UTF-8 multi-byte | ASCII-first; future: `ui_text_width()` for CJK |

## Critical Files to Modify

| File | Change |
|------|--------|
| `Makefile` | Add `src/ui/` subdirectory, object files |
| `src/cli.h` | Deprecate ANSI defines, include `ui_style.h` |
| `src/cli.c` | Migrate spinner to `ui_spinner_t` |
| `src/tool_display.c` | Use `ui_message_t` for output |
| `src/tools/ask_user_ui.c` | Refactor to use `ui_list_t`, `ui_block_t` |
| `src/terminal.c` | Add SIGWINCH handler registration |

## Verification Plan

1. **Build**: `gcc -std=gnu89 -pedantic -Wall -Wextra src/ui/*.c`
2. **Unit tests**: Buffer operations, layout math, style ANSI generation
3. **Visual tests**: Extend `tests/visual/` framework for new widgets
4. **Integration**: Run existing ask_user, tool_display to verify no regression
5. **Resize**: Test SIGWINCH with `kill -WINCH $$` during operation
6. **Graceful degradation**: Test with `TERM=dumb` for ASCII fallback

## Risks & Mitigations

| Risk | Mitigation |
|------|------------|
| Memory fragmentation | Pre-allocate buffer to 120x40, only realloc on significant resize |
| Visual test failures during migration | Incremental migration with baseline updates |
| C89 compliance drift | Add `gcc -std=gnu89 -pedantic` to CI |
| Performance on vintage Macs | Profile on 10.4 PPC; optimize diff algorithm if needed |
| Breaking existing UI | Keep old functions during transition; deprecate later |
