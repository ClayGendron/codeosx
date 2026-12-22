# Sizes

Measured on 22 December 2026 on a Mac with Apple silicon, macOS
27.3, Apple clang 21.0.0 (clang-2100.5.3.3), macOS 27.3 SDK, from the
current tree, except where a line gives another date.

## Binary

| Build | Bytes |
|---|---|
| `make` on Apple silicon (arm64) | 123,624 |
| `make release`, arm64 slice (macOS 11 and later) | 123,344 |
| `make release`, x86_64 slice (macOS 10.13 and later) | 114,920 |
| `make CC=gcc-16` on Apple silicon (Homebrew GCC) | 122,808 |
| Linux arm64, GCC 13.3 (Ubuntu 24.04) | 120,456 |
| Linux arm64, clang 18.1 (Ubuntu 24.04), 13 December | 102,160 |
| Linux x86_64, GCC 13.3 (cross-compiled, not run), 13 December | 119,512 |
| Limit for every single-architecture build | under 131,072 (128 KiB) |

The x86_64 slice carries both Network.framework and
SecureTransport code. The Linux figures were measured in an Ubuntu
24.04 container with `make`. Old Mac toolchains have not been measured.

Sections of the arm64 `make` build (`size -m build/codeosx`):

| Section | Bytes |
|---|---|
| `__text` (code) | 75,804 |
| `__cstring` (C strings) | 11,015 |
| `__data` (constant tables, packed strings, data) | 10,800 |
| `__stubs` (calls into system libraries) | 1,620 |
| `__got` (their addresses) | 1,136 |
| `__bss` (zeroed at start, not in the file) | 23,856 |

## Libraries

The arm64 build links `libSystem`, `Security.framework` and, weakly,
`Network.framework` (`otool -L build/codeosx`). CoreFoundation is
named on the link line but dropped because the arm64 build does not
call it. Nothing else is needed at run time; pqpipe, when used, is a
separate program.

## Memory

Measured on 13 December 2026. Peak use for one `-p` request against the real API (with an invalid
key, so the reply is a short error), measured with `/usr/bin/time -l`:

| Provider | Maximum resident set | Peak memory footprint |
|---|---|---|
| Network.framework | 11.8 MB | 3.9 MB |
| pqpipe (CodeOSX only; pqpipe is a separate process) | 6.2 MB | 1.9 MB |

The resident set includes shared system libraries mapped into the
process. Memory grows with the conversation, which is kept in memory
until `/clear` or compaction (`CODEOSX_COMPACT_AT`, 500,000 input
tokens by default).

## pqpipe

pqpipe 0.1.0-dev built with `make` on the same Mac: 79,064 bytes.
