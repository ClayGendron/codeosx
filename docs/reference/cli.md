# Command line

## Synopsis

```
codeosx [-p PROMPT] [-m NAME] [--debug]
codeosx --logout
codeosx --system-prompt
codeosx --upgrade
codeosx -v | -h
```

With no `-p`, CodeOSX starts an interactive session (see
[Interactive commands and keys](interactive.md)). With `-p`, it runs
one prompt, prints the result and exits.

## Usage text

`codeosx -h` prints this (the first line names the program as you
typed it):

<!-- usage -->
```
Usage: codeosx [options]

  -p, --print PROMPT  Run one prompt and exit
  -m, --model NAME    Use fable, opus (the default), sonnet or haiku
      --logout        Remove the saved API key and exit
      --system-prompt Show the system prompt and the tools, and exit
      --upgrade       Replace this program with the newest from GitHub
      --debug         Debug output to stderr
  -v, --version       Show the version
  -h, --help          Show this help

Environment:
  ANTHROPIC_API_KEY (else a saved key, else you are asked once),
  CODEOSX_MODEL, CODEOSX_EFFORT, CODEOSX_MAX_TOKENS, CODEOSX_TIMEOUT,
  CODEOSX_BASH_WAIT, CODEOSX_STREAM, CODEOSX_FSYNC, CODEOSX_FALLBACKS,
  CODEOSX_COMPACT_AT, CODEOSX_KEY_FILE, CODEOSX_TLS, CODEOSX_PQPIPE

HTTPS (CODEOSX_TLS):
  auto    the system's TLS; pqpipe if it cannot reach the API (default)
  system  the system's TLS only (Network.framework or SecureTransport)
  pqpipe  always pqpipe: TLS 1.3 with X25519MLKEM768 key exchange
  pqpipe is a separate program, found through CODEOSX_PQPIPE, PATH,
  /usr/local/bin or /opt/homebrew/bin. /status shows the one in use.
```
<!-- /usage -->

The list of variables there is short. The full list, with defaults,
is in [Environment variables](environment.md).

## Options

Options are read left to right. `-v`, `-h`, `--logout`,
`--system-prompt` and `--upgrade` act as soon as they are read, so
anything after them is ignored.

| Option | Meaning |
|---|---|
| `-p PROMPT`, `--print PROMPT` | Run `PROMPT` as one message, with tools, until the model stops; then exit. The next argument is always taken as the prompt, even if it starts with `-`. Given twice, the last one counts. See [Run CodeOSX from a script](../how-to/run-one-shot.md). |
| `-m NAME`, `--model NAME` | Use this model instead of `CODEOSX_MODEL`, with or without `-p`. `NAME` is `fable`, `opus`, `sonnet` or `haiku`, in upper or lower case, and means the [newest model](interactive.md#commands) of that family. Anything else, a full model id included, prints `Unknown model: NAME. Use fable, opus, sonnet or haiku.` on standard error. |
| `--logout` | Delete the saved API key file and exit. It does not touch `ANTHROPIC_API_KEY`. See [Set up your API key](../how-to/set-up-api-key.md). |
| `--system-prompt` | Print everything the model is told before your first message, and exit: the system prompt, filled in for this computer and directory, then each tool with its description and its input schema (JSON). It is the text a request started here would hold; only the line breaks of the schemas are added. Needs no API key and sends nothing. On a terminal long lines wrap; into a file or a pipe they do not. See [Output format](output.md#--system-prompt). |
| `--upgrade` | Check that a C compiler, `make`, `tar` and `gzip` are there and work, download the newest source from GitHub (the `main` branch), build it, and put it in the place of the program you started. Asks for your password (`sudo`) if only an administrator can write there. If a step fails, the installed program stays as it was. Needs no API key and sends none. See [Upgrade CodeOSX](../how-to/install.md#upgrade-codeosx). |
| `--download` | The part of `--upgrade` that downloads: write the newest source, a `.tar.gz`, to standard output. |
| `--debug` | Write request sizes, stream statistics, token usage and tool result sizes to standard error, as lines starting `[debug]`. The API key is never printed. |
| `-v`, `--version` | Print `codeosx 0.1.0-dev` and exit. |
| `-h`, `--help` | Print the usage text above and exit. |
| `-y`, `--yes` | Accepted and ignored: tools always run without asking. The option is kept so older scripts still run. |

Any other argument, or `-p` or `-m` as the last argument, prints
`Unknown option: ARG`, then the usage text, on standard error.

## Exit status

| Status | When |
|---|---|
| 0 | `-p` finished; `-v`, `-h`, `--system-prompt`; `--upgrade` replaced the program; `--logout` removed the key or there was none; an interactive session ended with `/quit`, `/exit`, Ctrl-D or Ctrl-C. |
| 1 | A configuration error (an invalid `CODEOSX_*` value, a malformed `ANTHROPIC_API_KEY`), no API key, no usable HTTPS provider at startup, `--logout` could not delete the file, `--upgrade` failed, or with `-p`: the request failed (an API error, a network error, a refusal, three replies in a row cut off at `max_tokens`). |
| 2 | An unknown option, an unknown model name, `-p` without a prompt or `-m` without a name. |
| 130 | With `-p`: interrupted with Ctrl-C. |

An interactive session that hits an error prints it and waits for the
next message; the error does not change the exit status.

## Standard output and standard error

Replies, tool lines and notes such as `[interrupted]` go to standard
output. Errors (`Error: ...`), retry notices, warnings and `--debug`
lines go to standard error. See [Output format](output.md).
