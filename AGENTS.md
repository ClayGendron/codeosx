# CodeOSX: Autonomous Implementation Brief

## Mission
Build a **complete Claude CLI in GNU C89** that runs on Mac OS X 10.0+ (2001-present).

## Key Constraints

- **GNU C89** (`-std=gnu89`) - ANSI C89 core + POSIX extensions for Mac OS X compatibility
  - Allows `inline` keyword (GNU C89)
  - Enables POSIX functions (termios, ioctl, etc.)
  - Must compile with GCC 2.95+ (`make OLD=1`)
- **Zero dependencies** - no bundled libraries. HTTPS uses the system's TLS
  (Network.framework, SecureTransport), else the separate, user-installed pqpipe program
  (https://github.com/ClayGendron/pqpipe). Never bundle TLS code or pqpipe.
- **Binary size** < 128 KiB (131072 bytes) per single-architecture build (`make size`)
- **Memory usage** < 5 MB runtime
- **Platform support** - PowerPC, Intel i386/x86_64, Apple silicon arm64

## Essential Documents (Read in Order)

1. **CONTRIBUTING.md** - Workflow, code rules, testing
2. **docs/README.md** - Documentation index (tutorials, how-to, reference, explanation)
3. **ROADMAP.md** - What is done and what is next
4. **Documentation/DECISIONS.md** - Architectural choices; add new ones here
5. **docs/reference/source-layout.md** - Every source file, and how a turn flows
6. **docs/reference/build.md** - Make targets and variables
7. **docs/reference/tests.md** - Test suites, the docs check, CI

## Critical Rules

**GNU C89 Compliance** (verify every commit):
```bash
make CFLAGS=-Werror && make size && make test
```
(The Makefile compiles `src/*.c` and `src/tools/*.c` with `-std=gnu89 -Wall -Wextra`.)

**Allowed** (GNU C89 extensions):
- `inline` keyword
- POSIX functions (termios, ioctl, etc. for terminal control)
- `//` comments (optional, but `/* */` preferred for consistency)

**Still Forbidden** (strict C89 rules):
- Mid-block declarations (declare at function start only)
- `long long` type
- `for (int i = 0; ...)` initialization

**Always**: Test immediately, commit frequently, update CHANGELOG.md, and update docs/ for
anything user-visible (`make test` checks the docs against the code)
