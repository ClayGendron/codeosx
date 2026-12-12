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
  after a refusal (`CODEOSX_FALLBACKS=0` disables); a refusal names its category.
- API version 2026-10-21 and the current models (Opus 5.5, Fable 5.2, Mythos 5.2, Sonnet 5.5,
  Haiku 5.5): `effort` sent explicitly (`CODEOSX_EFFORT`, default `high`), 64K output tokens when
  streaming, `eager_input_streaming` on every tool, no sampling parameters.
- `-p` one-shot mode, `--yes`, `/clear`, `/auto`, `/usage`; Ctrl-C interrupts a turn.
- API key: `ANTHROPIC_API_KEY` first (never saved), then a saved key, else asked once at
  startup (hidden input) and saved in the macOS Keychain (10.6+) or a 0600 key file
  (`CODEOSX_KEY_FILE`); `--logout` removes it. A rejected saved key says how to replace it.
- Long sessions compact: the API summarises older turns once a request's input reaches 500K
  tokens (server-side compaction, `CODEOSX_COMPACT_AT`). Later requests start at the summary
  and the older messages are freed.

### Network
- New socket/TLS layer with idle timeouts; minimal BearSSL TLS 1.2 profile.
- Strict HTTP/1.1 parsing (chunked, Content-Length), truncation detection.
- Trust anchors: GTS R1/R3/R4 and ISRG X1/X2, plus `CODEOSX_CA_FILE` / `SSL_CERT_FILE`.
- Clear message when the system clock is wrong.

### Build and tests
- One Makefile; BearSSL compiled directly; `-Oz`/`-Os` with section GC, no unwind tables or
  stack protector (`HARDEN=1` keeps them). 162 KB stripped on x86_64 Linux (was 305 KB);
  `LTO=1 TLS_SMALL=1` gives 150 KB. Compiler flags are probed, so one Makefile serves GCC 2.95
  through current clang.
- `make OLD=1`, `make release` (universal), `make SANITIZE=1`, `make dist`.
- Fuzz targets (`make fuzz`, `make fuzz-run`; libFuzzer in CI, a portable driver elsewhere) for
  SSE, stream reassembly, HTTP parsing, cJSON, the Markdown renderer and sanitiser, UTF-8
  cleaning and read/edit_file. Fixed what they found: a use-after-free on a `message_delta`
  carrying `content`, JSON bodies misread as SSE, ±DBL_MAX re-serialised as `null`, DEL
  reaching the terminal, and streamed Markdown differing from the whole render
  (see `fuzz/README.md`).
- Offline end-to-end tests against a scripted mock API, plus pty tests; CI on Linux (gcc, clang,
  sanitizers) and macOS (universal build).

### Performance
- Each message is serialised to JSON once and the request is sent as pieces: over a 40-turn
  session, CPU 111 → 9 ms and bytes allocated 126 → 15 MB.
- Keep-alive, TCP_NODELAY, one flush per request, TLS session resumption: 6 turns over
  loopback 550 → 8 ms of network overhead; at 50 ms RTT 1240 → 466 ms.
- SSE streaming: first visible output after ~0.1 s instead of when the whole reply is done.
  `CODEOSX_STREAM=0` falls back to plain JSON.
- `bash` wakes on a SIGCHLD self-pipe and captures output without extra copies; line-based
  `read_file` (518 → 52 µs for 100 KB); faster edits. `CODEOSX_FSYNC` selects durability.
- Trust store built on the first TLS connection with a streaming PEM reader (3.9× faster,
  accepts CRLF bundles); plain-HTTP runs never parse it.
- TLS record layer: portable ChaCha20-Poly1305 offered first, constant-time AES-GCM second,
  no RSA key exchange.
- An untrusted certificate or unreadable CA bundle fails at once instead of being retried.
- Syntax-highlighting keyword tables packed into strings (about 400 fewer relocations).

### Removed
- SQLite and session persistence (conversations live in memory only).
- Unused UI widget framework, old HTTP/TLS client, stale documents and debug files.
