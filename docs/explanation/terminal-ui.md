# Why the output is append-only

CodeOSX writes its output from top to bottom and never goes back.
Once a line is printed it stays as it is: no redrawn regions, no cursor
moving up over earlier output, no full-screen interface. The exact
format is in [Output format](../reference/output.md); this page explains
why it is built this way.

## The terminals it runs in

CodeOSX runs in Terminal.app on Mac OS X 10.0, in current Terminal and
iTerm2, over SSH, in `screen` and `tmux`, and into pipes and log files.
These differ in what they do with cursor movement, how they wrap long
lines, what happens on resize, and what they keep in the scrollback.

Full-screen interfaces and "redraw the last N lines" interfaces depend
on knowing exactly where every character is. That breaks in the cases
above: a resize re-wraps lines differently in each terminal, the
scrollback keeps half-erased frames, and a log file gets every redraw.
Writing forward only works the same in all of them, and the scrollback
is a faithful record of the session.

## What that means in practice

- **Replies stream a line at a time,** not a word at a time. A line is
  printed when it is complete, so Markdown can be rendered (bold, code,
  lists) and wrapped on whole words without ever going back. A table is
  held until its last row has arrived, then printed with its columns
  as wide as their widest cell.
- **The spinner** is one line, redrawn in place with a carriage return,
  and replaced by the reply when it starts. Nothing above it moves.
- **Tool lines** are redrawn in place only while the tool runs (the
  glyph spins), then left alone. The command's output, diff or error
  goes below.
- **`ask_user`** asks in plain numbered lines, and you type the answer
  as a normal line. There is no menu that redraws.
- **The input box** is the one exception: its rules are erased when you
  send, and drawn again when the reply ends. It is the bottom of the
  screen, below everything else, so nothing earlier is touched.

## Characters that exist everywhere

Every glyph CodeOSX prints is ASCII or a character that also exists in
Mac Roman (`•`, `›`, `—`), so it can be shown on Mac OS X 10.0.
There are no box-drawing characters or symbols that need a modern font.
Unless the locale (`LC_ALL`, `LC_CTYPE` or `LANG`) names UTF-8,
CodeOSX prints plain ASCII instead (`o`, `>`, `-`). Text from the model and from commands is printed with
control characters escaped, so it cannot move the cursor or change the
terminal's state.

## Colour

Colour is on only when standard output is a terminal, `TERM` is set
and not `dumb`, and `NO_COLOR` is not set. Without colour, CodeOSX prints the model's
Markdown as written, so piped output reads as plain text and can be
pasted elsewhere.
