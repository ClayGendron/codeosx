# Changelog

All notable changes to the CodeOSX project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

---

## [Unreleased]

### Phase 0: Foundation & Dependencies ✅ Complete
- Created directory structure (src/, build/, tests/)
- Integrated BearSSL 0.6 for TLS support (504KB library)
- Integrated SQLite 3.46.1 for persistence (1.4MB library)
- Integrated cJSON for JSON parsing (79KB library)
- Created Makefile with full build system
- All dependencies compile with GNU C89 (-std=gnu89)
- Created stubs: main.c, config.c/h, util.c/h

### Phase 1: Core Infrastructure ✅ Complete
- Implemented configuration system (config.c/h)
  - Environment variable parsing
  - API key validation
  - Default values for all settings
- Implemented HTTP client with BearSSL TLS (http_client.c/h)
  - Socket communication
  - TLS 1.2 handshake
  - POST requests
  - Response parsing
- Integrated cJSON library for JSON operations
- Created interactive CLI with REPL (cli.c/h)
  - Command processing
  - /help, /quit, /exit commands

### Phase 2: Tool System ✅ Complete
- Created dynamic tool registry (registry.c/h)
  - Tool registration system
  - Tool execution framework
  - 11 tools implemented across 6 categories
- File Tools (filesystem.c/h):
  - read_file - Read file contents
  - write_file - Write to files
  - edit_file - String replacement editing
  - list_directory - Directory listing
- Shell Tool (shell.c):
  - bash - Execute bash commands with timeout
  - Pipe redirection for stdout/stderr
  - Exit code capture
- Search Tools (search.c):
  - grep - Regex search across files
  - find_files - Glob pattern file finding
- Todo Tools (todos.c):
  - todos_read - Read from ~/.codeosx/todos.json
  - todos_write - Write to todo list
- User Interaction (ask_user.c):
  - ask_user - Interactive Q&A with multiple choice

### Phase 3: Agent System ✅ Complete
- Implemented agent coordinator (agent.c/h)
  - ReAct loop (Reason + Act) for autonomous task completion
  - Conversation history management
  - Iterative problem solving
  - Tool call parsing and execution
- Integrated tool registry with agent system
- Updated CLI to use agent instead of direct API calls
- All 11 tools registered and available to agent

### Phase 4: Session Management ✅ Complete
- Implemented SQLite-based persistence (session.c/h)
  - Database schema: sessions + messages tables
  - Session CRUD operations
  - Message storage and retrieval
- CLI integration:
  - Auto-create session on startup with timestamp
  - Auto-save user messages
  - Session info display
- Session management functions:
  - session_create, session_load, session_save_message
  - session_load_messages, session_list_all, session_delete

### Phase 5: Polish & Testing 🚧 In Progress
- Documented binary size trade-off (1.2MB final size)
- Updated DECISIONS.md with architectural decisions

---

## Template for Future Releases

```markdown
## [X.Y.Z] - YYYY-MM-DD

### Added
- New features

### Changed
- Changes to existing functionality

### Deprecated
- Soon-to-be removed features

### Removed
- Removed features

### Fixed
- Bug fixes

### Security
- Security improvements
```

---

## Version History (Planned)

- **v0.1.0-alpha**: Phase 0 complete (BearSSL + SQLite building)
- **v0.2.0-alpha**: Phase 1 complete (Basic chat with Claude API)
- **v0.3.0-alpha**: Phase 2 complete (All tools implemented)
- **v0.4.0-alpha**: Phase 3 complete (Multi-agent system)
- **v0.5.0-beta**: Phase 4 complete (Session persistence)
- **v1.0.0**: Phase 5 complete (Production-ready MVP)

---

## [0.0.1] - 2026-01-15

### Added
- Initial project structure
- Documentation system (DECISIONS.md, PROGRESS.md, CONTRIBUTING.md)
- Architecture specification (CODEOSX_ARCHITECTURE.md)
- Implementation plan (CODEOSX_IMPLEMENTATION_PLAN.md)
- Testing strategy (CODEOSX_TESTING.md)
- Build system specification (CODEOSX_BUILD_SYSTEM.md)

### Notes
- Project started: 2026-01-15
- Target platform: Mac OS X 10.0+ (PowerPC & Intel)
- Language: C89/ANSI C
- Goal: Claude CLI with maximum vintage OS compatibility

---

[Unreleased]: https://github.com/yourusername/codeosx/compare/v0.0.1...HEAD
[0.0.1]: https://github.com/yourusername/codeosx/releases/tag/v0.0.1
