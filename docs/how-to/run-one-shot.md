# Run CodeOSX from a script

`-p` runs one prompt, with tools, until the model is done, then exits:

```
$ codeosx -p "Run the tests and summarise any failures"
```

The model can read, write and run commands exactly as in an
interactive session, without asking. Run it in a directory, and as a
user, where that is acceptable (see
[Running tools without asking](../explanation/security.md)).

## The model

`-m` chooses it for this run: `fable`, `opus` (the default), `sonnet` or
`haiku`. No version: each name means the newest model of that family.

```
$ codeosx -m haiku -p "Which files in src/ are longer than 500 lines?"
```

Another name is refused with status 2, before anything is sent. See
[Choose the model and the effort](choose-model-and-effort.md).

## The API key

A script cannot answer the key prompt. Either save a key once by
running `codeosx` in a terminal, or set the variable:

```
$ ANTHROPIC_API_KEY=sk-ant-... codeosx -p "..."
```

Without a key, CodeOSX exits with status 1 and
`Error: no API key. Set ANTHROPIC_API_KEY, or run codeosx once in a
terminal to save one.`

## Exit status

| Status | Meaning |
|---|---|
| 0 | The model finished. |
| 1 | An error: configuration, API key, network, an API error after retries, a refusal, or three replies in a row cut off at `max_tokens`. The message is on standard error. |
| 2 | A wrong option or model name. |
| 130 | Interrupted with Ctrl-C. |

```
$ if codeosx -p "Fix the failing test in tests/" > log.txt; then echo done; fi
```

## Output

Standard output gets the reply and one line per tool call (see
[Output format](../reference/output.md)). Into a pipe or a file there
is no colour, no spinner, and the reply is the model's Markdown as
written. Errors and retry notices go to standard error.

```
$ codeosx -p 'Make hello.c print "hello, world", then build and run it.' | cat
I'll look at the file first.

• Read hello.c  7 lines

• Edit hello.c  +1 -1
  | 2
  | 3   int main(void)
  | 4   {
  | 5 -     printf("hello\n");
  | 5 +     printf("hello, world\n");
  | 6       return 0;
  | 7   }

• Bash cc -o hello hello.c && ./hello
  | hello, world

Done. `hello.c` now prints **hello, world**; I built it with `cc` and ran it.
```

(The model's words will differ from run to run.)

`--debug` adds request sizes, stream statistics and token counts on
standard error.

## Things that behave differently without a terminal

- `ask` does not ask; the model is told to decide on its own and
  say what it assumed.
- Apart from the key prompt (only in a terminal, only without a key),
  CodeOSX reads nothing from standard input in `-p` mode. To give the
  model a file, name it in the prompt; it reads files itself.
- Each `-p` run is a new conversation. Nothing is saved between runs.

## Use it as a sub agent

CodeOSX starts itself this way: the model can hand a large, separate piece
of work to `codeosx -p 'TASK'` as a [background
job](../reference/tools.md#sub-agents) and is woken when it is done. You
can ask for it ("use two sub agents: one for the docs, one for the
tests"). Other agents and scripts can do the same:

```
$ codeosx -m haiku -p 'Find every TODO in src/ and say which are still open' > todo.txt 2>&1 &
```

Without `-m`, a sub agent uses the model of the session that starts it.

The answer is at the end of the file. Agents that work at the same time
in one directory can overwrite each other's changes, so give each its own
files.

## Feed several messages to one session

Without `-p`, CodeOSX reads messages from standard input when it is not
a terminal, one per line (end a line with `\` to continue the message on
the next line). Commands work too:

```
$ printf 'List the files here\nNow count the lines in each\n/quit\n' | codeosx
```

Each message waits for the previous reply. The exit status is 0 unless
CodeOSX could not start; errors are printed and the next line is read.

## Useful settings for scripts

A run goes on until the model is done: there is no limit on tool calls or
time. Ctrl-C or `kill` stops it, with every command it started.

| Setting | Why |
|---|---|
| `CODEOSX_BASH_WAIT=3600` | Wait up to an hour for each command. By default one goes on in the background after 60 seconds, and jobs still running when the answer is done are stopped. |
| `CODEOSX_EFFORT=low` | Faster, cheaper answers for simple tasks. |
| `CODEOSX_STREAM=0` | Wait for whole replies; output appears per reply instead of per line. |
| `NO_COLOR=1` | No colour even when the output is a terminal. |
