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
logo animation and syntax highlighting; claim Mac OS X 10.0 via build-from-source, with official
binaries for modern Macs only (universal arm64 + x86_64); stay on BearSSL TLS 1.2; drop SQLite
without rewriting git history; no session persistence.
**Rationale**: Smallest tool surface that still covers reading, writing, editing, searching (via
bash) and asking. Persistence and extra tools cost size and complexity without changing what
the agent can do.
**Trade-offs**: No resume after exit. Search relies on the BSD/GNU tools present on the machine.
**Status**: Active

## 2026-12-12: Reliability architecture

**Decision**: Append-only verbatim transcript (cJSON), transactional turns, allowlist approval,
atomic writes with read-before-write staleness checks, one select()-based wait primitive with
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
**Status**: Active

## 2026-12-12: fork() for the bash tool, not vfork()

**Decision**: Spawn the shell with plain `fork()`.
**Rationale**: `scripts/bench_spawn.c` (spawn `/usr/bin/true` and wait, median of 200) on the
CI runners: macOS arm64 `fork` 1271 µs vs `vfork` 1236 µs with a 2 MB heap, equal at 32 MB,
and `vfork` slower at 256 MB; Linux `fork` +65-80 µs at any heap size. Our heap peaks near
2 MB. `vfork` is deprecated in current macOS SDKs (it broke the `-Werror` build) and its child
shares our memory, so a mistake there corrupts the parent. 35 µs does not pay for that.
**Status**: Active

---

## 2026-01-15: Documentation System

**Decision**: Three-tier documentation approach (DECISIONS.md, PROGRESS.md, todos.json)
**Rationale**:
- DECISIONS.md captures "why" decisions
- PROGRESS.md tracks "what" was completed
- todos.json manages "what's next" dynamically
**Alternatives Considered**:
- Single DEVELOPMENT.md file
- GitHub Issues/Projects
**Trade-offs**: Multiple files require discipline to maintain, but provide better organization
**Testing**: Files created and templates established
**Status**: Active

## 2026-12-12: fork() for the bash tool, not vfork()

**Decision**: Spawn the shell with plain `fork()`.
**Rationale**: `scripts/bench_spawn.c` (spawn `/usr/bin/true` and wait, median of 200) on the
CI runners: macOS arm64 `fork` 1271 µs vs `vfork` 1236 µs with a 2 MB heap, equal at 32 MB,
and `vfork` slower at 256 MB; Linux `fork` +65-80 µs at any heap size. Our heap peaks near
2 MB. `vfork` is deprecated in current macOS SDKs (it broke the `-Werror` build) and its child
shares our memory, so a mistake there corrupts the parent. 35 µs does not pay for that.
**Status**: Active

---

## Decisions Log

<!-- New decisions will be added below in reverse chronological order -->

## 2026-01-15: GNU C89 Instead of Strict C89

**Decision**: Use `-std=gnu89` instead of `-std=c89` for compilation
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
**Status**: Active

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
**Status**: Active

## 2026-12-12: fork() for the bash tool, not vfork()

**Decision**: Spawn the shell with plain `fork()`.
**Rationale**: `scripts/bench_spawn.c` (spawn `/usr/bin/true` and wait, median of 200) on the
CI runners: macOS arm64 `fork` 1271 µs vs `vfork` 1236 µs with a 2 MB heap, equal at 32 MB,
and `vfork` slower at 256 MB; Linux `fork` +65-80 µs at any heap size. Our heap peaks near
2 MB. `vfork` is deprecated in current macOS SDKs (it broke the `-Werror` build) and its child
shares our memory, so a mistake there corrupts the parent. 35 µs does not pay for that.
**Status**: Active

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
**Status**: Active
**Impact**: Low - Storage is not a constraint on target systems
