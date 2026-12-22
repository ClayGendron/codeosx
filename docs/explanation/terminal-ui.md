# Why the output is append-only

CodeOSX writes its output from top to bottom and never goes back.
Once a line is printed it stays as it is: no cursor moving up over
earlier output, no full-screen interface. Only the last rows, the
spinner and the prompt you type at, are redrawn. The exact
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
  held until its last row has arrived, because only then are the widths
  of its columns known. It is then printed once, wrapped inside its
  cells if it would be wider than prose.
- **The spinner and the prompt** are a small block below the output for as
  long as the model works. When a line is ready to be printed, the block
  is erased, the line goes where the block began, and the block is drawn
  again below it, all in one write. The cursor goes up only inside the
  block, whose rows CodeOSX has drawn itself and can count. What is above
  it scrolls into the scrollback whole and once.
- **Tool calls** are printed once each, when they have ended, with the
  output, diff or error below. Until then only the spinner turns, below what
  is already there. (Listing the calls as they are written was tried, and so
  was a line for the running call, redrawn when it ended. A line that
  scrolled past cannot be updated, so calls were there twice; and of several
  commands at the same time, only one could have such a line.) The price is
  that you do not see which command is running, only what has run.
- **Commands that run at the same time** are printed in the order they end,
  above the spinner.
- **Long output** cannot be expanded later, so the limits
  are generous (a diff is whole up to 60 lines), and `/show` prints the
  last call again in full, below.
- **No call runs before the reply is complete:** it can still be cut off or
  refused, and then its calls must not run.
- **A job that ends** wakes the model: the note and the reply are printed
  above the prompt, and what you were typing stays in it.
- **`ask`** asks in plain numbered lines, wrapped like a reply,
  and you type the answer with the same keys as a message. There is no
  menu that redraws.
- **The prompt** is a plain `> `, with no box or rules around it, always
  the last thing on the screen. What you send turns grey where you typed
  it.
- **A message sent while the model works** waits in grey right above the
  prompt, and is printed for good where the model gets it, so that the
  scrollback has the conversation in the order the model saw it. Grey is
  the only mark: there is no label, and it cannot be taken back, because
  it may be on its way already.
- **`/clear` and Ctrl-L** push the screen up into the scrollback with
  newlines and draw the banner at the top; nothing is erased.
- **No erasing below.** The editor never uses `ESC[J`: it overwrites
  each row and clears the rest of it (`ESC[K`). Terminal.app before OS X
  10.9 often did not show a line written after `ESC[J` until something
  else redrew it (seen on 10.7.5). The one exception is the first redraw
  after a resize, when the old rows may have been re-wrapped onto lines
  the editor does not know.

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
