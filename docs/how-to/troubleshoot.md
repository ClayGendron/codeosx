# Troubleshoot

Find the message CodeOSX printed, then read its section. Errors start
with `Error:` on standard error. Network errors usually start with
`HOST:PORT:`, for example `api.anthropic.com:443:`, and TLS errors from
the Mac's TLS end with `(error N)`, the system's error number; both are
left out of the headings below. Words in capitals (`PATH`, `N`, `REASON`)
stand for what CodeOSX fills in.

Three quick checks help in most cases:

```
$ date                         # is the clock right? certificates depend on it
$ codeosx -v                   # is this the binary you think it is?
$ codeosx                      # then /status: model, key source, HTTPS provider
```

In an interactive session, `/status` shows the HTTPS provider in use
or, until a connection works, why the last one failed.

## Starting up

### `Unknown option: ARG`

An argument CodeOSX does not know, or `-p` or `-m` with nothing after it. Exit
status 2. See [Command line](../reference/cli.md).

### `Error: ANTHROPIC_API_KEY looks malformed (it must be one word with no spaces or control characters).`

`ANTHROPIC_API_KEY` is set but contains a space, a control character or
a non-ASCII character, or is shorter than 10 or longer than 511
characters. A key copied with a trailing newline or a quote is the
usual cause. Set it again, or unset it to use the saved key.

### `Unknown model: NAME. Use fable, opus, sonnet or haiku.`

`-m` takes one of those four names, without a version. For another model,
give its full id in `CODEOSX_MODEL` instead (see
[Choose the model and the effort](choose-model-and-effort.md)).

### `Error: invalid CODEOSX_NAME`

`CODEOSX_MODEL`, `CODEOSX_EFFORT` or `CODEOSX_API_HOST` contains a
space or a control character, or is too long. Model names are one word,
such as `opus` or `claude-opus-5-6`.

### `Error: CODEOSX_EFFORT must be low, medium, high, xhigh, max or default.`

Use one of those words.

### `Error: CODEOSX_TLS must be auto, system or pqpipe.`

Use one of those words, or unset it for `auto`.

### `Warning: ignoring invalid CODEOSX_NAME=VALUE (expected MIN..MAX)`

A number setting is not a whole number in its range. CodeOSX uses the
default and goes on. The ranges are in
[Environment variables](../reference/environment.md).

### `Error: CODEOSX_TLS=system, but this build has no system TLS (set CODEOSX_TLS=pqpipe or auto).`

This binary was built without the Mac's TLS (`make SYSTLS=0`, or a
system other than macOS). Use pqpipe: see
[Set up HTTPS](set-up-https.md).

### `Error: CODEOSX_TLS=pqpipe, but pqpipe was not found.`

You asked for pqpipe and CodeOSX could not find it in `PATH`,
`/usr/local/bin` or `/opt/homebrew/bin`. The message goes on with how to
install it:

```
Install pqpipe and run codeosx again:
  git clone https://github.com/ClayGendron/pqpipe
  cd pqpipe
  make && sudo make install
For a copy somewhere else, set CODEOSX_PQPIPE=/path/to/pqpipe.
(On an older Mac, download the source on another computer and copy it over.)
```

See [Set up HTTPS](set-up-https.md#install-pqpipe).

### `Error: CODEOSX_PQPIPE=PATH is not an executable file (give its full path).`

`CODEOSX_PQPIPE` must be the absolute path of the pqpipe program, and
the file must be executable (`chmod +x`). A relative path or a
directory does not work. When it is set, CodeOSX does not search
elsewhere.

## Installing and upgrading

### `DIR is not writable. Try: sudo make install`

You may not write to that folder, by default `/usr/local/bin`. Use `sudo`, or
install into a folder of your own with `make install PREFIX=$HOME`.

### `Not installed, or not working: PROGRAMS`

`codeosx --upgrade` builds CodeOSX from source and could not find these
programs, or, for `cc`, could not compile a small test program. Install
Apple's developer tools: `xcode-select --install` on a current Mac, or
Xcode for your system on an old one. Then run it again.

### `GitHub answered with status N`

The download failed on GitHub's side. Try again later. Your program was
not changed. Errors with `codeload.github.com:443:` in front are about
the connection: see [HTTPS](#https).

### `cannot write the download`

The disk is full, or `TMPDIR` (else `/tmp`) cannot be written to.

### `The build failed. PATH is as it was.`

The lines above it are the compiler's last messages. The newest source
may be broken for your system: please open an issue on GitHub with
those lines, and go on using the version you have.

## The API key

### `Error: no API key. Set ANTHROPIC_API_KEY, or run codeosx once in a terminal to save one.`

No `ANTHROPIC_API_KEY`, no saved key, and CodeOSX cannot ask because
standard input or output is not a terminal (a script, `-p` in a pipe).
Set `ANTHROPIC_API_KEY`, or run `codeosx` once in a terminal and type
the key. See [Set up your API key](set-up-api-key.md).

### `No API key entered.`

You pressed Enter, Ctrl-C or Ctrl-D at the `API key:` prompt. CodeOSX
exits; start it again.

### `That does not look like an API key (one word, no spaces). Try again.`

What you typed contains a space or is shorter than 10 characters. After
three tries CodeOSX exits.

### `Could not save the key (PATH: REASON); using it for this session only.`

CodeOSX could not write the key file, for example because the directory
of `CODEOSX_KEY_FILE` does not exist or is not writable. The key works
until you quit. Fix the path, or use `ANTHROPIC_API_KEY`.

### `Warning: ignoring PATH: it must belong to you and be readable only by you (chmod 600 PATH)`

The key file is readable by other users, or belongs to another user.
CodeOSX does not use it, and asks for a key again. Run the `chmod`
command it shows, or delete the file with `codeosx --logout`.

### `Warning: the key saved in PATH looks malformed; ignoring it.`

The key file holds something that is not a key (two words, a control
character, fewer than 10 characters). CodeOSX asks for a new key and
replaces the file.

### `Warning: cannot read PATH: REASON`

The key file exists but cannot be opened, for example because of its
permissions. Fix it or delete it.

### `Error: cannot remove PATH: REASON`

`codeosx --logout` could not delete the key file. Delete it yourself.

### `The saved API key was rejected. Run codeosx --logout, then start codeosx again to enter a new one.`

Printed after `API error 401` when the key came from the key file. The
key was revoked or mistyped. Do as it says.

## HTTPS

### `This Mac's TLS can't connect to HOST: REASON.`

In `auto` mode, the Mac's TLS failed in TLS itself and pqpipe is not
installed. `REASON` is one of the TLS messages below. The message goes
on with how to install pqpipe. Before Mac OS X 10.9 this is expected:
the system has no TLS 1.2. Install pqpipe: see
[Set up HTTPS](set-up-https.md).

### `This build of CodeOSX uses pqpipe for HTTPS, and it was not found.`

This binary has no system TLS (`make SYSTLS=0`, or not macOS), so it
needs pqpipe. Install it, or set `CODEOSX_PQPIPE`.

### `the server did not speak TLS 1.2 or newer`

The Mac's TLS and the server found no TLS version in common.
api.anthropic.com needs TLS 1.2 or newer; SecureTransport has it only
from Mac OS X 10.9. In `auto` mode CodeOSX switches to pqpipe when it
is installed. Otherwise install pqpipe, or set `CODEOSX_TLS=pqpipe`.

### `the server did not speak TLS`

The server answered in something other than TLS: a captive portal (a
hotel or airport network that wants you to log in), a plain HTTP
proxy, or the wrong `CODEOSX_API_HOST` or `CODEOSX_API_PORT`. Open a web
page in a browser to get past a portal.

### `certificate not trusted`

The Mac's TLS could not build a trusted chain for the server's
certificate. Causes:

- An old Mac whose root certificates are older than the API's
  certificate authority. In `auto` mode CodeOSX switches to pqpipe,
  which brings its own roots; install pqpipe.
- A network that inspects TLS (a company proxy) with a root
  certificate this Mac does not trust. See
  [Use CodeOSX behind a TLS-inspecting proxy](use-behind-a-proxy.md).

### `certificate expired or not yet valid (check the system clock)`

Usually the Mac's clock is wrong. Set the date and time and try again.

### `the system clock is wrong: set the correct date and time`

The certificate check failed on dates and the clock is more than a day
before the date this CodeOSX was built. An old Mac with a flat clock
battery starts with a date years in the past. Set the date and time
(System Preferences, or `sudo date`).

### `certificate does not match the host name`

The certificate is not for the host CodeOSX connected to: a proxy or
captive portal answered instead, or `CODEOSX_API_HOST` names another
server.

### `TLS handshake failed`

Any other TLS failure. Try `CODEOSX_TLS=pqpipe` to see whether pqpipe
gets through, and `/status` for details.

### `TLS handshake: REASON`

`TLS handshake: timed out`: the handshake took longer than `CODEOSX_TIMEOUT` (SecureTransport). A
very slow network, or a firewall that swallows packets.

### `cannot resolve host HOST`

DNS failed: no network, or a wrong `CODEOSX_API_HOST`. Without
Network.framework, CodeOSX resolves IPv4 addresses only. Check the
network, then try again. With pqpipe,
pqpipe reports its own DNS errors.

### `connect: REASON`

The TCP connection failed: `connect: timed out` after 30 seconds,
`connect: Connection refused`, `connect: Network is unreachable`, and so
on. A firewall, no network, or a proxy that must be used for all
traffic. CodeOSX does not use HTTP proxies (`https_proxy` is ignored),
so a network that only allows traffic through one cannot be used.

### `pqpipe: ...`

A line that starts with `pqpipe:` is pqpipe's own error, passed on
unchanged, for example
`pqpipe: api.anthropic.com:443: certificate not trusted`. pqpipe's
[troubleshooting page](https://github.com/ClayGendron/pqpipe/blob/main/docs/how-to/troubleshoot.md)
explains each one. CodeOSX does not retry pqpipe's certificate errors,
alerts and usage errors. `pqpipe: cannot run it` means CodeOSX found
the file but the system could not run it (wrong architecture, not a
program).

### pqpipe timed out

`HOST:PORT: pqpipe: timed out`: pqpipe did not finish the handshake within 30 seconds.

### `pqpipe failed (exit status N)` and `pqpipe exited (exit status N)`

pqpipe stopped without printing an error, during the handshake
(`failed`) or later (`exited`). Run pqpipe by hand to see why:
`pqpipe -v api.anthropic.com </dev/null`.

### `cannot start pqpipe: REASON`, `socketpair: REASON`, `pipe: REASON`, `socket: REASON`

The system refused to create a process, socket or pipe, usually
because of a limit on processes or open files. Close other programs and
try again.

### `bad host name for pqpipe`

`CODEOSX_API_HOST` starts with `-` or is too long.

### `cannot create a TLS context`

SecureTransport could not start a connection. Try again; if it
persists, use `CODEOSX_TLS=pqpipe`.

## During a request

Network errors that happen after the connection is up:

| Message | Meaning |
|---|---|
| `sending request: REASON` | The request could not be sent. |
| `reading response: timed out` | No byte from the server for `CODEOSX_TIMEOUT` seconds (default 600). |
| `reading response: interrupted` | You pressed Ctrl-C (with `-p`). |
| `reading response: connection closed or malformed response` | The server or the network closed the connection, or the reply was not valid HTTP. |
| `read failed: REASON`, `read failed: connection lost` | Reading from the connection failed. |
| `write failed: REASON`, `write failed: connection closed` | Writing to the connection failed. |
| `TLS read failed (error N)`, `TLS write failed (error N)` | SecureTransport failed after the handshake. |
| `timed out waiting for the server`, `connection error` | The same, without more detail. |
| `malformed HTTP status line`, `bad Content-Length` | The reply was not valid HTTP: a proxy, or the wrong host. |
| `response too large` | The reply was larger than 64 MB (or an error reply larger than 64 KB). |
| `response stopped by consumer` | Reading stopped because the reply could not be used (see the stream errors below). |
| `out of memory`, `Out of memory`, `Out of memory building the request` | CodeOSX could not allocate memory. Free memory, or start a new chat with `/clear`. |

CodeOSX retries these up to `CODEOSX_MAX_RETRIES` times, printing:

### `MESSAGE` then `Retrying in Ns (attempt N of M)...`

A request failed and will be sent again after the wait shown. Esc
stops waiting. See [Retries](../reference/messages-api.md#retries).

### `(response cut off after partial output; nothing was run)`

Added to an error when part of the reply was already on the screen. To
avoid printing text twice, CodeOSX does not retry then. No tool from
that reply ran. If no tool had run earlier in the turn, the turn is
forgotten; send the message again. Otherwise the results so far are
kept, and your next message continues from them.

### `(stream incomplete after N events)`

Added to a network error that broke a streamed reply. If it keeps
happening, try `CODEOSX_STREAM=0`.

## API errors

### `API error STATUS TYPE: MESSAGE (request-id ID)`

The API refused the request. `MESSAGE` is the API's own explanation.
The common ones:

| Status and type | What to do |
|---|---|
| `400 invalid_request_error` | Read the message. A model that does not take a setting CodeOSX sends, or a conversation the API will not accept, are possible causes. `/clear` starts over. |
| `401 authentication_error` | The key is wrong or revoked. Set a new one: see [Set up your API key](set-up-api-key.md). |
| `403 permission_error` | The key may not use this model or feature. |
| `404 not_found_error` | Often a model name that does not exist. Check `CODEOSX_MODEL` or `/model`. |
| `413 request_too_large` | The conversation is too large. `/clear`, or lower `CODEOSX_COMPACT_AT`. |
| `429 rate_limit_error` | Too many requests or tokens. CodeOSX retries when the API says when to; without a `retry-after` header (a spend limit, for example) it stops. |
| `500 api_error`, `529 overloaded_error` | A problem on the API side. CodeOSX retries; if retries run out, wait and send the message again. |

The request id helps Anthropic support find the request.

### `API error STATUS: BODY`

The error reply was not the API's JSON, or was empty (`(empty body)`):
usually a proxy or captive portal answered.

### `API error (mid-stream) TYPE: MESSAGE`

The API reported an error in the middle of a streamed reply.
`overloaded_error`, `api_error`, `timeout_error` and `rate_limit_error`
are retried if nothing was shown yet.

### `stream ended early (N events, no message_stop)`

The streamed reply stopped before its end. Retried if nothing was shown
yet.

### `the API returned a response that could not be parsed`

The reply was not a message CodeOSX understands. `The API returned a
response that could not be parsed`, with a capital T, means a reply
without content. Not retried. If it
repeats, try `CODEOSX_STREAM=0` and report it.

Errors in the stream's format, which a correct server never sends; each
one stops the request:

| Message |
|---|
| `malformed event in stream`, `malformed or oversized event stream` |
| `unexpected EVENT in stream`: an event that cannot come at that point, or that lacks something. `EVENT` is its type, such as `content_block_delta` |

### `The model declined to continue with this request (safety category: CATEGORY).`

The model refused (stop reason `refusal`). No tool from that reply ran
and the reply is not kept; the rest of the turn is handled as for any
failure (see [Rollback](../explanation/reliability.md#rollback)).
Rephrase the request. Without
`CODEOSX_FALLBACKS=0`, a supported model may already have handed the
request to another model; this message means none answered. Without a
category: `The model declined to continue with this request.`

### `Stopped after three replies in a row were cut off at max_tokens. Send a message to continue, or raise CODEOSX_MAX_TOKENS.`

The model kept writing a tool call longer than one reply can be, such as
a very large file, and none of those calls ran. The conversation is kept.
Ask for smaller steps, or start CodeOSX with a higher
`CODEOSX_MAX_TOKENS` (at most 128000). With `-p` the exit status is 1.

### `[interrupted]`

You pressed Esc. A command that was running was killed. The conversation
is kept as far as it had come, and your next message goes on from there:
see [Stopping the model](../reference/interactive.md#stopping-the-model).
With `-p` you pressed Ctrl-C, and the exit status is 130.

## Other problems

**Garbled characters or boxes.** The terminal's character set does not
match the locale. Set `LANG=en_US.UTF-8` in a UTF-8 terminal, or unset
`LANG` and `LC_ALL` for plain ASCII output.

**Colours in a log file.** Colour is off when output is not a terminal.
To turn it off in a terminal, set `NO_COLOR=1`.

**The prompt draws badly after resizing.** Older terminals that cut
lines instead of re-wrapping them can leave a piece of a long message
above its redrawn rows; nothing else is lost. Ctrl-L redraws on a clean
screen.

**A command hangs.** Commands get no input (`/dev/null`), but a program
may wait for a key anyway, or a server may start in the foreground.
Press Esc to stop it. After 60 seconds (`CODEOSX_BASH_WAIT`) it goes
on in the background and the model goes on too; ask it to stop the job,
or type `!kill -TERM -N` with the job's number, which its tool line
shows.

**A server the model started is gone.** Background jobs stop at `/clear`
and when CodeOSX exits. Start a server that must stay in another window,
or with `!nohup COMMAND > FILE 2>&1 &`.
