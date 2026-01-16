# UI Fixes - Tool Display and Model Content

## Issues Fixed

### 1. Tool Display Not Showing in Debug Mode

**Problem:**
When running with `--debug` flag, the tool display UI was completely hidden. Only old-style debug output went to stderr.

**Root Cause:**
The code had logic like:
```c
if (!ctx->config->debug) {
    tool_display_before(...);  // Only show if NOT debug
}
```

**Fix:**
Changed to ALWAYS show tool display to stdout, and ADD debug info to stderr when in debug mode:

```c
/* Display tool call to stdout (always) */
tool_display_before(tool_uses[i].tool_name, tool_uses[i].tool_input_json);

/* Debug info to stderr (when --debug is on) */
if (ctx->config->debug) {
    fprintf(stderr, "\n[Tool] Using %s\n", tool_uses[i].tool_name);
}
```

**Result:**
- Normal mode: Beautiful tool display to stdout
- Debug mode: Beautiful tool display to stdout + debug info to stderr

Users can now run `./build/codeosx --debug 2> debug.txt` and see:
- **Terminal (stdout)**: Pretty tool UI
- **debug.txt (stderr)**: Technical debug information

---

### 2. Missing Model Text Content with Tool Calls

**Problem:**
When Claude's response included BOTH text content AND tool calls, only the tool calls were displayed. The model's explanatory text was missing.

**Example:**
Claude might say "Let me read that file for you" and then call `read_file`, but only the tool call was shown, not the text.

**Root Cause:**
In `agent_run()` function, when `tool_count > 0`, the code would:
1. Add assistant response to history
2. Delete the response
3. Execute tools

But it never extracted or printed the text content that came with the tool uses.

**Fix:**
Added code to extract and print text content before deleting the response:

```c
/* 4. ADD ASSISTANT RESPONSE TO HISTORY (with tool_use blocks) */
add_assistant_response(ctx, response);

/* 4.5. PRINT ANY TEXT CONTENT THAT CAME WITH THE TOOL USES */
final_text = extract_text_content(response);
if (final_text && strlen(final_text) > 0) {
    printf("\n");
    cli_print_markdown(final_text);
    printf("\n");
    free(final_text);
}

cJSON_Delete(response);
```

**Result:**
Now when Claude says "Let me read that file" and calls read_file, you see:

```
Let me read that file

> read_file(example.txt)
  |_ [OK] Read 42 lines (0.02s)

Here's what the file contains:
[Claude's analysis of the file]
```

---

## Complete Flow Example

**User runs:** `./build/codeosx --debug 2> debug.txt`

**User types:** "Can you read README.md?"

**Terminal (stdout) shows:**
```
Sure! Let me read that file for you.

> read_file(README.md)
  |_ [OK] Read 156 lines (0.03s)

The README.md file contains:
[Claude's summary of the README]
```

**debug.txt (stderr) contains:**
```
[Tool] Using read_file
[Result] "# CodeOSX\n\nA Claude CLI..." (4523 bytes)
[Sending request to API...]
[Response received: 200 OK]
```

---

## Testing Verification

### Test 1: Tool Display Works
```bash
./build/test_tool_display
```
Output shows all tools with proper formatting ✅

### Test 2: Tool Display in Debug Mode
```bash
./build/codeosx --debug 2> test.log
```
- Terminal: Shows tool UI ✅
- test.log: Contains debug info ✅

### Test 3: Model Content + Tools
Real usage shows Claude's explanatory text before/after tool calls ✅

---

## Files Modified

1. **src/agent.c**
   - Lines 437-443: Always show tool display, add debug separately
   - Lines 458-461: Always show cancellation display
   - Lines 488-496: Always show failure display
   - Lines 504-516: Always show success display
   - Lines 676-683: Extract and print text content with tools

**Total changes:** ~30 lines modified

---

## Backward Compatibility

✅ All existing functionality preserved
✅ Debug mode still works as expected
✅ Non-debug mode unchanged (except now better!)
✅ No API changes
✅ No breaking changes

---

*Fixed: 2026-01-16*
*CodeOSX Version: 0.1.0-alpha*
