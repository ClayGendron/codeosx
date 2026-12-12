# Architecture review (2026-12-12)

An independent structural review of `src/` at commit `200082c`, done by a separate agent
(Claude Fable 5.2) asked three questions: are the nouns and verbs right, is the code simple to
maintain, and are the right abstractions made. Read-only; vendored BearSSL and cJSON excluded.

Since the review: the duplicated `fork()` entry in `DECISIONS.md` and the committed `.pyc`
files (items 7 and 11) are fixed. Nothing else has been acted on yet.

## Verdict

The core pipeline (net → http → sse/msgstream → api → agent, plus `tools/`) is well layered,
small, and commented with reasons. The maintainability debt is almost all on the terminal and
presentation side, where two generations of code coexist. The newer code has terse headers,
`strbuf_t` and the NO_COLOR-aware `display_c()`. The older code (`terminal.c`, `ui/`,
`syntax.c`, `tools/ask_user_ui.c`, the Markdown half of `cli.c`) has a different brace style,
raw `\033[` literals, and large unused APIs. Almost every recommendation is a move, rename or
delete; none adds a framework.

## Keep these

- **The transcript as serialised pieces** (`agent.c` log + `call_api`). Each message is printed
  once and each request is prefix + messages + suffix. This is the right abstraction for
  "verbatim, append-only".
- **Transactional turns.** The `fail:` block in `agent_run` states its invariant clearly.
- **`msgstream` as an HTTP sink** that rebuilds the non-streaming shape, giving `agent.c` one
  code path for both.
- **`net.h`'s contract**: one wait loop, idle deadline, Ctrl-C, tick, and an opaque connection.
- **`tool_t` / `tool_result_t`**. `registry_execute` guarantees UTF-8-clean output.
- **`compat.h`** as the one home of portability rules.
- **Comments that record why.**

## Nouns and verbs

1. **Four modules own "the terminal", with five colour vocabularies.** Width is queried four
   ways: `cli_get_terminal_width`, `terminal_get_width`, `get_terminal_width` in
   `ui_viewport.c`, and `detect_size` in `ui_caps.c`. Colours are spelled `ANSI_*`, `C_*` and
   `COLOR_*`, plus raw literals in `ask_user_ui.c` and `ui/`. `tool_display.c` is half
   general output policy (`display_c`, `display_safe`).

   User-visible effect: `ask_user`'s UI ignores `NO_COLOR` and prints `❯ ← →` without a
   capability check.

   Fix: one `term.c/h` (raw mode, read key, width, colour on/off, colour macros, safe print,
   dumb-terminal check). Delete `ui/ui_caps.c`, whose only used function is a two-line `$TERM`
   check.
2. **`cli.c` is four modules**: spinner, REPL and slash commands, Markdown renderer, and
   streaming Markdown. It also forms an include cycle with `agent.c` and `api.c`. Split it by
   pure moves into `repl.c`, `spinner.c` and `markdown.c`.
3. **One noun, five names in `agent.c`**: conversation, log, msgs, transcript, history. Pick
   `transcript_*`. `log_take` hides that it frees its argument. The `ui_block_*` callbacks
   collide with the `ui/` prefix; rename them `on_stream_*`.
4. **`tool_arg_str` is used as a general JSON accessor** on API responses, while `msgstream.c`
   has its own `str_of`/`int_of`. Share one set: `json_str`, `json_long`, `json_bool`.
5. **`ask_user_ui.h` exports unprefixed globals** (`parse_questions`, `ui_state_t`, `MIN`,
   `MAX`, …). Prefix them `ask_*`.
6. **Small items.**
   - Give `strbuf` its own header.
   - `agent.h` says "/cost" where the command is `/usage`.
   - `/control auto|ask` are undocumented aliases.

## Simplicity

7. **Dead code.** The linker drops it, but readers still read it:
   - Most of `terminal.c` (resize pipe, scroll regions, cursor helpers).
   - About 18 of 19 functions in `ui_caps.h`.
   - Unused viewport and logo functions.
   - `net_write_all` and `net_resumed`.
   - `util_mkdir_p` and `util_term_write`.
   - The no-op `syntax_init`/`syntax_cleanup` and the unused `token_type_t`.

   `files_reset_state` is never called, so `/clear` keeps the old conversation's
   read-before-edit bookkeeping. Call it on `/clear`, or delete it.
8. **`md_render_part` is one 460-line function.**
   - The table branch puts `char cells[100][20][256]` (512 KB) on the stack and zeroes it for
     every table.
   - Inline bold/italic/code handling exists three times.
   - The table border code is repeated three times.
   - The streaming escape logic copies `display_safe`.

   Extract the fence, header and table code; measure column widths in a first pass and render
   in a second.
9. **`agent_run` mixes four jobs**: turn setup (merge/undo), the loop, stop-reason policy and
   rollback.
   - Extract `turn_begin`, `turn_rollback` and `refuse_tool_calls`. The last also dedupes the
     "one tool_result per tool_use" loop.
   - Make `streamed` and `bad_tool_input` locals returned by `call_api`.
10. **Repeated cleanup on error paths** in `api_messages` and `http_post_stream`. A single exit
    label would do. Correct as is; consider.
11. **Docs that mislead a newcomer**: superseded SQLite-era entries in `DECISIONS.md` still say
    "Active", and README's file map omits `sse.c`, `msgstream.c`, `terminal.c` and `util.c`.
12. **`ask_user_ui.c` debug plumbing**: four `debug_log*` helpers and a setter exist only to
    trace redraws. Delete them.

## Abstractions

13. **Consider**: the registry is more dynamic than five fixed tools need. Each tool file could
    export a `const tool_t`, and `registry.c` would hold a static table. That removes
    `registry_init`, `registry_register` and twelve externs.
14. **Consider**: per-tool knowledge lives in `tool_approval.c` and `tool_display.c` (name
    `strcmp`s, argument probing). Keep the approval previews central. A `headline_arg` field on
    `tool_t` would replace the probing; drop the unused `tool_name` parameter.
15. **Three ways to give tools configuration**: the handler's `config_t`,
    `files_set_sync_mode`, and `ask_user_ui_set_debug`. Read `config->fsync_mode` in `files.c`
    and delete the setters.
16. **Consider**: one `util_set_tick` wired once in `main`, instead of the `net` and `shell`
    tick setters.

**Leave alone, and why:**
- Single-instance globals (one host, one connection, one terminal).
- Per-layer result codes.
- `http.c` knowing three Anthropic headers.
- Two separate `select` loops.
- The logo and viewport (kept by decision).
- `cli.c` reading agent fields directly.

## Top recommendations, by value per effort

1. Delete dead code (item 7) and decide `files_reset_state`.
2. Fix the docs (item 11).
3. Split `cli.c` into `repl.c`, `spinner.c` and `markdown.c`.
4. One `term.c/h`. This also fixes `NO_COLOR` and Unicode in `ask_user`.
5. Break up `md_render_part` and remove the 512 KB stack array.
6. Tidy `agent_run` and use one noun, `transcript_*`.
7. Renames: `json_*` accessors and `ask_*` prefixes. Delete the debug helpers; pass
   `fsync_mode` via `config`.
8. Consider a static tool table and a single tick hook.
