# Creating Tests with Feedback - A Debugging Methodology

## Overview

This document describes the successful methodology we used to debug the ask_user UI rendering issues. This approach allowed Claude to see exactly what was happening in the terminal through debug output, leading to rapid bug identification and fixes.

## The Problem

When debugging interactive terminal UIs, Claude cannot see:
- The actual terminal output
- Cursor positions
- ANSI escape code effects
- Timing of rendering
- What the user sees vs. what the code intends

This creates a feedback gap - Claude implements fixes blind, without knowing if they work.

## The Solution: Debug Output Capture

The breakthrough came from capturing **detailed debug output** that shows exactly what the code is doing at each step.

### Key Principle

> "If Claude can't see your terminal, make the code tell Claude what it's doing"

## Methodology: 5 Steps

### Step 1: Create a Reproducible Test Harness

Don't debug in the full application. Create a minimal, isolated test tool.

**Example:** `tests/ask_user_manual_test.c`

```c
/* Predefined test scenarios */
const char *test_single_select = "{...json...}";
const char *test_multi_select = "{...json...}";

/* Menu-driven interface */
void print_menu(void) {
    printf("Select test scenario:\n");
    printf("  1. Single-select (3 options)\n");
    printf("  2. Multi-select (3 options)\n");
    // ...
}

/* Run scenario and show results */
void run_scenario(int index) {
    parse_questions(scenarios[index].json, &state);
    run_interactive_ui(&state);
    build_answers_json(&state);
}
```

**Benefits:**
- Reproducible - same input every time
- Quick iteration - no full app startup
- Isolated - no other components interfering
- Easy to modify scenarios

### Step 2: Add Detailed Debug Output to Code

Instrument the code with `fprintf(stderr, ...)` debug statements that show:
- Function entry/exit
- Variable values
- Cursor movements
- Line counts
- Decision branches taken

**Example:** `src/tools/ask_user_ui.c`

```c
static void clear_ui_lines(int num_lines) {
    int i;
    fprintf(stderr, "[DEBUG] Clearing %d lines (starting clear)\n", num_lines);

    /* Move up to the top */
    for (i = 0; i < num_lines; i++) {
        printf("\033[A");  /* Move up one line */
    }
    fprintf(stderr, "[DEBUG] Moved up %d lines\n", num_lines);

    /* Clear each line */
    for (i = 0; i < num_lines; i++) {
        printf("\r\033[2K");
        if (i < num_lines - 1) {
            printf("\n");
        }
    }
    fprintf(stderr, "[DEBUG] Cleared %d lines, cursor at bottom\n", num_lines);

    /* Move back up */
    for (i = 0; i < num_lines - 1; i++) {
        printf("\033[A");
    }
    fprintf(stderr, "[DEBUG] Moved back to top (moved up %d lines), ready to render\n",
            num_lines - 1);

    fflush(stdout);
}
```

**Key Debug Points:**
- **Before operations:** "Starting clear"
- **After major steps:** "Moved up N lines"
- **State changes:** "Cursor at bottom"
- **Completion:** "Ready to render"

### Step 3: Capture Debug Output to File

Separate debug output (stderr) from UI output (stdout):

```bash
./build/ask_user_test 2> debug.txt
```

**Why this works:**
- stdout shows UI (what user sees)
- stderr captures debug info (what code does)
- File preserves entire sequence
- Can be shared with Claude

### Step 4: User Performs Test and Shares Output

**Test procedure:**
```bash
./build/ask_user_test 2> debug.txt
# Select test scenario
# Perform actions that trigger the bug
# Exit
# Share debug.txt with Claude
```

**Example debug.txt:**
```
[DEBUG] count_render_lines: term_width=166, max_desc_len=156, total=13
[DEBUG] Clearing 13 lines (starting clear)
[DEBUG] Moved up 13 lines
[DEBUG] Cleared 13 lines, cursor at bottom
[DEBUG] Moved back to top (moved up 13 lines), ready to render
[DEBUG] count_render_lines: term_width=166, max_desc_len=156, total=13
[DEBUG] Clearing 13 lines (starting clear)
[DEBUG] Moved up 13 lines
[DEBUG] Cleared 13 lines, cursor at bottom
[DEBUG] Moved back to top (moved up 13 lines), ready to render
```

### Step 5: Claude Analyzes Debug Output

With the debug output, Claude can:

**Trace execution flow:**
- See exact sequence of operations
- Count iterations
- Verify state transitions

**Identify discrepancies:**
- Compare expected vs actual values
- Spot off-by-one errors
- Find state mismatches

**Verify fixes:**
- After applying fix, user runs test again
- New debug output shows corrected behavior

## Real Example: The Header Repeating Bug

### Initial Symptoms (User Report)
```
Header appears multiple times when navigating:

Line 2: [Question 1/1 - Language]
Line 4: [Question 1/1 - Language]
Line 6: [Question 1/1 - Language]
Line 8: [Question 1/1 - Language]
```

Without debug output, Claude made several incorrect guesses:
- Line counting mismatch? Fixed, but didn't help
- Cursor positioning? Fixed, but didn't help
- Initial blank line? Fixed, but didn't help

### Debug Output Revealed Truth

```
[DEBUG] Clearing 13 lines (starting clear)
[DEBUG] Moved up 13 lines
[DEBUG] Cleared 13 lines, cursor at bottom
[DEBUG] Moved back to top (moved up 13 lines), ready to render
```

**Claude's analysis:**
```
Initial render: cursor at line 14 (after 13 lines)
Move up 13 lines: cursor at line 1 ✓
Clear 13 lines: cursor at line 13 ✓
Move up 13 lines: cursor at line 0 ❌ BEFORE TOP!

Should move up 12 lines (N-1), not 13 lines (N)!
```

### The Fix

```c
/* OLD (broken) */
for (i = 0; i < num_lines; i++) {
    printf("\033[A");  /* Move up 13 lines */
}

/* NEW (fixed) */
for (i = 0; i < num_lines - 1; i++) {
    printf("\033[A");  /* Move up 12 lines */
}
```

### Verification

After fix, debug output showed:
```
[DEBUG] Moved back to top (moved up 12 lines), ready to render
```

User confirmed: **Header no longer repeats!**

## Template: Adding Debug Output

### For Any Function

```c
void my_function(int param1, char *param2) {
    fprintf(stderr, "[DEBUG my_function] Entry: param1=%d, param2=%s\n",
            param1, param2);

    /* Do work */
    int result = compute_something(param1);
    fprintf(stderr, "[DEBUG my_function] Computed result=%d\n", result);

    /* Decision point */
    if (result > 100) {
        fprintf(stderr, "[DEBUG my_function] Taking path A (result > 100)\n");
        // ...
    } else {
        fprintf(stderr, "[DEBUG my_function] Taking path B (result <= 100)\n");
        // ...
    }

    fprintf(stderr, "[DEBUG my_function] Exit: returning %d\n", result);
    return result;
}
```

### For Loops

```c
for (i = 0; i < count; i++) {
    fprintf(stderr, "[DEBUG] Loop iteration %d/%d\n", i + 1, count);
    // ... do work
}
fprintf(stderr, "[DEBUG] Loop completed: %d iterations\n", count);
```

### For State Changes

```c
fprintf(stderr, "[DEBUG] State before: cursor_line=%d\n", cursor_line);
cursor_line = cursor_line - offset;
fprintf(stderr, "[DEBUG] State after: cursor_line=%d (offset=%d)\n",
        cursor_line, offset);
```

### For Cursor Operations

```c
/* Moving cursor */
fprintf(stderr, "[DEBUG] Moving cursor up %d lines\n", count);
for (i = 0; i < count; i++) {
    printf("\033[A");
}
fprintf(stderr, "[DEBUG] Cursor moved\n");

/* Clearing */
fprintf(stderr, "[DEBUG] Clearing line\n");
printf("\033[2K");
fprintf(stderr, "[DEBUG] Line cleared\n");
```

## Best Practices

### DO:
- ✅ Use `fprintf(stderr, ...)` not `printf(...)` for debug output
- ✅ Prefix debug messages with `[DEBUG]` or `[DEBUG function_name]`
- ✅ Show variable values: `var=%d`, not just "processing var"
- ✅ Show entry and exit of functions
- ✅ Show decision branches taken
- ✅ Number iterations: "Loop 1/10", "Loop 2/10"
- ✅ Capture to file: `2> debug.txt`
- ✅ Keep debug messages concise but informative

### DON'T:
- ❌ Mix debug output with UI output (both on stdout)
- ❌ Make debug messages too verbose (slows down reading)
- ❌ Remove debug code after fixing (keep it for future debugging)
- ❌ Use debug output that requires interpretation (be explicit)
- ❌ Forget to flush: `fflush(stdout);` after complex operations

## When to Use This Methodology

**Use this approach when:**
- Debugging interactive terminal UIs
- Cursor positioning issues
- State management bugs
- Complex control flow
- Off-by-one errors
- Timing or sequencing issues
- Any time user can see the bug but Claude cannot

**Don't use for:**
- Compilation errors (compiler messages are sufficient)
- Simple logic errors (code review is faster)
- Performance issues (use profiling tools)

## Checklist: Implementing This Approach

- [ ] Create isolated test harness
- [ ] Add predefined test scenarios
- [ ] Instrument code with debug output
- [ ] Show all state changes and operations
- [ ] Test captures stderr to file
- [ ] User runs test and shares debug output
- [ ] Claude analyzes output
- [ ] Fix identified
- [ ] User verifies with new debug output
- [ ] Document the bug and fix
- [ ] Keep debug code for future use

## Example Test Harness Template

```c
/* tests/my_feature_test.c */
#include "../src/my_feature.h"
#include <stdio.h>

/* Test scenarios */
const char *scenario1 = "...";
const char *scenario2 = "...";

void run_test(const char *name, const char *input) {
    printf("===========================================\n");
    printf("Running: %s\n", name);
    printf("===========================================\n\n");

    /* Parse and run */
    state_t state;
    parse_input(input, &state);
    int result = run_feature(&state);

    /* Show results */
    if (result == 0) {
        printf("SUCCESS\n");
    } else {
        printf("FAILED\n");
    }

    cleanup(&state);
}

int main(void) {
    printf("Feature Test Tool\n\n");
    printf("Instructions:\n");
    printf("  Run: ./test 2> debug.txt\n");
    printf("  Share debug.txt with Claude\n\n");

    run_test("Scenario 1", scenario1);
    run_test("Scenario 2", scenario2);

    return 0;
}
```

## Why This Works

**For Claude:**
- Removes ambiguity - sees exactly what code does
- Provides concrete data for analysis
- Enables rapid iteration without guesswork
- Builds confidence in fixes

**For Developers:**
- Reproducible test cases
- Clear bug documentation
- Faster debugging cycles
- Better understanding of code behavior

## Success Metrics

You know this approach is working when:
- Claude identifies root cause in 1-2 iterations (not 5-10)
- Fixes work on first try (not "try this, then try that")
- User can verify fixes immediately
- Debug output becomes documentation of the bug

## Summary

**The core insight:** When Claude can't see your screen, make the code narrate what it's doing through debug output. Combined with a reproducible test harness, this creates a tight feedback loop that enables rapid debugging.

This methodology transformed our debugging from:
- ❌ 10+ iterations of blind guessing
- ❌ Multiple failed fixes
- ❌ User frustration with "still broken"

To:
- ✅ 2 iterations with debug output
- ✅ Root cause found immediately
- ✅ Fix worked on first try
- ✅ User: "Woohoo! We fixed this!"

**Key takeaway:** Debug output is Claude's eyes into your terminal.
