# Contributing to CodeOSX

CodeOSX aims to be the smallest useful agentic coding CLI that still builds on Mac OS X 10.0.
Every change is judged on three things: does it work on old Macs, does it keep the binary small,
and is it reliable.

## Build and test

```sh
make && make test           # must pass, with no compiler warnings
make SANITIZE=1 && make test
make fuzz-check             # fuzz seeds and regressions; parser changes: make fuzz-run (fuzz/README.md)
make size                   # note the size change in your PR
```

`make test` runs `tests/e2e.py`: a scripted mock of the Messages API over plain HTTP, so it needs
Python 3 but no API key or network. Add a test there for any behaviour you change. A test scripts
the responses the mock returns, runs `codeosx -p ... --yes`, and checks output, files and the
exact requests sent.

## Code rules

- C89 (`-std=gnu89`): declarations at the top of blocks, `/* */` comments, no `//`.
- No API newer than Mac OS X 10.0. `src/compat.h` lists what is banned (`poll`, `%zu`,
  `getline`, `strndup`, `clock_gettime`, `*at()` functions, ...) and holds every shim.
- No new dependencies. BearSSL and cJSON are vendored; do not edit them.
- Colours come from `term.h` (`term_c(C_BOLD)`), never raw `\033[` codes, so `NO_COLOR` and
  dumb terminals work everywhere.
- Text from the model or from files is untrusted: print it through `term_safe()` or the
  Markdown renderer (which strip control characters), never with raw `printf("%s")`.
- Everything that waits (network, child processes, prompts) must honour Ctrl-C via
  `util_interrupted()` and have a timeout.
- Tool results must be valid UTF-8 (the registry sanitizes; keep lengths, not `strlen`, for data
  that may contain NUL bytes).
- Keep functions short and files few. Deleting code is a feature.

## Layout

See "How it works" in the README. Trust anchors are generated with
`python3 scripts/gen_certs.py` and committed as `src/certs_data.h`.

## Releases

1. `scripts/bump_version.sh X.Y.Z` (the version lives only in `src/config.h`).
2. Update `CHANGELOG.md`.
3. `make release` on a Mac with Xcode for the universal binary; `make dist` for the source tarball.
