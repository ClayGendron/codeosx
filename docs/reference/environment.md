# Environment variables

CodeOSX has no configuration file. Everything is set with environment
variables, read once at startup (`src/config.c`, `src/apikey.c`,
`src/term.c`). An empty variable counts as unset.

## CodeOSX settings

| Variable | Default | Accepted values | Meaning |
|---|---|---|---|
| `ANTHROPIC_API_KEY` | (unset) | one word of printable ASCII, 10 to 511 characters | The API key. Used first and never saved. If unset, CodeOSX uses the saved key, or asks for one. See [Set up your API key](../how-to/set-up-api-key.md). |
| `CODEOSX_KEY_FILE` | `~/.codeosx/api_key` | a path | Where the key is saved and read. CodeOSX creates `~/.codeosx/` (mode 0700) for the default path only; for another path the directory must exist. |
| `CODEOSX_MODEL` | `opus` | `fable`, `opus`, `sonnet`, `haiku`, or a full model id (one word of printable ASCII) | The model. A name means the [newest model](interactive.md#commands) of that family. `-m` is used instead if given, and `/model` changes it at the start of a chat. |
| `CODEOSX_EFFORT` | `high` | `low`, `medium`, `high`, `xhigh`, `max`, `default` | Sent as `output_config.effort`. `default` sends none, which leaves it to the API. Not sent to models that take none. |
| `CODEOSX_MAX_TOKENS` | `64000` (`16000` with `CODEOSX_STREAM=0`) | 1 to 128000 | `max_tokens` for each response. |
| `CODEOSX_MAX_RETRIES` | `4` | 0 to 20 | Retries for one request after an overload, rate limit, server or network error. |
| `CODEOSX_TIMEOUT` | `600` | 5 to 86400 | Seconds without a byte from the server before a request fails. Connecting has its own fixed 30-second limit. |
| `CODEOSX_BASH_WAIT` | `60` | 1 to 86400 | Seconds a shell command (also a `!COMMAND`) runs before it goes on as a [background job](tools.md#background-jobs). |
| `CODEOSX_STREAM` | `1` | 0 to 1 | `1`: ask for a streamed reply and show it as it arrives. `0`: wait for the whole reply. |
| `CODEOSX_FSYNC` | `1` | `0`, `1`, `full` | How `write` and `edit` make data durable before the rename: `1` calls `fsync`; `0` skips it (faster; a crash can leave a short file); `full` uses `F_FULLFSYNC` on Mac OS X, which also flushes the drive's cache, and `fsync` where that does not exist. Any other value counts as `1`. |
| `CODEOSX_FALLBACKS` | `1` | 0 to 1 | `1`: for models that support it, let the API answer with another model when the requested model declines a request; CodeOSX prints `[answered by MODEL (server-side fallback)]`. `0`: never. |
| `CODEOSX_COMPACT_AT` | `500000` | 0 to 100000000 | Input tokens at which the API summarises older turns (server-side compaction, for models that support it). The API counts them. `0` turns compaction off. Values from 1 to 49999 count as 50000, the API's minimum. |
| `CODEOSX_TLS` | `auto` | `auto`, `system`, `pqpipe` | Which HTTPS provider to use. See [HTTPS providers](https.md). |
| `CODEOSX_PQPIPE` | (search) | an absolute path | pqpipe's full path. If unset, CodeOSX searches `PATH`, then `/usr/local/bin` and `/opt/homebrew/bin`. |

An integer outside its range, or not a number, prints
`Warning: ignoring invalid CODEOSX_NAME=VALUE (expected MIN..MAX)` and
the default is used. An invalid `CODEOSX_MODEL`, `CODEOSX_EFFORT`,
`CODEOSX_TLS` or `ANTHROPIC_API_KEY` is an error and CodeOSX exits with
status 1.

## For testing only

These point CodeOSX at another server. The offline tests use them to
talk to a mock API over plain HTTP.

| Variable | Default | Accepted values | Meaning |
|---|---|---|---|
| `CODEOSX_API_HOST` | `api.anthropic.com` | a host name | The API host. With pqpipe it must not start with `-`. |
| `CODEOSX_API_PORT` | `443` (`80` with `CODEOSX_USE_HTTPS=0`) | 1 to 65535 | The API port. |
| `CODEOSX_USE_HTTPS` | `1` | 0 to 1 | `0` sends requests, API key included, in plain text. Never use it with a real key. |

## Read from the system

| Variable | Used for |
|---|---|
| `HOME` | The default key file, `$HOME/.codeosx/api_key`. If unset, the home directory from the password database. |
| `PATH` | Finding pqpipe (absolute directories only). Shell commands get it with CodeOSX's own directory added at the end, if you started CodeOSX by a path, so that they find `codeosx`. |
| `NO_COLOR` | Any non-empty value turns colour off. |
| `TERM` | Unset, empty or `dumb`: no colour, no line editor, no spinner, ASCII glyphs. |
| `LC_ALL`, `LC_CTYPE`, `LANG` | The first one set decides whether the terminal takes UTF-8 (a value containing `UTF-8` or `utf8`). Without UTF-8, glyphs are ASCII and other characters in tool lines show as `?`. |
| `COLUMNS`, `LINES` | The terminal size when it cannot be read from the terminal (output is not a terminal). Otherwise 80 by 24. |
| `TERM_PROGRAM`, `TERM_PROGRAM_VERSION` | Whether the terminal re-wraps old lines when it gets narrower (Terminal.app from build 326, iTerm2 from version 2), so the line editor can redraw a long message correctly after a resize. |

## Set for shell commands

CodeOSX sets these in its own environment before the first shell
command, so every command (the model's and `!COMMAND`) inherits them,
along with everything else in CodeOSX's environment:

| Variable | Value | Why |
|---|---|---|
| `PAGER` | `cat` | A pager would wait for keys that never come. |
| `GIT_PAGER` | `cat` | The same for git. |
| `GIT_TERMINAL_PROMPT` | `0` | git fails instead of asking for a password. |
| `CODEOSX_SUB_AGENT` | `1` | A CodeOSX that finds it set is a [sub agent](tools.md#sub-agents): its system prompt leaves out how CodeOSX works and how to start more, and its own jobs get half a second instead of one to stop. |

Because commands inherit the environment, a command can read
`ANTHROPIC_API_KEY` if you set it. See
[Running tools without asking](../explanation/security.md).

Before each command it also sets `CODEOSX_MODEL` and `CODEOSX_EFFORT` to
the session's model and effort, for a sub agent.
