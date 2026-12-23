# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/en/1.0.0/); versions follow
[Semantic Versioning](https://semver.org/).

## [0.1.0] - 2026-12-22

The first release.

### Tools
- Five tools: `read`, `write`, `edit`, `bash`, `ask` (called `read_file`, `write_file`,
  `edit_file` and `ask_user` until December 2026; `bash` used to show as `Run`).
  Removed `glob`, `grep`, `find_files`, `list_directory`, `todos_read`, `todos_write`.
- Tools run without asking: the approval prompts, `/auto` and `tool_approval.c` are gone
  (`-y`/`--yes` is still accepted and does nothing). Control characters in what is shown are
  escaped.
- `ask` asks in plain lines: numbered choices, the answer typed like a message (cursor keys, paste,
  several lines), no menu that redraws. Questions and options wrap on words where replies do (90 columns or the terminal's
  width).
- Atomic writes; edits require a prior read and are refused if the file changed on disk.
- `edit` takes a list of changes to one file: all matched against the file as it was, all applied
  or none, every problem listed. (It took one `oldString` and `newString`; that still works.)
- `bash`: process group, stdin from /dev/null, merged output, Esc stops the whole group,
  head+tail capture.
- `bash` calls in a row in one reply run at the same time, up to 8. Each is shown when it ends, the
  first to end first, with its own time, and Esc stops them all together. A call to another
  tool still waits for the commands before it.
- Background jobs: a command still running after 60 seconds (`CODEOSX_BASH_WAIT`) is no longer
  killed but goes on in the background, and `background` moves it there at once. Its output goes
  to a private file in /tmp, and `/clear` and leaving CodeOSX stop it. Its end is shown and wakes
  the model, and what you were typing stays in the prompt. The `timeout` input and
  `CODEOSX_BASH_TIMEOUT` are gone.
- Sub agents: the model can start `codeosx -p 'TASK'` as a background job, with this session's
  model and effort, and is woken with its answer.
- Leaving CodeOSX, or closing its window, also stops the command in the foreground, and
  processes that ignore `SIGTERM`.

### Agent and API
- No limit on tool calls: a turn goes on until the model is done or you press Esc.
  `CODEOSX_MAX_ITERATIONS` (50 rounds) is gone. Only three replies in a row cut off at
  `max_tokens` in a tool call stop a turn: the model could try the same again without end.
- The system prompt tells the model to follow a project's AGENTS.md, CLAUDE.md or README, to
  keep uncommitted work safe, to take instructions only from you and those files, and to say
  what it could not check.
- Transcript kept verbatim (thinking blocks preserved); tool results of a turn sent together.
- `max_tokens`, `pause_turn` and `refusal` stop reasons handled; failed turns rolled back.
- A `!COMMAND`'s output and the notes of ended jobs are kept for the next message when a turn
  fails.
- A `!COMMAND`'s output is sent to the model as soon as the command ends, or when it moves to the
  background after 60 seconds (then again when it ends). It used to wait for your next message;
  it still does after Esc.
- Retries with jittered backoff honoring `retry-after` / `x-should-retry`.
- System prompt with OS, Mac model, processor, memory, disk space, working directory and date. It
  asks for care with risky actions (explain, then wait for an answer), for questions when the work
  is underspecified, and for short answers in basic Markdown. No colons or em dashes in it or in
  the tool descriptions, and it asks the model to avoid them. It also says how CodeOSX works (what
  you see, `/` commands, `!`, Esc, nothing saved, `codeosx --help`), so the model can answer
  questions about it; a sub agent does not get that part.
- `codeosx --system-prompt` prints the system prompt and the tools (descriptions and schemas) as
  they are sent. It needs no API key.
- Prompt caching; server-side model fallback
  after a refusal (`CODEOSX_FALLBACKS=0` disables); a refusal names its category.
- Models by name: `fable`, `opus`, `sonnet`, `haiku`, each the newest of its family (Fable 5.2,
  Opus 5.6, Sonnet 5.6, Haiku 5.5). `-m NAME` (`--model`) chooses one for a run, for sub agents
  too; `/model` lists these four, and `CODEOSX_MODEL` takes the names as well as full model ids.
  The default is now Opus 5.6 (was 5.5), which needs an organization with 30-day data retention.
- API version 2026-10-21: `effort` sent explicitly (`CODEOSX_EFFORT`, default `high`), 64K output tokens when
  streaming, `eager_input_streaming` on every tool, no sampling parameters.
- `-p` one-shot mode, `/clear`.
- Esc stops the model and keeps the conversation, so that the next message goes on from there. The
  text so far stays; half a tool call is dropped; a call that was running or had not started gets
  a result that says the human canceled it. Stopping while the API summarises a long conversation
  drops the summary, keeps the whole conversation, and puts the next summary off by 100,000 tokens.
  After Esc, a background job that ends does not wake the model until you send something.
- Ctrl-C ends CodeOSX while the model works, with one press. It used to stop the model and take the
  message back. (With `--debug` or without the line editor it still stops only the turn.)
- Fixed: an accented letter whose bytes came apart, over a slow connection, became `??`.
- Fixed: pasting coloured text left pieces of the colour codes in the message (`1m`).
- Fixed: a command could go on running when CodeOSX was killed in the instant it was started.
- Fixed: a reply without any content was kept, and the API then refused every later request of the
  conversation.
- `/cost` (or `/usage`) shows the tokens a session has used, by kind, and what they cost at list
  prices, which are built in. Each request counts at the price of the model that answered, the
  compaction pass and declined attempts that had begun to answer included. `/status` shows the total.
  A model without a known price is named, and gets no number.
- `/show` prints the last tool call again with its whole output, diff or file.
- API key: `ANTHROPIC_API_KEY` first (never saved), then a saved key, else asked once at
  startup (hidden input) and saved in a 0600 key file, `~/.codeosx/api_key` or
  `CODEOSX_KEY_FILE`. Not the macOS Keychain, which asked for the login password at every
  start of a rebuilt binary; `--logout` removes it. A rejected saved key says how to replace it.
- Long sessions compact: the API summarises older turns once a request's input reaches 500K
  tokens (server-side compaction, `CODEOSX_COMPACT_AT`). Later requests start at the summary
  and the older messages are freed.

### Terminal output
- Replies stream a line at a time, never word by word. Code blocks are highlighted line by
  line as they arrive. A table is printed once its last row is in; output already
  printed is never redrawn.
- Prose wraps at 90 columns (or the terminal's width, read again for each line) on whole
  words; code and over-long words (URLs) are not broken.
- Tables are never wider than prose: the widest columns get narrower and their text wraps
  inside the cells; with too many columns for that, each row becomes a block of
  `header | cell` lines.
- Fixed: a control character split over two pieces of a reply left its first byte behind.
- Syntax highlighting for 11 languages (C, C++, Objective-C, Swift, Go, Python, JavaScript,
  TypeScript, shell, JSON and diff), from one table-driven lexer.
- A long paragraph sent as one line is shown an output line at a time as it fills.
- A blank line before each reply. The spinner (`* Thinking |`, the `*` where the reply's
  goes), in the normal text colour, sits a blank line below the output, with the prompt below
  it, until the turn ends. It is only the phrase: no seconds.
- The prompt is always at the bottom: you can type and send while the model works. A message
  sent turns grey and goes to the model with the next tool results, or starts the next turn;
  several go as one, with line breaks. `/` and `!` lines wait for the end of the turn. Output is
  printed above the spinner and the prompt, which are the only rows ever redrawn.
- A tool call is printed once, when it is done, with its output below it. While the model writes
  its calls, and while they run, there is only the spinner, below what is already there.
- Tool calls are one line each: a status glyph (`•` done, `x` failed, `?` asks you), the tool, its
  target and a summary, cut to fit. Under it, as wide as the window: a command's output (20 lines, or the first 5
  and last 15; 50 if it failed or is your own `!COMMAND`), the diff of an edit or an overwritten
  file (60 lines), the start of a new file (40), or the error. Diffs compare line by line, with
  line numbers and three lines of context. A non-zero exit shows as a failure. One blank line
  between calls. Every glyph is ASCII or Mac Roman, so it looks the same on Mac OS X 10.0.
- You type after a plain `> `, one blank line below the output; there is no box or rule
  around it. A small line editor: cursor keys, word moves, history, multi-line input,
  bracketed paste.
- The message you send stays where you typed it, redrawn in grey, `>` included; a one-line
  message never moves the cursor up.
- Ctrl-C with nothing typed writes `Press Ctrl-C again to exit` on the prompt's line, then
  a new `> `; a second Ctrl-C exits.
- A `!` typed first turns the prompt into `!` (a shell command); Backspace at the start or
  Ctrl-C turns it back into `>`. Recalled `!` commands show it too. The prompt decides: text
  after `>` is a message even if it starts with `!`.
- The input is redrawn without erasing below (`ESC[J`): each row is overwritten and the
  rest of it cleared. Terminal.app before OS X 10.9 (checked on 10.7.5) often did not show a
  line written after `ESC[J` until something else redrew it.
- Terminal.app no longer shows its password (key) icon while a reply runs. Ctrl-Z, `fg` and
  Ctrl-\ during a reply leave the terminal as it should be.
- `/effort` sets the effort level (low ... max) at any time, from a list or by name.
  `/status` shows model, effort, cost, folder, where the API key comes from, the TLS in use and the
  version. `!COMMAND` runs a shell command yourself, shown like the
  model's, and sends the command and its output to the model. `/help` lists
  commands and keys in the same two columns, a label then the key. Every answer to a command sits one blank line below it.
- `/clear` pushes the screen up into the scrollback (nothing is erased, and one blank line
  stays below the old output) and shows the logo at the top again, with an empty prompt.
  Ctrl-L does the same and keeps what you were typing. Below the banner, `/clear` says that this is
  a new chat and with which model.
- `/model` chooses the model at the start of a chat (from a list with prices, by number or by name;
  a number not in the list or a command is refused). Models show by name, as in
  `opus (claude-opus-5-6)`.
- An unknown command says how to send the line as a message (with a space before the `/`).
- Messages (`/help`, `/status`, notes, errors) wrap on whole words where replies do, at 90 columns
  or the terminal's width.
  Below 43 columns the banner leaves out the logo.
- Resizing the terminal never erases output above the input, which counts re-wrapped rows
  only on terminals known to re-wrap (Terminal.app from OS X 10.9, iTerm2).
- Output into a pipe (`-p`) does not start with a blank line.

### Network
- New socket layer with idle timeouts and Ctrl-C.
- HTTPS through the system's TLS (Network.framework on macOS 10.14+: TLS 1.3, and
  X25519MLKEM768 on macOS 26; SecureTransport before that and in GCC builds: TLS 1.2 from
  10.9), or through the separate pqpipe program (TLS 1.3 + X25519MLKEM768).
  `CODEOSX_TLS=auto` (default) switches to pqpipe for the session after a TLS-level failure
  of the system's TLS; `system` and `pqpipe` force one. `CODEOSX_PQPIPE` gives pqpipe's path
  (else `PATH`, `/usr/local/bin`, `/opt/homebrew/bin`). With neither, CodeOSX explains how to
  install pqpipe. `/status` shows the provider and what it negotiated, or why the last
  connection failed. A server that answers a TLS handshake in plain text is reported as not
  speaking TLS, not as needing a newer TLS version.
- Removed the bundled BearSSL, the embedded trust anchors and `CODEOSX_CA_FILE` /
  `SSL_CERT_FILE` (the system's trust settings, or pqpipe's roots and `PQPIPE_CA_FILE`, apply).
- Strict HTTP/1.1 parsing (chunked, Content-Length), truncation detection.
- Clear message when the system clock is wrong.

### Build and tests
- `make install` copies the program to `/usr/local/bin`, or to `PREFIX/bin`.
- `codeosx --upgrade` checks for a compiler, `make`, `tar` and `gzip`, downloads the newest source from
  GitHub, builds it, and replaces the program that was started. Any failure leaves it as it was.
- Builds with GCC 14 and later on macOS are 2 KB smaller: without GCC's own library, which nothing uses.
- One Makefile; `-Oz`/`-Os` with section GC, LTO on Darwin, no unwind tables or stack
  protector (`HARDEN=1` keeps them). Without BearSSL: 123,544 bytes on arm64 (was 153,928)
  and 111,640 on x86_64 (was 164,256, of which 19 KB was a signature x86_64 does not need;
  only arm64 binaries are signed now). `make size` and `make release` fail at 128 KB
  (128,000 bytes).
  `make release` looks system functions up at start, which saves about 1.8 KB on arm64.
  Constant tables are in the data segment, duplicates in the code are merged, and the compiler
  and linker prefer small code: together about 13 KB less code segment on arm64.
  Compiler flags are probed, so one Makefile serves GCC 2.95 through current clang.
  On Mac OS X 10.7 `make` gives 124,644 bytes again (it had grown to 132,836).
- Fixed a crash in i386 builds with Xcode 4's GCC when a file is overwritten with more than 800
  changed lines: the compiler gets a sum in the diff wrong, so the code now avoids it.
- A tag `vX.Y.Z` makes a GitHub release: the checks of CI, then the program that they built and
  tested, for macOS 27 on Apple silicon (`make release`). All other Macs build from source.
- `make OLD=1`, `make release`, `make SANITIZE=1`, `make dist`, `make SYSTLS=0`
  (pqpipe only), `make NW=0` (SecureTransport only).
- Fuzz targets (`make fuzz`, `make fuzz-run`; libFuzzer in CI, a portable driver elsewhere) for
  SSE, stream reassembly, HTTP parsing, cJSON printing, the Markdown renderer and sanitiser, UTF-8
  cleaning and the read and edit tools. Fixed what they found: a use-after-free on a `message_delta`
  carrying `content`, JSON bodies misread as SSE, ±DBL_MAX re-serialised as `null` (in the
  vendored cJSON, since replaced), DEL reaching the terminal, and streamed Markdown differing
  from the whole render (see `fuzz/README.md`).
- The vendored cJSON 1.7 is replaced by CodeOSX's own small JSON reader and writer with the
  same API (`src/cJSON.c`). Numbers keep their source text, so they go back to the API exactly
  as they came.
- Long constant strings (system prompt, tool descriptions and schemas, usage, help, logo) live
  in `src/strings.txt`; `scripts/strpack.py` packs them into `src/strpack.c` (about 3 KB
  smaller).
- Documentation in `docs/`: tutorials, how-to guides, reference and explanation. `make test`
  first runs `tests/docs.sh`, which checks the docs against the code and the binary (usage,
  `/help`, commands, environment variables and defaults, make targets, every user-visible
  message, links); `make test-docs` runs it alone. The README is a short front page.
- Offline end-to-end tests against a scripted mock API, plus pty tests; CI on Linux (gcc, clang,
  sanitizers) and macOS 27.

### Performance
- Each message is serialised to JSON once and the request is sent as pieces: over a 40-turn
  session, CPU 111 → 9 ms and bytes allocated 126 → 15 MB.
- Keep-alive, TCP_NODELAY, one flush per request, TLS session resumption: 6 turns over
  loopback 550 → 8 ms of network overhead; at 50 ms RTT 1240 → 466 ms.
- SSE streaming: first visible output after ~0.1 s instead of when the whole reply is done.
  `CODEOSX_STREAM=0` falls back to plain JSON.
- `bash` wakes on a SIGCHLD self-pipe and captures output without extra copies; line-based
  `read` (518 → 52 µs for 100 KB); faster edits. `CODEOSX_FSYNC` selects durability.
- An untrusted certificate or a failed handshake fails at once instead of being retried.
- Syntax-highlighting keyword tables packed into strings (about 400 fewer relocations).

### Removed
- SQLite and session persistence (conversations live in memory only).
- BearSSL (`src/bearssl/`), `certs.c`, `certs_data.h`, `scripts/gen_certs.py`, the
  `CODEOSX_TLS_*` build knobs and `CODEOSX_CA_FILE`.
- Unused UI widget framework, old HTTP/TLS client, stale documents and debug files.
- The vendored cJSON (replaced, see Build and tests).
