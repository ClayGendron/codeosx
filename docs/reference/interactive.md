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
  /model [NAME]     Choose fable, opus, sonnet or haiku, at the start of a chat
  /effort [LEVEL]   How hard it thinks: low, medium, high, xhigh, max
  /cost             Tokens used so far, and what they cost
  /status           Model, effort, cost, folder and connection
  /show             All the output of the last tool call
  /clear            Start a new chat
  /help             Show this help
  /quit             Exit
  !COMMAND          Run a shell command and send its output to the model

Keys:
  Send              Enter (also while the model works)
  New line          Ctrl-J, Alt-Enter, or \ then Enter
  Earlier messages  Up, Down
  Stop the model    Esc
  Clear the prompt  Ctrl-C, when the model does not work
  Exit              Ctrl-C (twice at the prompt), or Ctrl-D
  Line start, end   Ctrl-A, Ctrl-E
  Word left, right  Alt-B, Alt-F
  Delete a word     Ctrl-W
  Delete the line   Ctrl-U to its start, Ctrl-K to its end
  Clear the screen  Ctrl-L
```
<!-- /help -->

## Commands

A line that starts with `/` is a command. The whole line must match: `/help` works, `/help me`
does not. Any other line starting with `/` prints `Unknown command. Type /help. To send it as a
message, put a space before it.`

| Command | What it does |
|---|---|
| `/help` | Prints the text above. |
| `/clear` | Starts a new conversation: forgets the messages, the files read (so they must be read again before an edit) and any `!COMMAND` output not sent yet, and stops background jobs. On a terminal it pushes the screen up into the scrollback and shows the banner at the top; nothing is erased. Then it prints `New chat with opus. Type /model to change the model.`, with the name of the model in use. The cost goes on counting. |
| `/model` | Lists the models, numbered, with their prices and the current one marked `(current)`, and asks for a number or a name. Enter alone keeps the current model. |
| `/model NAME` | Uses model `NAME`, or the model with that number in the list (1 to 4). `NAME` is `fable`, `opus`, `sonnet` or `haiku`, in upper or lower case. A full model id is accepted too, if it is one word without spaces that does not start with `/`; for one that is not in the list, the first message tells whether it exists. Only at the start of a chat: after the first message it prints `The model is chosen at the start of a chat. Type /clear to start a new chat, then /model.` |
| `/effort` | Lists the effort levels, with the current one marked, and asks for a number or a name. |
| `/effort LEVEL` | Sets the effort to `low`, `medium`, `high`, `xhigh` or `max`, by name or number, at any time. `default` sends no effort, which leaves it to the API. In the middle of a chat, the next request cannot use the prompt cache, so it costs more; CodeOSX says so. For a model that takes no effort setting, it says that the level is not sent. |
| `/show` | Prints the last tool call (the model's, or your own `!COMMAND`) again with its whole output, diff or file: no lines left out, no line cut, up to 512 KB. `ask` does not count. After `/clear`, or before the first call: `No tool call to show yet.` |
| `/cost`, `/usage` | Prints the tokens this session has used, by kind, and what they cost. See below. |
| `/status` | Prints the model, effort, cost, folder, where the API key comes from, the HTTPS provider, and the version. See below. |
| `/quit`, `/exit` | Ends the session (exit status 0) and stops background jobs. |

The models, with their list prices in US dollars per million tokens
(`opus` is the default):

| # | Name | Model | Input | Output |
|---|---|---|---|---|
| 1 | `fable` | `claude-fable-5-2` | $8.00 | $40.00 |
| 2 | `opus` | `claude-opus-5-6` | $4.00 | $20.00 |
| 3 | `sonnet` | `claude-sonnet-5-6` | $2.00 | $10.00 |
| 4 | `haiku` | `claude-haiku-5-5` | $0.10 | $0.50 |

For a request with a prompt of more than 100,000 tokens, `haiku` costs 5
times as much.

### `/cost`

```
                      Tokens      Cost
  Input                7,000     $0.03
  Cache writes        12,200     $0.06
  Cache reads        118,400     $0.02
  Output               2,740     $0.05
  Total              140,340     $0.17

An estimate from list prices, since CodeOSX started (/clear does not reset it).
Sub agents are not in it, nor what a reply you stopped had written.
```

- `Input` is what was sent without the prompt cache's help. `Cache
  writes` were stored for the next request, and `Cache reads` came from
  there, at a small part of the price.
- Each request counts at the price of the model that answered, so a
  [fallback](messages-api.md#request-body) answer or another model after
  `/clear` is priced right. The pass that summarises a long
  conversation counts too.
- An amount under a cent shows as `<$0.01`, and each row is rounded by
  itself.
- For a model whose price CodeOSX does not know, the cost is `?`, or
  leaves out what that model used if others have been paid for. It then
  says `The price of MODEL is not known, so what it used is not in the
  cost.`
- Not in it: [sub agents](tools.md#sub-agents), which are separate
  runs of CodeOSX, replies that were interrupted or broke off (the API
  sends the counts at the end), a request the model declined before it
  wrote anything (most of them are free), taxes and discounts. The bill
  is in the [Claude Console](https://platform.claude.com/).

The prices are built in; those of every model CodeOSX knows are in
[What CodeOSX sends to the API](messages-api.md#models).

### `/status`

```
  Model     opus (claude-opus-5-6)
  Effort    high
  Cost      $0.17 (see /cost)
  Folder    /Users/you/project
  API key   ANTHROPIC_API_KEY
  TLS       system, TLS 1.3 (Network.framework)
  Version   0.1.0-dev
```

- `Effort` is `default` when none is sent, with `(not sent: this model
  has none)` for models that take no effort setting.
- `Cost` is the total of `/cost`, or `not known` if a model was used
  whose price CodeOSX does not know.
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
- Esc stops the command, and nothing is sent. The command and its
  output so far, with `[The human canceled this command]`, go along with
  your next message. Ctrl-C stops the command and ends CodeOSX.
- If the request fails, they go along with your next message too.
  `/clear` drops them.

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
| Ctrl-C | Clear what you typed (and the `!` prompt). With nothing typed, write `Press Ctrl-C again to exit` and a new `> `; a second Ctrl-C exits. While the model works or a `!COMMAND` runs, one Ctrl-C exits. |
| Esc | While the model works or a `!COMMAND` runs, [stop it](#stopping-the-model). Otherwise nothing. |
| Ctrl-Z | Suspend CodeOSX (resume with `fg`). |

## Sending while the model works

The prompt stays at the bottom while the model works, below the spinner,
with the same keys (except Ctrl-L). A message you send turns grey and
waits there:

- If the model uses more tools, it gets the message with their results,
  and takes it into account in the same turn. The message is printed
  where that happens.
- If the turn ends first, the message starts the next one at once.
- Several messages sent in the same turn go together, as one message with
  line breaks between them.
- A `/` command or a `!COMMAND` runs when the turn has ended, and so does
  what you send after it. A `/` command also waits until you have not
  typed for a second, because it may ask you something.
- A message that was sent cannot be taken back.
- Text you have not sent stays in the prompt when the turn ends. If `ask`
  asks you something (it waits until you have not typed for a second), your
  text is put aside, and is back after your answer.

While a `!COMMAND` runs you can type and send too. What you send goes to
the model with the command's output.

If a request fails before any tool ran, its message is dropped from the
conversation, unless you sent another message after it (a `/` or `!` line
does not count): then both go together.

With `--debug` there is no prompt during a turn: keys wait and appear at
the next one.

## Stopping the model

Esc stops everything the turn is doing and prints `[interrupted]`. The
conversation stays as far as it had come, so your next message goes on
from there:

| When you press Esc | What stays in the conversation |
|---|---|
| Before the reply, or while CodeOSX waits to try again | Your message. |
| While the reply is written | The text so far. |
| In the middle of a tool call | The text and the whole calls before it. The unfinished call is dropped. |
| While a command runs | The call, its output so far, and `[The human canceled this tool call]`. The command is killed. |
| Before a call was started | The call, with `[The human canceled this tool call before it ran]`. |
| At a question of `ask` | The call, with `[The human canceled this tool call]`. |
| While the API summarises the conversation | The whole conversation; the unfinished summary is dropped. The next one is tried 100,000 tokens later, so that it does not start again at once. |

The model is also told `[The human stopped you here]`, together with your
next message.

- Messages you had already sent go to the model right after the stop, as
  the next turn. Text you have not sent stays in the prompt.
- Background jobs go on. When one ends after you pressed Esc, that is
  shown, but the model is not woken: it hears of it with your next
  message or `!COMMAND`. (A `/` command changes nothing here.)
- Only Esc alone counts. Arrow keys, Alt with a key, and pasted text do
  not stop anything.

Ctrl-C ends CodeOSX at once while the model works: commands and
background jobs are stopped, and the conversation is gone. Where CodeOSX
cannot see Esc during a turn (with `--debug`, and with the plain `> `
prompt) Ctrl-C does what Esc does here.

With the plain `> ` prompt there is no line editing; end a line with
`\` to continue the message on the next line.
