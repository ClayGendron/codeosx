# CodeOSX

```
   ______          __     ____  ______  __
  / ____/___  ____/ /__  / __ \/ ___/ |/ /
 / /   / __ \/ __  / _ \/ / / /\__ \|   /
/ /___/ /_/ / /_/ /  __/ /_/ /___/ /   |
\____/\____/\__,_/\___/\____//____/_/|_|
```

A coding agent for Claude in the terminal, written in C89 so that it
builds on every Mac from Mac OS X 10.0 (2001) to today. One program
file of about 120 KB, with no libraries but the system's.

You type a request. The model reads files, edits code and runs
commands in the current directory, through five tools: `read`,
`write`, `edit`, `bash` and `ask`. **Tools run without
asking**; CodeOSX shows each call, with its output or diff, when it is done.
Work in a folder under version control (see
[Running tools without asking](docs/explanation/security.md)).

> **Status: alpha (0.1.0-dev).** Tested on current macOS (Apple
> silicon), on Mac OS X 10.7.5 (Intel), and in CI on macOS and Linux.
> Written for, but not yet run on, the other versions from 10.0 to
> 10.15 and PowerPC. See [platforms](docs/reference/platforms.md).

## Quick start

```
$ git clone https://github.com/ClayGendron/codeosx
$ cd codeosx
$ make
$ ./build/codeosx                        # asks for your API key the first time
$ ./build/codeosx -p "explain main.c"    # one prompt, then exit
```

`make` needs only a C compiler and make. HTTPS uses the Mac's own TLS
where it can reach the API (Mac OS X 10.9 and later), and otherwise
[pqpipe](https://github.com/ClayGendron/pqpipe), a separate program
you install (see [Set up HTTPS](docs/how-to/set-up-https.md)).

## Documentation

Start with the [documentation index](docs/README.md). The main pages:

- Tutorials: [your first session](docs/tutorials/first-session.md),
  [let the model change code](docs/tutorials/first-edit.md)
- How-to: [install](docs/how-to/install.md) (including old Macs),
  [API key](docs/how-to/set-up-api-key.md),
  [HTTPS and pqpipe](docs/how-to/set-up-https.md),
  [scripts with `-p`](docs/how-to/run-one-shot.md),
  [troubleshoot](docs/how-to/troubleshoot.md)
- Reference: [command line](docs/reference/cli.md),
  [interactive session](docs/reference/interactive.md),
  [environment variables](docs/reference/environment.md),
  [tools](docs/reference/tools.md),
  [HTTPS providers](docs/reference/https.md)
- Explanation: [why it is this small](docs/explanation/design.md),
  [HTTPS without a bundled TLS library](docs/explanation/https.md),
  [post-quantum TLS](docs/explanation/post-quantum.md),
  [running tools without asking](docs/explanation/security.md)

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md), the [roadmap](ROADMAP.md) and
the [changelog](CHANGELOG.md).

## License

MIT ([LICENSE](LICENSE)). CodeOSX contains no third-party code.
