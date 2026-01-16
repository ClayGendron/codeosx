# CodeOSX: Autonomous Implementation Brief

## Mission
Build a **complete Claude CLI in GNU C89** that runs on Mac OS X 10.0+ (2001-present).

**Timeline**: 12-14 weeks (Phases 0-5)
**Current Phase**: Phase 0 - Foundation & Dependencies (Week 1)
**Progress**: 5% - Documentation complete, ready to begin implementation

## Working Mode: Fully Autonomous

**Continue working until**:
- ✅ Project is 100% complete (Phase 5 finished)
- ⚠️ You reach an impasse requiring user decision
- ⚠️ Critical blocker prevents progress

**Do NOT stop to ask permission** for standard implementation work. Make technical decisions, document them in `DECISIONS.md`, and keep moving forward.

## Key Constraints

- **GNU C89** (`-std=gnu89`) - ANSI C89 core + POSIX extensions for Mac OS X compatibility
  - Allows `inline` keyword (needed for BearSSL)
  - Enables POSIX functions (termios, ioctl, etc.)
  - Must compile with GCC 2.95+
- **Zero dependencies** - Bundle BearSSL + SQLite
- **Binary size** < 200 KB
- **Memory usage** < 5 MB runtime
- **Platform support** - PowerPC, Intel i386/x86_64

## Essential Documents (Read in Order)

1. **CONTRIBUTING.md** - Your workflow guide (session structure, C89 checklist, testing)
2. **Documentation/CODEOSX_IMPLEMENTATION_PLAN.md** - 12-14 week roadmap with detailed tasks
3. **Documentation/PROGRESS.md** - Track daily progress here
4. **Documentation/DECISIONS.md** - Document architectural choices here
5. **Documentation/CODEOSX_ARCHITECTURE.md** - System design reference
6. **Documentation/CODEOSX_BUILD_SYSTEM.md** - Makefile reference
7. **Documentation/CODEOSX_TESTING.md** - Testing strategies

## Session Workflow (from CONTRIBUTING.md)

1. **Start**: Check `PROGRESS.md` for current tasks
2. **Plan**: Use TodoWrite for 2-4 hour task list
3. **Implement**: Code → Test → Commit (every 1-2 hours)
4. **Document**: Update `PROGRESS.md` + `DECISIONS.md` after milestones
5. **Continue**: Move to next task until phase complete

## Current Tasks (Phase 0, Week 1)

```bash
# Day 1-2: Repository Setup
- [ ] Create src/, build/, tests/ directories
- [ ] Create initial Makefile skeleton
- [ ] Create main.c stub

# Day 3-7: BearSSL Integration
- [ ] Download BearSSL 0.6
- [ ] Compile with -std=c89 -pedantic
- [ ] Create test_bearssl.c
- [ ] Verify TLS 1.2 works

# Next: SQLite integration, complete Makefile
```

See `Documentation/CODEOSX_IMPLEMENTATION_PLAN.md` for complete phase breakdown.

## Critical Rules

**GNU C89 Compliance** (verify every commit):
```bash
gcc -std=gnu89 -pedantic -Wall -Wextra -Werror src/*.c
```

**Allowed** (GNU C89 extensions):
- `inline` keyword (needed for BearSSL compatibility)
- POSIX functions (termios, ioctl, etc. for terminal control)
- `//` comments (optional, but `/* */` preferred for consistency)

**Still Forbidden** (strict C89 rules):
- Mid-block declarations (declare at function start only)
- `long long` type (except in SQLite which uses it internally)
- `for (int i = 0; ...)` initialization

**Always**: Test immediately, commit frequently, update PROGRESS.md after sessions

## When to Ask User

Only stop autonomous work for:
- **Architectural choice** with multiple valid approaches
- **Critical blocker** with no clear workaround
- **Platform compatibility** requiring hardware you can't test
- **User preference** needed (performance vs size trade-offs)

Otherwise: Make the decision, document in `DECISIONS.md`, keep building.

## Success Criteria

**Phase 0 Exit** (Week 2):
```bash
make clean && make
./build/codeosx --version
# Output: CodeOSX version 0.1.0-alpha
```

**Final Deliverable** (Week 12-14):
```bash
./build/codeosx
> Read the README file
> Write a test program in C
> Run make && ./test
# Full Claude CLI with multi-agent system working on vintage Mac OS X
```

## Start Here

1. Read **CONTRIBUTING.md** (full workflow)
2. Use TodoWrite to create Phase 0 task list
3. Begin implementation - don't stop until complete or blocked
4. Update PROGRESS.md after each session
5. Reference other docs as needed

**Now begin autonomous implementation. Work through all 5 phases to completion.**
