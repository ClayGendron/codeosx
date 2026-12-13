# Set up your API key

CodeOSX needs an Anthropic API key. Create one in the
[Claude Console](https://platform.claude.com/). CodeOSX looks for it in
this order:

1. `ANTHROPIC_API_KEY`, if set. CodeOSX never saves it.
2. The key file: `~/.codeosx/api_key`, or the file `CODEOSX_KEY_FILE`
   names.
3. Otherwise, in a terminal, it asks once at startup and saves the key
   in the key file.

`/status` shows which one is in use (`API key  ANTHROPIC_API_KEY`, or
the key file's path).

## Save the key (the usual way)

Start CodeOSX in a terminal without `ANTHROPIC_API_KEY` set:

```
$ codeosx
...
Please input Anthropic API Key or set ANTHROPIC_API_KEY environment variable.
Key will be saved at /Users/you/.codeosx/api_key.

API key:
Saved in /Users/you/.codeosx/api_key. To remove it: codeosx --logout
```

What you type or paste at `API key:` is not shown. CodeOSX creates
`~/.codeosx/` with mode 0700 and the file with mode 0600 (written to a
temporary file, synced, then renamed). Later starts use it without
asking.

If what you type contains a space or is too short, CodeOSX says `That
does not look like an API key (one word, no spaces). Try again.`, up to
three times. If the file cannot be written, it says `Could not save the
key (PATH: REASON); using it for this session only.`

## Use the environment instead

For one shell session, or in a script:

```
$ export ANTHROPIC_API_KEY=sk-ant-...
$ codeosx -p "explain main.c"
```

Nothing is saved. Shell commands that CodeOSX runs for the model
inherit the variable. A saved key is not in their environment, but they
can read the file, as you can.

## Keep the key somewhere else

```
$ export CODEOSX_KEY_FILE=/Volumes/Secure/codeosx_key
```

CodeOSX then reads and saves the key there. The directory must exist;
CodeOSX creates only its own `~/.codeosx/`.

## Remove the saved key

```
$ codeosx --logout
Removed the API key saved in /Users/you/.codeosx/api_key.
```

With no file, it says `No API key is saved in PATH.` `--logout` does
not touch `ANTHROPIC_API_KEY`.

## Replace a key that stopped working

When the saved key is rejected, CodeOSX prints the API's 401 error and
`The saved API key was rejected. Run codeosx --logout, then start
codeosx again to enter a new one.` Do that.

## How the file is protected

The file holds the key in plain text, protected only by its
permissions, like an SSH private key. CodeOSX refuses a key file that
another user owns or that others can read:

```
Warning: ignoring /Users/you/.codeosx/api_key: it must belong to you and be readable only by you (chmod 600 /Users/you/.codeosx/api_key)
```

The key is not kept in the macOS Keychain. A Keychain item is tied to
the program's code signature, and every rebuilt binary has a new one,
so macOS would ask for your login password at every start. The file
works the same way on Mac OS X 10.0 and on current macOS. See the
2026-12-13 entry in [the decision log](../../Documentation/DECISIONS.md).

Problems: see [Troubleshoot](troubleshoot.md#the-api-key).
