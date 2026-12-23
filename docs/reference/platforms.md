# Supported platforms

CodeOSX is written for every Mac OS X and macOS release from 10.0
(2001) to today, on PowerPC, Intel (i386 and x86_64) and Apple silicon
(arm64).

## What has been run

| Platform | Status |
|---|---|
| macOS 26.5, Apple silicon, Apple clang 17 | Built and tested: `make`, `make test`, the real API through Network.framework and through pqpipe. |
| macOS 27, Apple silicon (GitHub's `xcode-27`), Apple clang | Built with `-Werror` and tested in CI. The program of a release is this one. |
| Linux (Ubuntu, GCC and clang) | Built with `-Werror`, tested, tested under ASan/UBSan, and fuzzed in CI. HTTPS through pqpipe only. |
| Mac OS X 10.7.5, Intel (Core 2 Duo), Apple clang 4.1 and llvm-gcc 4.2 | Built as x86_64 and as i386 with both, and as i386 with `OLD=1`, all with `-Werror`; the offline test suites pass on each (2026-12-22, with Python 2.7 through a small adapter that is not in the tree). `make` uses clang for x86_64; the llvm-gcc and i386 builds are over the [size limit](sizes.md#binary). See the [known problems](tests.md#known-problems). |
| The other versions from 10.0 to 10.15, and PowerPC | Not yet run. The code and the Makefile are written for them, as below. |

## What the code assumes

- C89 with GNU extensions (`-std=gnu89`), so GCC 2.95 (Mac OS X 10.0's
  compiler) can build it. No `long long`, no declarations after
  statements, no C99 library functions.
- Only POSIX calls that Mac OS X 10.0 had. `src/compat.h` lists the
  rules: no `poll()`, no `getline`, `strndup`, `strnlen`, `dprintf`,
  `arc4random_buf`, `clock_gettime` or the `*at()` calls; names are
  resolved with `gethostbyname()` (IPv4).
- The Makefile works with GNU make 3.79 (Mac OS X 10.0) and probes each
  compiler flag before using it.
- Output uses only ASCII and characters that exist in Mac Roman, so
  the terminal looks the same on Mac OS X 10.0. With a non-UTF-8 locale
  everything is plain ASCII.
- `/bin/bash` is used for commands when present, else `/bin/sh` (Mac
  OS X 10.0 and 10.1 have no bash).

## HTTPS by system

| System | Provider | Notes |
|---|---|---|
| macOS 26 and later | Network.framework | TLS 1.3 with X25519MLKEM768. |
| macOS 10.14 to 15, clang build | Network.framework | TLS 1.3, classical key exchange. |
| Mac OS X 10.9 to 10.13, or a GCC build on 10.9 and later | SecureTransport | TLS 1.2. Needs root certificates that trust the API's certificate. |
| Mac OS X 10.2 to 10.8 | SecureTransport, then pqpipe | SecureTransport has no TLS 1.2; `auto` switches to pqpipe. |
| Mac OS X 10.0 and 10.1 (`make SYSTLS=0`) | pqpipe | The SDK has no SecureTransport. |
| Linux and other Unix systems | pqpipe | |

See [HTTPS providers](https.md).

## Builds by system

| System | Command |
|---|---|
| macOS 11 and later | `make`, or a [release](https://github.com/ClayGendron/codeosx/releases) for macOS 27 on Apple silicon |
| macOS 10.13 and later, Intel | `make` |
| Mac OS X 10.4 to 10.12 | `make` |
| Mac OS X 10.2 and 10.3 (GCC 3.x) | `make OLD=1` |
| Mac OS X 10.0 and 10.1 (GCC 2.95) | `make OLD=1 SYSTLS=0` |
| Linux | `make` |

`OLD=1` drops `-Wextra` and section garbage collection, which old
compilers and linkers lack. Old SDKs without `socklen_t` need
`CFLAGS=-DCOMPAT_NO_SOCKLEN_T`. See [Build](build.md).
