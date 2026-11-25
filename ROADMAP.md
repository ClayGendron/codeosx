# CodeOSX Roadmap: the most minimal agentic CLI for every Mac

_Written 2026-11-25 from a full review of `main` at `e7259c9`. Sizes below were measured on
x86_64 Linux with GCC 13; Mach-O numbers will differ slightly, but the proportions hold._

---

## 1. Where the project stands today

**It works.** `make` builds cleanly from a fresh clone, BearSSL is vendored, and the binary
runs. It has an 11-tool ReAct loop, an inline TUI with markdown and syntax highlighting,
tool approval prompts, and an arrow-key `ask_user` UI. SQLite was already removed from the
*build* in `d0043a9`.

**It is not ready to share yet.** Three kinds of problem stand in the way:

| Area | Finding |
|---|---|
| Repo weight | `src/sqlite/` (9.3 MB, unused), `src.old/` (3.2 MB, including a second copy of BearSSL), `Makefile.old`, `src/cli.c.corrupted`, `src/cli.c.from_old`, `CLEANUP_BACKUP_LIST.txt`, `hello_world.md`, `cli_ui_reference.txt`, 14 planning docs (about 6,400 lines, mostly stale), and 4 debug READMEs in `tests/`. The `.git` pack is 8 MB. |
| Docs truth | The README still claims SQLite sessions, a 1.2 MB binary, 10 tools (there are 11), and "empty trust anchors" (there are now 2 pinned roots). It tells you to download BearSSL, which is already vendored, and its default model is outdated. |
| Dead weight in the binary | About 5,000 lines of `src/ui/` widgets (block, list, gauge, input, confirm, dropdown, message, frame, layout, viewport) are compiled and tested, but the app never calls them. The UI tests pass (22/22) while covering only unused code. |
| Tests | The "unit" tests (`make test-unit`) are live-API integration tests and fail without a key. Nothing tests HTTP parsing, JSON building, or tool behavior offline. |
| Build | There are about 50 warnings. No CI. No size tracking. |

### Binary size today (stripped, x86_64)

| Build | Size |
|---|---|
| Current `make` (`-O2`, no gc, stripped) | 305 KB |
| Same sources, `-Os -ffunction-sections -fdata-sections -Wl,--gc-sections` | **223 KB** |
| └ of which BearSSL (`br_ssl_client_init_full`) | ~115 KB |
| └ of which app code (cJSON 19K, syntax 15K, cli 12K, filesystem 10K, ui_* …) | ~110 KB |

These BearSSL profiles were measured in isolation with a tiny harness:

| BearSSL profile | text |
|---|---|
| `br_ssl_client_init_full` (every suite, every curve, TLS 1.0–1.2) | 115 KB |
| **Minimal: TLS 1.2 only, ECDHE-{ECDSA,RSA} + {AES-128-GCM, ChaCha20-Poly1305}, all EC curves, RSA/ECDSA verify** | **80 KB** |
| Floor: ChaCha20 + X25519 only | 75 KB (an extra 5 KB isn't worth the compatibility risk) |

---

## 2. Bugs and hardening findings (ranked)

### P0: security

1. **Shell injection in `glob`, with no approval.** `tool_glob` (`src/tools/filesystem.c:845-854`)
   interpolates the model-supplied `pattern` and `path` into `find "%s" -name "%s"` and runs it
   with `popen()`. `glob` is not in the approval list (`src/tool_approval.c`), so a pattern like
   `x" -o -exec rm -rf ~ {} + -o -name "` runs unapproved. Any prompt-injected file the agent
   reads could trigger it.
2. **Approval is opt-out for anything that isn't named.** `approval_needs_approval()` is a
   denylist of 3 tool names. Every new tool is auto-approved by default. It should be an allowlist
   of read-only tools.
3. **Pinned trust anchors with no escape hatch** (`src/certs.c`). Only GTS Root R4 and
   GlobalSign R1 are trusted, and GlobalSign R1 **expires 2028-01-28**. Any CA change at
   Anthropic, and any TLS-intercepting corporate proxy, bricks every shipped binary. The
   container this review ran in is itself behind such a proxy. No CA-file override exists.

### P0: reliability

4. **A bash timeout kills CodeOSX itself.** `tool_bash` calls `alarm()` with no `SIGALRM` handler
   (`src/tools/shell.c:141`), and the default action is to terminate the *parent*. It also drains
   stdout to EOF before it reads stderr, so a child that writes more than a pipe buffer to stderr
   deadlocks. The child inherits the TTY's stdin, so interactive commands hang. No process group
   is used, so grandchildren survive. There are 2×64 KB stack buffers, and output is truncated
   silently.
5. **Chunked response bodies get corrupted.** `read_chunked_body` (`src/http.c:144`) calls
   `tls_read()` once and then advances by the full `chunk_size`, but `br_sslio_read` returns
   *at most* one record (about 16 KB). The fix is `br_sslio_read_all`.
6. **No read timeout.** `sock_read` (`src/tls.c:53`) loops on 100 ms `select()` forever. A stalled
   server hangs the CLI permanently. Only `connect` has a 30 s limit.
7. **Ctrl-C kills the process.** There is no `SIGINT` handling, so you can't cancel a turn, and the
   terminal can be left in raw mode or on the alternate screen.
8. **The history can be corrupted on error paths.** If a request fails, or the iteration limit is
   reached, the transcript is left ending in a user/tool_result turn with no assistant reply.
   Turns aren't transactional.
9. **Thinking blocks are dropped.** `add_assistant_response` keeps only `text` and `tool_use`.
   Current Claude models return `thinking` blocks that must be sent back **unchanged**. Under the
   API's history-editing check, a mangled transcript can produce a 400.
10. **`stop_reason` is ignored.** A `max_tokens` cut-off mid-`tool_use` runs a truncated tool
    call, and `refusal` isn't handled. `max_tokens` is 4096, which is too low for real edits.
11. **No retries.** 429, 529 (overloaded), 5xx, and dropped connections are all fatal. Neither
    `retry-after` nor `x-should-retry` is honored.

### P1: correctness and quality

12. **No system prompt at all.** The model doesn't know the OS, the cwd, or how to use the tools.
13. **Config is ignored.** `CODEOSX_MAX_ITERATIONS` has no effect (the loop is hard-coded to 10),
    and so do `CODEOSX_USE_HTTPS` and `prompt_caching`.
14. **Tool results are pretty-printed JSON wrappers** (`{"success": true, "stdout": …}` via
    `cJSON_Print`). That wastes tokens on every call, and plain text is better for the model.
15. **The request JSON is built, printed, re-parsed, and printed again** on every turn
    (`send_api_request`).
16. **No streaming.** The user stares at a spinner for the whole generation, and long turns on
    current models can run for minutes.
17. **Unbounded context.** Nothing manages growth.
18. **Old-OS portability hazards.** `%zu` (`agent.c`, `http.c`) is not in pre-C99 libc printf.
    `write()`/`fread()` return values are ignored. `gethostbyname()` is IPv4 only (acceptable
    for 10.0, but it should go through a compat shim).

---

## 3. High-level vision

> **One file. One dependency. Every Mac since 2001.**
> A ~120 KB binary that talks to Claude over TLS, runs four tools, and never corrupts your
> terminal, your files, or its own transcript.

What "minimal" means here, as design rules:

- **Minimal tools.** Use `bash` plus a file editor, which is the shape Claude is trained on.
  "Start with bash for breadth; promote to a dedicated tool only when you need to gate, render,
  audit, or parallelize." The edit tool earns its place through staleness checks and diffs that
  can be rendered and approved. `grep`, `find`, `glob`, `list_directory`, and the todos become
  `bash` calls. Claude's API offers **Anthropic-defined** tools (`bash_20250124` and
  `text_editor_20250728`) that need *no JSON schema* in the binary or in the prompt. That means
  fewer bytes and fewer tokens.
- **Minimal state.** No database. The conversation is an **append-only** list of raw API content
  blocks. That's what the API's history-editing rules require anyway, and it serializes for
  free to a JSONL file for `--resume`.
- **Minimal UI.** Line-oriented, streaming text with an optional ANSI touch. It works in a 10.0
  Terminal.app, over `ssh`, in `script(1)`, and piped (`codeosx -p "…" | tee`). Raw mode is
  used only for single-keystroke approvals.
- **Minimal context work on the client.** Context management is delegated to the server
  (compaction and context editing) instead of being reimplemented in C. One stable system
  prompt and the top-level `cache_control` give prompt caching at almost no code cost.
- **Hardening means behaving well under adversity.** Slow or flaky networks, wrong clocks on old
  Macs, TLS-intercepting proxies, huge or binary tool output, Ctrl-C at any moment, and a model
  that emits truncated or hostile tool input.

---

## 4. Low-level architecture target

```
main.c     args, signals (SIGINT/SIGWINCH/SIGPIPE), one-shot vs REPL        ~250 LOC
agent.c    loop, append-only transcript (cJSON array of raw blocks),
           stop_reason handling, approval gate, JSONL save/resume           ~450
api.c      request builder, SSE stream parser, retry/backoff, usage         ~450
net.c      connect (deadline), BearSSL minimal profile, idle timeouts,
           CA bundle loading (embedded roots + SSL_CERT_FILE)               ~400
http.c     tiny HTTP/1.1: status, headers, chunked + content-length         ~250
tools.c    bash (fork/exec, pgid, poll both pipes, deadline, SIGKILL,
           head+tail truncation), editor (view/create/str_replace/insert,
           path checks, atomic write via temp+rename)                       ~600
term.c     tty detect, raw mode for y/n/a, ANSI on/off, width               ~200
render.c   streaming markdown-lite (bold, code fences, headings)            ~250
compat.h   snprintf/%zu/socklen_t/getaddrinfo shims for 10.0–10.3           ~80
cJSON.c    kept (battle-tested; gc-sections drops the unused half)
bearssl/   vendored, compiled with only the needed files
```

The core targets about **3,000 LOC** outside cJSON and BearSSL, down from about 13,000 today.
The pure parts (HTTP parsing, SSE parsing, transcript building, editor ops, truncation) take
**no I/O**, so they can be unit-tested and fuzzed offline.

**Network loop rule:** every blocking point goes through one `select()` helper that takes a
*deadline*, checks a `volatile sig_atomic_t interrupted`, and ticks the spinner. That single
helper fixes items 4, 6, and 7 and keeps the spinner working.

**Size budget per architecture slice (stripped):**

| Component | Today | Target |
|---|---|---|
| BearSSL | 115 KB | 80 KB |
| cJSON | 19 KB | ~12 KB after gc |
| App (agent/api/net/http/tools/term/render) | ~90 KB | 30–40 KB |
| **Total** | **223 KB** (best flags) / 305 KB (current) | **≤ 130 KB** (stretch: ≤ 110 KB) |

A 4-way universal binary (ppc, i386, x86_64, arm64) is the sum of its slices, so ship thin
per-arch binaries alongside it. Don't use UPX: it trips antivirus scanners and breaks arm64 code
signing.

---

## 5. Industry research

_(See §8 for sources. Summarized here so the plan stands on its own.)_

<!-- RESEARCH -->

---

## 6. Milestones

Each milestone is shippable on its own and ends with green CI.

### M0: Truth and hygiene (≈1 day)
- Delete `src/sqlite/`, `src.old/`, `Makefile.old`, `src/cli.c.corrupted`, `src/cli.c.from_old`,
  `CLEANUP_BACKUP_LIST.txt`, `hello_world.md`, `cli_ui_reference.txt`, `tests/test_sqlite.c`,
  `tests/test_bearssl.c`, and the debug READMEs in `tests/`.
- Fold `Documentation/` (14 files) into `README.md`, `ARCHITECTURE.md`, and `DECISIONS.md`.
  Keep CHANGELOG and CONTRIBUTING, trimmed.
- Rewrite the README so every claim is true and checked against the binary.
- Add CI (GitHub Actions): macOS arm64 and x86_64 builds, a Linux build with ASan/UBSan, `-Werror`,
  and a **size report and size gate** posted on every PR.
- *Optional, your call:* rewrite git history to purge the 9 MB SQLite blob before going public,
  which takes the clone from about 8 MB to under 2 MB. Do this only before anyone else has
  cloned the repo.

### M1: Stop the bleeding (P0 fixes, ≈2–3 days)
- Remove `popen` from `glob` (or delete the tool; see M3). Make approval an **allowlist**.
- Rewrite `bash`: `/dev/null` stdin, `setpgid`, both pipes drained under one `select()` with a
  deadline, `killpg(SIGTERM)` then `SIGKILL`, a capped head+tail capture
  (`…[N bytes truncated]…`), and heap buffers.
- `br_sslio_read_all` for chunks. Idle and total deadlines on every socket op.
- `SIGINT` cancels the current turn (a second press exits). Restore the terminal on every exit
  path (`atexit` plus signal handlers).
- Transactional turns: snapshot the transcript length and roll back on failure.
- Store assistant content **verbatim** (cJSON array) and replay it unchanged. Thinking blocks are
  preserved for free.
- Check `stop_reason`: `max_tokens` with a pending tool_use means don't run it, so retry with more
  room. `refusal` means stop and show the reason. `pause_turn` means resend.
- Add CA bundle support: `SSL_CERT_FILE` / `CODEOSX_CA_FILE`, plus `/etc/ssl/cert.pem` when it's
  present, plus the embedded roots (add ISRG X1 and a second GTS root, and drop sole reliance on
  GlobalSign R1). Print a clear message when the clock is before the build date.

### M2: Make it testable offline (≈2 days)
- Give `http.c` and `api.c` a transport interface so tests can feed canned bytes, including
  chunk boundaries split at every offset, truncated streams, and garbage.
- Make `CODEOSX_USE_HTTPS=0` (plain HTTP to localhost) real, then add a **scripted mock API
  server** (about 100 lines of Python, CI only) for end-to-end agent tests: tool loop, retry on
  529, `max_tokens` cut-off, Ctrl-C mid-stream, resume.
- Add libFuzzer targets for the HTTP, SSE, and JSON tool-input parsers (Linux CI).
- Turn the current `test-unit` into an opt-in `make test-live` that runs only when a key is set.

### M3: Get small (≈2–3 days)
- **Tool set:** `bash` + `str_replace_based_edit_tool` (both Anthropic-defined), with `ask_user`
  as an optional third tool. Drop `grep`, `find_files`, `glob`, `list_directory`, `read_file`,
  `write_file`, and `todos_*` (the editor covers view and create).
- Plain-text tool results. Compact (`PrintUnformatted`) request JSON, built once.
- Delete the unused `src/ui/` widgets and the logo animation. Put syntax highlighting behind
  `make FEATURES=highlight` (off by default).
- Use the BearSSL minimal profile and compile only the BearSSL files it needs (no `make` inside
  BearSSL, no `T0Comp.exe` or tools).
- Flags: `-Os`, `-ffunction-sections -fdata-sections` plus `-Wl,-dead_strip` (Apple ld) or
  `--gc-sections`, and strip `-x`. The CI gate becomes **≤ 130 KB** on x86_64 and arm64.

### M4: A modern API client (≈3 days)
- **SSE streaming**: render text deltas live. Accumulate `input_json_delta` per block, parse
  strictly when the block ends, and return `INVALID_JSON` to the model on failure. Treat `ping`
  events as the idle-timeout heartbeat.
- **Retries:** exponential backoff with jitter on 408/409/429/5xx/529 and on connection errors,
  honoring `retry-after` and `x-should-retry`. Cap the attempts and keep Ctrl-C able to interrupt.
- **Prompt caching:** a frozen system prompt (OS, arch, cwd, date, all fixed per session) plus the
  top-level `cache_control`. Show `cache_read_input_tokens` with `--verbose` so cache misses are
  visible.
- **Context:** send server-side compaction (beta) so that long sessions survive with zero client
  code. Append the full `response.content` back to the transcript every time.
- **Defaults:** `anthropic-version: 2026-10-21`. The default model is `claude-opus-5-5`, set with
  `CODEOSX_MODEL` (`claude-sonnet-5-5` and `claude-haiku-5-5` are cheaper alternatives).
  Streaming uses `max_tokens` 64000. Show token usage and estimated cost on `/cost`.
- `-p "prompt"` one-shot mode (non-interactive, exit code reflects success) and `--resume`
  from JSONL.

### M5: Every Mac (≈1 week, mostly toolchains and hardware)
- `compat.h` and a `make CC=… ARCH=…` matrix; see §7.
- Universal `lipo` packaging plus thin binaries, with ad-hoc codesign for arm64.
- Real-hardware or emulator smoke tests: QEMU `mac99` with 10.4/10.5 PPC, a Snow Leopard VM for
  i386 and x86_64, and current macOS on arm64.

### M6: Ship v0.1.0
- GitHub Release with per-arch tarballs, SHA-256 sums, and install instructions (including the
  Gatekeeper quarantine note for modern macOS).
- `SECURITY.md` with an honest threat model: the agent runs commands as you, approval is the
  boundary, and prompt injection from files you read is possible.
- A 30-second demo GIF: the same binary on Tiger PPC and on macOS 26 arm64.

**Definition of "ready to share":** a fresh clone gives `make` with no warnings, and the binary
is ≤ 130 KB and runs on at least one PPC, one Intel, and one Apple Silicon Mac. CI is green, with
no known P0 issues and a README with nothing false in it.

---

## 7. Mac build matrix

<!-- MATRIX -->

---

## 8. Decisions for the maintainer

1. **Tool set.** Should it be strictly `bash` + editor (recommended), or keep `ask_user` (the
   arrow-key UI is genuinely nice) and/or `grep`/`glob` as approval-free read-only tools?
2. **TUI.** Should it be line-oriented streaming only (recommended for size and old terminals),
   or keep the logo animation, syntax highlighting, and alternate screen as compile-time
   features?
3. **Oldest supported OS for official binaries.** Should official binaries target 10.4 Tiger and
   up, with 10.0–10.3 as "build from source on the machine" (recommended), or claim 10.0
   officially?
4. **TLS.** Should it stay on BearSSL TLS 1.2 (smallest, proven, needs only TLS 1.2 on the
   server side), or plan for a TLS 1.3-capable library as a hedge?
5. **History rewrite.** Should the history be rewritten to drop the SQLite blob before
   publicizing (a smaller clone, but it breaks existing clones and forks)?
