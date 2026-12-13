# Tools

CodeOSX gives the model five tools. They run as soon as the model calls
them, without asking you, with your user's permissions. What that means
for safety is in [Running tools without asking](../explanation/security.md).

The tool descriptions and input schemas the model sees are in
`src/strings.txt`. Relative paths are taken from the directory
CodeOSX was started in. Paths are not confined to that directory.

Every tool result is made valid UTF-8 before it is sent: a byte that is
not part of a valid UTF-8 sequence, and a NUL byte, become `?`.

## `read_file`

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
  `write_file` and `edit_file` check them (below). `/clear` forgets
  them. CodeOSX remembers the last 256 files read.

## `write_file`

Create a file or replace all of it.

| Input | Type | Meaning |
|---|---|---|
| `filePath` | string | The file. Its directory must exist. |
| `content` | string | The whole new content. |

- An existing file must have been read with `read_file` in this
  session, and must not have changed since (same modification time and
  size). Otherwise the call fails with `File exists but has not been
  read in this session. Read it with read_file first.` or `File changed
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

## `edit_file`

Replace exact text in a file.

| Input | Type | Default | Meaning |
|---|---|---|---|
| `filePath` | string | (required) | The file. |
| `oldString` | string | (required) | The exact text to replace, white space included. |
| `newString` | string | (required) | The replacement. |
| `replaceAll` | boolean | false | Replace every occurrence. |

- The same read-before-write and unchanged-since checks as
  `write_file`, and the same atomic write.
- `oldString` must occur exactly once unless `replaceAll` is true.
  Errors: `oldString was not found in the file. It must match exactly,
  including whitespace and indentation. Read the file again.`;
  `oldString occurs N times. Add surrounding lines to make it unique, or
  set replaceAll to true.`; `oldString is empty. Use write_file to
  create a file.`; `oldString and newString are identical; nothing to
  change.`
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
| `timeout` | integer | `CODEOSX_BASH_TIMEOUT` (120) | Seconds, from 1 to 600. Values outside are clamped. |

- The command runs as `/bin/bash -c COMMAND`, or `/bin/sh -c COMMAND`
  where `/bin/bash` does not exist (Mac OS X 10.0 and 10.1), in the
  current directory. Each call is a new shell: `cd` and variables do
  not carry over.
- Standard input is `/dev/null`, so a command that waits for input
  gets end of file instead of hanging. Standard output and standard
  error go to one pipe, in the order written.
- The command runs in its own process group. On timeout or Ctrl-C the
  whole group gets `SIGTERM`, then, after at most one second, `SIGKILL`.
- The result keeps the first 40 KB and the last 40 KB of output, with
  `[... N bytes omitted ...]` between them, then one last line:
  `[Exit code N]`, `[Killed by signal N]`, `[Command timed out after N s
  and was killed]` or `[Interrupted by the user]`. No output gives
  `(no output)`.
- When the shell exits, CodeOSX waits at most 0.25 seconds more for
  output, then returns. A background job (`server &`) that keeps the
  output open cannot hang it; redirect such a job's output to a file.
- The environment is CodeOSX's, plus `PAGER=cat`, `GIT_PAGER=cat` and
  `GIT_TERMINAL_PROMPT=0`.
- A non-zero exit code is not an error for the API, but the tool line
  shows it as a failure.

`!COMMAND` in the input box uses this tool, without a `timeout` input.

## `ask_user`

Ask you one to four multiple-choice questions.

| Input | Type | Meaning |
|---|---|---|
| `questions` | array of 1 to 4 | Each with `question` (text), `header` (a short label), `multiSelect` (boolean) and `options`: 2 to 4 objects with `label` and `description`. |

- Each question is printed with numbered choices. A last choice, `Type
  something`, lets you type your own answer.
- You answer with a number, or with several numbers (`1 3`, commas also
  work) when `multiSelect` is true, then Enter.
- Ctrl-C or Ctrl-D at a prompt skips the remaining questions; the
  model gets `The user declined to answer. Ask what they would like to
  do instead.`
- Without a terminal (`-p` into a pipe, or standard input not a
  terminal) the tool does not ask: the model gets `ask_user is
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
| `Invalid input: expected {"questions": [{"question", "header", "options": [{"label", "description"}], "multiSelect"}]}` | `ask_user` got no usable question. |
| `Missing required parameter: filePath`, `Missing required parameter: command`, `Missing required parameters: filePath and content`, `Missing required parameters: filePath, oldString, newString` | A required input was missing or empty. |
| `Cannot open PATH: REASON`, `Cannot open directory PATH: REASON`, `PATH is not a regular file`, `Error reading PATH`, `Cannot write PATH: REASON`, `Write failed for PATH: REASON`, `Cannot replace PATH: REASON` | The system call failed; `REASON` is the system's message. |
| `Could not create pipe`, `Could not fork`, `Out of memory`, `out of memory` | `bash` or a file tool could not get resources. |
| `Not run: the user interrupted.` | You pressed Ctrl-C before this call started. |
| `Not run: your response hit max_tokens, so this call may be incomplete. Retry with smaller steps (e.g. shorter file content, several edits).` | The reply was cut off by `max_tokens`, or a tool input did not parse. No call in that reply runs. |

How each call looks on the screen is in [Output format](output.md).
