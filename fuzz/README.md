# Fuzzing

Fuzz targets for the code that handles untrusted bytes: what the API sends back, and
what the model writes. They are test code: none of it is linked into `build/codeosx`.

| Target | Code under test | Input | Oracle (besides ASan/UBSan) |
|---|---|---|---|
| `fuzz_sse` | `src/sse.c` | response body | same events for every chunking |
| `fuzz_msgstream` | `src/msgstream.c` (+ `sse.c`, `cJSON.c`) | SSE stream or plain JSON body | same message, state, error and callbacks for every chunking; message serialises and parses back |
| `fuzz_http` | `src/http.c` | everything the server sends: status, headers, chunked / Content-Length / until-EOF body | same status, headers and body for every chunking |
| `fuzz_json` | `src/cJSON.c` | JSON text (no NUL after it) | print parses back; printing is idempotent (CodeOSX's cJSON prints unformatted only) |
| `fuzz_markdown` | `md_print`, `md_stream_*`, `syntax.c`, `term_safe` (colour terminal) | model text | no control byte but LF/TAB, no DEL, ESC only in our own SGR sequences; streamed render equals whole render |
| `fuzz_markdown_plain` | the same without colour | model text | no ESC or control bytes at all |
| `fuzz_utf8` | `tool_utf8_sanitize` (`tools/registry.c`) | tool output | equals a byte-by-byte reference at every alignment; result is valid UTF-8 without NUL |
| `fuzz_files` | `read_file` line logic, `edit_file` matching (`tools/files.c`), in a temp directory | flags, content, old/new string | output and edited file equal a reference implementation |

The streaming parsers get each input three times: whole, one byte at a time, and cut at
random points chosen from the input, and every run must give the same result.
`fuzz_http` swaps out `net.c` at link time: it defines the `net_*` functions itself and
hands the input to `http.c` in pieces, so `http.c` is tested unchanged.

## Running

```sh
make fuzz                              # build/fuzz/fuzz_*: gcc or clang, ASan + UBSan
make fuzz-check                        # every seed and regression input, once
make fuzz-run FUZZ_SECONDS=60          # each target for 60 s; stops at the first crash
build/fuzz/fuzz_sse fuzz/corpus/sse    # one target over a corpus
build/fuzz/fuzz_sse -max_total_time=300 -dict=fuzz/dict/sse.dict fuzz/corpus/sse
```

Two engines, the same target sources:

- **Portable driver** (`fuzz/driver.c`, the default): works with any compiler. It runs the
  files and directories it is given, then mutates them for `-runs=N` or
  `-max_total_time=S`. Built with `-fsanitize-coverage=trace-pc` (GCC, clang) it keeps
  inputs that reach new code, like a small AFL; without that it mutates blindly.
  Flags: `-runs -max_total_time -max_len -seed -timeout -dict -artifact_prefix`.
- **libFuzzer**: `make fuzz CC=clang FUZZ_ENGINE=libfuzzer` (needs clang's compiler-rt;
  on Debian/Ubuntu `libclang-rt-<version>-dev`). CI runs this for 60 s per target.

A crash or hang writes the input to `build/fuzz/artifacts/` (`crash-*`, `timeout-*`;
`make fuzz-run`) or to the current directory. Reproduce with
`build/fuzz/fuzz_<target> <file>`. For `fuzz_markdown`, `FUZZ_MD_DUMP=/tmp/md` saves
both renders when the streamed and whole output differ.

## Corpora

`fuzz/corpus/<target>/` holds small seeds (realistic streams, bodies, Markdown) and a
`regress-*` file for every bug the fuzzers found; `make fuzz-check` runs them all. New
inputs found by libFuzzer go to `build/fuzz/corpus/<target>/` (not committed).
`fuzz/dict/` has the tokens each format is made of.

When you fix a bug a fuzzer found, add the (minimised) input as
`fuzz/corpus/<target>/regress-<what>` and check that it fails before the fix.

## Bugs found so far

- `msgstream.c`: a `message_delta` carrying `content` replaced the message's content
  array while the parser still pointed into it (use after free). `merge()` no longer
  moves `content`. (`regress-message-delta-content-uaf`)
- `msgstream.c`: a plain JSON body was taken for an event stream when its leading
  blanks came in a read of their own. The JSON/SSE decision is now made on the first
  non-blank byte, whatever read it is in. (`regress-json-sniff-leading-blank`)
- `cJSON.c` (the vendored cJSON 1.7, since replaced): ±DBL_MAX printed with 15 digits, which
  overflows to infinity when read back, so a re-serialised message (tool input from the model)
  said `null` or was rejected. The fix was a fallback to 17 digits. CodeOSX's own `cJSON.c`
  keeps each number's source text and prints it unchanged, so the problem cannot occur; the
  input stays as a regression test. (`regress-dbl-max-print`)
- `cli.c` (now `markdown.c`): DEL (0x7f) from the model reached the terminal in colour mode. It is now
  dropped like the other control characters. (`regress-del-byte`)
- `cli.c` (now `markdown.c`): `*`, `**` or a backtick at the start of a line left the renderer at "line
  start", so a following `|` or ```` ``` ```` opened a table or a code block in the whole
  render but not in the streamed one, which broke the promise that both look the same.
  (`regress-toggle-then-table`, `regress-toggle-then-fence`)

`src/cJSON.c` is CodeOSX's own JSON reader and writer with the cJSON API; it replaced the
vendored cJSON 1.7, whose known quirks (a UTF-8 BOM skipped only when 5 bytes were available,
`cJSON_Minify` misreading `"\\"`) went with it. The new reader skips a BOM whenever its 3
bytes are there.
