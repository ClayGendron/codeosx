# Build system

One `Makefile` builds CodeOSX with any C compiler from GCC 2.95 to
current clang, using only GNU make 3.79 features (the make of Mac OS X
10.0). Compiler and linker flags are probed: a flag the compiler does
not accept is left out.

## Targets

| Target | What it does |
|---|---|
| `all` | The default. Builds `build/codeosx`: size-optimised, stripped, and on arm64 ad-hoc signed. Objects go to `build/obj/`. |
| `install` | Builds, then copies `build/codeosx` to `PREFIX/bin/codeosx`, by default `/usr/local/bin/codeosx` (`sudo make install`). The new file takes the place of the old one in one step (`scripts/install.sh`), so a CodeOSX that is running goes on undisturbed. |
| `test` | Builds, then runs the docs check (`tests/docs.sh`) and the offline tests (`tests/run.sh`). Needs Python 3; no network or API key. See [Tests](tests.md). |
| `test-docs` | Builds, then runs only the docs check. |
| `size` | Prints the binary's size and segments. Fails when a single-architecture binary is 128,000 bytes (128 KB) or more. A universal binary is not checked. |
| `release` | What a release has, for Apple silicon and macOS 27 (`RELEASE_MACOS` in the `Makefile`); needs the SDK of that macOS. Cleans, builds `build/codeosx`, fails if it is 128,000 bytes or more, and packs it with the license into `build/codeosx-VERSION-macos-arm64.tar.gz`, with its SHA-256 sum beside it. See [Make a release](../how-to/maintain-release.md). |
| `dist` | `git archive` of the committed `HEAD` (not the working tree) into `build/codeosx-VERSION.tar.gz`. |
| `fuzz` | Builds the fuzz targets into `build/fuzz/`, with AddressSanitizer and UBSan where the compiler has them. Test code only. |
| `fuzz-run` | Runs each fuzz target for `FUZZ_SECONDS`; stops at the first crash. |
| `fuzz-check` | Runs each fuzz target once over its committed corpus (seeds and regressions). |
| `clean` | Removes `build/`. |

CodeOSX is one file, so you can also copy `build/codeosx` where you
want it. See [Install CodeOSX](../how-to/install.md).

## Variables

Set them on the command line: `make OLD=1`.

| Variable | Effect |
|---|---|
| `CC` | The compiler (default `cc`). |
| `PREFIX` | Where `install` puts the program: `PREFIX/bin` (default `/usr/local`). `DESTDIR`, if set, goes in front, for packaging. |
| `CFLAGS`, `CPPFLAGS`, `LDFLAGS` | Added to CodeOSX's own flags. `release` uses `CFLAGS` and `LDFLAGS` for `-arch` and `-mmacosx-version-min`. |
| `OLD=1` | For old toolchains (GCC 2.95 and 3.x, Mac OS X 10.0 to 10.3): no section garbage collection, `-Wall` without `-Wextra`. |
| `DEBUG=1` | `-O0 -g`, not stripped. |
| `SANITIZE=1` | `-O1 -g` with AddressSanitizer and UBSan, not stripped. Needs a modern compiler. |
| `NOLTO=1` | No link-time optimisation. LTO is on by default on macOS where `-flto` works, and off elsewhere. |
| `HARDEN=1` | Keep the stack protector, CET landing pads and unwind tables, which the default build leaves out to save about 25 KB, and on Linux RELRO, which pads the file by up to 30 KB on arm64. |
| `SYSTLS=0` | macOS: no system TLS; HTTPS only through pqpipe. For the Mac OS X 10.0 and 10.1 SDKs, which lack SecureTransport. |
| `NW=0` | macOS: SecureTransport only, no Network.framework. |
| `NOPIE=1` | Linux only: a non-PIE executable. |
| `TARGET` | The output path (default `build/codeosx`). |
| `FUZZ_ENGINE` | `driver` (default, the portable driver in `fuzz/driver.c`) or `libfuzzer` (needs clang's compiler-rt). |
| `FUZZ_SECONDS` | Seconds per target for `fuzz-run` (default 60). |
| `FUZZ_FLAGS` | Extra flags for the fuzz targets in `fuzz-run`. |
| `FUZZ_DIR` | Where fuzz builds go (default `build/fuzz`). |

## What the default build does

- `-std=gnu89`, and `-Oz` where the compiler has it (clang, GCC 12 and
  later), else `-Os`.
- No unwind tables, stack protector, CET landing pads or compiler
  ident string (unless `HARDEN=1`); `-fomit-frame-pointer`. Each flag
  is used only if the compiler accepts it without a warning.
- `-ffunction-sections -fdata-sections` and dead stripping (unless
  `OLD=1`). On macOS: one data segment, which also gets the constant
  tables, only `_main` exported, no function-starts table, system
  functions looked up at start. On Linux: `--gc-sections`, `-O1`, no
  build id, no RELRO (unless `HARDEN=1`), and on arm64 the workaround
  for a fault of the Cortex-A53 that takes no extra space
  (`--fix-cortex-a53-843419=adr`).
- On macOS, link-time optimisation with the machine outliner, tail
  merging, and LLVM options that choose smaller code over faster.
- Signed overflow wraps (`-fno-strict-overflow`), no vector code, no tail
  calls: smaller. With GCC also none of the passes that copy code or
  values to save time (`-fno-tree-sra`, `-fno-shrink-wrap` and others),
  and on macOS from GCC 14 on none of GCC's own library
  (`-nodefaultlibs -lSystem`), of which 2 KB would go into every
  program.
- On macOS, HTTPS through the system:
  `-framework Security -framework CoreFoundation`, plus
  `-weak_framework Network` and `-fblocks` when the compiler has
  blocks and the SDK has Network.framework (10.14 and later; else
  `-DCODEOSX_NO_NW`, SecureTransport only). Frameworks the binary does not call
  are dropped at link time (arm64 builds do not use SecureTransport).
  `SYSTLS=0` passes `-DCODEOSX_NO_SYSTLS` and links no framework.
- Every object is rebuilt when any header or the Makefile changes.
- `BUILD_EPOCH`, the build time, is compiled in; CodeOSX uses it to
  tell a wrong clock from an expired certificate.

The version is `CODEOSX_VERSION` in `src/config.h`, the only place it
is defined. The Makefile reads it from there for `dist`.

`src/strpack.c` and `src/strpack.h` are generated from
`src/strings.txt`, but not by `make`: run `scripts/strpack.py` after
changing `src/strings.txt` (see
[Change the long strings](../how-to/maintain-strings.md)). The docs
check fails when they are out of date.
