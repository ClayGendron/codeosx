# CodeOSX documentation

The documentation is split into four kinds, following
[Diátaxis](https://diataxis.fr/). Each answers a different need; pick
the one that matches yours.

| If you want to... | Read |
|---|---|
| learn CodeOSX by using it, step by step | **Tutorials** |
| get a specific task done | **How-to guides** |
| look up an exact fact: an option, a setting, a message | **Reference** |
| understand why CodeOSX works the way it does | **Explanation** |

## Tutorials

Start here if you are new to CodeOSX.

1. [Your first session](tutorials/first-session.md): build CodeOSX,
   save your key, ask about a folder.
2. [Let the model change code](tutorials/first-edit.md): an edit, a
   build, and how to check and undo it.

## How-to guides

Using CodeOSX:

- [Install CodeOSX](how-to/install.md): current Macs, Mac OS X 10.9 to
  10.15, PowerPC and Intel Macs with 10.0 to 10.8, Linux
- [Set up your API key](how-to/set-up-api-key.md)
- [Set up HTTPS](how-to/set-up-https.md): when you need pqpipe, and how
  to install it
- [Get post-quantum key exchange](how-to/get-post-quantum.md)
- [Use CodeOSX behind a TLS-inspecting proxy](how-to/use-behind-a-proxy.md)
- [Run CodeOSX from a script](how-to/run-one-shot.md) with `-p`
- [Choose the model and the effort](how-to/choose-model-and-effort.md)
- [Troubleshoot](how-to/troubleshoot.md): every error message

Maintaining CodeOSX:

- [Contribute a change](../CONTRIBUTING.md)
- [Add a tool](how-to/maintain-add-a-tool.md)
- [Change the long strings](how-to/maintain-strings.md) (`strings.txt`
  and `strpack`)
- [Keep the binary under 128 KiB](how-to/maintain-size.md)
- [Update the API version and the models](how-to/maintain-api-and-models.md)
- [Run the tests and the fuzzers](how-to/maintain-tests-and-fuzzing.md)
- [Make a release](how-to/maintain-release.md)

## Reference

- [Command line](reference/cli.md): options, exit status
- [Interactive session](reference/interactive.md): slash commands,
  `!COMMAND`, keys, models
- [Environment variables](reference/environment.md): every setting, its
  default and range
- [Tools](reference/tools.md): the five tools, their limits and
  messages
- [Output format](reference/output.md): replies, tool lines, glyphs
- [HTTPS providers](reference/https.md): system TLS, pqpipe, what
  `/status` shows, TLS errors
- [What CodeOSX sends to the API](reference/messages-api.md): headers,
  body, betas, models, retries
- [Build](reference/build.md): make targets and variables
- [Supported platforms](reference/platforms.md): what has and has not
  been run
- [Sizes](reference/sizes.md): binary, sections, memory
- [Tests](reference/tests.md): suites, the docs check, CI
- [Source layout](reference/source-layout.md): every file, and how a
  turn flows
- [Files](reference/files.md): what CodeOSX reads and writes

## Explanation

- [Why CodeOSX is this small](explanation/design.md)
- [HTTPS without a bundled TLS library](explanation/https.md)
- [Post-quantum TLS, December 2026](explanation/post-quantum.md)
- [Why the output is append-only](explanation/terminal-ui.md)
- [Reliability: rollback, atomic writes, retries](explanation/reliability.md)
- [Running tools without asking](explanation/security.md): what the
  model can do, and how to run it safely

## Project records

- [Changelog](../CHANGELOG.md)
- [Roadmap](../ROADMAP.md)
- [Decision log](../Documentation/DECISIONS.md): why things are the way
  they are, including superseded decisions
- [Architecture review](../Documentation/ARCHITECTURE_REVIEW.md): a
  review of the design, with the status of each item
- [Fuzzing](../fuzz/README.md)

## pqpipe

pqpipe, the program CodeOSX uses for HTTPS where the Mac's TLS cannot
reach the API, has its own documentation:
[pqpipe docs](https://github.com/ClayGendron/pqpipe/blob/main/docs/README.md),
including [Use pqpipe with CodeOSX](https://github.com/ClayGendron/pqpipe/blob/main/docs/how-to/use-with-codeosx.md).

## Keeping the docs right

`make test` runs `tests/docs.sh` first, which checks the docs against
the code and the binary: the usage text, `/help`, slash commands,
environment variables with their defaults and ranges, make targets,
every user-visible error message, tool names, model ids, the API
version, and every relative link. See
[Tests](reference/tests.md#what-the-docs-check-covers).

Commands and outputs in these pages were run on macOS 26.5 on
13 December 2026, except where a page says otherwise. Model replies
in the examples come from a mock server; the real model's words will
differ.
