# CodeOSX UI Features

This document showcases the new UI features implemented in CodeOSX.

## 1. Tool Display System

The tool display system shows what tools are doing with beautiful, color-coded output.

### Format

```
> tool_name(compact_params)
  |_ [STATUS] Result info (timing)
```

### Examples

**Bash Command:**
```
> bash(git status)
  |_ [OK] Exit code: 0 (0.15s)
```

**Read File:**
```
> read_file(main.c)
  |_ [OK] Read 42 lines (0.02s)
```

**Write File:**
```
> write_file(output.txt)
  |_ [OK] Wrote 256 bytes (0.01s)
```

**Edit File:**
```
> edit_file(config.json)
  |_ [OK] File edited (0.03s)
```

**List Directory:**
```
> list_directory(src/)
  |_ [OK] Found 15 items (0.01s)
```

**Grep Search:**
```
> grep("TODO")
  |_ [OK] Found 12 matches (0.05s)
```

**Glob Pattern:**
```
> glob("*.c")
  |_ [OK] Found 8 matches (0.01s)
```

**Todo Updates:**
```
> todos_write(5 items)
  |_ [OK] Todos updated (0.01s)
```

**Ask User:**
```
> ask_user(2 questions)
  |_ [OK] User selected: Option 1 (5.20s)
```

**Error Case:**
```
> bash(invalid_command)
  |_ [ERROR] Command not found (0.01s)
```

### Color Coding

- **Tool name**: Cyan + Bold (`\033[1m\033[36m`)
- **[OK] tag**: Green (`\033[32m`)
- **[ERROR] tag**: Red (`\033[31m`)
- All ANSI codes work on Mac OS X 10.0+

---

## 2. Tool Approval System

For safety, dangerous operations require user approval by default.

### Tools Requiring Approval

- `bash` - All shell commands
- `write_file` - Writing files
- `edit_file` - Editing files

### Approval Prompt

```
+--- Tool Approval Required ---+

Tool: bash
Command: rm -rf build/

Allow this operation? [y/n]:
```

or

```
+--- Tool Approval Required ---+

Tool: write_file
File: /etc/hosts

Allow this operation? [y/n]:
```

### Approval Modes

**Default Mode (Ask):**
- Prompts for each dangerous operation
- User types 'y' to approve, 'n' to deny

**Auto Mode:**
- Auto-approves all operations
- Enable with: `/control auto`
- Return to prompts with: `/control ask`

---

## 3. CLI Commands

### Help Command

```
> /help

CodeOSX Commands:
  /help         - Show this help message
  /quit         - Exit the program
  /exit         - Exit the program
  /control auto - Auto-approve all tool operations
  /control ask  - Prompt for approval (default)

Or type any message to send to Claude.
```

### Control Commands

**Enable auto-approval:**
```
> /control auto

Control mode: AUTO (all operations auto-approved)
```

**Return to asking:**
```
> /control ask

Control mode: ASK (prompt for approval)
```

---

## 4. Visual Testing Framework

The visual testing framework validates terminal UI output automatically.

### Running Visual Tests

```bash
# Build visual testing tools
make visual-framework

# Capture baselines (first time only)
make test-visual-update-baselines

# Run all visual tests
make test-visual
```

### Example Output

```
Running visual tests...
✓ vt_simple (PASS)

1/1 tests passed
```

### AI-Readable Reports

Visual tests generate JSON reports that AI agents can parse:

```json
{
  "test": "vt_simple",
  "status": "PASS",
  "timestamp": "2026-01-16T14:30:00Z",
  "terminal_size": {"width": 80, "height": 24},
  "result": {
    "identical": true,
    "num_differences": 0
  },
  "ai_visibility": {
    "can_parse": true,
    "format_version": "1.0"
  }
}
```

---

## Design Principles

### ASCII-Only Characters

All UI uses ASCII characters for Mac OS X 10.0+ compatibility:

- Box drawing: `+---+` and `|` (not Unicode `┌─┐`)
- Bullets: `>` (not Unicode `❯` or `⏺`)
- Status: `[OK]` and `[ERROR]` (not `✓` or `✗`)

### Color Support

ANSI color codes work on vintage Macs:

- Colors: Red, Green, Cyan, Yellow
- Attributes: Bold
- All terminals since Mac OS X 10.0 support these codes

### Timing Display

All tool operations show elapsed time:
- Format: `(0.15s)` for sub-second precision
- Helps users understand performance
- Useful for debugging slow operations

---

## Testing

All UI components have been tested:

✅ Visual testing framework - Captures and compares terminal output
✅ Tool approval prompts - Clear, simple yes/no prompts
✅ Tool display system - Beautiful output for all 9 tools
✅ CLI commands - /help and /control work correctly
✅ Color coding - Green for success, Red for errors
✅ ASCII compatibility - Works on Mac OS X 10.0+

---

## Future Enhancements

Potential improvements for future versions:

- Progress bars for long-running operations
- Session-based approval ("remember for this session")
- Customizable color schemes
- More visual test coverage
- Tool output truncation for very long results

---

*Generated: 2026-01-16*
*CodeOSX Version: 0.1.0-alpha*
