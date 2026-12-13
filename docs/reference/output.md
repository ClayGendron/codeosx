# Output format

CodeOSX only ever adds lines below what is on the screen. The input
box is the one thing redrawn in place; a tool line's spinner is redrawn
on its own line. Why is in [The append-only terminal](../explanation/terminal-ui.md).

## Layout

- Exactly one blank line separates blocks: your message, each part of
  the reply, each tool call, a note, an error.
- While waiting for the model, a spinner sits on a line of its own: a
  label (`Thinking`, `Pondering`, `Consulting Finder`, ...), a frame
  from `| / - \` and, after 2 seconds, the seconds waited. The first
  line of the reply takes its place. When a tool call is being
  streamed the label is `Preparing tool call`; during server-side
  compaction it is `Compacting context`.
- Into a pipe or file, there is no spinner, no colour, no input box,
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
  between `+---+` borders, each column as wide as its widest cell (up
  to 255 bytes a cell, 20 columns and 100 rows a table). Tables are
  never wrapped.

With colour off (`NO_COLOR`, `TERM=dumb`, or output not a terminal),
replies are printed as the model wrote them, Markdown markers
included, a line at a time.

In both modes, control characters from the model (other than newline
and tab) are removed, so a reply cannot move the cursor or change the
terminal.

## Tool calls

Each call is one header line, then sometimes a block under it:

```
• Read hello.c  7 lines

• Edit hello.c  +1 -1
  | 5 -     printf("hello\n");
  | 5 +     printf("hello, world\n");

x Run make test  exit 2  1.4s
  | cc -c main.c
  | … +40 lines
  | FAILED test_61
```

The header is: a glyph, the tool's short name, its target (a path,
relative to the current directory when it is under it, or the first
line of a command, with `…` when more lines follow), a summary, and the
time taken when it was one second or more. It is cut to fit the width,
never wrapped. While the tool runs, the glyph column is the spinner.

| Glyph | ASCII form | Meaning |
|---|---|---|
| `•` (green) | `o` | Done. |
| `x` (red) | `x` | Failed: an error, or a command that exited non-zero, timed out, was killed or interrupted. |
| `?` (yellow) | `?` | Asking you (`ask_user`); the questions follow. |

| Tool | Short name | Summary |
|---|---|---|
| `read_file` | `Read` | `N lines`, `N entries`, `binary file` |
| `write_file` | `Write` | `created, N lines` or `overwrote, N lines` |
| `edit_file` | `Edit` | `+ADDED -REMOVED` lines; `+A -R in N places` with `replaceAll`; `line ends only` |
| `bash` | `Run` | nothing on success; `exit N`, `timed out`, `killed`, `interrupted` |
| `ask_user` | `Ask` | `N questions` |

The block under the header, each line behind a dim `|`:

- **A command's output**: all of it up to 7 lines; otherwise the first 2
  and the last 3 lines with `… +N lines` between. Escape sequences are
  removed, and for a line rewritten with carriage returns (a progress
  bar) only its last state is shown.
- **An edit**: the changed lines, numbered, `-` for old and `+` for new,
  with one line of context on each side, about 10 rows at most (`… +N
  lines` for the rest).
- **A new file**: its first 4 lines, numbered.
- **An error**: its first line, wrapped to at most 3 rows, in red.

The `…` glyph is `...` without UTF-8. Every glyph CodeOSX prints is
ASCII or in the Mac Roman character set (`•`, `…`, `›`, `—`), which
every font on Mac OS X 10.0 has, so output looks the same on old and
new Macs. Without a UTF-8 locale, CodeOSX prints the ASCII forms, and
other non-ASCII characters in tool lines show as `?`.

## The input box

Two rules (`—`, or `-` without UTF-8) as wide as the terminal, with
`> ` before the first line of text. After you send, the box is replaced
by `> ` and your message in grey.

## Notes

Lines CodeOSX adds itself, on standard output:

| Note | Meaning |
|---|---|
| `[interrupted]` | You pressed Ctrl-C during a reply. |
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
