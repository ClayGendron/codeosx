# Add a tool

CodeOSX has five tools on purpose (see
[Why CodeOSX is this small](../explanation/design.md)). Before adding a
sixth, check that `bash` cannot do the job: every tool costs binary
size, tokens in every request, and a place where the model can go
wrong. These steps use a made-up tool, `list_todo`.

## 1. Write the description and schema

Add both to `src/strings.txt`, then regenerate the packed strings (see
[Change the long strings](maintain-strings.md)):

```
LIST_TODO_DESC "List TODO comments in a file, with line numbers."
LIST_TODO_SCHEMA "{\"type\":\"object\",\"properties\":{"
    "\"filePath\":{\"type\":\"string\",\"description\":\"Path to the file\"}"
    "},\"required\":[\"filePath\"]}"
```

```
$ python3 scripts/strpack.py src/strings.txt src/strpack
```

The schema must be valid JSON: the registry parses it at startup, and
if it is not, CodeOSX prints `internal error: bad schema for tool NAME`
and stops.

## 2. Write the handler

In `src/tools/todo.c`, with a header `src/tools/todo.h` that declares
`extern const tool_t TOOL_LIST_TODO;`:

```c
#include "todo.h"
#include "../util.h"
#include "../compat.h"
#include "../strpack.h"

static void tool_list_todo(const cJSON *input, const config_t *config,
                           tool_result_t *out)
{
    const char *path = json_str(input, "filePath");

    COMPAT_UNUSED(config);
    if (path == NULL || *path == '\0') {
        tool_error(out, "Missing required parameter: filePath");
        return;
    }
    /* ... build the result in a strbuf_t ... */
    tool_ok(out, util_strdup("..."), "3 found");
}

const tool_t TOOL_LIST_TODO = {
    "list_todo", S_LIST_TODO_DESC, S_LIST_TODO_SCHEMA, TOOL_READ_ONLY, tool_list_todo
};
```

Rules for handlers:

- C89 (`-std=gnu89`): declarations at the top of a block, `/* */`
  comments, nothing newer than Mac OS X 10.0 (`src/compat.h`).
- Check every input: the model can send anything, including a cut-off
  call. Missing or wrong inputs are `tool_error` results, never crashes.
- `tool_ok` takes ownership of a `malloc`'d text. The registry cleans
  it to valid UTF-8 afterwards; keep lengths for data that may contain
  NUL bytes.
- Anything that waits must honour Esc and Ctrl-C (`util_interrupted()`) and
  have a timeout, and call `util_tick()` so the spinner moves.
- The summary (at most 159 bytes) is what the tool line shows.
- Flags: `TOOL_INTERACTIVE` if the tool talks to the terminal itself
  (no spinner; the header is printed before it runs). `TOOL_READ_ONLY`
  is informational; nothing reads it today.

## 3. Register it

- Add `&TOOL_LIST_TODO` to `TOOLS[]` in `src/tools/registry.c`, and
  include its header there.
- Add `src/tools/todo.c` to `SOURCES` in the `Makefile`. The fuzz
  build picks it up from there.
- Add its name with a capital, `Todo\0`, to the list in
  `tool_display_name` (`src/tool_display.c`) if it is one word;
  otherwise tool lines show it as it is (`list_todo`). The header shows
  `filePath` or `command` as the target when the input has one.

## 4. Test it

Add tests to `tests/e2e.py`: the mock API returns a `tool_use` for the
new tool and the test checks the `tool_result` CodeOSX sends back and
what it prints. One test checks the exact list of tool names sent to
the API (its check is labelled `five tools`); update it.

```
$ make && make test
$ make size
```

## 5. Document it

Add a `## \`list_todo\`` section to
[docs/reference/tools.md](../reference/tools.md) with its inputs,
limits and every message it can return, and a row to the tool table in
[docs/reference/output.md](../reference/output.md). `make test` fails
until both are there.
