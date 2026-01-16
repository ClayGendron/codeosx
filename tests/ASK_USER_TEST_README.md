# Ask User UI - Manual Test Tool

## Quick Start

```bash
./build/ask_user_test
```

This launches an interactive menu where you can test different question scenarios.

## What This Tool Does

- Provides 5 predefined test scenarios with different question types
- Shows you the JSON input and parsed structure before running
- Runs the interactive UI so you can test navigation and selection
- Shows the final answers in JSON format
- Easy to give specific feedback about what went wrong

## Available Test Scenarios

### 1. Single-select (3 options)
Basic single-selection question with 3 programming language options.

**Test:**
- Arrow keys (↑↓) navigate between options
- **Enter or Tab** selects current option and advances
- Each option has a short description

### 2. Multi-select (3 options) ✅
Multi-selection question with 3 development tool options.

**Test:**
- Arrow keys (↑↓) navigate between options
- **Enter key toggles checkboxes** [ ] ↔ [✔]
- **Tab** advances to next question (keeps selections)
- Can toggle multiple options before advancing

### 3. Multiple questions (2 questions)
Two questions in sequence: single-select then multi-select.

**Test:**
- Tab key to skip to next question
- Left/Right arrows to navigate between questions
- Each question should clear completely before showing next

### 4. Long descriptions
Tests truncation of very long description text.

**Test:**
- Descriptions longer than terminal width should truncate with "..."
- No text wrapping to multiple lines
- UI should stay within terminal bounds

### 5. No descriptions
Simple options without any description text.

**Test:**
- Minimal UI rendering
- Should be very compact

## Using the Test Tool

1. Run: `./build/ask_user_test`
2. Select a scenario (1-5)
3. Review the parsed JSON structure
4. Press Enter to start the interactive UI
5. Test the behavior (navigation, selection, etc.)
6. Check the results
7. Note any issues you see

## Debug Output

The tool will output debug messages to stderr, like:

```
[DEBUG] count_render_lines: term_width=166, max_desc_len=156, total=15
[DEBUG] Clearing 15 lines
[DEBUG] Space pressed: multiSelect=1, current_selection=0, num_options=4, has_custom=1
[DEBUG] Toggled option 0 to selected=1
```

**Important things to check:**

1. **Line count consistency**: `total=15` should stay the same when navigating within same question
2. **Space key**: Should see "Toggled option X to selected=Y" when pressing Space
3. **Multi-select**: Should see `multiSelect=1` for multi-select questions

## Reporting Issues

When you report an issue, please include:

1. **Which scenario** (1-5)
2. **Terminal size**: Run `echo "cols=$(tput cols) lines=$(tput lines)"`
3. **What you did**: "Pressed ↓ three times, then Space"
4. **What happened**: "Header repeated twice, Space did nothing"
5. **Debug output**: Copy the stderr debug messages
6. **What you expected**: "Checkbox should toggle"

### Example Issue Report

```
Scenario: 2 (Multi-select)
Terminal: 166 cols x 48 lines
Steps:
  1. Selected scenario 2
  2. Pressed ↓ to navigate to second option
  3. Pressed Space

What happened:
  - Question header appeared twice (old header 2 lines above new one)
  - Space key did nothing, checkbox didn't toggle
  - Debug shows: "Space press ignored (condition failed)"

Expected:
  - Header should appear once
  - Checkbox should toggle from [ ] to [✔]

Debug output:
[DEBUG] count_render_lines: term_width=166, max_desc_len=156, total=15
[DEBUG] Clearing 15 lines
[DEBUG] Space pressed: multiSelect=1, current_selection=1, num_options=4, has_custom=1
[DEBUG] Space press ignored (condition failed)
```

## Modifying Test Scenarios

You can easily modify the test scenarios by editing `tests/ask_user_manual_test.c`:

Look for the const char* definitions at the top:
- `test_single_select`
- `test_multi_select`
- `test_multiple_questions`
- `test_long_descriptions`
- `test_no_descriptions`

Change the JSON, then rebuild:
```bash
gcc -std=gnu89 -Wall -Wextra -O2 -I./src -o build/ask_user_test \
    tests/ask_user_manual_test.c src/tools/ask_user_ui.o \
    src/terminal.o src/cJSON.o -lm
```

## Common Issues to Watch For

### Issue 1: Header Repeating When Navigating
**How to see it:**
- Select scenario 2 (multi-select)
- Press ↓ to navigate down
- Look above the UI - do you see old question headers?

**Debug clue:**
- Check if line count changes: `total=15` then `total=17`
- If it changes, that's the bug

### Issue 2: Space Key Not Working (Multi-select)
**How to see it:**
- Select scenario 2 (multi-select)
- Press Space on any option
- Does the checkbox toggle [ ] ↔ [✔]?

**Debug clue:**
- Look for: "Space press ignored (condition failed)"
- Check: `multiSelect=1` and `current_selection < num_options - has_custom`

### Issue 3: Text Wrapping
**How to see it:**
- Select scenario 4 (long descriptions)
- Do long descriptions wrap to multiple lines?
- Or are they truncated with "..."?

**Expected:**
- Should truncate with "..." if longer than terminal width
- Should NOT wrap to next line

## Quick Tests

**Test 1 - Multi-Select (most important):**
```bash
./build/ask_user_test
# Select 2
# Press ↓↓ (navigate down twice)
# Press Space (should toggle checkbox)
# Does it work?
```

**Test 2 - Navigation:**
```bash
./build/ask_user_test
# Select 2
# Press ↓↓↓↑↑ (navigate down and up)
# Does header repeat?
# Is there leftover text?
```

**Test 3 - Multiple Questions:**
```bash
./build/ask_user_test
# Select 3
# Answer first question (Enter)
# Does second question appear cleanly?
# Or do you see artifacts from first question?
```
