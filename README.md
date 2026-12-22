```
   ______          __     ____  ______  __
  / ____/___  ____/ /__  / __ \/ ___/ |/ /
 / /   / __ \/ __  / _ \/ / / /\__ \|   /
/ /___/ /_/ / /_/ /  __/ /_/ /___/ /   |
\____/\____/\__,_/\___/\____//____/_/|_|
```

An *extremely* lightweight (<128 KB) terminal AI agent written in C that builds on every Mac OS X 10.0+ computer (2001-Present). CodeOSX has only five tools (`read`, `write`, `edit`, `bash`, `ask`) and minimal prompting for ultimate flexibility during use.

# Quick Start

```
$ git clone https://github.com/ClayGendron/codeosx
$ cd codeosx
$ make
$ sudo make install     # puts codeosx in /usr/local/bin
$ codeosx               # asks for your API key the first time
```

All you need is a C compiler and `make`, which come with Apple's developer tools. To install without `sudo`, use `make install PREFIX=$HOME` and add `~/bin` to your `PATH`. On Mac OS X 10.8 and earlier, start with [Install CodeOSX](docs/how-to/install.md), because those Macs also need [pqpipe](https://github.com/ClayGendron/pqpipe) for HTTPS.

To upgrade later:

```
$ codeosx --upgrade
```

# Why?

It all started with wanting to get something like Claude Code on my 2007 iMac. I use that computer as a home base for my CD music collection, and I occasionally run into compatibility issues where it would be great to have an AI agent dig into them for me. I started working with Claude on building something with all the bells and whistles, but over time I realized that a purer solution like [Pi](https://pi.dev) would be much more useful, and a more interesting engineering problem.

The secondary goal became to make it as cross-compatible and computationally efficient as possible. We achieved that by doing the following:

- **Portable:** It is written in GNU C89, the C that the compiler of Mac OS X 10.0 understands, and it only makes system calls that 10.0 already had.
- **Independent:** It uses no libraries except the ones that come with the system. HTTPS goes through the Mac's own TLS, or through pqpipe on Macs whose TLS is too old.
- **Small:** The entire program is about 124 KB, and every change is checked against a limit of 128 KB.
- **Efficient:** It builds in a few seconds on a current Mac and uses about 4 MB of memory of its own for a short request.
- **Plain:** It prints text from top to bottom like any other command and only redraws the last lines, at the prompt, so it works in old terminals and leaves your scrollback intact.

So far it has been run on current macOS (Apple silicon) and on Mac OS X 10.7.5 (Intel). It is written for the versions in between, the older ones, and PowerPC, but has not been tested there.

In the end, it is quite a delightful tool to work with when the goal is to be more intentional and focused on development work, while still having a coding agent there to do the heavy lifting.

# Documentation

**CodeOSX does not ask before it edits a file or runs a command.** [Running tools without asking](docs/explanation/security.md) explains what that means and how to work safely.

| If you want to... | Read |
|---|---|
| Learn it step by step | [Your first session](docs/tutorials/first-session.md), then [Let the model change code](docs/tutorials/first-edit.md) |
| Install it, also on an old Mac | [Install CodeOSX](docs/how-to/install.md), [Set up your API key](docs/how-to/set-up-api-key.md), [Set up HTTPS](docs/how-to/set-up-https.md) |
| Use it from a script or as a sub agent | [Run CodeOSX from a script](docs/how-to/run-one-shot.md) |
| Pick a model | [Choose the model and the effort](docs/how-to/choose-model-and-effort.md) |
| Fix a problem | [Troubleshoot](docs/how-to/troubleshoot.md), which has every error message |
| Look something up | [Command line](docs/reference/cli.md), [keys and slash commands](docs/reference/interactive.md), [tools](docs/reference/tools.md), [environment variables](docs/reference/environment.md) |
| Know how it works, and why | [Why CodeOSX is this small](docs/explanation/design.md), [Why the output is append-only](docs/explanation/terminal-ui.md), [HTTPS without a bundled TLS library](docs/explanation/https.md) |
| Work on CodeOSX itself | [Contributing](CONTRIBUTING.md), [source layout](docs/reference/source-layout.md), [roadmap](ROADMAP.md), [changelog](CHANGELOG.md) |

The [documentation index](docs/README.md) lists every page.

# License

[MIT](LICENSE)
