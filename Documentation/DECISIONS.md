# CodeOSX Implementation Decisions

**Purpose**: Document all significant architectural and implementation decisions made during development.

**Format**: Each entry should include the decision, rationale, alternatives considered, and trade-offs.

---

## Decision Template

```markdown
## YYYY-MM-DD: Brief Decision Title
**Decision**: What was decided
**Rationale**: Why this decision was made
**Alternatives Considered**: Other options evaluated
**Trade-offs**: What we gain vs what we sacrifice
**Testing**: How we verified this decision
**Status**: Active | Superseded | Deprecated
```

---

## 2026-12-12: Scope and direction for 0.1

**Decision**: Five tools (`read_file`, `write_file`, `edit_file`, `bash`, `ask_user`); keep the
logo animation (later: the logo is printed once, without animation, so output stays
append-only) and syntax highlighting; claim Mac OS X 10.0 via build-from-source, with official
binaries for modern Macs only (universal arm64 + x86_64); stay on BearSSL TLS 1.2 (superseded
2026-12-13: system TLS, else pqpipe); drop SQLite
without rewriting git history; no session persistence.
**Rationale**: Smallest tool surface that still covers reading, writing, editing, searching (via
bash) and asking. Persistence and extra tools cost size and complexity without changing what
the agent can do.
**Trade-offs**: No resume after exit. Search relies on the BSD/GNU tools present on the machine.
**Status**: Active

## 2026-12-12: Reliability architecture

**Decision**: Append-only verbatim transcript (cJSON), transactional turns, allowlist approval
(superseded: approval was removed and tools run without asking; see the CHANGELOG and
`docs/explanation/security.md`), atomic writes with read-before-write staleness checks, one select()-based wait primitive with
idle deadlines and Ctrl-C everywhere, strict HTTP parsing, offline mock-API tests.
**Rationale**: Every P0 bug found in review (dropped thinking blocks, corrupted history on
errors, alarm() killing the process, partial TLS reads corrupting chunked bodies, glob shell
injection, truncated approval prompts) traced back to the absence of one of these.
**Status**: Active

## 2026-12-12: Measure before optimising

**Decision**: Performance work starts with measurement spikes (bytes moved, allocations,
syscalls, latency, RSS, startup) per subsystem; only measured wins are applied.
**Status**: Active

## 2026-12-12: fork() for the bash tool, not vfork()

**Decision**: Spawn the shell with plain `fork()`.
**Rationale**: `scripts/bench_spawn.c` (spawn `/usr/bin/true` and wait, median of 200) on the
CI runners: macOS arm64 `fork` 1271 µs vs `vfork` 1236 µs with a 2 MB heap, equal at 32 MB,
and `vfork` slower at 256 MB; Linux `fork` +65-80 µs at any heap size. Our heap peaks near
2 MB. `vfork` is deprecated in current macOS SDKs (it broke the `-Werror` build) and its child
shares our memory, so a mistake there corrupts the parent. 35 µs does not pay for that.
**Status**: Active

## 2026-12-12: Save the API key in the Keychain, or a 0600 file

**Decision**: Key order is `ANTHROPIC_API_KEY` (never stored), then the saved key, then ask
once and save. macOS 10.6+ builds use the Keychain (SecItem API); others use
`~/.codeosx/api_key` with mode 0600, refused if others can read it.
**Rationale**: The Keychain encrypts with the user's login secret; that is real encryption.
Without a system keystore, encrypting the file with a key stored on the same disk only
obfuscates it, so the file relies on permissions, as SSH keys and most CLIs do. 10.2-10.5 have
an older Keychain API, but supporting it would mean a third code path.
**Status**: Superseded by 2026-12-13

## 2026-12-13: Save the API key only in the 0600 file, not the Keychain

**Decision**: Every build saves the key in `~/.codeosx/api_key` (mode 0600, refused if others
can read it) or the file `CODEOSX_KEY_FILE` names. The Keychain code and the Security and
CoreFoundation frameworks are gone. (Security and CoreFoundation were linked again later the
same day for the system TLS; see "HTTPS through the system's TLS" below. The key is still not
in the Keychain.)
**Rationale**: A Keychain item's access list names the binary's code signature. Every rebuild
or unsigned build has a new one, so macOS asked for the login password at every start. The file
is protected the way SSH keys are, and behaves the same on 10.0 and on current macOS.
**Status**: Active

## 2026-12-12: Compact long sessions at 500K input tokens, counted by the API

**Decision**: Use the API's threshold compaction (`compact_20260112`, trigger `input_tokens`
500000) on every request; the client never counts tokens. (Later: the threshold is
`CODEOSX_COMPACT_AT`, default 500000, 0 to turn it off, and only models that support
compaction get it.)
**Rationale**: The rule is "compact when Anthropic says we sent more than 500K input tokens".
Threshold compaction is exactly that, decided on Anthropic's own count, in the same request,
with one request field and no extra round trip; on-demand compaction would need a second
request, a summary swap and rules about where it may happen. The response's compaction block
is kept verbatim; later requests start at it and the older messages are freed between turns.
**Status**: Active

## 2026-12-13: HTTPS through the system's TLS, else pqpipe; no bundled TLS

**Decision**: Remove BearSSL, the embedded trust anchors and `CODEOSX_CA_FILE`. HTTPS uses
the operating system's TLS when it can reach the API, and otherwise the separate pqpipe
program, which the user installs. `CODEOSX_TLS=auto|system|pqpipe` (default `auto`): auto
tries the system's TLS and, after a TLS-level failure (protocol version, handshake, trust;
not DNS, connect or timeout) on the first connection, uses pqpipe for the rest of the
session. (As built: on any connection until one through the system's TLS has succeeded.) With no pqpipe, CodeOSX prints how to install it. System TLS is Network.framework
when the compiler has blocks and the target has it (macOS 10.14+, weak-linked), else
SecureTransport on our own socket (10.2+); arm64 builds (11.0+) leave SecureTransport out.
pqpipe runs per connection with a socketpair as stdin/stdout and `-v`; its handshake report on
stderr says when the connection is up and which group it used (`/status`).
**Rationale**: Measured on macOS 26 (Apple clang 17, against api.anthropic.com and against
`openssl s_server -tls1_3 -groups X25519MLKEM768` with a private CA):
- CFStream (CFStreamCreatePairWithSocketToHost + SSL settings), CFHTTPStream and
  SecureTransport all negotiate TLS 1.2 (ECDHE-ECDSA-AES128-GCM) and fail with -9836 against
  a TLS 1.3-only server: on macOS 26 all three are still SecureTransport. TLS 1.3 cannot be
  asked for (`SSLSetProtocolVersionMax(kTLSProtocol13)` returns -9830).
- Network.framework with default parameters negotiates TLS 1.3 (0x0304, suite 0x1302) and
  completes a handshake with the server that only accepts X25519MLKEM768; the server's trace
  shows X25519MLKEM768 offered and selected. This matches Apple's statement that macOS 26
  enables X25519MLKEM768 by default for URLSession and Network.framework.
- Trust for the private CA came from `SecTrustSetAnchorCertificates` in a verify block or after
  `kSSLSessionOptionBreakOnServerAuth`, in probes and a scratch test build only; no keychain
  or trust setting was touched. The shipped code always uses the system's trust evaluation.
- Size: the whole TLS stack cost about 40 KB of content; without it arm64 is 123,416 bytes
  (153,928 before) and x86_64 107,400. Content added over a pqpipe-only build: SecureTransport
  +2.3 KB, Network.framework +4.0 KB (arm64), both together +4.0 KB of x86_64 text.
- Streaming: reads return per TLS record as data arrives with every provider (same timing as
  the BearSSL build, line by line at 0.3 s intervals, measured against a local SSE server).
- Latency of a request to the API (401 with an invalid key): BearSSL 0.10-0.13 s, Network
  0.12 s, SecureTransport 0.10 s, pqpipe 0.09-0.10 s.
**Alternatives Considered**: Keep BearSSL (TLS 1.2 only, no PQ, 40 KB, and our own
certificate code to maintain); bundle pqpipe (the user does not want it bundled); CFStream
(same engine as SecureTransport plus its own DNS and run loop, for nothing); Network.framework
only (would leave 10.9-10.13 and GCC builds without system TLS).
**Trade-offs**: Macs before 10.9 (no TLS 1.2) and non-Apple systems need pqpipe installed. A
corporate TLS-inspecting proxy now works through the system's trust settings rather than
`CODEOSX_CA_FILE` (pqpipe takes `PQPIPE_CA_FILE`). SecureTransport is deprecated; if Apple
removes it, 10.13-target builds lose their fallback (Network.framework covers 10.14+).
Network.framework does not report the key-exchange group, so `/status` shows only the TLS
version for it.
**Testing**: Real API 401 through Network.framework, SecureTransport (`make NW=0`) and pqpipe;
local fallback tests (untrusted certificate, TLS 1.0-only server, TLS 1.3-only server for
SecureTransport) with and without pqpipe; offline e2e tests with a stand-in pqpipe.
**Status**: Active

## 2026-12-13: Documentation in docs/, checked against the code

**Decision**: User and maintainer documentation lives in `docs/`, split into tutorials, how-to
guides, reference and explanation (Diátaxis), as in pqpipe. The README is a short front page.
`make test` first runs `tests/docs.sh`, which compares the docs with the binary and the source:
usage text, `/help`, slash commands, environment variables with defaults and ranges, make
targets, every user-visible message, tool names, model ids, the API version, and relative links.
`Documentation/` keeps this log and the architecture review, linked from `docs/README.md`;
it was not moved because a source comment (`src/tools/shell.c`) refers to this file by path.
**Rationale**: The README had grown to cover everything and had drifted from the code (approval
prompts that no longer existed, old sizes, a vendored cJSON that had been replaced). A check
in `make test` catches that kind of drift in the commit that causes it.
**Trade-offs**: A change to any user-visible message also needs a docs change in the same
commit. The check needs Python 3, as the tests already do.
**Status**: Active

---

_Entries below are historical. Decisions about SQLite, session persistence, the 11-tool set and
the UI widget framework are superseded by the entries above._

## 2026-01-15: Project Initialization

**Decision**: Use phased implementation approach with 5 main phases over 12-14 weeks
**Rationale**:
- Breaks down complex C rewrite into manageable milestones
- Allows for early testing of critical components (BearSSL, SQLite)
- Provides clear deliverables for each phase
**Alternatives Considered**:
- Bottom-up approach (tools first, then agent system)
- Top-down approach (agent system first, stub tools)
**Trade-offs**: Phased approach requires more upfront planning but reduces integration risk
**Testing**: Each phase has defined deliverables and success criteria
**Status**: Superseded (2026-12-12: the phased plan is done; scope is set by "Scope and direction for 0.1")

---

## 2026-01-15: Documentation System

**Decision**: Three-tier documentation approach (DECISIONS.md, PROGRESS.md, todos.json)
(superseded; the current approach is "Documentation in docs/, checked against the code",
2026-12-13)
**Rationale**:
- DECISIONS.md captures "why" decisions
- PROGRESS.md tracks "what" was completed
- todos.json manages "what's next" dynamically
**Alternatives Considered**:
- Single DEVELOPMENT.md file
- GitHub Issues/Projects
**Trade-offs**: Multiple files require discipline to maintain, but provide better organization
**Testing**: Files created and templates established
**Status**: Superseded (2026-12-12: PROGRESS.md and todos.json are gone; ROADMAP.md, CHANGELOG.md and this file remain; 2026-12-13: see "Documentation in docs/, checked against the code")

---

## Decisions Log

<!-- New decisions will be added below in reverse chronological order -->

## 2026-01-15: GNU C89 Instead of Strict C89

**Decision**: Use `-std=gnu89` instead of `-std=c89` for compilation
**Note (2026-12-13)**: Still in force: every file is built with `-std=gnu89`. The reasons below
were about BearSSL, which has since been removed; the SQLite and BearSSL tests it mentions no
longer exist. The Makefile does not pass `-pedantic`.
**Rationale**:
- BearSSL 0.6 uses `static inline` functions extensively in headers
- The `inline` keyword is not available in strict C89 (ANSI C89)
- GNU C89 includes the `inline` extension while maintaining C89 compatibility
- GCC on Mac OS X 10.0+ supports GNU C89 extensions
- This is a minimal deviation from strict C89 with practical benefits
**Alternatives Considered**:
- Use older BearSSL version (0.5 or earlier) - may have TLS compatibility issues
- Define macro to remove `inline` keywords - complex and error-prone
- Use C99 mode - breaks compatibility with very old compilers
- Use OpenSSL instead of BearSSL - too large (~2MB vs 504KB)
**Trade-offs**:
- Gain: Can use BearSSL 0.6 with modern TLS 1.2 support
- Gain: Clean compilation without modifying BearSSL source
- Sacrifice: Slightly less strict C89 compliance (but still very compatible)
- Sacrifice: May need to verify on very old GCC 2.95 (Mac OS X 10.0-10.3)
**Testing**:
- Compiled successfully with `gcc -std=gnu89 -pedantic -Wall -Wextra`
- BearSSL test passed (test_bearssl.c)
- SQLite test passed (test_sqlite.c)
- Full build successful with 34KB binary
**Status**: Active

## 2026-01-15: BearSSL 0.6 for TLS Support

**Decision**: Use BearSSL 0.6 as the TLS/SSL library
**Rationale**:
- Small footprint: 504KB compiled library vs 2MB+ for OpenSSL
- Modern TLS 1.2 support
- Clean C implementation with no external dependencies
- Well-maintained and security-focused
**Alternatives Considered**:
- OpenSSL: Too large, overkill for our needs
- mbedTLS: Larger than BearSSL, more complex
- No TLS: Not viable for Claude API (requires HTTPS)
**Trade-offs**:
- Gain: Excellent size/functionality ratio (504KB)
- Gain: Active maintenance and security updates
- Sacrifice: Requires GNU C89 for inline keyword support
- Sacrifice: May need patching for very old GCC 2.95
**Testing**:
- Successfully compiled on macOS 14+ with Clang
- Initialized SSL client context (test_bearssl.c passed)
- Library created: build/libbearssl.a (504KB)
**Status**: Superseded by 2026-12-13 (system TLS, else pqpipe)

## 2026-01-15: SQLite 3.46.1 for Session Storage

**Decision**: Use SQLite 3.46.1 amalgamation for session persistence
**Rationale**:
- Single-file amalgamation (sqlite3.c) simplifies integration
- Latest version includes performance improvements and bug fixes
- Compiles cleanly with GNU C89
- Well-tested and stable
**Alternatives Considered**:
- Older SQLite 3.6.x for better old OS compatibility - outdated, missing features
- Custom flat-file storage - reinventing the wheel, error-prone
- No persistence - poor user experience
**Trade-offs**:
- Gain: Robust, proven database engine
- Gain: SQL interface for complex queries
- Sacrifice: 1.4MB library size (but still under budget)
- Sacrifice: May have compatibility issues on very old OS versions
**Testing**:
- Successfully compiled with -std=gnu89
- In-memory database test passed (test_sqlite.c)
- Library created: build/libsqlite3.a (1.4MB)
**Status**: Superseded (2026-12-12: SQLite and session persistence were dropped; see "Scope and direction for 0.1")

---

## 2026-01-15: Binary Size Trade-off

**Decision**: Accept 1.2MB binary size with static SQLite linking
**Rationale**:
- Original 200KB budget was ambitious for a full-featured Claude CLI
- Static linking of dependencies (BearSSL 504KB + SQLite 1.4MB) is necessary for portability
- Core application code (~2,600 LOC) is reasonably small
- Modern Macs have abundant storage, vintage Macs can spare a few MB
- Trade convenience (single binary, no dependencies) for size
**Alternatives Considered**:
- Dynamic linking to system SQLite - not available on all target OS versions
- Remove session persistence - poor user experience
- Use custom flat-file storage - increases code complexity, error-prone
- Compress binary with UPX - adds complexity, may break on some OS versions
**Trade-offs**:
- Gain: Full persistence with robust SQL database
- Gain: Single self-contained binary
- Gain: Works on all target platforms (Mac OS X 10.0+)
- Sacrifice: Binary size increased from 188KB to 1.2MB
- Sacrifice: Longer download time on slow connections
**Testing**:
- Binary compiles and links successfully
- Session database initialization works
- Sessions created and messages saved successfully
**Status**: Superseded (2026-12-12: without SQLite the binary is about 160 KB; 2026-12-13:
without BearSSL, 123,544 bytes on arm64, and every single-architecture build must stay under
128 KiB, checked by `make size`)
**Impact**: Low - Storage is not a constraint on target systems
