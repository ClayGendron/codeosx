# Debugging Ask User UI Issues

## Current Issues Reported

1. **Multi-select not working** - Space key doesn't toggle checkboxes
2. **Header repeating when navigating** - Question header appears multiple times

## Debug Build

The current build includes extensive debug output to diagnose these issues.

### What Was Fixed

1. **Line counting mismatch**
   - `count_render_lines()` now uses same terminal width logic as render
   - Always counts description lines (they get truncated if needed)
   - Updates line count after every render

2. **Missing line count updates**
   - Added `lines_rendered = count_render_lines(state)` after every render
   - Ensures we clear the correct number of lines on next navigation

### Running Debug Tests

#### Test 1: Multi-Select Specific Test
```bash
./build/test_multiselect
```

**What to test:**
1. Navigate with arrow keys (↑↓)
2. Press SPACE on each option
3. Check if checkbox toggles: [ ] → [✔]
4. Watch stderr for debug messages

**Expected debug output:**
```
[DEBUG] count_render_lines: term_width=80, max_desc_len=60, total=14
[DEBUG] Clearing 14 lines
[DEBUG] Space pressed: multiSelect=1, current_selection=0, num_options=4, has_custom=1
[DEBUG] Toggled option 0 to selected=1
[DEBUG] Clearing 14 lines
[DEBUG] count_render_lines: term_width=80, max_desc_len=60, total=14
```

**What the debug tells us:**
- `multiSelect=1` means multi-select is enabled
- `current_selection` shows which option is highlighted
- `num_options` includes the "Type something" option
- `has_custom=1` means there's a custom text option
- `Toggled option X to selected=Y` shows the toggle happened

#### Test 2: Full Interactive Test
```bash
./build/test_ask_user_ui
```

This has 2 questions: single-select and multi-select. Test both.

#### Test 3: With Real CodeOSX
```bash
./build/codeosx

> Can you ask me a few questions?
```

Watch the stderr output for debug messages.

## Interpreting Debug Output

### Multi-Select Not Working

If you press SPACE and see:
```
[DEBUG] Space pressed: multiSelect=1, current_selection=2, num_options=5, has_custom=1
[DEBUG] Space press ignored (condition failed)
```

This means the condition check failed. The condition is:
```c
q->multiSelect && q->current_selection < q->num_options - q->has_custom_option
```

Breaking it down:
- `q->multiSelect` must be true (1)
- `q->current_selection` must be less than `q->num_options - q->has_custom_option`

Example:
- If `num_options = 5` and `has_custom = 1`
- Then valid selections are 0, 1, 2, 3 (not 4, which is the "Type something" option)
- If you're on option 4 and press space, it's ignored (correct behavior)

### Header Repeating

If you see the header appearing multiple times when navigating, check:

```
[DEBUG] count_render_lines: term_width=80, max_desc_len=60, total=14
[DEBUG] Clearing 14 lines
```

Then after navigation:
```
[DEBUG] count_render_lines: term_width=80, max_desc_len=60, total=16
[DEBUG] Clearing 16 lines
```

If the line count **changes** between navigations of the same question, that's a bug! It should stay constant for the same question.

**Root cause scenarios:**

1. **Terminal width changed mid-render** (e.g., user resized window)
   - Expected behavior: line count might change
   - Fix: None needed, user action

2. **Description length check mismatch**
   - This should now be fixed
   - Both functions use same `max_desc_len` calculation

3. **Not clearing enough lines**
   - If we calculated 14 but there were actually 16 lines
   - Old header remains visible 2 lines above new one

## Common Issues and Solutions

### Issue: Space does nothing on multi-select question

**Diagnose:**
```bash
./build/test_multiselect 2>&1 | grep "Space pressed"
```

Look for: `multiSelect=0` → means question isn't marked as multi-select
Look for: `condition failed` → means selection is out of range

**Fix:**
- If `multiSelect=0`: Check JSON input, ensure `"multiSelect": true`
- If out of range: Don't press space on "Type something" option

### Issue: Checkboxes not appearing

**Diagnose:**
Look at the rendered output. Should see:
```
  [✔] Option 1
  [ ] Option 2
```

If you see numbers instead:
```
  1. Option 1
  2. Option 2
```

Then `q->multiSelect` is false during render.

**Fix:** Check question parsing in `parse_questions()`

### Issue: Header appears multiple times

**Diagnose:**
Count the actual lines being rendered:
```bash
./build/test_ui_static
```

Manually count lines from header to instructions.

Then run with debug:
```bash
./build/test_multiselect 2>&1 | grep "count_render_lines"
```

Compare actual count with debug output.

**Fix:**
- If counts match but still seeing duplicates: clear operation failing
- If counts don't match: update `count_render_lines()` logic

## Manual Line Count

For the multi-select test question, expected lines:

```
Line 1:  [Question 1/1 - Dev Tools]
Line 2:  (blank)
Line 3:  Which development tools do you use? (Select all that apply)
Line 4:  (blank)
Line 5:  ❯ [✔] Git ←
Line 6:       Version control system
Line 7:    [ ] Docker
Line 8:       Containerization platform
Line 9:    [ ] VS Code
Line 10:      Code editor
Line 11:   [ ] Type something
Line 12: (blank)
Line 13: ↑↓: Navigate · Space: Toggle · Enter: Next · Tab: Jump · Esc: Cancel
Line 14: (blank from final \n)
```

Total: 14 lines

This should match `count_render_lines` debug output.

## Next Steps

1. Run `./build/test_multiselect` and report:
   - Does SPACE toggle checkboxes?
   - What does debug output show?
   - Does header repeat when navigating?

2. Check line counts:
   - Does `count_render_lines` output match manual count?
   - Does it stay constant when navigating same question?

3. If issues persist:
   - Provide full debug output
   - Describe terminal size (run `echo "cols=$(tput cols) lines=$(tput lines)"`)
   - Describe exact steps to reproduce
