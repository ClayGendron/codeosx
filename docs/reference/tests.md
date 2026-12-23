# Tests

All tests run offline: no network and no API key. They need Python 3
and a POSIX shell. `make test` runs them in this order and stops at the
first suite that fails.

| Suite | Command | What it checks |
|---|---|---|
| Docs check | `tests/docs.sh BINARY` (`make test-docs`) | The docs against the code and the binary (below). |
| End-to-end | `python3 tests/e2e.py BINARY` | 148 tests. The real binary against a mock API on 127.0.0.1: requests, tool calls and results, file and shell tools, retries, timeouts, errors, the key file, terminal output. Replies are plain JSON. |
| Streaming | `python3 tests/test_stream.py BINARY` | 165 tests. The end-to-end suite again (without its 3 keep-alive tests) with every reply sent as an event stream, split at random points, plus 20 streaming tests (byte-exact reconstruction, calls shown once, when they have run, mid-stream errors, truncation, pings). |

`tests/run.sh BINARY` runs the last two. Both Python suites take
`-k NAME` to run only the tests whose name contains `NAME`:

```
$ python3 tests/e2e.py build/codeosx -k retry
```

Each test prints `ok` or `FAIL` with its name and time; the suite ends
with `N/M passed` and exits with status 1 if any failed.

## How the end-to-end tests work

`tests/e2e.py` starts a mock HTTP server in the test process. Each test
lists the replies the mock returns, runs `build/codeosx` (usually with
`-p`) in a temporary directory with `CODEOSX_USE_HTTPS=0`,
`CODEOSX_API_HOST=127.0.0.1`, `CODEOSX_API_PORT=PORT` and
`CODEOSX_MAX_RETRIES=2`, then checks the requests the mock received,
the files left behind, the output and the exit status. Tests that need
a terminal run the binary in a pseudo-terminal. `tests/sse_mock.py`
turns replies into event streams for `tests/test_stream.py`.

Every request that any test makes is also checked against the API's rules
for messages (`invalid()`): roles in order, no empty message or blank
text, a result right after every tool call, thinking with its signature.
A test that leaves the conversation in a state the API would refuse
fails, whatever else it checks.

No test uses TLS. The pqpipe tests use a fake pqpipe, a small Python
script that relays plain TCP and prints pqpipe's status lines, to check
how CodeOSX starts it, reads its lines and reports its errors. The
system TLS frameworks and the real pqpipe are checked by hand (see
[Test changes to HTTPS](../how-to/maintain-tests-and-fuzzing.md#test-changes-to-https)).

## What the docs check covers

`tests/docs.sh` runs the binary and reads the source, then checks:

| Check | Against |
|---|---|
| The usage block in [cli.md](cli.md) | `codeosx -h` |
| The `/help` block in [interactive.md](interactive.md) | `/help` in a session |
| Every slash command | `src/repl.c` |
| Every environment variable, its default and its range in [environment.md](environment.md) | `src/config.c`, `src/config.h` and every `getenv` |
| Every `make` target and variable in [build.md](build.md) and in the Makefile's header comment | the Makefile |
| Every user-visible error and warning in [troubleshoot.md](../how-to/troubleshoot.md), [set-up-api-key.md](../how-to/set-up-api-key.md), [tools.md](tools.md) and [output.md](output.md); every message quoted in a troubleshooting heading | the C source and `src/strings.txt` |
| Tool names, model ids and prices, betas, the API version, the `/model` list, the version number | the source |
| `src/strpack.c` and `src/strpack.h` | regenerated from `src/strings.txt` |
| Every relative link and `#anchor` in the Markdown files | the files and their headings |

It prints `docs: N checks ok` or the list of problems, and exits with
status 1 if there are any.

## Fuzzing

Eight fuzz targets cover the code that handles untrusted bytes: the
HTTP reader, the event-stream and message parsers, JSON, the Markdown
renderer, UTF-8 cleaning and the file tools' line logic. They are
built separately (`make fuzz`) and never linked into `build/codeosx`.
See [fuzz/README.md](../../fuzz/README.md).

## Continuous integration

`.github/workflows/ci.yml` runs on every push and pull request, and
before every [release](../how-to/maintain-release.md):

| Job | Steps |
|---|---|
| `linux` (gcc and clang) | `make CFLAGS=-Werror`, `make size`, `make test`, then `make SANITIZE=1` and `make test` again. |
| `fuzz` | Fuzz targets with clang and libFuzzer: `make fuzz-check`, then `make fuzz-run` for 60 seconds per target; then the portable driver with gcc. |
| `macos` | On macOS 27 and Apple silicon: `make release CFLAGS=-Werror`, then `make test` with that program, which the run keeps. |

## Known problems

`make test` needs `python3`, which Mac OS X 10.7 does not have. The
suites pass there with Python 2.7 through a small adapter that is not in
the tree.
