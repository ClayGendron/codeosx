# Files

## Files CodeOSX keeps

| Path | What it holds | Created |
|---|---|---|
| `~/.codeosx/` | The directory for the key file, mode 0700. | When a key is saved to the default path. |
| `~/.codeosx/api_key` | The API key and a newline, mode 0600. | When you type a key at startup. Removed by `codeosx --logout`. |
| `$CODEOSX_KEY_FILE` | The same, at a path you choose. CodeOSX does not create its directory. | As above. |

`~` is `HOME`, or the home directory from the password database if
`HOME` is not set. The key is written to `PATH.tmp` in the same
directory, synced, then renamed over the key file.

Nothing else is kept: no settings file, no history file, no
conversation log, no cache. Input history and the conversation live in
memory and end with the session.

## Files the model's tools write

`write` and `edit` write files where the model asks; a
relative path is relative to the directory CodeOSX was started in. Each write goes to a temporary
file next to the target, `PATH.codeosx-PID.tmp`, which is synced
(`CODEOSX_FSYNC`) and renamed over the target. If CodeOSX is killed in
the middle, that temporary file may be left behind; the target is
either the old or the new version, never a mix.

Consequences of replacing a file by renaming:

- The file keeps its permission bits, but its owner becomes the user
  running CodeOSX, and hard links to the old file keep the old content.
  Extended attributes and ACLs are not copied.
- A symbolic link is written through in place (not atomically), so the
  link stays a link.
- A new file gets mode 0666 minus your `umask`.

The `bash` tool can write anything the user running CodeOSX can.

## Files of `codeosx --upgrade`

It works in a new folder, `codeosx-upgrade-PID` in `TMPDIR` (else
`/tmp`), which only you can read and which it removes at the end. The
new program is copied to `PATH.new` next to the old one, then renamed
over it.

## Files CodeOSX reads

| Path | Why |
|---|---|
| The key file | The API key, if `ANTHROPIC_API_KEY` is not set. |
| `/bin/bash`, else `/bin/sh` | The shell for the `bash` tool. |
| `pqpipe` in `CODEOSX_PQPIPE`, `PATH`, `/usr/local/bin`, `/opt/homebrew/bin` | HTTPS through pqpipe. |
| Any file the model asks for | `read`. |

The Mac's TLS reads the system's trust settings and root certificates;
pqpipe has its own roots, plus `PQPIPE_CA_FILE` if set.
