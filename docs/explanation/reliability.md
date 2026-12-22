# Reliability: rollback, atomic writes, retries

A coding agent changes files and runs commands for you, often while you
are not watching. When something fails (the network, the API, the
model, a command), CodeOSX should leave your files and the conversation
in a state that is easy to reason about. This page explains how.

## The conversation is kept exactly

CodeOSX keeps every message the API returns exactly as it came,
thinking blocks and signatures included, and sends it back unchanged.
It never rebuilds a message from what it printed. The API checks
thinking blocks, so an edited history would be rejected; a verbatim one
also means the model sees exactly what it said.

All tool results of one reply go back together in one message, in the
order of the calls.

## Rollback

A turn is everything from your message to the model's final answer:
several requests, and the tools run in between. If the turn fails
(network error after retries, API error, refusal):

- **No tool has run yet:** the whole turn is forgotten, as if you had
  not sent the message. Sending it again is always safe. If you had
  sent another message while the model worked, that starts the next turn,
  and the dropped one goes with it (not after a refusal).
- **Tools have run:** their results stay in the conversation, because
  the files have changed and the model must know. A last reply from
  the model that was not answered is dropped. Your next message is
  added to the results, so the model sees both what it did and what you
  say next.

A refusal is never added to the conversation, and no tool from a
refused or cut-off reply runs.

Stopping the model with Esc is not a failure, and nothing is rolled back.
The API accepts a conversation only if every tool call has a result and
no block is half finished, so CodeOSX cuts the reply back to its last
finished part (text may end anywhere), answers the calls that did not
finish with a result that says you canceled them, and tells the model
that you stopped it. See [Stopping the
model](../reference/interactive.md#stopping-the-model).

## Retries

Requests are retried, up to `CODEOSX_MAX_RETRIES` (4) times, when a
retry can help: timeouts, connection errors, 408, 409, 429 with a
`retry-after`, and 5xx, unless the API says `x-should-retry: false`.
The wait starts at 1 second and doubles up to 30, with random jitter so
that many clients do not retry at once; the API's `retry-after` is
honoured up to 60 seconds. Esc stops waiting.

A request is not retried once part of the reply has been printed:
retrying would print the text twice, and the half-shown reply cannot
be kept. CodeOSX says `(response cut off after partial output; nothing
was run)` and rolls back. Errors that would fail the same way again
are not retried either: a failed TLS handshake or untrusted
certificate, pqpipe missing, or a certificate error or alert from
pqpipe.

## Atomic writes

`write` and `edit` never write into the file you have. They
write a temporary file next to it, sync it to disk, and rename it over
the original. A crash, a full disk or Ctrl-C leaves either the old file
or the new one, never a half-written mix.
`CODEOSX_FSYNC` sets how hard the sync is: `1` (`fsync`, the default),
`full` (`F_FULLFSYNC` on macOS, which also flushes the drive's cache),
or `0` (no sync, faster on slow disks).

Symbolic links are the exception: they are written through in place, so
the link stays a link. See [Files](../reference/files.md) for the other
side effects of replacing a file.

## Read before write

The model must read a file before it may change or overwrite it, and
the file must not have changed on disk since that read (size and
modification time are compared). Otherwise the write is refused and the
model is told to read it again. This catches the model writing from a
stale memory of a file, and you editing a file while the agent works on
it.

`edit` replaces exact text that must occur once (or every
occurrence, if asked). If the text is not found, or found more than
once, nothing is written.

## Waiting

Every wait in CodeOSX (network reads and writes, the TLS handshake,
pqpipe's report, a running command, the pause between retries) waits in
slices of at most 100 milliseconds, with `select()` or, for
Network.framework, a semaphore, and checks for Esc, Ctrl-C and its deadline
between slices. Nothing blocks forever: a server that stops sending times out
after `CODEOSX_TIMEOUT`, a pqpipe handshake after 30 seconds, and a
command goes on as a background job after 60 seconds
(`CODEOSX_BASH_WAIT`). While several commands run at the same time, one loop
reads the output of all of them, so none is held up by another. Esc stops
every running command with its whole process
group, and leaving CodeOSX, also by a closed window, does the same for
every background job.

## Strict parsing

HTTP replies, event streams and JSON are parsed strictly: a malformed
reply is an error, not a guess. Tool output is cleaned to valid UTF-8
before it is sent, so a binary file or a strange command cannot make
the next request invalid. The parsers are fuzzed (see
[Tests](../reference/tests.md#fuzzing)).
