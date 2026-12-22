# Interactive commands and keys

In an interactive session you type after `> `, in a small line editor.
When you press Enter, your message turns grey where you typed it and the
reply is printed below it. On a terminal that cannot take the editor
(standard input or output is not a terminal, or `TERM` is `dumb` or
unset), CodeOSX reads a plain line after `> ` instead.

## `/help`

`/help` prints this:

<!-- help -->
```
Commands:
  /help             Show this help
  /clear            Clear the screen and start a new conversation
  /model [NAME]     Choose fable, opus, sonnet or haiku (at the start of a chat)
  /effort [LEVEL]   How hard the model thinks: low, medium, high, xhigh, max
  /show             Show all the output of the last tool call
  /status           Model, effort, folder, and tokens used so far
  /quit             Exit

  !COMMAND          Run a shell command and send its output to the model

Keys:
  Send the message:                        Enter
  Start a new line in a message:           Ctrl-J, Alt-Enter, or \ then Enter
  Cycle through earlier messages:          Up / Down
  Interrupt the model or clear the input:  Ctrl-C
  Exit:                                    Ctrl-C twice, or Ctrl-D
  Go to the start or end of the line:      Ctrl-A / Ctrl-E
  Move one word left or right:             Alt-B / Alt-F
  Delete to the end or start of the line:  Ctrl-K / Ctrl-U
  Delete the word before the cursor:       Ctrl-W
  Clear the screen:                        Ctrl-L
```
<!-- /help -->

## Commands

A line that starts with `/` is a command. The whole line must match: `/help` works, `/help me`
does not. Any other line starting with `/` prints `Unknown command. Type /help.`

| Command | What it does |
|---|---|
| `/help` | Prints the text above. |
| `/clear` | Starts a new conversation: forgets the messages, the files read (so they must be read again before an edit) and any `!COMMAND` output not sent yet, and stops background jobs. On a terminal it pushes the screen up into the scrollback and shows the banner at the top; nothing is erased. Without a terminal it prints `Conversation cleared.` |
| `/model` | Lists the models, numbered, with the current one marked `(current)`, and asks for a number or a name. Enter alone keeps the current model. |
| `/model NAME` | Uses model `NAME`, or the model with that number in the list (1 to 4). `NAME` is `fable`, `opus`, `sonnet` or `haiku`, in upper or lower case. A full model id is accepted too, if it is one word without spaces that does not start with `/`; for one that is not in the list, the first request tells whether it exists. Only at the start of a chat: after the first message it prints `The model is chosen at the start of a chat. Type /clear to start a new chat, then /model.` |
| `/effort` | Lists the effort levels and asks for a number or a name. |
| `/effort LEVEL` | Sets the effort to `low`, `medium`, `high`, `xhigh` or `max`, by name or number, at any time. `default` sends no effort, which leaves it to the API. In the middle of a chat, the next request cannot use the prompt cache, so it costs more; CodeOSX says so. For a model that takes no effort setting, it says that the level is not sent. |
| `/show` | Prints the last tool call (the model's, or your own `!COMMAND`) again with its whole output, diff or file: no lines left out, no line cut, up to 512 KB. `ask` does not count. After `/clear`, or before the first call: `No tool call to show yet.` |
| `/status` | Prints the version, model, effort, folder, tokens used in this session, where the API key comes from, and the HTTPS provider. See below. |
| `/usage` | The same as `/status`. |
| `/quit`, `/exit` | Ends the session (exit status 0) and stops background jobs. |

The model list:

| # | Name | Model |
|---|---|---|
| 1 | `fable` | `claude-fable-5-2` |
| 2 | `opus` | `claude-opus-5-6` (the default) |
| 3 | `sonnet` | `claude-sonnet-5-6` |
| 4 | `haiku` | `claude-haiku-5-5` |

### `/status`

```
  Version   0.1.0-dev
  Model     claude-opus-5-6  (server-side fallback on)
  Effort    high
  Folder    /Users/you/project
  Tokens    0 in (0 from cache), 0 out
  API key   ANTHROPIC_API_KEY
  TLS       system, TLS 1.3 (Network.framework)
```

- `Model` says `(server-side fallback on)` if the model has it (`haiku` does
  not), unless `CODEOSX_FALLBACKS=0`.
- `Effort` is `default` when none is sent, with `(not sent: this model
  has none)` for models that take no effort setting.
- `Tokens` counts input (including cache reads and writes) and output
  for this session, as the API reported them.
- `API key` is `ANTHROPIC_API_KEY` or the path of the key file.
- `TLS` is described in [HTTPS providers](https.md#what-status-shows).

## `!COMMAND`

A line that starts with `!` runs the rest of the line as a shell
command. In the line editor, a `!` typed first becomes the prompt in
place of `>`, to show that the line is a shell command; Backspace at
the start of the line, or Ctrl-C, makes it a message again. The prompt
decides: text after `>` is sent to the model even if it starts with
`!` (when you delete what was before it, say). The command is run
the same way the model's `bash` tool does (same shell and output
limits), and shown the same way.

When it ends, the command and its output are sent to the model as a
message, and the model answers:

```
<user-shell-command>
$ COMMAND
OUTPUT
[Exit code N]
</user-shell-command>
```

- A command that still runs after 60 seconds (`CODEOSX_BASH_WAIT`) goes on
  as a [background job](tools.md#background-jobs). The model gets the
  output so far at once, and is woken when the job ends.
- Ctrl-C stops the command, and nothing is sent. The command and its
  output so far go along with your next message.
- If the request fails, or you interrupt the model, they go along with
  your next message too. `/clear` drops them.

A `!` alone prints `Type a command after !, for example !ls`.

## Keys at the prompt

| Key | Action |
|---|---|
| Enter | Send the message. Leading blank lines and trailing white space are dropped; an empty message is not sent. |
| `\` then Enter, Ctrl-J, Alt-Enter | New line in the message. |
| Paste | Pasted text keeps its newlines (bracketed paste; on terminals without it, an Enter that arrives with more input right behind it counts as a new line). |
| Left, Right, Ctrl-B, Ctrl-F | Move one character. |
| Alt-B, Alt-F, or Alt or Ctrl with Left or Right | Move one word. |
| Home, End, Ctrl-A, Ctrl-E | Start or end of the line. |
| Up, Down, Ctrl-P, Ctrl-N | Move between the rows of the message; past the first or last row, step through the last 50 messages sent in this session. |
| Backspace | Delete the character before the cursor. At the start of a shell command (`!` prompt), make it a message again (`>`). |
| Delete | Delete the character under the cursor. |
| Ctrl-D | Delete the character under the cursor; with nothing typed, exit. |
| Ctrl-K, Ctrl-U | Delete to the end or start of the line. |
| Ctrl-W, Alt-Backspace | Delete the word before the cursor. |
| Ctrl-L | Push the screen up into the scrollback and show the banner, keeping the conversation and what you typed. |
| Ctrl-C | Clear what you typed (and the `!` prompt). With nothing typed, write `Press Ctrl-C again to exit` and a new `> `; a second Ctrl-C exits. |
| Ctrl-Z | Suspend CodeOSX (resume with `fg`). |

While the model works, Ctrl-C interrupts it: a running command is
killed, tools not started yet are not run, and `[interrupted]` is
printed. Keys typed while a reply runs are not shown in it; they wait
and appear at the next prompt.

With the plain `> ` prompt there is no line editing; end a line with
`\` to continue the message on the next line.
