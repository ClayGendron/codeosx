# Change the long strings

The long constant strings (the system prompt, tool descriptions and
schemas, the usage and help text, longer answers to commands, the logo,
the pqpipe install help, and error messages longer than about 50
characters, named `M_...`)
live in `src/strings.txt`. `scripts/strpack.py` packs them with
byte-pair encoding into `src/strpack.c` and `src/strpack.h`: today
15,959 bytes of text become 9,324 bytes of tables. The code gets a string with
`str_get(S_NAME)`, which unpacks it into one of four rotating buffers.

`make` does not run the script, so that a build needs no Python. You
run it, and commit `src/strings.txt`, `src/strpack.c` and
`src/strpack.h` together.

## Change a string

1. Edit `src/strings.txt`. Each entry is a name at the start of a line,
   then one or more C string literals; continuation lines start with
   white space. Lines starting with `#` are comments.

   ```
   USAGE "Usage: %s [options]\n"
       "\n"
       "  -p, --print PROMPT  Run one prompt and exit\n"
   ```

2. Regenerate:

   ```
   $ python3 scripts/strpack.py src/strings.txt src/strpack
   97 strings, 15959 bytes -> blob 9068 + pairs 256
   ```

3. Build and test:

   ```
   $ make && make test
   ```

Rules:

- Only ASCII, and no NUL bytes: the packer uses the byte values 128 to
  255 for pairs and stops with an assertion error otherwise. Write
  non-ASCII output in C code instead (as `tool_display.c` does for `•`).
- Escapes are C escapes (`\n`, `\"`, `\\`), plus `\e` for ESC.
- A string used as a `printf` format (`USAGE`, `PROMPT`, `STATUS`, many `M_...`)
  keeps its conversions (`%s`, `%ld`) in the order the code passes the
  arguments. The compiler cannot check these, so run the message once.
  Print a string without conversions with `fputs`.
- Each unpacked string must fit in `STRPACK_MAX` bytes, which the script
  sets from the longest string; and at most four strings from
  `str_get` may be in use at once.

## Add a string

Add an entry with a new name, regenerate, and use `str_get(S_NEWNAME)`
in the code (include `strpack.h`). Removing one: delete the entry and
every `S_` use, then regenerate.

## When the docs check complains

`make test` regenerates the files into a temporary directory and
compares. `src/strpack.c is not generated from src/strings.txt` means
someone edited `src/strings.txt` without running the script, or edited
the generated files by hand. Run step 2.

Text that the docs quote (the usage text, `/help`) is checked against
what the binary prints, so after changing `USAGE`, `ENVHELP`,
`HELP_CMDS` or `HELP_KEYS`, update
[docs/reference/cli.md](../reference/cli.md) and
[docs/reference/interactive.md](../reference/interactive.md) too.
