# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/en/1.0.0/); versions follow
[Semantic Versioning](https://semver.org/).

## [Unreleased] - 0.1.0-dev

Nothing has been released yet. This is the state of the tree.

### Tools
- Five tools: `read_file`, `write_file`, `edit_file`, `bash`, `ask_user`.
  Removed `glob`, `grep`, `find_files`, `list_directory`, `todos_read`, `todos_write`.
- Approval is an allowlist (only read-only tools skip it) and prompts show the full command,
  content or diff, with control characters escaped.
- Atomic writes; edits require a prior read and are refused if the file changed on disk.
- `bash`: process group, stdin from /dev/null, merged output, timeout and Ctrl-C kill the whole
  group, head+tail capture, background jobs cannot hang the agent.

### Agent and API
- Transcript kept verbatim (thinking blocks preserved); tool results of a turn sent together.
- `max_tokens`, `pause_turn` and `refusal` stop reasons handled; failed turns rolled back.
- Retries with jittered backoff honoring `retry-after` / `x-should-retry`.
- System prompt with OS, working directory and date; prompt caching; server-side model fallback
  (`CODEOSX_FALLBACKS=0` disables).
- `-p` one-shot mode, `--yes`, `/clear`, `/auto`, `/usage`; Ctrl-C interrupts a turn.

### Network
- New socket/TLS layer with idle timeouts; minimal BearSSL TLS 1.2 profile.
- Strict HTTP/1.1 parsing (chunked, Content-Length), truncation detection.
- Trust anchors: GTS R1/R3/R4 and ISRG X1/X2, plus `CODEOSX_CA_FILE` / `SSL_CERT_FILE`.
- Clear message when the system clock is wrong.

### Build and tests
- One Makefile; BearSSL compiled directly; `-Os` with section GC. 210 KB stripped (was 305 KB).
- `make OLD=1`, `make release` (universal), `make SANITIZE=1`, `make dist`.
- Offline end-to-end tests against a scripted mock API, plus pty tests; CI on Linux (gcc, clang,
  sanitizers) and macOS (universal build).

### Removed
- SQLite and session persistence (conversations live in memory only).
- Unused UI widget framework, old HTTP/TLS client, stale documents and debug files.
