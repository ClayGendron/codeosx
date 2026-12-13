# Architecture review (2026-12-12)

An independent structural review of `src/` at commit `200082c`, done by a separate agent
(Claude Fable 5.2) asked three questions: are the nouns and verbs right, is the code simple to
maintain, and are the right abstractions made. Read-only; vendored BearSSL and cJSON excluded.

Since the review: the duplicated `fork()` entry in `DECISIONS.md` and the committed `.pyc`
files (items 7 and 11) are fixed. A follow-up pass acted on items 1-16; each item below has a
*Status* note. Result: `src/` (without BearSSL and cJSON) went from 11,617 to 10,325 lines and
the stripped gcc binary from 166,272 to 162,096 bytes.

**Later changes (checked 2026-12-13).** Some code this review names no longer exists, so a few
*Status* notes below describe an intermediate state. Each affected item has a *Now* note.
In short: BearSSL is gone (HTTPS through the system's TLS or pqpipe), the vendored cJSON is
replaced by CodeOSX's own `src/cJSON.c`, `src/ui/` and `tool_approval.c` are deleted (tools
run without asking), and `ask_user` asks in plain numbered lines. `src/` is now about 12,300
lines with no third-party code; the arm64 binary is 123,544 bytes. The file map is in
[docs/reference/source-layout.md](../docs/reference/source-layout.md).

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
   *Status: done.* `term.c/h` owns raw mode, keys, width (`term_width`), colour on/off
   (`term_color`, `term_c`, one `C_*` set), `term_is_dumb`, `term_utf8` and safe printing
   (`term_safe`, `term_safe_n`). `terminal.c`, `ui/ui_caps.*` and the general half of
   `tool_display.c` are gone; Markdown and `syntax.c` use the `C_*` set. `ask_user` honours
   `NO_COLOR`, uses ASCII without a UTF-8 locale or on `TERM=dumb`, and prints model text
   through `term_safe` (pty tests). Cursor-movement codes in `ask_user_ui.c` and `ui/` remain.
   *Now:* `ui/` is deleted, and `ask_user_ui.c` asks in plain lines with no cursor movement.

   User-visible effect: `ask_user`'s UI ignores `NO_COLOR` and prints `❯ ← →` without a
   capability check.

   Fix: one `term.c/h` (raw mode, read key, width, colour on/off, colour macros, safe print,
   dumb-terminal check). Delete `ui/ui_caps.c`, whose only used function is a two-line `$TERM`
   check.
2. **`cli.c` is four modules**: spinner, REPL and slash commands, Markdown renderer, and
   streaming Markdown. It also forms an include cycle with `agent.c` and `api.c`. Split it by
   pure moves into `repl.c`, `spinner.c` and `markdown.c`.
   *Status: done* (pure moves): `repl.c`, `spinner.c` (`spinner_*`), `markdown.c` (`md_print`,
   `md_stream_*`). Only `repl.c` includes `agent.h`; the cycle is gone.
3. **One noun, five names in `agent.c`**: conversation, log, msgs, transcript, history. Pick
   `transcript_*`. `log_take` hides that it frees its argument. The `ui_block_*` callbacks
   collide with the `ui/` prefix; rename them `on_stream_*`.
   *Status: done.* `transcript_t` / `transcript_*`; `log_take` is `transcript_append_and_free`;
   the callbacks are `on_stream_*`.
4. **`tool_arg_str` is used as a general JSON accessor** on API responses, while `msgstream.c`
   has its own `str_of`/`int_of`. Share one set: `json_str`, `json_long`, `json_bool`.
   *Status: done.* `json_str`, `json_long`, `json_bool` in `util.c`, used everywhere.
5. **`ask_user_ui.h` exports unprefixed globals** (`parse_questions`, `ui_state_t`, `MIN`,
   `MAX`, …). Prefix them `ask_*`.
   *Status: done.* `ask_option_t`, `ask_question_t`, `ask_state_t`, `ask_parse`, `ask_run`,
   `ask_answers_text`, `ask_free`, `ASK_MAX_*`; `MIN`/`MAX` deleted.
6. **Small items.**
   - Give `strbuf` its own header.
   - `agent.h` says "/cost" where the command is `/usage`.
   - `/control auto|ask` are undocumented aliases.
   *Status:* the `/cost` comment is fixed. Not done: a separate `strbuf.h` (it would touch
   most files for no reader benefit while `util.h` stays small) and `/control auto|ask`
   (removing or documenting them changes behaviour; left for a decision).
   *Now:* `/control` is gone with the approval prompts; the commands are listed in
   [docs/reference/interactive.md](../docs/reference/interactive.md).

## Simplicity

7. **Dead code.** The linker drops it, but readers still read it:
   - Most of `terminal.c` (resize pipe, scroll regions, cursor helpers).
   - About 18 of 19 functions in `ui_caps.h`.
   - Unused viewport and logo functions.
   - `net_write_all` and `net_resumed`.
   - `util_mkdir_p` and `util_term_write`.
   - The no-op `syntax_init`/`syntax_cleanup` and the unused `token_type_t`.
   *Status: done*, each symbol grepped over `src/` and `tests/` first. `/clear` now calls
   `files_reset_state` (test `clear_forgets_files_read`). `net.c`'s `resumed` field stays: it is
   set in the TLS handshake code, which this pass did not touch. *Now:* gone with BearSSL.

   `files_reset_state` is never called, so `/clear` keeps the old conversation's
   read-before-edit bookkeeping. Call it on `/clear`, or delete it.
8. **`md_render_part` is one 460-line function.**
   - The table branch puts `char cells[100][20][256]` (512 KB) on the stack and zeroes it for
     every table.
   - Inline bold/italic/code handling exists three times.
   - The table border code is repeated three times.
   - The streaming escape logic copies `display_safe`.
   *Status: done.* `md_fence`, `md_header`, `md_table` (two passes, no stack array),
   `md_list_marker`; one inline routine `md_mark` (with `md_inline` into a `strbuf_t`); the
   stream uses `term_safe_n`. Output verified byte-identical on 3,025 inputs by a differential
   harness (whole and streamed, colour and not).

   Extract the fence, header and table code; measure column widths in a first pass and render
   in a second.
9. **`agent_run` mixes four jobs**: turn setup (merge/undo), the loop, stop-reason policy and
   rollback.
   - Extract `turn_begin`, `turn_rollback` and `refuse_tool_calls`. The last also dedupes the
     "one tool_result per tool_use" loop.
   - Make `streamed` and `bad_tool_input` locals returned by `call_api`.

   *Status: done.* `turn_begin`, `turn_rollback`, `refuse_tool_calls`; `call_api` returns the
   `API_F_*` flags of its call. Compaction behaviour unchanged (tests).
   *Now:* `turn_begin` remains; the rollback is back inline in `agent_run`'s `fail:` block, and
   `refuse_tool_calls` is gone (a refused reply is never added to the transcript, so there are
   no tool calls to answer). `run_tools` answers the calls of a cut-off reply with "Not run".
10. **Repeated cleanup on error paths** in `api_messages` and `http_post_stream`. A single exit
    label would do. Correct as is; consider.
    *Status: skipped.* Correct as is, and `http.c` is being changed by the fuzzing fixes; a
    restructure there now would only cause merge conflicts.
11. **Docs that mislead a newcomer**: superseded SQLite-era entries in `DECISIONS.md` still say
    "Active", and README's file map omits `sse.c`, `msgstream.c`, `terminal.c` and `util.c`.
    *Status: done.* Superseded entries are marked; the README file map lists every module.
    *Now:* the README is a short front page; the documentation is in `docs/` and checked
    against the code by `make test` (`tests/docs.sh`).
12. **`ask_user_ui.c` debug plumbing**: four `debug_log*` helpers and a setter exist only to
    trace redraws. Delete them.
    *Status: done.* Deleted, with `ask_user_ui_set_debug`.

## Abstractions

13. **Consider**: the registry is more dynamic than five fixed tools need. Each tool file could
    export a `const tool_t`, and `registry.c` would hold a static table. That removes
    `registry_init`, `registry_register` and twelve externs.
    *Status: done.* Each tool file exports a `const tool_t`; `registry.c` holds the table.
14. **Consider**: per-tool knowledge lives in `tool_approval.c` and `tool_display.c` (name
    `strcmp`s, argument probing). Keep the approval previews central. A `headline_arg` field on
    `tool_t` would replace the probing; drop the unused `tool_name` parameter.
    *Status: partly.* The unused `tool_name` parameter is gone (`display_tool_arg` is static).
    `headline_arg` is not added: `ask_user`'s headline is nested (`questions[0].question`), so
    the field would still need a special case and would not make the code smaller.
    *Now:* `tool_approval.c` is deleted; per-tool display knowledge is in `tool_display.c`.
15. **Three ways to give tools configuration**: the handler's `config_t`,
    `files_set_sync_mode`, and `ask_user_ui_set_debug`. Read `config->fsync_mode` in `files.c`
    and delete the setters.
    *Status: done.* `files.c` reads `config->fsync_mode`; both setters are deleted.
16. **Consider**: one `util_set_tick` wired once in `main`, instead of the `net` and `shell`
    tick setters.
    *Status: done.* `util_set_tick`/`util_tick`; `net_set_tick` and `shell_set_tick` are gone.

**Leave alone, and why:**
- Single-instance globals (one host, one connection, one terminal).
- Per-layer result codes.
- `http.c` knowing three Anthropic headers.
- Two separate `select` loops.
- The logo and viewport (kept by decision). *Now:* the viewport is gone; the logo is printed
  once.
- `cli.c` reading agent fields directly. *Now:* `repl.c`.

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
