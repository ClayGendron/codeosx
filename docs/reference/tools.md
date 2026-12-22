# Tools

CodeOSX gives the model five tools. They run as soon as the model calls
them, without asking you, with your user's permissions. What that means
for safety is in [Running tools without asking](../explanation/security.md).

The tool descriptions and input schemas the model sees are in
`src/strings.txt`. Relative paths are taken from the directory
CodeOSX was started in. Paths are not confined to that directory.

Every tool result is made valid UTF-8 before it is sent: a byte that is
not part of a valid UTF-8 sequence, and a NUL byte, become `?`.

The calls of one reply run in order, one after another, except that
`bash` calls in a row run [at the same time](#several-commands-at-the-same-time).

## `read`

Read a text file with line numbers, or list a directory.

| Input | Type | Default | Meaning |
|---|---|---|---|
| `filePath` | string | (required) | File or directory. |
| `offset` | integer | 1 | First line to return (1-based). |
| `limit` | integer | 2000 | Most lines to return. |

- Each line is returned as a 6-wide line number, a tab, then the line,
  like `cat -n`. A line longer than 2000 characters is cut and ends in
  ` [line truncated]`.
- The result stops at 256 KB, always at the end of a whole line. When
  lines remain, it ends with `(File continues. Read more with offset=N.)`.
- An empty file gives `(empty file)`. An `offset` past the end is an
  error: `offset N is past the end of PATH`.
- A file with a NUL byte in its first 8000 bytes is binary: the result
  is `PATH is a binary file (N bytes); not shown.`
- A directory gives its entries sorted by name, one per line,
  directories ending in `/`, at most 1000, then `... and N more
  entries`. An empty one gives `(empty directory)`.
- A successful read of a file records its modification time and size.
  `write` and `edit` check them (below). `/clear` forgets
  them. CodeOSX remembers the last 256 files read.

## `write`

Create a file or replace all of it.

| Input | Type | Meaning |
|---|---|---|
| `filePath` | string | The file. Its directory must exist. |
| `content` | string | The whole new content. |

- An existing file must have been read with `read` in this
  session, and must not have changed since (same modification time and
  size). Otherwise the call fails with `File exists but has not been
  read in this session. Read it with the read tool first.` or `File changed
  on disk since it was last read. Read it again before modifying it.`
  A new file needs no read.
- The write is atomic: the content goes to `PATH.codeosx-PID.tmp` in the
  same directory, is synced (see `CODEOSX_FSYNC`), then renamed over
  the file. An existing file keeps its permission bits. If anything
  fails, the temporary file is removed and the old file is untouched.
- A symbolic link is written through in place, so the link stays a
  link. That write is not atomic.
- The result is `Created PATH (N bytes, N lines)` or `Overwrote PATH (N
  bytes, N lines)`.

## `edit`

Replace exact text in one file, in one place or several.

| Input | Type | Default | Meaning |
|---|---|---|---|
| `filePath` | string | (required) | The file. |
| `edits` | array | (required) | The replacements, each with the inputs below. |
| `edits[].oldString` | string | (required) | The exact text to replace, white space included. |
| `edits[].newString` | string | (required) | The replacement. |
| `edits[].replaceAll` | boolean | false | Replace every occurrence. |

- The same read-before-write and unchanged-since checks as
  `write`, and the same atomic write.
- Every `oldString` is matched against the file as it was before the
  call, so the order of the edits does not matter and two edits can swap
  two words. Edits must not overlap: `No edit was applied. edits[N] and
  edits[N] overlap. Merge them into one edit.`
- All edits are applied, in one write, or none. The error lists every
  edit that failed, after `No edit was applied.`, as `edits[N]:` (counted
  from 0) and one of the messages below; with a single edit, only the
  message.
- `oldString` must occur exactly once unless `replaceAll` is true.
  Errors: `oldString was not found in the file. It must match exactly,
  including whitespace and indentation. Read the file again.`;
  `oldString occurs N times. Add surrounding lines to make it unique, or
  set replaceAll to true.`; `oldString is empty. Use the write tool to create a file.`; `oldString and newString are identical; nothing to
  change.`; `oldString and newString are required.`
- Models do not always follow the schema. `edits` as a JSON string, a
  single edit without a list, and `oldString`, `newString` and
  `replaceAll` next to `filePath` all work. A second replacement in an
  invented input such as `oldString2` is refused, not ignored: `Put each
  replacement in its own item of edits.`
- Files up to 32 MB can be edited; larger ones give `PATH is too large
  to edit (N bytes)`. The match is byte for byte, so it works on any
  bytes, but the model only ever sees the file as cleaned UTF-8 (see
  above): text containing bytes that are not UTF-8 cannot be matched.
- The result is `Edited PATH: replaced N occurrence(s).`

## `bash`

Run a shell command and return its output and exit code.

| Input | Type | Default | Meaning |
|---|---|---|---|
| `command` | string | (required) | The command. |
| `background` | boolean | false | Make it a background job at once, for a server or a watcher. |

- The command runs as `/bin/bash -c COMMAND`, or `/bin/sh -c COMMAND`
  where `/bin/bash` does not exist (Mac OS X 10.0 and 10.1), in the
  current directory. Each call is a new shell: `cd` and variables do
  not carry over.
- Standard input is `/dev/null`, so a command that waits for input
  gets end of file instead of hanging. Standard output and standard
  error go to one pipe, in the order written.
- The command runs in its own process group. On Esc or Ctrl-C the whole group
  gets `SIGTERM`, then, after at most one second, `SIGKILL`.
- A command that is still running after 60 seconds (`CODEOSX_BASH_WAIT`)
  is not killed: it goes on as a background job (below), and the call
  returns. There is no other time limit.
- The result keeps the first 40 KB and the last 40 KB of output, with
  `[... N bytes omitted ...]` between them, then one last line:
  `[Exit code N]`, `[Killed by signal N]`, `[The human canceled this tool
  call]` (for a `!COMMAND`, `[The human canceled this command]`) or the line
  of a background job. No output gives `(no output)`.
- When the shell exits, CodeOSX waits at most 0.25 seconds more for
  output, then returns. A `server &` that keeps the output open cannot
  hang it, but is on its own: it is not a job, and it stops when it next
  writes, unless its output goes to a file.
- The environment is CodeOSX's, plus `PAGER=cat`, `GIT_PAGER=cat` and
  `GIT_TERMINAL_PROMPT=0`.
- A non-zero exit code is not an error for the API, but the tool line
  shows it as a failure.

`!COMMAND` at the prompt uses this tool, without `background`.

### Several commands at the same time

When a reply has several `bash` calls in a row, their commands start
together, up to 8 at a time. With more, the next one starts when any of
them has ended.

- A call to another tool ends the row: it waits for the commands before
  it, and the commands after it wait for it.
- Each is shown when it has ended or become a background job, so the one
  that ends first is shown first. The time on its line is its own. The
  model goes on when that is true of all of them, as with a single call,
  and gets the results in the order of its calls.
- The commands can get in each other's way, as two `git` commands do that
  both need the index. The model is told to put commands that depend on
  each other or change the same files in one call, joined with `&&`.
- Esc stops all of them at once. One that had already ended keeps its
  result.
- The time until a command becomes a job counts from its own start.

### Background jobs

A command becomes a job after 60 seconds, or with `background` after one
second, so that a command that fails at once gives a plain result with its
output and exit code.

- The call returns the output so far and, as its last line, `[Still
  running, now as background job N; output in /tmp/codeosx-PID-N.log.
  Stop it with kill -TERM -N]`.
- `N` is the job's process group; the tool line shows it (`background job
  N`). `kill -TERM -N` stops the job and
  everything it started; `kill -0 N` tells whether it still runs.
- The file has the output so far, as the call returned it, and collects
  the rest. Only you can
  read it. When it grows past 64 MB it starts again, with the line `[...
  earlier output dropped ...]`.
- When a job ends, `[Background job N ended with exit code N; output in
  PATH]` or `[Background job N was killed by signal N; output in PATH]` is
  shown and given to the model. While the model works, that is after the
  result of the tool call that is running.
- Between turns, the end of a job wakes the model: the note is printed
  above the prompt, which keeps what you were typing, and a turn starts
  with it as the message, followed by
  `[The note above was sent by CodeOSX, not by the user.]`. The result of
  the call that made the job ends with `. You will be woken when it ends]`. If
  that turn fails, the note goes along with your next
  message (so does the output of a `!COMMAND`).
- The note waits for your next message, and starts no turn, when you
  stopped the model with Esc and have sent nothing since, when the job
  was stopped with `SIGTERM`, and without the line editor (a pipe,
  `TERM=dumb`).
- All this holds for your own `!COMMAND` too.
- `/clear` and the end of CodeOSX (`/quit`, the end of a `-p` run, a
  closed window, `SIGTERM`) stop all jobs, with everything they started,
  and remove their files: `SIGTERM` first, and `SIGKILL` for what is left
  after a second. A command still in the foreground is stopped the same
  way. Only `kill -9` on CodeOSX itself leaves them behind.
- At most 16 jobs run at a time. With 16, a further command stays in the
  foreground until it ends or a job does. The file of an ended job is
  removed when 16 more have started.

### Sub agents

`codeosx -p 'TASK'` in a command is a sub agent: a separate CodeOSX with a
conversation of its own, which does the task and prints its answer. The
system prompt tells the model to start one with `background` for a large,
separate piece of work. Nothing else is special about it: it is a
background job, its end wakes the model, and it stops when CodeOSX exits.

- It uses the model and effort chosen in this session, the same API key
  and the same directory. It knows nothing else about the conversation.
- With `-m` it uses another model: `fable`, `opus`, `sonnet` or `haiku`
  (see [Options](cli.md#options)). The model is told so, and can give a
  small job to a cheaper one.
- `codeosx` is found even when you started it by its path: the program's
  directory is added at the end of `PATH` for commands.
- Its output file has its tool lines, then its answer at the end.
- A sub agent is not told about sub agents (`CODEOSX_SUB_AGENT` is set),
  so it does not start more of them on its own.
- Each one makes API requests of its own, and like every CodeOSX it runs
  tools without asking.

## `ask`

Ask you one to four multiple-choice questions, to find out what you need
or to leave a decision to you.

| Input | Type | Meaning |
|---|---|---|
| `questions` | array of 1 to 4 | Each with `question` (text), `header` (a short label), `multiSelect` (boolean) and `options`: 2 to 4 objects with `label` and `description`. |

- Each question is printed with numbered choices. A last choice, `Type
  something`, lets you type your own answer.
- You answer with a number, or with several numbers (`1 3`, commas also
  work) when `multiSelect` is true, then Enter. The [keys of the
  prompt](interactive.md#keys-at-the-prompt) work, except those for earlier
  messages, Ctrl-L, and Ctrl-J, which is Enter here.
- Esc at a prompt [stops the model](interactive.md#stopping-the-model).
- Ctrl-D at a prompt skips the remaining questions; the
  model gets `The user declined to answer. Ask what they would like to
  do instead.`
- Without a terminal (`-p` into a pipe, or standard input not a
  terminal) the tool does not ask: the model gets `The ask tool is
  unavailable: not running in an interactive terminal. Proceed with your
  best judgment and state your assumptions.`
- The result is `The user answered:` followed by each question and the
  answers.

## Other results the model can get

| Result | When |
|---|---|
| `Unknown tool: NAME` | The model called a tool that does not exist. |
| `Tool input must be a JSON object` | The input was not an object. |
| `Tool produced no result` | A tool returned nothing (a bug). |
| `Invalid input: expected {"questions": [{"question", "header", "options": [{"label", "description"}], "multiSelect"}]}` | `ask` got no usable question. |
| `Missing required parameter: filePath`, `Missing required parameter: command`, `Missing required parameters: filePath and content`, `Missing required parameters: filePath, and edits: a list of {oldString, newString}` | A required input was missing or empty. |
| `Cannot open PATH: REASON`, `Cannot open directory PATH: REASON`, `PATH is not a regular file`, `Error reading PATH`, `Cannot write PATH: REASON`, `Write failed for PATH: REASON`, `Cannot replace PATH: REASON` | The system call failed; `REASON` is the system's message. |
| `Could not create pipe`, `Could not fork`, `Out of memory`, `out of memory` | `bash` or a file tool could not get resources. |
| `[The human canceled this tool call]` | You pressed Esc while this call ran. After the output of a command, if it had any. |
| `[The human canceled this tool call before it ran]` | You pressed Esc before this call started. |
| `Not run: your response hit max_tokens, so this call may be incomplete. Retry with smaller steps (e.g. shorter file content, several edit calls).` | The reply was cut off by `max_tokens`, or a tool input did not parse. No call in that reply runs. |

How each call looks on the screen is in [Output format](output.md).
