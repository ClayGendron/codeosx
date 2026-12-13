# Run the tests and the fuzzers

What each suite covers is in [Tests](../reference/tests.md).

## Before every commit

```
$ make && make size && make test
```

`make test` runs the docs check first, then the offline suites. On a
compiler that has them, also run the tests under AddressSanitizer and
UBSan, as CI does on Linux:

```
$ make clean && make SANITIZE=1 && make test
$ make clean && make
```

For a quick round while you work, run only the tests you are changing:

```
$ python3 tests/e2e.py build/codeosx -k edit_file
$ python3 tests/test_stream.py build/codeosx -k truncat
$ make test-docs
```

## Add a test

Tests are Python functions marked `@test` in `tests/e2e.py`. Each one
lists the replies the mock API returns, using the helpers `msg`,
`text` and `tool`, runs the binary, and checks what came back:

```python
@test
def bash_reports_exit_code():
    r = Run([msg([tool("bash", {"command": "exit 3"}, "t1")], "tool_use"),
             msg([text("done")])])
    res = r.results(1)[0]
    check("[Exit code 3]" in res["content"], "exit code in the result", r)
    r.cleanup()
```

`Run` starts the mock, runs `codeosx -p` in a temporary directory, and
keeps the requests (`r.requests`), the output (`r.out`, `r.err`) and the
exit status (`r.code`); `r.results(i)` is the `tool_result` blocks of
request `i`. Read nearby tests for terminal (pty), key-file
and pqpipe examples. Every new test also runs in the streaming suite
unless its name starts with `keepalive`.

When you change what CodeOSX prints, change the docs in the same
commit: the docs check fails on any user-visible message that the docs
do not quote.

## Fuzz

```
$ make fuzz                       # build build/fuzz/fuzz_* (ASan/UBSan where available)
$ make fuzz-check                 # every seed and regression input, once
$ make fuzz-run FUZZ_SECONDS=300  # each target for 5 minutes
```

With clang and its compiler runtime, libFuzzer finds more:

```
$ make fuzz CC=clang FUZZ_ENGINE=libfuzzer
$ make fuzz-run CC=clang FUZZ_ENGINE=libfuzzer FUZZ_SECONDS=300
```

A crash writes its input to `build/fuzz/artifacts/`. Reproduce it with
`build/fuzz/fuzz_TARGET FILE`, fix the bug, and add the input as
`fuzz/corpus/TARGET/regress-WHAT`. The targets, oracles and the bugs
found so far are in [fuzz/README.md](../../fuzz/README.md).

Run `make fuzz-check` after changing `src/http.c`, `src/sse.c`,
`src/msgstream.c`, `src/cJSON.c`, `src/markdown.c`, `src/syntax.c`,
`src/term.c` or `src/tools/files.c`.

## Test changes to HTTPS

No automatic test covers the system TLS or the real pqpipe. After a
change to `src/net.c` or `src/http.c`, check each provider by hand
against the real API with an invalid key (never a real one in a test):

```
$ export ANTHROPIC_API_KEY=sk-invalid-0000000000 CODEOSX_KEY_FILE=/nonexistent
$ CODEOSX_TLS=system ./build/codeosx -p hi
Error: API error 401 authentication_error: invalid x-api-key (request-id req_...)
$ CODEOSX_TLS=pqpipe ./build/codeosx -p hi
Error: API error 401 authentication_error: invalid x-api-key (request-id req_...)
```

A `401` means the connection, the TLS handshake, the certificate check
and HTTP all worked. Check `/status` in an interactive session to see
which provider was used.

An arm64 build has no SecureTransport code (its deployment target,
macOS 11, always has Network.framework). Test the SecureTransport path
on an Intel Mac, with a GCC build or `make NW=0`, or on Mac OS X 10.9 to
10.13.

Then check a few failures, for example a host whose certificate does
not match (`CODEOSX_API_HOST`) and a port that does not speak TLS
(`CODEOSX_API_PORT`), and compare the messages with
[Troubleshoot](troubleshoot.md#https).
