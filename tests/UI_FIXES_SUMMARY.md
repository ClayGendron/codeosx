# Ask User UI Rendering Fixes

## Problem Report
User reported rendering issues where the question header appeared multiple times across the screen, with overlapping text creating a "mess".

Example from user's terminal:
```
[Question 1/3 - Language]
                                                                           [Question 1/3 - Language]

                              [Question 1/3 - Language]
                                                                                                         [Question 1/3 - Language]
```

## Root Causes Identified

### 1. Missing Carriage Return Before Clear
**Issue**: `clear_ui_lines()` moved cursor up but didn't return to start of line first
**Fix**: Added `\r` before `\033[A\033[2K` to ensure cursor at column 0 before clearing

**Before**:
```c
printf("\033[A\033[2K");  /* Move up and clear, but cursor could be anywhere on line */
```

**After**:
```c
printf("\r\033[A\033[2K");  /* Move to start, then up and clear */
```

### 2. Output Buffering
**Issue**: `printf()` output was buffered, causing incomplete renders before clearing
**Fix**: Added `fflush(stdout)` after all render operations

**Added**:
```c
fflush(stdout);  /* After clear_ui_lines() */
fflush(stdout);  /* After render_question_inline() */
```

### 3. No Terminal Width Checking
**Issue**: Long descriptions would wrap to multiple lines, but line counting assumed no wrapping
**Fix**: Added terminal width detection and truncation of long text

**Added**:
```c
term_width = terminal_get_width();
max_desc_len = (term_width > 70) ? (term_width - 10) : 60;

if (desc_len < max_desc_len) {
    printf("\r     \033[2m%s\033[0m\n", opt->description);
} else {
    /* Truncate with ellipsis */
    printf("\r     \033[2m");
    for (j = 0; j < (max_desc_len - 3); j++) {
        putchar(opt->description[j]);
    }
    printf("...\033[0m\n");
}
```

### 4. Inconsistent Cursor Positioning
**Issue**: Not all `printf()` calls started with `\r` to ensure cursor at line start
**Fix**: Added `\r` prefix to all line-start prints in render function

**Example changes**:
```c
printf("\r\033[1m[Question %d/%d", ...);  /* Header */
printf("\r\033[1m❯ ");                    /* Cursor */
printf("\r  ");                            /* Non-cursor option */
printf("\r     \033[2m%s\033[0m\n", ...); /* Description */
printf("\n\r\033[2m");                     /* Instructions */
```

## Test Scripts Created

### 1. `test_ui_static.c` - Static Rendering Test
- Renders UI once without interaction
- Shows exactly what the UI looks like
- Includes verification checklist
- **Usage**: `./build/test_ui_static`

### 2. `test_ui_render.sh` - Automated Rendering Tests
- Checks terminal size requirements (60+ cols, 20+ lines)
- Runs interactive test
- Provides verification checklist
- **Usage**: `./tests/test_ui_render.sh`

### 3. `test_ui_sizes.sh` - Terminal Size Testing
- Tests rendering at current size
- Provides instructions for manual resize testing
- Lists common test sizes (80x24, 120x30, 60x20, 200x40)
- **Usage**: `./tests/test_ui_sizes.sh`

## Files Modified

### `src/tools/ask_user_ui.c`
- `clear_ui_lines()`: Added `\r` prefix and `fflush()`
- `render_question_inline()`:
  - Added terminal width detection
  - Added description truncation
  - Added `\r` prefixes to all line-start prints
  - Added `fflush()` at end
- `run_interactive_ui()`: Added `fflush()` after initial newline

### Test Files Created
- `tests/test_ui_static.c` - Static render test program
- `tests/test_ui_render.sh` - Rendering test script
- `tests/test_ui_sizes.sh` - Size testing script
- `tests/UI_FIXES_SUMMARY.md` - This file

### Documentation Updated
- `tests/TESTING_ASK_USER.md` - Added "Recent Fixes" section

## Verification Steps

### Quick Verification:
```bash
# Build everything
make clean && make

# Test static rendering
./build/test_ui_static

# Test interactive UI
./build/test_ask_user_ui
```

### Expected Results:
1. Question header appears **exactly once** at top
2. Options are vertically aligned with proper indentation
3. No overlapping or duplicate text
4. Descriptions are truncated with "..." if too long for terminal width
5. Cursor and selection indicators appear in correct positions
6. UI clears cleanly when navigating between options

### With Real CodeOSX:
```bash
./build/codeosx

> Can you ask me a few questions?
```

Should now see:
- Single question header
- Clean vertical layout
- No text wrapping or duplication
- Smooth re-rendering when using arrow keys

## Technical Details

### Terminal Control Codes Used:
- `\r` - Carriage return (move to column 0)
- `\033[A` - Move cursor up one line
- `\033[2K` - Clear entire line
- `\033[1m` - Bold text
- `\033[2m` - Dim text
- `\033[0m` - Reset formatting

### Key Insights:
1. **Always return to line start**: Terminal cursor position is stateful; must explicitly move to column 0
2. **Flush early, flush often**: Buffered output breaks interactive UIs
3. **Measure before rendering**: Terminal width is dynamic; must check before printing
4. **Account for ANSI codes**: Control sequences don't take visual space but do take string length
5. **Test at multiple sizes**: What works at 200 cols breaks at 60 cols

## Performance Impact
- Added 1 system call per render for terminal width (minimal impact)
- Added fflush() calls (necessary for correctness, negligible performance cost)
- Description truncation reduces output for very long descriptions (slight improvement)

## Backward Compatibility
- All changes maintain existing API
- No breaking changes to JSON input/output format
- Terminal width fallback (defaults to 80) if ioctl fails

## Future Improvements
Consider for future:
1. Word wrapping for descriptions instead of truncation
2. Scrolling for very long question text
3. Dynamic line counting that accounts for actual wrapped lines
4. Progress bar for multi-question flows
5. Color scheme customization
