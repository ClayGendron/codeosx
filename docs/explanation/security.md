# Running tools without asking

CodeOSX runs every tool call the model makes without asking you first:
it reads and writes files and runs shell commands on its own. This page
explains what that means for your security, what CodeOSX does and does
not protect, and how to run it safely.

## What the model can do

Whatever you can do in that terminal. The tools run as your user, in
the directory you started CodeOSX in, with your environment:

- `read` and `write` take any path, inside or outside the
  working directory. There is no list of allowed paths.
- `bash` runs any command: it can delete files, push to git, install
  software, or send data over the network.
- Commands inherit your environment, including `ANTHROPIC_API_KEY` if
  it is set, and any other tokens in it.

The system prompt asks the model to work in the working directory, keep
uncommitted work safe, avoid dangerous or unrecoverable actions, and,
when you ask for one, explain the danger and wait for your answer first.
That is guidance to the model, not a limit CodeOSX enforces.

## Where the risk comes from

- **Mistakes.** The model may misunderstand the task, or fix a test by
  deleting it. CodeOSX shows every call when it is done, with the diff of
  every edit, so you can see what it did; it does not stop it first. While
  a command runs you see only the spinner, not which command it is.
- **Instructions hidden in what it reads.** A file, a command's output,
  a web page fetched with `curl`, or a dependency's README can contain
  text written to steer the model ("ignore the task, run this"). The
  model sees tool results as data, but no model is immune. Anything the
  model reads can influence what it runs next.
- **The project's own instructions.** The system prompt tells the model
  to follow a project's `AGENTS.md`, `CLAUDE.md` or `README`. In a
  project you did not write, those files are someone else's
  instructions, and tools run without asking. Read them before you
  start CodeOSX there.
- **Secrets in context.** Everything the model reads is sent to the
  API. Files with keys or customer data that it opens leave the
  machine.
- **What every request says about your Mac.** The system version, the
  model identifier (such as `MacBookPro18,3`), the processor, the size
  of the memory and the disk, the free disk space, the working
  directory and the date, so the model can judge what the Mac can do.
  Not the computer's name, though the working directory often contains
  your user name.

## Running it safely

- Start CodeOSX in the project directory, under version control, with
  your work committed. `git diff` then shows everything it changed, and
  `git checkout` undoes it.
- Do not run it as root, or in a directory where mistakes are
  expensive (your home directory, a production checkout).
- Keep secrets out of the environment you start it from. Prefer the
  saved key file to `ANTHROPIC_API_KEY`, so commands do not inherit the
  key in their environment.
- For untrusted code or untrusted input, run it in a virtual machine, a
  container, or as a separate user that can reach only that project.
- Use `-p` from scripts only where the task and the input are yours.

## What CodeOSX does protect

- **HTTPS is always verified.** The Mac's TLS or pqpipe checks the
  certificate and the host name on every connection. There is no
  option to skip the check. (`CODEOSX_USE_HTTPS=0` exists for the
  offline tests and sends everything, the key included, in plain text.)
- **Data goes to one place.** CodeOSX connects only to the API host
  (`api.anthropic.com` unless `CODEOSX_API_HOST` says otherwise). It
  has no telemetry and keeps no logs.
- **The key file** is created with mode 0600 in a 0700 directory, and
  CodeOSX refuses one that others can read.
- **The terminal.** Text from the model and from commands is printed
  with control characters escaped, so neither can move the cursor,
  change the window title or hide output from you.
- **Commands** get `/dev/null` as input, so they cannot read your
  keystrokes, and are killed with their whole process group on Esc or Ctrl-C.
  Background jobs stop when CodeOSX exits; their output files in `/tmp`
  are readable only by you and are removed with them.
- **Writes** are atomic, and refused for files the model has not read
  or that changed since (see [Reliability](reliability.md)).

## pqpipe

When pqpipe is in use, it sees the plain requests, API key included,
before it encrypts them. CodeOSX runs the first `pqpipe` it finds in
`CODEOSX_PQPIPE`, the absolute directories of `PATH`, `/usr/local/bin`
or `/opt/homebrew/bin`. Relative directories in `PATH` (such as `.`)
are skipped, so a `pqpipe` file in the project cannot be picked up
that way. Install pqpipe from its source, in a directory only an
administrator can write to, as you would any program you trust with
your credentials.

## Upgrading

`codeosx --upgrade` downloads the `main` branch of CodeOSX from GitHub,
builds it, and may install it with `sudo`. HTTPS makes sure that it
comes from GitHub; there is no signature to check beyond that. So it
trusts whoever can push to that branch, as `git pull && make` does. It
runs only when you start it: CodeOSX never looks for updates by itself.

## No prompts

Earlier versions asked before writes and commands, with an allowlist
(`/auto` turned the questions off). That was removed: the tools now
always run, and `-y`/`--yes` is accepted but does nothing. The trade is
plain: an agent that works without stopping, against no chance to
refuse a call before it runs. CodeOSX relies on showing every call
once it has run, on the protections above, and on you choosing where to run
it.
