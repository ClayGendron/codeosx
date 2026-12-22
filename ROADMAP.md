# CodeOSX Roadmap: the most minimal agentic CLI for every Mac

## Status (2026-12-21)

| Milestone | State |
|---|---|
| M0 Truth and hygiene | **Done.** Dead code, SQLite, unused UI widgets and stale docs deleted from the tree (history kept, per decision 5). CI added. Documentation rewritten as `docs/`, checked against the code by `make test`. |
| M1 Stop the bleeding | **Done.** Every P0 item below is fixed: new `net.c`/`http.c`/`api.c`, rewritten `bash`, verbatim transcript, stop-reason handling, transactional turns, clock check. Two M1 items were later replaced: the allowlist approval (tools now run without asking) and the CA bundle support (BearSSL removed; the system's trust settings or pqpipe's apply). |
| M2 Testable offline | **Done.** `tests/e2e.py` (98 tests) and `tests/test_stream.py` (111 tests: the e2e suite over SSE plus 16 streaming tests), also run under ASan/UBSan in CI; 8 fuzz targets in `fuzz/`; `tests/docs.sh` checks the docs. All of them pass on macOS 27.3. |
| M3 Get small | **Done.** 2026-12-13: BearSSL removed (HTTPS through the system's TLS, else pqpipe). `make` on arm64: 123,544 bytes; `make release` slices: arm64 123,968, x86_64 111,640. Every single-architecture build must stay under 128 KiB (131,072 bytes), checked by `make size`, `make release` and CI. Logo and syntax highlighting kept (decision 2). |
| M4 Modern API client | **Done.** Retries, caching, server-side fallback, compaction, effort, `-p`, SSE streaming. No `--resume`: sessions are deliberately not persisted. |
| M5 Every Mac | **Started.** 2026-12-21, Mac OS X 10.7.5 on an Intel iMac: builds with clang 4.1 (64-bit) and llvm-gcc 4.2 (64-bit and i386), and both Python suites passed on all three builds, except one streaming test that was too large for its time limit (since fixed) and one pseudo-terminal test that fails now and then. Nothing has run yet on the other versions from 10.0 to 10.15, on PowerPC or with GCC 2.95. |
| M6 Ship v0.1.0 | **Not started.** No release, no `SECURITY.md`. |
| M7 Side quests | Not started. "The 128K Club" is moot: the default build already fits. "A kinder clock error" is partly done (`the system clock is wrong: set the correct date and time`). |

Open, in rough order:

- Run on the other old Macs (M5; 10.7.5 is done): build with `make OLD=1` on 10.0 to 10.3, with
  `make` on 10.4 to 10.12, and talk to the API through pqpipe there.
- Fix or explain the streaming test timeout above.
- Test the tree of 21 December on the 10.7.5 iMac again (background jobs, sub agents, `edit` with
  several changes): it was last tested there before them.
- Small display gaps: an `edit` whose changes cancel out shows no diff and does not say that nothing
  changed; `Press Ctrl-C again to exit` is not wrapped on words in a window under 30 columns.
- `SECURITY.md` with the threat model of tools that run without asking (the docs page
  `docs/explanation/security.md` is a start).
- Release v0.1.0 (M6), following `docs/how-to/maintain-release.md`.

### Performance phase

After M1 the goal is every knob that lowers latency, memory and size. Each area gets a
measurement spike first (bytes moved, allocations, syscalls, time to first byte, RSS, startup),
then only the changes the numbers justify: request JSON path, network/TLS (keep-alive, session
resumption, buffer sizes), binary/startup/memory, tool execution, and SSE streaming.

Results (x86_64 Linux, measured by the spikes before and after each change):

| Area | Before | After |
|---|---|---|
| Request JSON, 40-turn session | 111 ms CPU, 126 MB allocated, 3.6 MB peak heap | 9 ms, 15 MB, 1.7 MB |
| Network, 6 turns, loopback | 550 ms | 8 ms |
| Network, 6 turns, 50 ms RTT | 1240 ms | 466 ms |
| First visible output (long reply) | 20.0 s (whole reply) | 0.10 s (streaming) |
| `bash` spawn (`fork`, 2 MB heap, macOS arm64) | — | 1.27 ms; `vfork` saved 35 µs, so it was dropped |
| `read` 100 KB | 518 µs | 52 µs |
| `edit` 10 MB | 19 ms | 9 ms |
| Untrusted certificate | 12.8 s of retries | 7 ms, clear error |
| Binary (stripped) | 210 KB | 162 KB; without BearSSL (2026-12-13) 123,544 bytes arm64 (`make`), 111,640 x86_64 (`make release` slice) |

Still unverified: builds with GCC 2.95. (Cipher order and session resumption were BearSSL
questions; BearSSL is gone.)

---

_The rest of this document was written 2026-11-25 from a full review of `main` at `e7259c9`,
and is kept as the plan of record. It describes the project as it was then: BearSSL, eleven
tools, approval prompts. Sizes below were measured on x86_64 Linux with GCC 13. The status
table above is what is true now; items below marked "Superseded" were replaced later._

---

## 1. Where the project stands today

**It works.** `make` builds cleanly from a fresh clone, BearSSL is vendored, and the binary
runs. It has an 11-tool ReAct loop, an inline TUI with markdown and syntax highlighting,
tool approval prompts, and an arrow-key `ask` UI. SQLite was already removed from the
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

_(Sources are in §9. This section is a summary so the plan stands on its own.)_

### 5.1 What other minimal agents leave out

| Agent | Size and shape | Tools | Deliberately omitted |
|---|---|---|---|
| **mini-swe-agent** | ~100 lines of Python | `bash` only, with no tool-calling API. Each command runs in a fresh subprocess. | Everything else. It still scores >74% on SWE-bench Verified and is the reference harness for the "Bash Only" leaderboard. |
| **Pi** (Zechner) | Small TypeScript core with a system prompt under 1K tokens | read, write, edit, bash (grep/find/ls are opt-in) | MCP, sub-agents, plan mode, permission popups, todos, background bash. All of it is left to extensions. |
| **nanocode** | ~250 lines in one stdlib-only file | read, write, edit, glob, grep, bash | Everything else |
| **aider** | Large | No tool calls for edits. The model writes text diffs, and a ~1K-token repo map supplies context. | Tool calling |
| **Codex CLI / opencode / Claude Code** | Large | Rich | Nothing, but each has a *permission model* worth copying (below). |

**Takeaways for CodeOSX**

- **The industry floor is read, write, edit, and bash, and bash alone is viable.** The
  Anthropic-defined `text_editor_20250728` covers read, write, and edit in a single tool
  (`view`/`create`/`str_replace`/`insert`). So **`bash` + editor gives the Pi tool set in two
  tool definitions, with zero schema bytes in the binary.** That's the recommendation.
- **The evidence on bash-only versus dedicated tools is mixed.** A 2026 ablation found pass rates
  "statistically tied," while an 11,700-run study found structured tools improve *consistency*.
  The pragmatic answer matches Anthropic's guidance: use bash for breadth, plus a dedicated
  editor because it can be gated, diffed, and checked for staleness.
- **Permissions:** Codex pairs a sandbox mode (read-only, workspace-write, full) with an approval
  policy. On macOS it uses **Seatbelt** (`sandbox-exec`, which exists from 10.5). opencode and
  Claude Code use per-tool allow/ask/deny rules where *deny always wins*. For CodeOSX:
  - Editor `view` auto-allowed. Writes and `bash` ask, with "a" meaning always for this session.
  - A `--yolo` flag.
  - Later, an optional `sandbox-exec` workspace-write profile on 10.5 and newer. It's cheap
    hardening with no code in the binary beyond an `execv` prefix.
- **Pi's system prompt is under 1K tokens.** CodeOSX should aim for **under 600** and keep it
  frozen for the whole session, because that's what keeps the prompt cache and thinking blocks
  valid.

### 5.2 Messages API facts a hand-rolled client must get right

- **SSE event order:** `message_start` → (`content_block_start`, deltas, `content_block_stop`)×N
  → `message_delta` (stop_reason, usage) → `message_stop`.
  - `ping` can arrive anywhere.
  - **An `error` event (for example `overloaded_error`) can arrive *after* HTTP 200.** The stream
    parser has to treat it as a retryable failure and roll back the turn.
  - Unknown event types must be ignored, which is what makes the client forward-compatible.
- **Tool input** arrives as `input_json_delta.partial_json` fragments. Concatenate them and parse
  once at `content_block_stop`.
- **Stop reasons:** `end_turn`, `tool_use`, `max_tokens`, `stop_sequence`, `pause_turn` (resend
  as is, without adding "continue"), and `refusal` (HTTP 200, with `stop_details`; never run
  that turn's tools).
- **Retries:** retry 408/409/429/5xx/529 and connection errors with backoff, and honor
  `retry-after` (seconds) and `x-should-retry`. A spend-cap 429 has no `retry-after` and never
  recovers, so show the message and stop.
- **Turns:** send all `tool_result` blocks of a turn in **one** user message.
- **Caching:** use the top-level `cache_control: {type: "ephemeral"}`, with at most 4 breakpoints.
  The minimum prefix is 512 tokens on the newest models, and the order is tools → system →
  messages. Writes cost 1.25×, reads about 0.1×.
- **History is append-only.** Current models bind `thinking` blocks to the exact preceding
  prefix. Editing the system prompt, the tool list, or any earlier message makes them invalid,
  and that can be a 400. **This rules out client-side truncation of old tool results.** Use
  server-side compaction (beta) or context editing instead.
- **Current-model rules:** forced `tool_choice` (`any`/`tool`), assistant prefill, and
  disabled thinking all return 400 on the newest models. `anthropic-version: 2026-10-21` rejects
  `temperature`/`top_p`/`top_k`, which CodeOSX doesn't send.
- **Unknown:** which TLS versions and ciphers api.anthropic.com accepts. No public report was
  found, and this review's container is behind an intercepting proxy. **Action item (M1):** run
  `openssl s_client -connect api.anthropic.com:443 -tls1_2` from an open network and record the
  negotiated suite in DECISIONS.md.

### 5.3 TLS: BearSSL is the right call for v0.1, but build a seam

*Superseded 2026-12-13: BearSSL is gone. HTTPS uses the system's TLS (Network.framework,
SecureTransport) or the separate pqpipe program (TLS 1.3 + X25519MLKEM768); see
Documentation/DECISIONS.md.*

- BearSSL's last release is **0.6 (2018)**. It supports TLS 1.0–1.2 only, and TLS 1.3 has been
  "planned" for years. curl dropped its BearSSL backend in 2025 because of the missing TLS 1.3.
  It is still the smallest correct, constant-time, C89-friendly client, and it handshakes fine
  today. This was verified here: TLS 1.2 with ECDHE-RSA-CHACHA20-POLY1305 over X25519, through
  the proxy, using the CA-bundle path.
- **The risk:** if api.anthropic.com ever drops TLS 1.2, every shipped binary dies.
  **The hedge:** keep TLS behind a 5-function interface in `net.c` (`connect`, `read`, `write`,
  `close`, `error`) so the backend can be swapped. These are the candidates:
  - **Crypto Ancienne (cryanc):** TLS 1.3, and the *only* library found that explicitly supports
    gcc 2.95 on Mac OS X 10.0/10.1. But it has **no ECDSA**, and Anthropic's GTS Root R4 chain is
    ECDSA P-384, so it can't verify that chain today. Its certificate checking is also weak.
  - **wolfSSL `--enable-c89`:** a vendor-claimed ~60 KB TLS 1.3 client with minimal X.509.
    Proper verification, but a heavier build.
  - **tlse:** a single file, but TLS 1.3 client support is "experimental".
  - **Mbed TLS 3:** needs C99, so it's out for old compilers.
- BearSSL needs `<stdint.h>`, which may be missing on 10.0/10.1. Ship a fallback `compat/stdint.h`
  that's used only when the compiler lacks one.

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
  *(Superseded: approval was later removed; tools run without asking.)*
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
  *(Superseded 2026-12-13: no CA bundle or embedded roots; the system's trust settings or
  pqpipe's roots and `PQPIPE_CA_FILE` apply. The clock message remains.)*

### M2: Make it testable offline (≈2 days)
- Give `http.c` and `api.c` a transport interface so tests can feed canned bytes, including
  chunk boundaries split at every offset, truncated streams, and garbage.
- Make `CODEOSX_USE_HTTPS=0` (plain HTTP to localhost) real, then add a **scripted mock API
  server** (about 100 lines of Python, CI only) for end-to-end agent tests: tool loop, retry on
  529, `max_tokens` cut-off, Ctrl-C mid-stream, resume.
- Add libFuzzer targets for the HTTP, SSE, and JSON tool-input parsers (Linux CI).
- Turn the current `test-unit` into an opt-in `make test-live` that runs only when a key is set.

### M3: Get small (≈2–3 days)
- **Tool set (decided):** `read`, `write`, `edit`, `bash`, `ask`. Drop
  `grep`, `find_files`, `glob`, `list_directory` and `todos_*` (bash covers search).
- Plain-text tool results. Compact (`PrintUnformatted`) request JSON, built once.
- Delete the unused `src/ui/` widgets. Keep the logo animation and syntax highlighting
  (decided). *(The logo is now printed once, without animation: output is append-only.)*
- Use the BearSSL minimal profile and compile only the BearSSL files it needs (no `make` inside
  BearSSL, no `T0Comp.exe` or tools). *(Superseded 2026-12-13: BearSSL removed.)*
- Flags: `-Os`, `-ffunction-sections -fdata-sections` plus `-Wl,-dead_strip` (Apple ld) or
  `--gc-sections`, and strip `-x`. The CI gate becomes **≤ 130 KB** on x86_64 and arm64.
  *(Done: the gate is under 128 KiB, 131,072 bytes, per single-architecture build.)*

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
  *(Token usage is on `/status`; there is no `/cost`.)*
- `-p "prompt"` one-shot mode (non-interactive, exit code reflects success). No `--resume`:
  the conversation lives in memory and is gone when the program exits (decided).

### M5: Every Mac (≈1 week, mostly toolchains and hardware)
- `compat.h` and a `make CC=… ARCH=…` matrix; see §7.
- Universal `lipo` packaging plus thin binaries, with ad-hoc codesign for arm64.
- Real-hardware or emulator smoke tests: QEMU `mac99` with 10.4/10.5 PPC, a Snow Leopard VM for
  i386 and x86_64, and current macOS on arm64.

### M6: Ship v0.1.0
- GitHub Release with per-arch tarballs, SHA-256 sums, and install instructions (including the
  Gatekeeper quarantine note for modern macOS).
- `SECURITY.md` with an honest threat model: the agent runs commands as you, approval is the
  boundary, and prompt injection from files you read is possible. *(Approval is gone; see
  `docs/explanation/security.md`.)*
- A 30-second demo GIF: the same binary on Tiger PPC and on macOS 26 arm64.

**Definition of "ready to share":** a fresh clone gives `make` with no warnings, and the binary
is ≤ 130 KB and runs on at least one PPC, one Intel, and one Apple Silicon Mac. CI is green, with
no known P0 issues and a README with nothing false in it.

### M7: Side quests (just for fun, after v0.1.0)
None of these block a release. They're here because they'd be fun to build and fun to show.

- **The Cheetah Run.** Find a real Mac OS X 10.0 machine (dead PRAM battery and all), build
  with `make OLD=1` and the native cc, and have CodeOSX fix one of its own bugs on it. Commit
  the fix from that machine, and put the photo in the README.
- **The 128K Club.** An opt-in `make TINY=1` build without the logo and syntax tables that fits
  in 131,072 bytes, the same amount of RAM as the original Macintosh 128K. Decision 2 still
  holds: the default build keeps both. *(Moot: since 2026-12-13 the default build fits.)*
- **Hall of Shavings.** A `SIZES.md` that CI appends to whenever a commit makes the binary
  smaller: date, commit, bytes saved, and who did it. Biggest single cut wins bragging rights.
- **A kinder clock error.** When the clock reads 1970 or 2001, say so in plain words: "It's
  1970 on this Mac. The PRAM battery has probably died; set the date and try again."
  *(Partly done: `the system clock is wrong: set the correct date and time`.)*
- **The G3 benchmark.** Time-to-first-token on a 233 MHz beige G3 next to an M-series Mac,
  both in the release notes. Losing by a lot is the point.

---

## 7. Mac build matrix

No single toolchain spans 2001–2026. The plan is to build each slice with the newest toolchain
that still targets it, then `lipo` the slices together.

| Slice | Toolchain | Deployment target | Where it builds |
|---|---|---|---|
| arm64 | Current Xcode / clang | macOS 11.0 (the arm64 floor) | GitHub Actions `macos-latest` |
| x86_64 (modern) | Current Xcode / clang | 10.13 (accepted with a warning by Xcode 26; Xcode 27 reportedly moves to 12.0, so pin the Xcode version) | GitHub Actions |
| x86_64 + i386 (legacy) | Xcode 3.2.6 on Snow Leopard, 10.4u/10.5 SDK | 10.4 (i386) / 10.5 (x86_64) | Snow Leopard VM, manual or a self-hosted runner |
| ppc (G3/G4/G5) | Xcode 3.2.6 or 2.5 (GCC 4.0) on Leopard/Tiger | 10.4 (or 10.3.9 with GCC 3.3) | Real PPC hardware or QEMU `mac99` |
| ppc for 10.0–10.3 | Apple cc (gcc 2.95 / 3.1 / 3.3) on the machine itself | Native | "Build from source": `make` must work with the native cc |

Rules that keep this matrix working:

- **One Makefile using only GNU make 3.79 features** (Apple's developer tools shipped GNU
  make from 10.0 on): `ifdef`/`ifeq`, `$(shell)`, `$(wildcard)`. No generated headers at build
  time (the trust-anchor header is generated once and committed).
- **`compat.h`** is the only place that does feature detection:
  - `%zu` → cast to `unsigned long`, with `%lu`.
  - `socklen_t` typedef (it appeared in 10.2 or 10.3).
  - `gethostbyname()` always, and `getaddrinfo` only behind `#ifdef`.
  - `select()` everywhere, never `poll()`. Apple's poll has been broken on ttys and `/dev` nodes
    for years.
  - Fallback `stdint.h`.
  - The MacPorts legacy-support list as a checklist of what's missing before 10.7: `getline`,
    `strndup`, `strnlen`, `dprintf`, `arc4random_buf`, `clock_gettime`, and `*at()`. Simply
    never use any of them.
- **Randomness:** BearSSL seeds from `/dev/urandom`. Whether it exists on 10.0 is unverified, so
  check it on real hardware. Fall back to an *error*, never to a weak seed. *(Obsolete for
  CodeOSX: it has no TLS code. pqpipe has the same question.)*
- **Old Macs often have a dead PRAM battery,** which means a clock set to 1970/2001 and failed
  certificate validation. Detect `time() < build date` and print a clear instruction rather than
  "TLS error 54".
- **Slow CPUs:** a G3 does ECDHE plus RSA/ECDSA verification in well under a second, but
  timeouts must be *idle* timeouts (no bytes for N seconds), not total ones.
  (Crypto Ancienne's README warns that a 25 MHz 68030 took 22 s per TLS 1.2 transaction.)
- **arm64 binaries must be signed.** Apple ld ad-hoc signs automatically. After `lipo`, re-run
  `codesign -s - -f`. Users downloading through a browser will hit Gatekeeper quarantine;
  document the `xattr -d com.apple.quarantine` workaround.

---

## 8. Decisions (answered 2026-12-12)

1. **Tool set:** `read`, `write`, `edit`, `bash`, `ask`.
2. **TUI:** keep the logo animation and syntax highlighting. They stay, and are skipped
   automatically when output is not a terminal. *(The logo is now static.)*
3. **Oldest OS:** claim Mac OS X 10.0. The code is written so it compiles on the machine itself
   (`make OLD=1` with the native cc); official release binaries target modern Macs only
   (universal arm64 macOS 11+ and x86_64 10.13+, `make release`).
4. **TLS:** stay on BearSSL (TLS 1.2). *Superseded 2026-12-13: the system's TLS, else pqpipe.*
5. **SQLite:** dropped from the tree; git history is **not** rewritten.
6. **Sessions:** no persistence. Nothing is written to disk about the conversation.
7. **Performance:** after the hardening work, measure everything (spikes) and take every knob
   that improves latency, memory and size.

---

## 9. Sources

- mini-swe-agent: https://github.com/SWE-agent/mini-swe-agent · https://www.swebench.com/bash-only.html
- Pi: https://lucumr.pocoo.org/2026/1/31/pi/
- nanocode: https://deepwiki.com/1rgs/nanocode
- aider edit formats and repo map: https://aider.chat/docs/more/edit-formats.html · https://aider.chat/docs/repomap.html
- Codex sandboxing: https://developers.openai.com/codex/concepts/sandboxing
- opencode permissions: https://opencode.ai/docs/permissions
- Claude Code permission modes: https://code.claude.com/docs/en/permission-modes
- Tool-surface studies: https://arxiv.org/abs/2405.15793 · https://arxiv.org/abs/2607.10569 ·
  https://www.microsoft.com/en-us/research/publication/the-devil-is-in-the-interface-evaluating-how-tool-architecture-shapes-coding-agent-behavior/
- Anthropic API docs:
  - Streaming: https://platform.claude.com/docs/en/build-with-claude/streaming
  - Errors: https://platform.claude.com/docs/en/api/errors
  - Prompt caching: https://platform.claude.com/docs/en/build-with-claude/prompt-caching
  - Stop reasons: https://platform.claude.com/docs/en/api/handling-stop-reasons
  - Compaction: https://platform.claude.com/docs/en/build-with-claude/compaction
  - Context editing: https://platform.claude.com/docs/en/build-with-claude/context-editing
- Xcode deployment floors: https://developer.apple.com/xcode/system-requirements · https://mjtsai.com/blog/2026/09/01/ending-the-golden-era-for-backward-compatible-apps/
- Legacy Mac build tooling: https://github.com/macports/macports-legacy-support · https://github.com/mistydemeo/tigerbrew · https://github.com/tpoechtrager/osxcross
- macOS poll() bugs: https://daniel.haxx.se/blog/2016/10/11/
- BearSSL status: https://bearssl.org/changelog.html · https://daniel.haxx.se/blog/2025/06/11/
- BearSSL custom client profile: https://cgit.freebsd.org/src/plain/contrib/bearssl/samples/custom_profile.c
- TLS alternatives: https://github.com/classilla/cryanc · https://github.com/eduardsui/tlse · https://www.wolfssl.com/?p=48314

Some research pages (bearssl.org, mariozechner.at, osxcross) were blocked from the research
environment. Those claims come from mirrors or search snippets and are marked as uncertain
where it matters.
