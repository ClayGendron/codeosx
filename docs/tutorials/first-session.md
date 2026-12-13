# Your first session

In this tutorial you build CodeOSX, give it your API key, ask it about
a folder, and look at what it did. It takes about ten minutes. You need
a Mac with the command line tools (`cc` and `make`) and an Anthropic
API key from the [Claude Console](https://platform.claude.com/).

The steps below use a current Mac. On an older one, follow
[Install CodeOSX](../how-to/install.md) first, then continue from
step 2.

## 1. Build CodeOSX

```
$ git clone https://github.com/ClayGendron/codeosx
$ cd codeosx
$ make
$ ./build/codeosx -v
codeosx 0.1.0-dev
```

`make` prints one line per source file and finishes in a few seconds.
The result is one file, `build/codeosx`, about 120 KB. Copy it onto
your `PATH`:

```
$ sudo cp build/codeosx /usr/local/bin/
```

## 2. Make a folder to work in

CodeOSX works on the folder you start it in, and the model can change
any file there without asking. For this tutorial, use a new folder
with a small C program:

```
$ mkdir ~/hello && cd ~/hello
$ printf '#include <stdio.h>\n\nint main(void)\n{\n    printf("hello\\n");\n    return 0;\n}\n' > hello.c
$ printf 'hello: hello.c\n\tcc -o hello hello.c\n' > Makefile
```

## 3. Start CodeOSX and give it your key

```
$ codeosx
```

The first time, CodeOSX asks for your key:

```
Please input Anthropic API Key or set ANTHROPIC_API_KEY environment variable.
Key will be saved at /Users/you/.codeosx/api_key.

API key:
```

Paste the key and press Enter. It is not shown as you type. CodeOSX
saves it in a file only you can read and confirms:

```
Saved in /Users/you/.codeosx/api_key. To remove it: codeosx --logout
```

Then it shows its banner and an input box between two rules:

```
   ______          __     ____  ______  __
  / ____/___  ____/ /__  / __ \/ ___/ |/ /
 / /   / __ \/ __  / _ \/ / / /\__ \|   /
/ /___/ /_/ / /_/ /  __/ /_/ /___/ /   |
\____/\____/\__,_/\___/\____//____/_/|_|

CodeOSX: A terminal agent for Mac OS X (v0.1.0-dev)
Type /help for commands

————————————————————————————————————————————————————————————————————————————————
> 
————————————————————————————————————————————————————————————————————————————————
```

Next time, CodeOSX uses the saved key and starts at the banner.

## 4. Ask a question

Type a question and press Enter:

```
> What is in this folder?
```

The rules disappear, your message turns grey, and a spinner runs while
the model works. To answer, the model decides to look, and CodeOSX
runs the command it asks for, without asking you:

```
> What is in this folder?

• Run ls -l
  | total 16
  | -rw-r--r--  1 you  staff  76 Dec 13 18:34 hello.c
  | -rw-r--r--  1 you  staff  36 Dec 13 18:34 Makefile

* This folder holds a small C program:

    * hello.c prints hello and exits.
    * Makefile builds it with cc.

  Run make to build it, then ./hello.
```

The model's words will be different. Read the output from the top:

- `• Run ls -l` is a tool call: the model ran `ls -l`. `•` means it
  succeeded; a failure shows `x`.
- The lines starting with `|` are what the command printed.
- The reply starts with `*`. Code and file names appear in another
  colour.

Then the input box comes back for your next message.

## 5. Look at the session

Type `/status`:

```
> /status

  Version   0.1.0-dev
  Model     claude-opus-5-5  (server-side fallback on)
  Effort    high
  Folder    /Users/you/hello
  Tokens    3712 in (0 from cache), 96 out
  API key   /Users/you/.codeosx/api_key
  TLS       system, TLS 1.3 (Network.framework)
```

This shows the model, the folder the tools work in, the tokens used so
far, where the key came from, and how CodeOSX reached the API: here
through the Mac's own TLS. On an older Mac it would show pqpipe (see
[Set up HTTPS](../how-to/set-up-https.md)).

Type `/help` to see the other commands and keys.

## 6. Quit

Type `/quit`, or press Ctrl-C twice. The conversation is not saved;
the next `codeosx` starts a new one.

## What you did

You built CodeOSX, saved your API key, and asked the model about a
folder. The model ran a command to find out, and CodeOSX showed you the
command and its output.

Next, [let the model change code](first-edit.md).
