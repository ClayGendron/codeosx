# Sizes

Measured on 22 December 2026 on a Mac with Apple silicon, macOS
27.3, Apple clang 21.0.0 (clang-2100.5.3.3), macOS 27.3 SDK, from the
current tree, except where a line gives another date.

## Binary

| Build | Bytes |
|---|---|
| `make` on Apple silicon (arm64) | 123,720 |
| `make release` (arm64, macOS 27) | 123,720 |
| arm64 for macOS 11 and later | 123,424 |
| x86_64 for macOS 10.13 and later | 123,208 |
| `make CC=gcc-16` on Apple silicon (Homebrew GCC) | 121,896 |
| Linux arm64, GCC 13.3 (Ubuntu 24.04) | 122,336 |
| Linux arm64, clang 18.1 (Ubuntu 24.04), 13 December | 102,160 |
| Linux x86_64, GCC 13.3 (cross-compiled, not run), 13 December | 119,512 |
| `make` on Mac OS X 10.7.5 (x86_64, clang 4.1 of Xcode 4.6) | 124,644 |
| The same for i386 (`CC='clang -arch i386'`) | 124,492 |
| Limit for every single-architecture build | under 128,000 (128 KB) |

The x86_64 build carries both Network.framework and
SecureTransport code. The Linux figures were measured in an Ubuntu
24.04 container with `make`. Of the old Mac toolchains only
Xcode 4.6 has been measured. Its other compiler, `CC=gcc` (GCC 4.2 on LLVM),
builds a working program that is over the limit: 128,808 bytes for
x86_64 and 132,832 for i386. So does clang for i386 (`CC="cc -arch i386"`):
128,588 bytes.

Sections of the arm64 `make` build (`size -m build/codeosx`):

| Section | Bytes |
|---|---|
| `__text` (code) | 83,280 |
| `__cstring` (C strings) | 6,211 |
| `__data` (constant tables, packed strings, data) | 14,848 |
| `__stubs` (calls into system libraries) | 1,644 |
| `__got` (their addresses) | 1,152 |
| `__bss` (zeroed at start, not in the file) | 25,688 |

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
