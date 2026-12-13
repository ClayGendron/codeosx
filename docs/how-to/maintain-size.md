# Keep the binary under 128 KiB

Every single-architecture build of CodeOSX must be smaller than
131,072 bytes (128 KiB). `make size` and `make release` fail at that
size or above, locally and in CI. The current sizes are in
[Sizes](../reference/sizes.md).

## Measure

```
$ make clean && make && make size
binary: 123544 bytes
...
```

`make size` prints the file size and `size`'s segment table. For a
section-by-section view on macOS:

```
$ size -m build/codeosx
```

Compare against `main` before and after a change. Build both from
clean: the build date is compiled in, and stale objects from another
configuration give wrong numbers.

## Where the bytes are

On arm64 (123,544 bytes): about 70 KB of code, 10 KB of C strings,
8 KB of constant tables, and the rest is Mach-O structure, the dynamic
symbol stubs and the code signature. The packed strings
(`src/strpack.c`) hold the system prompt, tool descriptions and help
text.

## What already keeps it small

The Makefile builds with `-Oz` (else `-Os`), link-time optimisation on
macOS, `-ffunction-sections -fdata-sections` with dead stripping, no
unwind tables, no stack protector, no exported symbols, no
function-starts table, one data segment, and `strip`. Long strings are
packed by `scripts/strpack.py`. TLS is the system's or pqpipe's, so no
TLS library is linked in. See [Build](../reference/build.md).

## When a change makes it too big

In rough order of what has worked:

1. Look for code that duplicates something already in `src/util.c`,
   `src/term.c` or `src/cJSON.c`.
2. Move long string constants to `src/strings.txt` (see
   [Change the long strings](maintain-strings.md)).
3. Prefer tables to code: `MODEL_FLAGS` in `src/agent.c` and `NAMES`
   in `src/tool_display.c` are packed strings rather than arrays of
   structs.
4. Each new library function adds a stub and a symbol name; check
   `nm -u build/codeosx` for new imports.
5. Check the x86_64 slice too, with `make release` on a machine with
   Xcode. It has been smaller than arm64 so far, but not by a fixed
   amount.

Do not trade correctness, error messages or tests for bytes. A change
that does something new and must be larger is a reason to discuss the
limit, not to hide the cost.
