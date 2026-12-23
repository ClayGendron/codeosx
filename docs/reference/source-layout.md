# Source layout

About 12,300 lines of C89 (`-std=gnu89`) in `src/`, with no third-party
code. Every file builds with GCC 2.95 through current clang.

## Program

| File | Lines | What it does |
|---|---|---|
| `main.c` | 120 | Options, setup, exit status. |
| `repl.c` | 634 | The interactive session: banner, slash commands, `!COMMAND`, one-shot mode (`-p`). |
| `lineedit.c` | 1293 | The prompt: a small line editor (keys, history, multi-line input, bracketed paste). |
| `spinner.c` | 177 | The spinner while waiting. |
| `markdown.c` | 1035 | Markdown output, for a whole reply or streamed a line at a time. |
| `syntax.c` | 861 | Syntax highlighting for fenced code blocks, a line at a time, from one table-driven lexer. |
| `term.c` | 387 | The terminal: colour on or off, width, raw keys, safe printing of untrusted text. |
| `tool_display.c` | 902 | Tool call lines, command output, diffs. |
| `agent.c` | 1071 | The conversation loop: request, text and tool calls, results, repeat. System prompt, model flags and prices, cost, rollback. |
| `api.c` | 265 | The Messages API request: headers, retries with backoff, error messages. |
| `msgstream.c` | 409 | Rebuilds the whole message from streamed events and passes text on as it arrives. |
| `sse.c` | 94 | Server-sent events parser. |
| `http.c` | 432 | HTTP/1.1 POST with strict parsing: chunked, Content-Length and until-close bodies; keep-alive. |
| `net.c` | 1405 | Connections with timeouts and Ctrl-C: plain TCP, SecureTransport, Network.framework, pqpipe. |
| `apikey.c` | 225 | The API key: environment, key file, asking once, `--logout`. |
| `config.c` | 202 | Environment variables. Defaults are in `config.h`, with the version. |
| `util.c` | 344 | Ctrl-C flag, time, the growable `strbuf_t`, JSON helpers. |
| `cJSON.c` | 503 | A small JSON reader and writer with the cJSON API. Numbers keep their source text. |
| `compat.h` | | Portability rules and shims for Mac OS X 10.0. |
| `strings.txt` | 350 | The long strings: system prompt, tool descriptions and schemas, usage, help, longer answers to commands, logo. |
| `strpack.c`, `strpack.h` | | Generated from `strings.txt` by `scripts/strpack.py`. Do not edit. |

## Tools (`src/tools/`)

| File | What it does |
|---|---|
| `registry.c` | The tool table, running a tool, cleaning results to UTF-8. |
| `files.c` | `read`, `write`, `edit`. |
| `shell.c` | `bash`, several commands at the same time, and background jobs. |
| `ask_user.c`, `ask_user_ui.c` | `ask`: checking the input, and asking in plain lines. |

## Other directories

| Path | What it holds |
|---|---|
| `tests/` | `docs.sh`, `run.sh`, `e2e.py`, `test_stream.py`, `sse_mock.py` (see [Tests](tests.md)). |
| `fuzz/` | Fuzz targets, the portable driver, seed corpora and dictionaries (see [fuzz/README.md](../../fuzz/README.md)). |
| `scripts/` | `install.sh` (for `make install` and the next one), `upgrade.sh` (the second half of `codeosx --upgrade`, run from the source it downloaded), `strpack.py` (string packer), `bump_version.sh` (sets the version), `release_notes.sh` (the text of a GitHub release), `bench_spawn.c` (the fork/vfork measurement behind a decision). |
| `docs/` | This documentation. |
| `Documentation/` | The decision log and the architecture review. |
| `.github/workflows/` | `ci.yml`, continuous integration (see [Tests](tests.md#continuous-integration)), and `release.yml` (see [Make a release](../how-to/maintain-release.md)). |

## How a turn flows

1. `repl.c` reads a message and hands it to `agent.c`.
2. `agent.c` appends it to the conversation (kept exactly as the API
   returned it, thinking blocks included) and builds the request.
3. `api.c` sends it through `http.c` and `net.c`, retrying on the
   errors listed in [Retries](messages-api.md#retries).
4. `msgstream.c` rebuilds the reply from the stream (`sse.c`), passing
   text to `markdown.c` as each line completes.
5. If the reply asks for tools, `agent.c` runs them one after another
   (`bash` calls in a row at the same time) through
   `tools/registry.c`, shows each with `tool_display.c`, sends all the
   results in one message, and goes back to step 3.
6. When the reply ends without tool calls, the turn is over. If it
   failed before any tool ran, the conversation is put back as it was.
