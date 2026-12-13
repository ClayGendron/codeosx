# Run CodeOSX from a script

`-p` runs one prompt, with tools, until the model is done, then exits:

```
$ codeosx -p "Run the tests and summarise any failures"
```

The model can read, write and run commands exactly as in an
interactive session, without asking. Run it in a directory, and as a
user, where that is acceptable (see
[Running tools without asking](../explanation/security.md)).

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
| 1 | An error: configuration, API key, network, an API error after retries, a refusal, or `CODEOSX_MAX_ITERATIONS` reached. The message is on standard error. |
| 2 | A wrong option. |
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
  | 5 -     printf("hello\n");
  | 5 +     printf("hello, world\n");

• Run cc -o hello hello.c && ./hello
  | hello, world

Done. `hello.c` now prints **hello, world**; I built it with `cc` and ran it.
```

(The model's words will differ from run to run.)

`--debug` adds request sizes, stream statistics and token counts on
standard error.

## Things that behave differently without a terminal

- `ask_user` does not ask; the model is told to decide on its own and
  say what it assumed.
- Apart from the key prompt (only in a terminal, only without a key),
  CodeOSX reads nothing from standard input in `-p` mode. To give the
  model a file, name it in the prompt; it reads files itself.
- Each `-p` run is a new conversation. Nothing is saved between runs.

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

| Setting | Why |
|---|---|
| `CODEOSX_MAX_ITERATIONS=20` | Stop a run that goes on too long (default 50 rounds of tools). |
| `CODEOSX_BASH_TIMEOUT=600` | Allow long builds (the most a command can run is 600 seconds). |
| `CODEOSX_EFFORT=low` | Faster, cheaper answers for simple tasks. |
| `CODEOSX_STREAM=0` | Wait for whole replies; output appears per reply instead of per line. |
| `NO_COLOR=1` | No colour even when the output is a terminal. |
