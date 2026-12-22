# Why CodeOSX is this small

CodeOSX is a coding agent in one program file of about 120 KB, written
in C89, with no libraries but the system's. This page explains the
choices behind that.

## The goal

CodeOSX should run on every Mac from Mac OS X 10.0 (2001) to today,
including PowerPC Macs, and be buildable on each of them with the
compiler that came with it. That rules out almost everything modern
tools rely on:

- **The language.** Mac OS X 10.0 ships GCC 2.95, which knows C89 with
  GNU extensions and nothing later. So CodeOSX is C89 (`-std=gnu89`):
  no declarations after statements, no `long long`, no C99 library
  calls.
- **The system calls.** Only what 10.0 had. `src/compat.h` lists what
  is off limits (`poll`, `getline`, `strndup`, `clock_gettime`, the
  `*at()` calls) and why.
- **The libraries.** No package manager reaches these systems, so a
  library would have to be bundled and built on each of them. CodeOSX
  bundles none. Its JSON code is its own (`src/cJSON.c`, a small reader
  and writer with the cJSON API).
- **The make.** GNU make 3.79. The Makefile has no `$(or)` and probes
  each compiler flag before using it.

## Why small matters

Size is a measure of how much there is to get wrong, port, and review.
A 128 KB limit per architecture (checked by `make size` and in CI)
keeps the program something one person can read. It also forces
decisions: every feature has to be worth its bytes.

What the limit has shaped:

- **Five tools.** `read`, `write`, `edit`, `bash` and
  `ask`. Searching, listing and finding files go through `bash`,
  which the model already knows how to use. Each extra tool would cost
  code, tokens in every request, and another way for the model to go
  wrong.
- **No TLS library.** HTTPS uses the Mac's TLS, or pqpipe as a separate
  program (see [HTTPS without a bundled TLS library](https.md)). That
  removed about 40 KB and all certificate code.
- **No session storage.** The conversation lives in memory. Long
  sessions are kept in bounds by the API's compaction, not by a
  database. There is no resume after exit.
- **Packed strings.** The system prompt, tool schemas, help text and
  long messages are packed by `scripts/strpack.py`, about half the size
  of plain C strings.
- **Build flags.** `-Oz`, link-time optimisation, dead stripping, no
  unwind tables, no stack protector and, on Linux, no RELRO by default
  (`make HARDEN=1` keeps them).

## What it does not do

Being small means saying no:

- No permission prompts: tools run without asking (see
  [Running tools without asking](security.md)).
- No HTTP proxy support, no MCP, no plugins, no image input, no
  conversation history on disk. Where CodeOSX resolves host names itself
  (SecureTransport), only IPv4.
- No configuration file: settings are environment variables.
- One request at a time. Only `bash` calls in a row run at the same time.

These follow from the goal and the limit. Some could be added if they
earn their bytes; the [roadmap](../../ROADMAP.md) lists what is
planned.

## History

CodeOSX started in January 2026 with BearSSL, SQLite, eleven tools and
a widget-based terminal UI, at 1.2 MB. In December 2026 it was cut down
to the current design. The [decision log](../../Documentation/DECISIONS.md)
records each step, including the superseded decisions.
