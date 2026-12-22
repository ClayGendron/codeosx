# Keep the binary under 128 KB

Every single-architecture build of CodeOSX must be smaller than
128,000 bytes (128 KB). `make size` and `make release` fail at that
size or above, locally and in CI. The current sizes are in
[Sizes](../reference/sizes.md).

## Measure

```
$ make clean && make && make size
binary: 123672 bytes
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

On arm64 (123,672 bytes): about 80 KB of code, 7 KB of C strings,
14 KB of constant tables, and the rest is Mach-O structure, the dynamic
symbol stubs and the code signature. The packed strings
(`src/strpack.c`) hold the system prompt, tool descriptions, help
text and long messages.

## What already keeps it small

The Makefile builds with `-Oz` (else `-Os`), link-time optimisation on
macOS, `-ffunction-sections -fdata-sections` with dead stripping, no
unwind tables, no stack protector, no exported symbols, no
function-starts table, no lazy binding, one data segment that also holds
the constant tables, LLVM and GCC options that prefer small code, and `strip`.
Long strings are packed by `scripts/strpack.py`. TLS is the system's or pqpipe's, so no
TLS library is linked in. See [Build](../reference/build.md).

## When a change makes it too big

In rough order of what has worked:

1. Look for code that duplicates something already in `src/util.c`,
   `src/term.c` or `src/cJSON.c`.
2. Move long string constants to `src/strings.txt` (see
   [Change the long strings](maintain-strings.md)).
3. Prefer tables to code: `MODEL_FLAGS` in `src/agent.c` and the
   tool names in `src/tool_display.c` are packed strings rather than
   arrays of structs.
4. Each new library function adds a stub and a symbol name; check
   `nm -u build/codeosx` for new imports.
5. Measure on an old Mac too, if you have one. A compiler from 2012 makes
   other choices than today's: the build there was 9 KB larger without
   anyone noticing.
6. Check both slices of `make release` too, on a machine with Xcode.
   They target older systems, so the linker lays them out differently
   from a plain `make`.

On arm64 the file grows in steps: code and constants fill 16 KB pages,
and the file jumps by 16 KB when `__TEXT` needs one page more than its
98,304 bytes, which is over the limit. The file size does not show how
close that is. Add up the sections of `__TEXT` in `size -m`, plus about
1.6 KB of headers. On 21 December 2026 the release had 10 KB left there,
and 5 KB in the page of `__DATA`. The build with Homebrew's GCC is much
closer: under 100 bytes on 22 December 2026, so check it too.

Do not trade correctness, error messages or tests for bytes. A change
that does something new and must be larger is a reason to discuss the
limit, not to hide the cost.
