# Testing the Ask User UI

## Overview

The ask_user tool now has a rich interactive UI with:
- Arrow key navigation (↑↓←→)
- **Enter key to toggle checkboxes (multi-select) or advance (single-select)**
- **Tab key to advance to next question**
- Custom text input option
- Inline rendering (non-invasive, appears below Claude's message)
- Terminal width aware (truncates long descriptions, prevents wrapping)
- Proper screen clearing between renders

## Keybindings

### Single-Select Questions
- **↑↓**: Navigate between options
- **Enter** or **Tab**: Select current option and advance to next question
- **←→**: Jump between questions
- **Esc**: Cancel

### Multi-Select Questions
- **↑↓**: Navigate between options
- **Enter**: Toggle checkbox on/off for current option
- **Tab**: Advance to next question (keeps all selected options)
- **←→**: Jump between questions
- **Esc**: Cancel

## Recent Fixes (2026-01-16)

### Rendering Issues Fixed:
1. **Multiple renders bug**: Added `\r` (carriage return) to move cursor to start of line before clearing
2. **Output buffering**: Added `fflush(stdout)` after renders to ensure immediate display
3. **Text wrapping**: Added terminal width detection to truncate long descriptions
4. **Line clearing**: Improved `clear_ui_lines()` to properly position cursor before clearing

### What Was Broken:
- Question header appearing multiple times across screen
- Overlapping text from previous renders
- Text wrapping causing incorrect line counts
- Clear operation not moving cursor properly

## Test Scripts

### Quick Test Suite

Run all tests:
```bash
./tests/test_ui_render.sh       # Full rendering test
./tests/test_ui_sizes.sh        # Terminal size testing
./build/test_ui_static          # Static render (no interaction)
./build/test_ask_user_ui        # Interactive test with sample questions
```

## Manual Testing

### Test 1: Interactive UI Test Program

Run the standalone test program:

```bash
./build/test_ask_user_ui
```

**Expected behavior**:
1. Shows parsed questions with their options
2. Displays interactive UI inline (not full-screen)
3. Arrow keys navigate between options
4. Current selection shown with `❯` cursor and `←` indicator
5. For multi-select: Space toggles checkboxes [✔] / [ ]
6. Enter advances to next question
7. Tab jumps to next question
8. Esc cancels (returns error JSON)
9. After last question, returns answers JSON

**Test scenarios**:
- Navigate up/down through options
- Use Tab to jump between questions
- For multi-select question: toggle multiple options with Space
- Select "Type something" option and enter custom text
- Press Esc to test cancellation
- Complete all questions to test submission

### Test 2: Integration with CodeOSX

Run CodeOSX and trigger ask_user:

```bash
export ANTHROPIC_API_KEY=sk-ant-...
./build/codeosx

> Hey! My name is Clay!
```

**Expected behavior**:
1. Claude should use ask_user tool to ask about remembering your name
2. UI appears inline below Claude's message (not full-screen)
3. After answering, Claude receives your response
4. Conversation continues naturally

**Verify**:
- UI doesn't clear entire screen
- UI appears below Claude's output
- Terminal scrolls naturally
- UI clears only its own lines when re-rendering
- Answers are correctly formatted in JSON

### Test 3: Multi-Question Flow

Create a test that asks multiple questions:

```bash
./build/codeosx

> I need help choosing a tech stack
```

**Expected behavior**:
1. Claude asks multiple related questions
2. Each question appears after answering previous one
3. Tab key allows jumping forward
4. Left arrow allows going back
5. All answers collected at the end

### Test 4: Error Recovery

Test cancellation:

```bash
./build/test_ask_user_ui
# Press Esc immediately
```

**Expected output**:
```json
{
  "success": false,
  "error": "User cancelled"
}
```

## UI Layout

### Single-select question:
```
[Question 1/2 - Auth method]

What authentication method should we use?

❯ 1. JWT tokens ←
     JSON Web Tokens for stateless auth
  2. Session cookies
     Server-side session management
  3. OAuth 2.0
     Delegated authentication
  4. Type something

↑↓: Navigate · Enter: Select · Tab: Next question · Esc: Cancel
```

### Multi-select question:
```
[Question 2/2 - Features]

Which features should we enable?

  [✔] Email notifications
       Send email alerts to users
❯ [ ] Push notifications ←
       Browser push notifications
  [✔] Dark mode
       Dark theme support
  [ ] Type something

↑↓: Navigate · Space: Toggle · Enter: Next · Tab: Jump · Esc: Cancel
```

## Answers JSON Format

### Single-select:
```json
{
  "success": true,
  "answers": {
    "What authentication method should we use?": "JWT tokens"
  }
}
```

### Multi-select:
```json
{
  "success": true,
  "answers": {
    "Which features should we enable?": "Email notifications, Dark mode"
  }
}
```

### Custom text:
```json
{
  "success": true,
  "answers": {
    "What's your preferred approach?": "I'd like to use PostgreSQL"
  }
}
```

## Known Issues / Limitations

1. **Terminal compatibility**: Requires ANSI escape code support (Mac OS X 10.0+ built-in)
2. **Unicode support**: Uses UTF-8 for ❯, ←, ✔ symbols (falls back gracefully on older systems)
3. **Window resize**: UI doesn't dynamically adjust to window size changes during interaction
4. **Long descriptions**: Descriptions longer than 60 chars are hidden for compact display

## Success Criteria

- [ ] Arrow keys navigate smoothly
- [ ] Space toggles checkboxes in multi-select mode
- [ ] Enter advances through questions correctly
- [ ] Tab allows jumping between questions
- [ ] Esc cancels gracefully
- [ ] UI appears inline below Claude's message
- [ ] UI doesn't clear entire screen
- [ ] Terminal scrolls naturally
- [ ] Answers JSON matches expected format
- [ ] Claude successfully receives and processes answers
- [ ] Multi-turn conversations maintain context after ask_user

## Files Modified

- `src/terminal.c` / `src/terminal.h` - Terminal control (raw mode, arrow keys)
- `src/tools/ask_user_ui.c` / `src/tools/ask_user_ui.h` - Interactive UI implementation
- `src/tools/ask_user.c` - Simplified to use UI infrastructure
- `Makefile` - Added terminal.c and ask_user_ui.c to build
- `tests/test_ask_user_ui.c` - Standalone test program
