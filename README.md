# CodeOSX

```
   ______          __     ____  ______  __
  / ____/___  ____/ /__  / __ \/ ___/ |/ /
 / /   / __ \/ __  / _ \/ / / /\__ \|   /
/ /___/ /_/ / /_/ /  __/ /_/ /___/ /   |
\____/\____/\__,_/\___/\____//____/_/|_|
```

A minimal agentic coding CLI for Claude, written in C89 so it builds on every Mac from
Mac OS X 10.0 (2001) to today. One self-contained binary, about 160 KB, with no runtime
dependencies: TLS is built in (BearSSL) and so are the trust anchors.

You type a request. Claude reads files, runs commands and edits code in the current directory,
asking before anything changes.

## Quick start

```sh
make
./build/codeosx                     # interactive; asks for your API key the first time
./build/codeosx -p "explain main.c" # one prompt, then exit
```

`make` needs only a C compiler and make. Everything else, BearSSL included, is in the tree.

### API key

CodeOSX uses `ANTHROPIC_API_KEY` when it is set, and then saves nothing. Otherwise it uses the
key it saved earlier, and if there is none it asks once at startup (input hidden) and saves it:

- **macOS 10.6 and later** (and `make release`): in the login Keychain, encrypted by the system,
  under the service name `codeosx`. After you install a new build, macOS may ask once whether
  codeosx may read it.
- **Older Macs and other systems**: in `~/.codeosx/api_key`, readable only by you (mode 0600,
  like an SSH key). It is not encrypted: without a system keychain there is nowhere safer to keep
  the decryption key than next to the file. A key file others can read is ignored.

`CODEOSX_KEY_FILE=/path` stores the key in that file instead, on any system.
`codeosx --logout` removes the saved key.

## Tools

| Tool | What it does | Asks first? |
|---|---|---|
| `read_file` | Read a file with line numbers, or list a directory | no |
| `write_file` | Create or replace a file (atomic write) | yes |
| `edit_file` | Replace an exact, unique string in a file | yes |
| `bash` | Run a shell command (timeout, output capped, Ctrl-C kills it) | yes |
| `ask_user` | Ask you multiple-choice questions (arrow-key UI) | no |

Approval prompts show the complete command, the new file content, or the old and new text of an
edit. Answer `y`, `n`, or `a` (always allow this tool for the rest of the session). `--yes` or
`/auto on` skips the prompts. When there is no terminal to ask (for example `-p` in a script),
tools that change things are refused unless `--yes` is given.

Safety rules the tools enforce:
- A file must be read before it is edited or overwritten, and an edit is refused if the file
  changed on disk since it was read.
- Writes go to a temporary file that is renamed into place, so a crash never leaves a half-written
  file.
- `bash` runs with stdin from `/dev/null`, in its own process group, and is killed (with its
  children) on timeout or Ctrl-C. Output keeps the first and last 40 KB.

## Usage

```
codeosx [options]
  -p, --print PROMPT  Run one prompt and exit (exit code 0 on success)
  -y, --yes           Run tools without asking
      --debug         Request sizes and token usage on stderr
  -v, --version
  -h, --help
```

In the interactive prompt:

| Command | |
|---|---|
| `/help` | Commands |
| `/clear` | Start a new conversation |
| `/auto on`, `/auto off` | Toggle approval prompts |
| `/usage` | Tokens used in this session |
| `/quit` | Exit (or Ctrl-D) |

End a line with `\` to continue a message on the next line. Ctrl-C interrupts the model or a
running command; at the prompt, press it twice to exit.

Conversations are kept in memory only. Nothing about a session is written to disk, and it is
gone when the program exits.

## Configuration

All configuration is through environment variables.

| Variable | Default | |
|---|---|---|
| `ANTHROPIC_API_KEY` | (saved key) | Used first, and never saved; see [API key](#api-key) |
| `CODEOSX_MODEL` | `claude-opus-5-5` | |
| `CODEOSX_MAX_TOKENS` | 64000 | Output tokens per response (16000 with `CODEOSX_STREAM=0`) |
| `CODEOSX_EFFORT` | `high` | How hard the model works: `low`, `medium`, `high`, `xhigh`, `max`, or `default` to let the API choose |
| `CODEOSX_MAX_ITERATIONS` | 50 | Tool rounds per message before stopping |
| `CODEOSX_MAX_RETRIES` | 4 | Retries for overload, rate limit and network errors |
| `CODEOSX_TIMEOUT` | 600 | Seconds of server silence before giving up |
| `CODEOSX_BASH_TIMEOUT` | 120 | Default seconds per command (the model can ask for up to 600) |
| `CODEOSX_STREAM` | 1 | Show the reply as it is generated; `0` waits for the whole reply |
| `CODEOSX_FSYNC` | 1 | `1`: fsync each written file; `0`: skip (faster); `full`: also flush the drive cache |
| `CODEOSX_FALLBACKS` | 1 | Server-side model fallback when the model declines a request; `0` disables |
| `CODEOSX_COMPACT_AT` | 500000 | Input tokens at which the API summarises older turns (it counts, CodeOSX doesn't); `0` disables, minimum 50000 |
| `CODEOSX_CA_FILE` | | Extra PEM trust anchors (falls back to `SSL_CERT_FILE`); needed behind a TLS-intercepting proxy |
| `NO_COLOR` | | Any value turns off colour |

**Server-side fallback is on by default.** For supported models, when the model's safety
classifiers decline a request, the API may answer with another model instead; CodeOSX prints
`[answered by …]` when that happens. Set `CODEOSX_FALLBACKS=0` to always get the requested
model, or an error that names the category it declined.

**API version.** CodeOSX speaks `anthropic-version: 2026-10-21` and works with every current
model (`claude-opus-5-5` by default; `claude-fable-5-2`, `claude-mythos-5-2`, `claude-sonnet-5-5`,
`claude-haiku-5-5` and older ones through `CODEOSX_MODEL`). It sets `effort` explicitly
(Opus 5.5 would otherwise default to `medium`), never sends sampling parameters, lets the model
think adaptively, and streams tool input as it is written.

## Building

```sh
make              # optimised for size, stripped: build/codeosx
make test         # offline tests: mock API, no key or network needed (Python 3)
make DEBUG=1      # -O0 -g
make SANITIZE=1   # AddressSanitizer + UBSan
make release      # macOS universal binary: arm64 (11.0+) and x86_64 (10.13+)
make OLD=1        # old toolchains (GCC 2.95/3.x, Mac OS X 10.0-10.3)
make LTO=1 TLS_SMALL=1   # smallest: link-time optimisation, generic-code P-256 (~150 KB)
make HARDEN=1     # keep stack protector, CET and unwind tables (larger)
make dist         # source tarball
```

### Which Mac?

| Mac | How |
|---|---|
| Apple Silicon and Intel, macOS 10.13 or later | `make release` (universal binary), or `make` |
| Older Intel and PowerPC Macs | Build from source on the machine: `make`, or `make OLD=1` for GCC 2.95/3.x |

The source avoids every API newer than Mac OS X 10.0 (see `src/compat.h`). On a machine with a
dead clock battery the date is wrong and certificate checks fail; CodeOSX detects this and tells
you to set the clock.

A downloaded binary on modern macOS may be quarantined by Gatekeeper:
`xattr -d com.apple.quarantine codeosx`.

## How it works

```
main.c          flags, setup
repl.c          prompt, slash commands, one-shot mode (-p)
spinner.c       spinner while waiting
markdown.c      Markdown output, whole or streamed as it arrives
syntax.c        syntax highlighting for fenced code blocks
ui/             logo animation (ui_logo.c, ui_viewport.c)
term.c          the terminal: colour on/off (NO_COLOR, TERM=dumb), width, raw keys,
                safe printing of untrusted text
tool_display.c  tool call lines
tool_approval.c approval prompts with the full command, content or diff
agent.c         conversation loop: request -> text / tool calls -> results -> repeat
api.c           Messages API: headers, retries with backoff, error messages
msgstream.c     rebuilds the whole message from streamed (SSE) events, passes text on as it arrives
sse.c           server-sent events parser
http.c          HTTP/1.1 POST: chunked and Content-Length bodies, strict parsing
net.c           sockets with idle timeouts and Ctrl-C, BearSSL TLS 1.2
certs.c         embedded trust anchors (certs_data.h, from scripts/gen_certs.py)
apikey.c        API key: environment, Keychain or 0600 file, asking once
config.c        environment variables
util.c          Ctrl-C flag, time, strbuf_t growable buffer, json_str/json_long/json_bool
compat.h        portability rules and shims for Mac OS X 10.0
tools/          registry.c (tool table, UTF-8 cleanup), read/write/edit (files.c),
                bash (shell.c), ask_user (ask_user.c, arrow-key UI in ask_user_ui.c)
```

The conversation is stored exactly as the API returned it (including thinking blocks) and sent
back unchanged. Requests use prompt caching. A turn that fails before any tool ran is rolled back,
so retrying is always safe. Stop reasons `max_tokens`, `pause_turn` and `refusal` are handled.
Tool output is cleaned to valid UTF-8 before it is sent.

## Status

Alpha (0.1.0-dev). See [ROADMAP.md](ROADMAP.md) for what is done and what is next.

## License

MIT. Includes [BearSSL](https://bearssl.org/) (MIT) and [cJSON](https://github.com/DaveGamble/cJSON) (MIT).
