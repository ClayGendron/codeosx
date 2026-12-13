# Contributing to CodeOSX

CodeOSX aims to be the smallest useful agentic coding CLI that still builds on Mac OS X 10.0.
Every change is judged on three things: does it work on old Macs, does it keep the binary small,
and is it reliable.

## Build and test

```sh
make && make test           # must pass, with no compiler warnings
make SANITIZE=1 && make test
make fuzz-check             # fuzz seeds and regressions; parser changes: make fuzz-run (fuzz/README.md)
make size                   # fails at 128 KiB; note the size change in your PR
```

`make test` runs three suites (see [docs/reference/tests.md](docs/reference/tests.md)):

1. `tests/docs.sh`, which checks the docs against the code and the binary: usage text, `/help`,
   slash commands, environment variables and defaults, make targets, every user-visible
   message, and every relative link.
2. `tests/e2e.py`: a scripted mock of the Messages API over plain HTTP, so it needs Python 3
   but no API key or network. Add a test there for any behaviour you change. A test scripts
   the responses the mock returns, runs `codeosx -p ... --yes`, and checks output, files and
   the exact requests sent.
3. `tests/test_stream.py`: the same suite with every reply streamed, plus streaming tests.

A change to what CodeOSX prints, accepts or reads is a change to the docs in `docs/`, in the
same commit. `make test-docs` runs the docs check alone.

## Code rules

- C89 (`-std=gnu89`): declarations at the top of blocks, `/* */` comments, no `//`.
- No API newer than Mac OS X 10.0. `src/compat.h` lists what is banned (`poll`, `%zu`,
  `getline`, `strndup`, `clock_gettime`, `*at()` functions, ...) and holds every shim.
- No dependencies. `src/cJSON.c` is CodeOSX's own small JSON reader and writer with the
  cJSON API, not the upstream library. There is no TLS code in the tree: HTTPS goes through
  the system's TLS or the separate pqpipe program (`src/net.c`).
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

See [docs/reference/source-layout.md](docs/reference/source-layout.md). Long constant strings
(help text, tool schemas) live in `src/strings.txt`; after changing it run
`python3 scripts/strpack.py src/strings.txt src/strpack` and commit both
([docs/how-to/maintain-strings.md](docs/how-to/maintain-strings.md)).

Other maintainer guides: [add a tool](docs/how-to/maintain-add-a-tool.md),
[keep the binary small](docs/how-to/maintain-size.md),
[update the API version and models](docs/how-to/maintain-api-and-models.md),
[tests and fuzzing](docs/how-to/maintain-tests-and-fuzzing.md).

## Releases

See [docs/how-to/maintain-release.md](docs/how-to/maintain-release.md). In short:

1. `scripts/bump_version.sh X.Y.Z` (the version lives only in `src/config.h`).
2. Update `CHANGELOG.md` and the version in the docs examples.
3. `make release` on a Mac with Xcode for the universal binary; commit, then `make dist` for
   the source tarball of `HEAD`.
