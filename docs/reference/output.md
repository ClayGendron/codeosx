# Output format

CodeOSX only ever adds lines below what is on the screen. Only the
last rows are redrawn: the spinner, and the prompt you are typing at.
`/clear` and Ctrl-L push the screen up and draw the banner at the top. Why is in [The append-only terminal](../explanation/terminal-ui.md).

## Layout

- Exactly one blank line separates blocks: your message, each part of
  the reply, each tool call, a note, an error.
- While waiting for the model or a tool, a spinner sits on a line of its own, a
  blank line below the output, where the next block goes: a
  `*` (in the column where the reply's `*` goes), a label (`Thinking`,
  `Pondering`, `Consulting Finder`, ...) and a frame from `| / - \`.
  During server-side compaction the label is `Compacting context`.
- In an interactive session the spinner stays until the turn ends, also
  while a reply streams, with the [prompt](#the-prompt) below it. Lines
  are printed above the two. With `-p`, `--debug`, or no line editor
  there is no such prompt, and the first line of the reply (or a tool
  line, or an error) takes the spinner's place.
- Into a pipe or file, there is no spinner, no colour, no line editor,
  and no blank line at the very start.

## Replies

With colour on, replies are rendered from Markdown a line at a time as
they arrive:

- The first line starts with `* `; later lines are indented two spaces.
- Prose wraps on spaces at 90 columns, or the terminal's width if it is
  narrower (read again for every line). A word longer than the line
  (a URL) is not broken.
- `#` and `##` headers are bold and underlined, `###` to `######` bold.
  `**bold**`, `*italic*` and `` `code` `` are shown without their
  markers. `---`, `***` and `___` are rules. List items are indented
  with `*` as the marker; a `>` quote is shown behind `|`.
- Fenced code blocks are indented and never wrapped. They are
  highlighted for 11 languages, by the fence's language name: C, C++,
  Objective-C, Swift, Go, Python, JavaScript, TypeScript, shell, JSON
  and diff (the names each one accepts are in `src/syntax.c`). Other
  languages are shown dim.
- A table is held until its last row arrives, then printed once,
  between `+---+` borders (up to 20 columns; after 100 rows a new table
  starts, with the same header). `\|` in a cell is a `|`. It is never wider than prose. Each column is as wide as its
  widest cell if that fits. If not, the widest columns are made
  narrower, their text wraps on spaces inside the cells, and a border
  goes below every row; words longer than 12 columns (URLs) may be
  broken. If even that does not fit, because there are too many columns,
  each row becomes a block of `| header | cell |` lines (or of cells
  alone, in a table without a header).

With colour off (`NO_COLOR`, `TERM=dumb`, or output not a terminal),
replies are printed as the model wrote them, Markdown markers
included, a line at a time. In an interactive session a long line is
printed in rows as it arrives, broken at spaces.

In both modes, control characters from the model (other than newline
and tab) are removed, or shown as `^X` or `?` with colour off, so a
reply cannot move the cursor or change the terminal.

## Tool calls

While the model writes its calls, and while they run, there is only the
spinner. When a call has ended, or has become a background job, it is
printed once, with its output, above the spinner. The calls run in order, but
commands in a row run
[at the same time](tools.md#several-commands-at-the-same-time) and are
printed in the order they end. Only `ask` prints its header first, then its
questions.

A call that ran is one header line, then sometimes a block under it:

```
• Read hello.c  7 lines

• Edit hello.c  +1 -1
  | 2
  | 3   int main(void)
  | 4   {
  | 5 -     printf("hello\n");
  | 5 +     printf("hello, world\n");
  | 6       return 0;
  | 7   }

x Bash make test  exit 2  1.4s
  | cc -c main.c
  | … (more lines)
  | FAILED test_61
```

The header is: a glyph, the tool's short name, its target (a path,
relative to the current directory when it is under it, or the first
line of a command, with `…` when more lines follow), a summary, and the
time taken when it was one second or more. It is cut to fit the width,
never wrapped: the time goes first, then the end of a command, or the
summary after a path.

| Glyph | ASCII form | Meaning |
|---|---|---|
| `•` (green) | `o` | Done. |
| `x` (red) | `x` | Failed: an error, or a command that exited non-zero, was killed or interrupted. |
| `?` (yellow) | `?` | Asking you (`ask`); the questions follow. |

| Tool | Short name | Summary |
|---|---|---|
| `read` | `Read` | `N lines`, `N entries`, `binary file` |
| `write` | `Write` | `created, N lines`; `overwrote, N lines, +ADDED -REMOVED` (no counts if nothing changed; `final newline only`) |
| `edit` | `Edit` | `+ADDED -REMOVED` lines; `+A -R in N places` for several; `final newline only` |
| `bash` | `Bash` | nothing on success; `exit N`, `killed`, `interrupted`; `background job N` |
| `ask` | `Ask` | `N questions` |

The block under the header, each line behind a dim `|`:

| Block | Shown whole up to | If longer |
|---|---|---|
| A command's output | 20 lines | the first 5 and the last 15 |
| The output of a command that failed, or of your own `!COMMAND` | 50 lines | the first 10 and the last 40 |
| The diff of an edit, or of a file overwritten | 60 lines | the first 40 and the last 20 |
| A new file | 40 lines | the first 40 |
| An error | 3 rows | its first line, cut |

`… +N lines` stands where lines are left out (never for a single line:
that one is shown). A line longer than the window is wide is cut with
`…`.

- **Command output**: escape sequences are removed, and for a line
  rewritten with carriage returns (a progress bar) only its last state
  is shown.
- **Diffs** compare line by line: `-` for an old line, `+` for a new
  one, with three unchanged lines around each change and a lone `…`
  where more of them are left out. `-` lines have their number in the
  old file, the others in the new one. Past 800 changed lines, a diff
  may be a few lines longer than it has to be. An overwritten file that is not
  text, or is over 32 MB, has no diff.
- **New files** are numbered; **errors** are red.

`/show` prints the last call again with nothing left out or cut (up to
512 KB): every line of its command, its block whole, what `read` read, and
for a background job the file that collects its output.

Questions (`ask`) wrap on spaces where prose does, later rows
under the first. Descriptions go beside their labels, or, if one of
them does not fit there, all of them below:

```
  Storage (1/2): Where should the settings go?
    1. Property list
       The usual place; the defaults command can read it.
    2. A plain text file
       Easy to edit by hand.
    3. Type something
  Choose › 1
  | Property list
```

The `…` glyph is `...` without UTF-8. Every glyph CodeOSX prints is
ASCII or in the Mac Roman character set (`•`, `…`, `›`, `—`), which
every font on Mac OS X 10.0 has, so output looks the same on old and
new Macs. Without a UTF-8 locale, CodeOSX prints the ASCII forms, and
other non-ASCII characters in tool lines show as `?`.

## The prompt

One blank line, then `> ` and the text, wrapped at spaces, its later
rows indented under it. For a shell command the prompt is `! `. After
you send, the message is drawn again in grey, `> ` included, where you
typed it.

While the model works, the bottom of the screen is:

```
* I will run the tests first.

* Consulting Finder |

> also update the changelog
> and bump the ver
```

The first `>` line, in grey, has been sent and waits for the model's next
step. The last one is still being typed. When the model gets the message,
it is printed above, after the tool calls that ran before it. What
happens to it is in [Sending while the model
works](interactive.md#sending-while-the-model-works). If the window is too
small for all of it, the last sent rows are shown, and with fewer than 5
rows, or 10 columns, only the prompt.

## Answers to commands

What a `/` command prints (its text is in
[Interactive commands](interactive.md#commands)) sits between two blank
lines, in plain columns. The current choice in a list, the totals and the
headings are bold, and side notes are dim; nothing is told by colour
alone. Text wraps where prose does, and the columns fit in 40.

## Notes

Lines CodeOSX adds itself, on standard output:

| Note | Meaning |
|---|---|
| `[interrupted]` | You [stopped the model](interactive.md#stopping-the-model) with Esc. |
| `[Background job N ended with exit code N; output in PATH]`, `[Background job N was killed by signal N; output in PATH]` | A [background job](tools.md#background-jobs) ended. Shown after a tool call, in place of an empty prompt (the model's reply to it follows), or below your next message; the model gets the same line. Several that ended together follow each other without blank lines. |
| `[answered by MODEL (server-side fallback)]` | The requested model declined and the API answered with another model (`CODEOSX_FALLBACKS`). |
| `[context compacted: N input tokens summarised]` | The API summarised older turns (`CODEOSX_COMPACT_AT`). |
| `[response cut off: max_tokens (N) reached; set CODEOSX_MAX_TOKENS to raise it]` | A reply without tool calls hit `max_tokens`. |
| `[response cut off at max_tokens; asking the model to retry in smaller steps]` | A reply with tool calls hit `max_tokens`; none of them ran. |

On standard error:

| Line | Meaning |
|---|---|
| `Error: MESSAGE` | The request failed. See [Troubleshoot](../how-to/troubleshoot.md). |
| `MESSAGE` then `Retrying in Ns (attempt N of M)...` | A failed request is being retried. |
| `Warning: ...` | A setting or the key file was ignored. |
| `[debug] ...` | With `--debug`. |

## `--system-prompt`

`codeosx --system-prompt` prints the system prompt, then each tool's
description and input schema, under these headings:

```
=== System prompt ===

You are CodeOSX, a coding agent in a terminal on a human's computer. ...

=== Tool read ===

Read a text file, returned with line numbers (cat -n style). ...

{
  "type": "object",
  "properties": {
    "filePath": {"type": "string", "description": "Path to the file or directory"},
...
```
