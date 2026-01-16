# CodeOSX Feature Parity Analysis

**Date**: 2026-01-15
**Purpose**: Detailed comparison of features between OpenCode, LionCode, and target CodeOSX implementation

---

## Feature Categories

1. [Core Agent System](#1-core-agent-system)
2. [Tool System](#2-tool-system)
3. [Session Management](#3-session-management)
4. [User Interface](#4-user-interface)
5. [API Integration](#5-api-integration)
6. [Configuration System](#6-configuration-system)
7. [Extensibility](#7-extensibility)
8. [Git Integration](#8-git-integration)
9. [Advanced Features](#9-advanced-features)

---

## 1. Core Agent System

### Multi-Agent Support

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **Primary Agents** | ✅ build, plan | ❌ Single agent only | ✅ build, plan | **HIGH** |
| **Subagents** | ✅ general, explore | ❌ None | ✅ explore | **HIGH** |
| **Agent Switching** | ✅ Tab/Shift+Tab, F2 | ❌ N/A | ✅ `/agent` command | **HIGH** |
| **Subagent Calling** | ✅ Via Task tool | ❌ N/A | ✅ Via task tool | **HIGH** |
| **Custom Agents** | ✅ JSON/Markdown config | ❌ N/A | ❌ Not MVP | LOW |
| **Agent Permissions** | ✅ Per-agent rulesets | ❌ N/A | ✅ Hard-coded (build=full, plan=read-only) | **MEDIUM** |

**CodeOSX Implementation**:
- **Build Agent**: Default, full access, can call explore/plan subagents
- **Plan Agent**: Read-only, for exploration and planning
- **Explore Agent**: Fast search-only subagent (grep, find_files, read_file)
- **Agent Type Enum**: `typedef enum { AGENT_BUILD, AGENT_PLAN, AGENT_EXPLORE } agent_type_t;`

**Missing from OpenCode** (acceptable for MVP):
- Specialized agents (title, summary, compaction)
- Custom agent definitions via config files
- Agent color customization

---

### ReAct Loop

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **Reasoning & Acting** | ✅ Yes | ✅ Yes | ✅ Yes | **HIGH** |
| **Max Iterations** | ✅ Configurable | ✅ 100 (hardcoded) | ✅ 100 default, configurable | **HIGH** |
| **Tool Streaming** | ✅ SSE streaming | ❌ No | ⚠️ Basic SSE (future) | MEDIUM |
| **Error Recovery** | ✅ Retry logic | ✅ Tool errors returned to LLM | ✅ Same as LionCode | **HIGH** |
| **Parallel Tool Calls** | ✅ Experimental batch tool | ❌ Sequential only | ❌ Sequential only | LOW |

**CodeOSX Implementation**:
- Same ReAct loop as LionCode (proven, simple)
- Sequential tool execution (one at a time)
- Tool errors returned as `{error: "message"}` to Claude
- Max iterations configurable via `CODEOSX_MAX_ITERATIONS`

---

## 2. Tool System

### File Operation Tools

| Tool | OpenCode | LionCode | CodeOSX Target | Implementation |
|------|----------|----------|----------------|----------------|
| **read_file** | ✅ 2000 lines default | ✅ 50KB limit | ✅ 50KB limit | `src/tools/filesystem.c::read_file_handler()` |
| **write_file** | ✅ Full file overwrite | ✅ Full file overwrite | ✅ Full file overwrite | `src/tools/filesystem.c::write_file_handler()` |
| **edit_file** | ✅ Exact string replacement | ✅ Exact string replacement | ✅ Exact string replacement | `src/tools/filesystem.c::edit_file_handler()` |
| **list_directory** | ✅ (as List tool) | ✅ Shows file types | ✅ Shows file types | `src/tools/filesystem.c::list_directory_handler()` |
| **glob** | ✅ Pattern matching | ❌ find_files instead | ✅ find_files (glob patterns) | `src/tools/search.c::find_files_handler()` |

**Safety Features** (all implementations):
- Absolute path enforcement
- Path traversal prevention (`..` rejection)
- File size limits

**CodeOSX Specifics**:
- Use POSIX file I/O: `open()`, `read()`, `write()`, `close()`
- Use `dirent.h` for directory listing: `opendir()`, `readdir()`, `closedir()`
- Manual glob pattern matching (no POSIX `glob()` on Mac OS X 10.0)

---

### Search Tools

| Tool | OpenCode | LionCode | CodeOSX Target | Implementation |
|------|----------|----------|----------------|----------------|
| **grep** | ✅ Ripgrep wrapper | ✅ Python regex, 100 results | ✅ POSIX regex, 100 results | `src/tools/search.c::grep_handler()` |
| **find_files** | ❌ (has glob instead) | ✅ Glob patterns, 100 results | ✅ Same as LionCode | `src/tools/search.c::find_files_handler()` |
| **CodeSearch** | ✅ Zen feature | ❌ No | ❌ Not MVP | - |
| **WebSearch** | ✅ Zen feature | ❌ No | ❌ Not MVP | - |

**CodeOSX Implementation**:
- **grep**: Use `<regex.h>` with `regcomp()`, `regexec()`
  - Recursive directory traversal
  - File type filtering (skip binaries: `.jpg`, `.png`, `.exe`, etc.)
  - Case-insensitive option
  - Result limit: 100 matches

- **find_files**: Manual glob pattern matching
  - Recursive `readdir()` traversal
  - Pattern matching: `*`, `?`, `**` (recursive)
  - Result limit: 100 files

---

### Execution Tools

| Tool | OpenCode | LionCode | CodeOSX Target | Implementation |
|------|----------|----------|----------------|----------------|
| **bash** | ✅ Persistent shell sessions | ✅ One-shot with timeout | ✅ One-shot with timeout | `src/tools/shell.c::bash_handler()` |
| **Timeout Support** | ✅ Configurable | ✅ 30s default | ✅ 30s default, configurable | fork() + alarm() |
| **Dangerous Command Blocking** | ✅ Yes | ✅ Yes | ✅ Same patterns as LionCode | Regex pattern matching |

**CodeOSX Implementation**:
```c
/* Fork/exec with timeout */
pid_t pid = fork();
if (pid == 0) {
    /* Child process */
    execl("/bin/sh", "sh", "-c", command, (char *)NULL);
    exit(127);
}

/* Parent: wait with alarm() timeout */
signal(SIGALRM, timeout_handler);
alarm(30);  /* 30 second timeout */
int status;
waitpid(pid, &status, 0);
alarm(0);  /* Cancel alarm */
```

**Blocked Commands** (same as LionCode):
- `rm -rf /`
- `mkfs`
- `dd if=`
- Writes to `/dev/`
- `chmod -R 777 /`
- Fork bombs: `:(){ :|:& };:`

---

### Task Management Tools

| Tool | OpenCode | LionCode | CodeOSX Target | Implementation |
|------|----------|----------|----------------|----------------|
| **TodoWrite** | ✅ Full task management | ✅ todos_write (replace all) | ✅ todos_write | `src/tools/todos.c::todos_write_handler()` |
| **TodoRead** | ✅ Yes | ✅ todos_read | ✅ todos_read | `src/tools/todos.c::todos_read_handler()` |
| **todos_add** | ❌ (uses TodoWrite) | ✅ Add single task | ✅ Add single task | `src/tools/todos.c::todos_add_handler()` |
| **todos_update** | ❌ (uses TodoWrite) | ✅ Update task status | ✅ Update task status | `src/tools/todos.c::todos_update_handler()` |

**Storage**:
- OpenCode: In-memory, in session state
- LionCode: `~/.lioncode_todos.json`
- CodeOSX: `~/.codeosx/todos.json`

**JSON Format** (all):
```json
[
  {
    "content": "Task description",
    "status": "pending|in_progress|completed",
    "activeForm": "Present continuous form"
  }
]
```

---

### User Interaction Tools

| Tool | OpenCode | LionCode | CodeOSX Target | Implementation |
|------|----------|----------|----------------|----------------|
| **AskUserQuestion** | ✅ Rich multi-question UI | ❌ No | ✅ Basic CLI version | `src/tools/ask_user.c::ask_user_handler()` |
| **Multi-select** | ✅ Yes | ❌ N/A | ✅ Yes (numbered checkboxes) | Terminal input parsing |
| **Question Header** | ✅ Yes (chip/tag display) | ❌ N/A | ✅ Yes (bold header) | ANSI formatting |
| **Options Description** | ✅ Yes | ❌ N/A | ✅ Yes (shown below option) | Text wrapping |

**CodeOSX Implementation**:
```
Choose your approach:

Strategy: Which implementation should we use?

1. [ ] Option A
   Description of option A with trade-offs explained.

2. [ ] Option B
   Description of option B with different approach.

3. [ ] Option C
   Description of option C as alternative.

4. [ ] Other (enter custom text)

Enter selection (1-4) or comma-separated for multiple:
```

**Multi-select** (if `multiSelect: true`):
```
Enter selections (comma-separated, e.g. "1,3"): 1,2
```

---

### Subagent Coordination Tools

| Tool | OpenCode | LionCode | CodeOSX Target | Implementation |
|------|----------|----------|----------------|----------------|
| **Task** | ✅ Spawn background agents | ❌ No | ✅ Call subagents (blocking) | `src/agent.c::agent_call_subagent()` |
| **Background Execution** | ✅ Via `run_in_background` | ❌ N/A | ❌ Blocking only | - |
| **Subagent Types** | ✅ general, explore, many more | ❌ N/A | ✅ plan, explore | Hard-coded |
| **Resume Agent** | ✅ Via agent ID | ❌ N/A | ❌ Not MVP | - |

**CodeOSX Task Tool**:
```json
{
  "name": "task",
  "description": "Call a specialized subagent to perform a task...",
  "input_schema": {
    "type": "object",
    "properties": {
      "subagent_type": {"type": "string", "enum": ["plan", "explore"]},
      "description": {"type": "string"},
      "prompt": {"type": "string"}
    },
    "required": ["subagent_type", "prompt"]
  }
}
```

**Implementation**:
1. Build agent calls task tool
2. Agent coordinator creates subagent instance
3. Subagent runs ReAct loop with limited tools
4. Returns result string to build agent
5. Build agent continues with result

---

## 3. Session Management

### Session Persistence

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **Storage Format** | ✅ JSON files | ❌ None (in-memory only) | ✅ SQLite database | **HIGH** |
| **Storage Location** | `~/.opencode/storage/` | ❌ N/A | `~/.codeosx/sessions.db` | **HIGH** |
| **Message History** | ✅ Full history saved | ❌ Lost on exit | ✅ Full history saved | **HIGH** |
| **Session Metadata** | ✅ ID, slug, title, timestamps | ❌ N/A | ✅ ID, title, agent, timestamps | **HIGH** |

**CodeOSX SQLite Schema**:
```sql
CREATE TABLE sessions (
    session_id TEXT PRIMARY KEY,
    parent_session_id TEXT,
    title TEXT NOT NULL,
    agent_type TEXT NOT NULL,
    created_at INTEGER NOT NULL,
    updated_at INTEGER NOT NULL
);

CREATE TABLE messages (
    message_id INTEGER PRIMARY KEY AUTOINCREMENT,
    session_id TEXT NOT NULL,
    role TEXT NOT NULL,
    content TEXT,
    tool_use_json TEXT,
    tool_result_json TEXT,
    created_at INTEGER NOT NULL
);
```

---

### Session Operations

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **Create Session** | ✅ Auto or manual | ❌ Implicit | ✅ Auto on startup | **HIGH** |
| **Load Session** | ✅ By ID or slug | ❌ N/A | ✅ By ID via `/load` | **HIGH** |
| **Save Session** | ✅ Auto-save | ❌ N/A | ✅ Auto-save after each turn | **HIGH** |
| **Fork Session** | ✅ Parent-child relationship | ❌ N/A | ✅ Create child with history copy | **HIGH** |
| **Delete Session** | ✅ Yes | ❌ N/A | ✅ Yes via `/delete` | MEDIUM |
| **List Sessions** | ✅ Yes | ❌ N/A | ✅ Yes via `/list` | MEDIUM |
| **Session Title** | ✅ Auto-generated by AI | ❌ N/A | ✅ Default "New Session", manual rename | MEDIUM |

**CodeOSX CLI Commands**:
- `/save` - Explicitly save current session
- `/load <session_id>` - Load existing session
- `/fork` - Fork current session (creates child)
- `/list` - List all sessions (sorted by updated_at)
- `/delete <session_id>` - Delete session

---

### Session History Management

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **Clear History** | ✅ `/clear` in TUI | ✅ `/clear` | ✅ `/clear` (keeps session) | **HIGH** |
| **Undo/Redo** | ✅ Revert system | ❌ No | ✅ Message removal (DELETE FROM messages WHERE message_id > X) | MEDIUM |
| **Compaction** | ✅ Auto/manual | ❌ No | ❌ Not MVP | LOW |
| **Export Session** | ✅ JSON, Markdown | ❌ No | ⚠️ Future: JSON export | LOW |
| **Import Session** | ✅ JSON | ❌ No | ⚠️ Future: JSON import | LOW |

**CodeOSX Undo** (simple approach):
```sql
-- Remove last N messages
DELETE FROM messages
WHERE session_id = ? AND message_id > (
    SELECT message_id FROM messages
    WHERE session_id = ?
    ORDER BY message_id DESC
    LIMIT 1 OFFSET ?
);
```

---

## 4. User Interface

### CLI/REPL Features

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **Interactive REPL** | ✅ Rich TUI | ✅ Basic CLI | ✅ CLI/REPL (like LionCode) | **HIGH** |
| **Readline Support** | ✅ Yes | ✅ Yes | ✅ Yes (GNU readline or libedit) | **HIGH** |
| **Command History** | ✅ Yes | ✅ ~/.lioncode_history | ✅ ~/.codeosx_history | **HIGH** |
| **Markdown Rendering** | ✅ Rich formatting | ✅ ANSI colors | ✅ ANSI colors (port from LionCode) | **HIGH** |
| **Thinking Indicator** | ✅ Progress spinner | ✅ Animated lion actions | ✅ Simple spinner | MEDIUM |
| **Tool Display** | ✅ Rich formatting | ✅ `* tool_name(args)` | ✅ Same as LionCode | MEDIUM |

**CodeOSX Thinking Indicator**:
```
Thinking...  |
Thinking...  /
Thinking...  -
Thinking...  \
```

Or port LionCode's lion actions:
```
Prowling through code...
Stalking bugs...
Pouncing on solutions...
```

---

### Slash Commands

| Command | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **/help** | ✅ Yes | ✅ Yes | ✅ Yes | **HIGH** |
| **/quit** | ✅ Yes | ✅ Yes | ✅ Yes | **HIGH** |
| **/clear** | ✅ Yes | ✅ Yes | ✅ Yes | **HIGH** |
| **/agent** | ✅ Cycle with Tab | ❌ N/A | ✅ `/agent <build\|plan\|explore>` | **HIGH** |
| **/save** | ✅ Export | ✅ Stub (unused) | ✅ Save session | **HIGH** |
| **/load** | ❌ (via CLI args) | ❌ N/A | ✅ `/load <session_id>` | **HIGH** |
| **/fork** | ✅ Yes | ❌ N/A | ✅ Yes | **HIGH** |
| **/list** | ✅ (in TUI) | ❌ N/A | ✅ List sessions | MEDIUM |
| **/history** | ✅ Message view | ✅ Stub (unused) | ❌ Not MVP | LOW |

---

### Markdown Rendering

| Feature | OpenCode | LionCode | CodeOSX Target | Implementation |
|---------|----------|----------|----------------|----------------|
| **Bold** | ✅ Yes | ✅ `**text**` → ANSI bold | ✅ Same | Port from LionCode |
| **Italic** | ✅ Yes | ✅ `*text*` → ANSI italic | ✅ Same | Port from LionCode |
| **Headers** | ✅ Yes | ✅ Bold + newline | ✅ Same | Port from LionCode |
| **Code Blocks** | ✅ Syntax highlighting (shiki) | ✅ Cyan, indented | ✅ Cyan, indented | Port from LionCode |
| **Inline Code** | ✅ Yes | ✅ Cyan | ✅ Cyan | Port from LionCode |
| **Lists** | ✅ Rich formatting | ✅ Indented | ✅ Indented | Port from LionCode |
| **Tables** | ✅ Yes | ✅ ASCII art | ✅ ASCII art | Port from LionCode |
| **Links** | ✅ Clickable | ✅ Underlined + URL | ✅ Same | Port from LionCode |

**CodeOSX**: Port `lioncode/utils/markdown.py` → `src/markdown.c`
- Same regex patterns for parsing
- Same ANSI escape codes
- Same visible length calculation for tables

---

## 5. API Integration

### Claude API Features

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **POST /v1/messages** | ✅ Yes | ✅ Yes | ✅ Yes | **HIGH** |
| **TLS 1.2** | ✅ Native (Node/Bun) | ✅ Python ssl lib | ✅ BearSSL | **HIGH** |
| **Prompt Caching** | ✅ Yes | ✅ Yes | ✅ Yes | **HIGH** |
| **Streaming (SSE)** | ✅ Full streaming | ❌ No | ⚠️ Basic (future) | MEDIUM |
| **Extended Thinking** | ✅ Yes | ❌ No | ❌ Not MVP | LOW |
| **Anthropic-Version Header** | ✅ 2023-06-01 | ✅ 2023-06-01 | ✅ 2023-06-01 | **HIGH** |

**CodeOSX BearSSL**:
- Embed BearSSL source (~300 files, compiles to ~20KB)
- Embed CA certificates (for api.anthropic.com)
- TLS 1.2 handshake via `br_ssl_client_init_full()`

**Prompt Caching** (same as LionCode):
```json
{
  "system": [
    {
      "type": "text",
      "text": "System prompt...",
      "cache_control": {"type": "ephemeral"}
    }
  ]
}
```

---

### Multi-Provider Support

| Provider | OpenCode | LionCode | CodeOSX Target | Priority |
|----------|----------|----------|----------------|----------|
| **Anthropic Claude** | ✅ Yes | ✅ Yes | ✅ Yes | **HIGH** |
| **OpenAI** | ✅ Yes | ❌ No | ❌ Not MVP | LOW |
| **Google Gemini** | ✅ Yes | ❌ No | ❌ Not MVP | LOW |
| **Others** (20+ providers) | ✅ Yes | ❌ No | ❌ Not MVP | LOW |

**CodeOSX**: Anthropic Claude only for MVP

---

## 6. Configuration System

### Configuration Loading

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **Config Files** | ✅ Multiple locations, merging | ❌ No | ❌ Not MVP | LOW |
| **Environment Variables** | ✅ Yes | ✅ Yes | ✅ Yes | **HIGH** |
| **CLI Arguments** | ✅ Yes | ✅ Yes | ✅ Yes | **HIGH** |
| **JSONC Support** | ✅ Yes (comments, trailing commas) | ❌ N/A | ❌ N/A | LOW |

**CodeOSX Configuration** (environment variables only):
- `ANTHROPIC_API_KEY` - API key (required)
- `CODEOSX_API_HOST` - API hostname (default: api.anthropic.com)
- `CODEOSX_API_PORT` - API port (default: 443)
- `CODEOSX_USE_HTTPS` - Enable HTTPS (default: true)
- `CODEOSX_MODEL` - Claude model (default: claude-sonnet-4-5-20250929)
- `CODEOSX_MAX_TOKENS` - Response limit (default: 4096)
- `CODEOSX_PROMPT_CACHING` - Enable caching (default: true)
- `CODEOSX_MAX_ITERATIONS` - ReAct loop limit (default: 100)
- `CODEOSX_HISTORY_FILE` - History file path (default: ~/.codeosx_history)
- `CODEOSX_SESSION_DB` - Session database path (default: ~/.codeosx/sessions.db)

**CLI Arguments**:
- `--agent <build|plan|explore>` - Start with specific agent
- `--session <session_id>` - Load existing session
- `--proxy <host:port>` - Proxy for TLS 1.2 workaround
- `--no-https` - Use HTTP instead of HTTPS
- `--test-connection` - Test API connection and exit

---

### Agent Configuration

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **Custom Agents** | ✅ JSON/Markdown files | ❌ N/A | ❌ Not MVP | LOW |
| **Agent Prompts** | ✅ Customizable | ✅ Hardcoded | ✅ Hardcoded | MEDIUM |
| **Agent Permissions** | ✅ Per-tool patterns | ❌ N/A | ✅ Per-agent presets | MEDIUM |
| **Agent Temperature** | ✅ Configurable | ❌ Uses model default | ❌ Uses model default | LOW |

**CodeOSX**: Hard-coded agent prompts in `src/agent.c`
- Future: Load from `~/.codeosx/agents/<name>.txt`

---

## 7. Extensibility

### Plugin System

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **Plugin Loading** | ✅ npm packages, local files | ❌ No | ❌ Not MVP | LOW |
| **Plugin Hooks** | ✅ 13+ hooks | ❌ No | ❌ Not MVP | LOW |
| **Custom Tools** | ✅ Via plugins or files | ❌ Hardcoded only | ❌ Hardcoded (MVP) | LOW |
| **Custom Agents** | ✅ Via config | ❌ No | ❌ Not MVP | LOW |

**CodeOSX Future**: External command tools
```json
{
  "tools": {
    "my_tool": {
      "command": ["/path/to/script.sh", "{input}"],
      "description": "Tool description",
      "input_schema": {...}
    }
  }
}
```

Call external script, parse JSON output, return to Claude.

---

## 8. Git Integration

### Git Awareness

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **Detect Repository** | ✅ Yes | ❌ No | ⚠️ Future | MEDIUM |
| **Detect Worktree** | ✅ Yes | ❌ No | ⚠️ Future | MEDIUM |
| **Read .git/config** | ✅ Yes | ❌ No | ⚠️ Future | LOW |
| **Create Commits** | ✅ Via bash tool + prompts | ❌ No | ⚠️ Future | LOW |
| **Branch Management** | ✅ Via bash tool | ❌ No | ⚠️ Future | LOW |

### Git Implementation Options for CodeOSX

**Option 1: Shell out to `git` command** (simplest)
```c
system("git rev-parse --show-toplevel");  /* Detect repo root */
```
**Pros**: Simple, works if git installed
**Cons**: Requires git installation, not guaranteed on old Mac OS X

**Option 2: libgit2 (if compatible with Mac OS X 10.0+)**
```c
git_libgit2_init();
git_repository_open(&repo, ".");
```
**Pros**: Full Git functionality without external dependency
**Cons**: libgit2 may not compile on very old systems (need to verify)

**Option 3: Manual .git parsing** (read-only)
```c
/* Check if .git directory exists */
/* Parse .git/config for repo info */
/* Read .git/HEAD for current branch */
```
**Pros**: Minimal, no dependencies, works everywhere
**Cons**: Read-only, limited functionality

**Recommendation**: **Option 3 for MVP** (manual .git parsing)
- Detect repository root
- Read current branch
- Read remote URLs
- No commit creation (use bash tool + git command)

**Future**: Add Option 2 (libgit2) if compilation on 10.0+ is verified

---

## 9. Advanced Features

### Language Server Protocol (LSP)

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **LSP Support** | ✅ 15+ languages | ❌ No | ❌ Not MVP | LOW |
| **Go to Definition** | ✅ Yes | ❌ No | ❌ Not MVP | LOW |
| **Find References** | ✅ Yes | ❌ No | ❌ Not MVP | LOW |
| **Hover Info** | ✅ Yes | ❌ No | ❌ Not MVP | LOW |

**Rationale**: LSP servers may not run on Mac OS X 10.0-10.3

---

### Model Context Protocol (MCP)

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **MCP Servers** | ✅ Local & remote | ❌ No | ❌ Not MVP | LOW |
| **OAuth Support** | ✅ Yes | ❌ No | ❌ Not MVP | LOW |
| **Dynamic Tools** | ✅ From MCP servers | ❌ No | ❌ Not MVP | LOW |

**Rationale**: MCP requires modern dependencies, not compatible with old OS

---

### Server & Web UI

| Feature | OpenCode | LionCode | CodeOSX Target | Priority |
|---------|----------|----------|----------------|----------|
| **HTTP Server** | ✅ Hono-based | ❌ No | ❌ Not MVP | LOW |
| **Web UI** | ✅ SolidJS | ❌ No | ❌ Not MVP | LOW |
| **Desktop App** | ✅ Tauri | ❌ No | ❌ Not MVP | LOW |
| **WebSocket** | ✅ Yes | ❌ No | ❌ Not MVP | LOW |

**Rationale**: Focus on CLI only for maximum compatibility

---

## Summary: MVP Feature Set for CodeOSX

### Must Have (HIGH Priority)

**Agent System**:
- ✅ Build agent (full access)
- ✅ Plan agent (read-only)
- ✅ Explore subagent (search-only)
- ✅ Agent switching via `/agent` command
- ✅ Subagent calling via task tool

**Tools**:
- ✅ read_file, write_file, edit_file, list_directory
- ✅ bash (fork/exec with timeout)
- ✅ grep, find_files
- ✅ todos_read, todos_write, todos_add, todos_update
- ✅ ask_user (interactive questions)
- ✅ task (call subagent)

**Session Management**:
- ✅ SQLite persistence (sessions.db)
- ✅ Save/load sessions
- ✅ Fork sessions
- ✅ Auto-save after each turn

**CLI/UI**:
- ✅ CLI/REPL with readline
- ✅ Command history (~/.codeosx_history)
- ✅ Markdown rendering (ANSI colors)
- ✅ Thinking indicator
- ✅ Slash commands (/agent, /save, /load, /fork, /clear, /quit)

**API**:
- ✅ Claude API via BearSSL (TLS 1.2)
- ✅ Prompt caching
- ✅ ReAct loop with tools

### Should Have (MEDIUM Priority)

- ⚠️ Basic Git detection (manual .git parsing)
- ⚠️ Session listing (/list)
- ⚠️ Session deletion (/delete)
- ⚠️ Undo (message removal)

### Nice to Have (LOW Priority)

- ❌ LSP integration
- ❌ MCP support
- ❌ Multi-provider support
- ❌ Plugin system
- ❌ Custom agents via config
- ❌ Web UI
- ❌ Streaming responses (SSE)
- ❌ Session export/import

### Out of Scope for MVP

- Desktop app (Tauri)
- TUI (ncurses)
- Advanced Git operations (commits, branches)
- Remote execution
- Telemetry

---

## Implementation Priority Matrix

| Priority | Feature Category | Estimated Effort | Compatibility Risk |
|----------|-----------------|------------------|-------------------|
| 1 | HTTP Client + BearSSL | 2 weeks | MEDIUM (need to test BearSSL on 10.0) |
| 2 | SQLite Session Storage | 1 week | LOW (SQLite very portable) |
| 3 | Agent System (build, plan, explore) | 2 weeks | LOW |
| 4 | File Tools (read, write, edit, list) | 1 week | LOW |
| 5 | Search Tools (grep, find_files) | 1 week | LOW |
| 6 | Shell Tool (bash) | 1 week | LOW |
| 7 | Todo Tools | 3 days | LOW |
| 8 | Ask User Tool | 3 days | LOW |
| 9 | Task Tool (subagent calling) | 1 week | LOW |
| 10 | CLI/REPL with readline | 1 week | LOW |
| 11 | Markdown Renderer | 3 days | LOW |
| 12 | Slash Commands | 2 days | LOW |
| 13 | Configuration (env vars) | 1 day | LOW |
| 14 | Testing & Bug Fixes | 2 weeks | - |

**Total Estimated Effort**: ~12-14 weeks for MVP

---

## Next Steps

1. Review this feature parity analysis
2. Finalize MVP scope (confirm must-haves)
3. See `CODEOSX_IMPLEMENTATION_PLAN.md` for phase breakdown
4. See `CODEOSX_TESTING.md` for testing strategy
