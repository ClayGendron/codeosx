# CodeOSX Implementation Decisions

**Purpose**: Document all significant architectural and implementation decisions made during development.

**Format**: Each entry should include the decision, rationale, alternatives considered, and trade-offs.

---

## Decision Template

```markdown
## YYYY-MM-DD: Brief Decision Title
**Decision**: What was decided
**Rationale**: Why this decision was made
**Alternatives Considered**: Other options evaluated
**Trade-offs**: What we gain vs what we sacrifice
**Testing**: How we verified this decision
**Status**: Active | Superseded | Deprecated
```

---

## 2026-12-22: A tag makes the release, and it has one program

**Decision**: Pushing a tag `vX.Y.Z` runs `.github/workflows/release.yml`: the tag must be the version in
`src/config.h` and have a section in `CHANGELOG.md`, then all of CI runs, and the program that its `macos`
job built and tested is published with its SHA-256 sum. It is built for Apple silicon and the newest
macOS (27) only. `make release` builds the same on any Mac with that SDK.
**Rationale**: The Mac on which a program is built should be able to test it, and GitHub's newest is an
Apple silicon one. Everyone else can build CodeOSX in seconds, which it is made for. What is published is
the file that passed the tests, not a second build of it.
**Alternatives Considered**: The universal binary (arm64 from macOS 11, x86_64 from 10.13) that
`make release` built before: twice the size, and half of it was never run; a release on every push to
`main`; notarising, which needs a paid Apple account and its keys at GitHub.
**Trade-offs**: Intel Macs and macOS 26 and earlier have no download. The program is ad-hoc signed, so a
copy downloaded with a browser is quarantined; the release says to use `curl`. `--upgrade` still follows
`main` (below).
**Status**: Active

---

## 2026-12-22: `codeosx --upgrade` builds the newest source from GitHub

**Decision**: `--upgrade` runs a short shell script from the packed strings. It checks for `make`, `tar`
and `gzip`, compiles a test program, starts `codeosx --download` to fetch the source of the `main`
branch, unpacks it, and hands over to `scripts/upgrade.sh` in that source, which builds it and replaces
the program that was started (`scripts/install.sh`, also used by `make install`).
**Rationale**: A build from source fits every Mac; a binary would need one per system and compiler.
CodeOSX downloads the source itself because the `curl` of an old Mac cannot reach GitHub, while CodeOSX
can, through pqpipe. What comes after the download is in the source, not in the program, so it costs no
bytes and can be mended without an upgrade.
**Alternatives Considered**: `curl | sh` (see above, and it does not know where the program is); a
download of release binaries (there will be none for old Macs); `git pull` in the
clone (it may be gone, or hold changes); a look for updates at start (a request nobody asked for).
**Trade-offs**: It trusts the `main` branch and HTTPS; nothing is signed. The version number does not
tell two builds of `main` apart. About 700 bytes of code and 550 of packed strings.
**Testing**: `upgrade_replaces_the_program`, `upgrade_that_fails_leaves_the_program`,
`make_install_puts_the_program_in_place` in `tests/e2e.py`
**Status**: Active

---

## 2026-12-22: Esc stops the model and keeps the conversation, Ctrl-C ends the program

**Decision**: Esc during a turn stops it and rolls nothing back. The reply is cut back to what the API
takes: text up to any point, finished thinking that something follows, finished tool calls. Calls that
were running or had not started get a result that says the human canceled them, and a user text says
that the human stopped the model there. The next message joins that one. Esc during a compaction drops
the summary, keeps the history as it was, and raises the trigger by 100,000 tokens (to at most
900,000) until one finishes. Ctrl-C during a turn ends CodeOSX.
**Rationale**: Ctrl-C used to stop the turn and forget the message if no tool had run, so a correction
had to repeat everything. A tool call without a result, half a thinking block or an empty message make
the API refuse every later request, so what is kept must be exactly what it accepts. Without the higher
trigger, the next request would start the same summary again. After a stop the user wants quiet, so the
end of a background job waits for the next message.
A question is answered in the line editor, with its own prompt: reading a plain line and having the
terminal end it at Esc broke erasing and pasting.
**Alternatives Considered**: Keeping nothing of a stopped reply (the model would not know what the user
saw and objects to); marking the text itself as cut off (words the model did not write in its own
message); Esc twice (the first would seem to do nothing).
**Trade-offs**: Esc is also the first byte of arrow keys and Alt. It counts only when nothing follows it
at once, so a key whose bytes arrive late over a slow line could stop the turn. With `--debug` and
without the line editor, keys are not read during a turn, so there Ctrl-C still stops only the turn. The
output tokens of a stopped reply are not known and are missing from `/cost`. About 700 bytes of code.
**Testing**: every request of every test is checked against the API's rules for messages (`invalid()` in
`tests/e2e.py`); `pty_esc_at_any_point_of_a_reply` presses Esc after each event of a reply;
`pty_esc_while_compacting`, `pty_esc_at_a_question`, `pty_esc_stops_all_commands_together`,
`pty_after_esc_a_job_wakes_nobody`, `pty_after_esc_a_failed_turn_takes_nothing_away`,
`pty_ctrl_c_while_the_model_works_ends_codeosx`
**Status**: Active

---

## 2026-12-22: The size limit is 128 KB, not 128 KiB
**Context**: The limit for a single-architecture build was 131,072 bytes. "128 KB" is what people
read, and in decimal it is 128,000.
**Decision**: Every single-architecture build stays under 128,000 bytes. `make size`, `make release`
and CI check it.
**Rationale**: The number means what it says, and the current compilers' builds already fit: the largest,
`make` on arm64, has 123,672 bytes. On Mac OS X 10.7.5 `make` had grown to 132,836 unnoticed, over the
old limit too: clang 4.1 copied functions into their callers even with `-Oz`. With
`-inline-threshold=0` for the compiler and the linker it is 124,644.
**Trade-offs**: 3,072 bytes less. On arm64 Macs little changes, because the file grows there in steps
of 16 KB and the next step was over the old limit too. On Linux and x86_64 the room is really smaller.
GCC 4.2 of Xcode 4 stays over the limit there (128,808 bytes, i386 132,832), and so does clang for i386
(128,588); `make` builds x86_64 with clang.
**Testing**: `make size` on 10.7.5 as well as here; both test suites pass there for x86_64 and i386.
**Status**: Active
**Impact**: Low

## 2026-12-22: The prompt is always at the bottom, and takes messages during a turn

**Decision**: In an interactive session the spinner, the messages sent and the prompt are a block below
the output for the whole turn. A message sent during a turn waits there in grey. It goes to the model
as a text block after the next tool results, or starts the next turn if there are none; several are
one message, joined with line breaks. `/` and `!` lines, and what follows them, wait for the end of the
turn. Nothing sent can be taken back. Output is printed by erasing the block, writing the lines, and
drawing the block below them.
**Rationale**: Correcting the model used to mean Ctrl-C, or waiting for it to finish the wrong thing.
Tool results already go in a user message, so a text block after them needs no extra request, keeps the
roles in order and leaves the prompt cache valid. The transcript shows the message where the model got
it. A `/` command can change the conversation that the turn is using, so it has to wait. When a turn
fails before a tool ran, its message is dropped as before, unless another was sent after it:
"no, the other file" makes no sense alone, so both go together. (A stopped turn keeps its message, see
the entry above about Esc.)
**Alternatives Considered**: Sending at once by stopping the reply (loses work that is paid for); one turn
per message (the model would answer the first without knowing the second); a scroll region for the
output (`ESC[r`: lines that leave it do not reach the scrollback in several terminals); a thread for the
keys (every write would need a lock).
**Trade-offs**: The cursor goes up inside the block, which "append-only" did not allow before; what is
above it is still never touched. Keys are read between other work, up to 25 ms late. A terminal that
re-wraps lines unannounced can keep a stale piece of the block above it after a resize. With `--debug`
the block is off, because its notes would land in it. 2.3 KB of code.
**Testing**: `pty_messages_sent_during_a_turn_go_with_the_tool_results`,
`pty_messages_sent_during_the_last_reply_start_a_turn`, `pty_commands_sent_during_a_turn_wait_for_its_end`,
`pty_esc_does_not_take_back_what_was_sent`, `pty_question_sets_the_typed_text_aside`,
`pty_message_the_model_refuses_is_dropped`, `pty_resize_during_a_turn_never_moves_above_the_block`,
`pty_message_dropped_early_goes_with_what_was_sent_after_it`, `pty_esc_before_a_question_stops_it`,
`pty_paste_and_keys_that_come_in_parts`, `pty_sent_message_is_shown_in_a_small_window`,
`pty_stopped_message_stays_once`, `pty_command_that_asks_waits_for_a_pause`,
`the_prompt_stays_below_a_long_reply`
**Status**: Active

---

## 2026-12-22: `/cost` counts at list prices built into the program

**Decision**: `/cost` shows the session's tokens by kind (input, cache writes, cache reads, output) and
what they cost, and `/status` has the total. The prices are in `MODEL_FLAGS`, in cents per million
tokens, for every model on it that the API still serves. Cost is added up when a reply's usage arrives,
once for each pass in `usage.iterations`, at the price of the model that ran it. It counts from the
start of the program, and `/clear` does not reset it. `/usage`, once the same as `/status`, is the same
as `/cost`, which has the tokens now.
**Rationale**: The user asked to see the cost, with fixed prices. Per pass, because one request can hold a
declined attempt, a fallback on another model and a compaction, and because haiku's price depends on the
size of each prompt. Older models are listed because a fallback answers with those and never with one of
the four. Two numbers a model are enough today: output is 5 times the input price and a 5-minute cache
write 1.25 times, for all of them. Money spent stays spent, so `/clear` does not reset it.
**Alternatives Considered**: Prices for the four names only (every fallback answer would have none);
computing the cost from the totals when asked (wrong after a change of model, and for haiku); asking the
Usage and Cost API (it needs an admin key and is minutes late); adding up sub agents (they are separate
processes that report nothing back).
**Trade-offs**: An estimate. It is wrong when prices change until CodeOSX is updated. It misses sub
agents and replies that were cut off, whose usage never arrives. A refusal before any output counts as
free, which is so for most categories but not all.
**Testing**: `cost_uses_each_models_prices`, `cost_goes_on_after_clear`, `cost_of_a_fallback_answer`,
`cost_includes_the_compaction`, `cost_of_an_unknown_model`, `pty_screens_of_commands`; `tests/docs.sh`
compares the prices in the docs with the code
**Status**: Active

---

## 2026-12-22: Each command's screen answers one question

**Decision**: `/model` shows prices instead of ids, `/cost` what was spent, `/status` how the session is
set up, `/help` one column for commands and keys. They are plain columns that fit in 40, the current
choice in bold with `(current)`, and at most two lines of hints. Models go by name, with the id behind it
where one is confirmed. Text wraps where replies do (`term_wrap` uses `term_text_width`).
**Rationale**: `/status` mixed settings and use, and `/model` gave no help with choosing. A line that
starts with `/` but is no command is often a path, so the answer says how to send it. `/clear` and Ctrl-L
looked the same, although only one forgets the chat.
**Alternatives Considered**: A line about each model and level (it wraps at 40 columns and says less than
the price); a warning that server-side fallback is on (it is the default, and a fallback answer says so
when it happens).
**Trade-offs**: Whether fallback is on is no longer on `/status`.
**Testing**: `pty_screens_of_commands`, `pty_help_and_effort_screens`, `slash_message_after_a_space`,
`model_command_lists_the_four`
**Status**: Active

---

## 2026-12-22: `bash` calls in a row run at the same time

**Decision**: When a reply has several `bash` calls in a row, their commands start together, up to 8 at
a time. One `select()` loop reads all their pipes. The other tools still run one at a time, and end the
row. A call is printed once, when it has ended or become a background job, so of several commands the
first to end is printed first. While anything runs there is only the spinner, below what is there. The
model gets the results in the order of its calls, when all have ended. A single call follows the same
rule.
**Rationale**: Models send calls together because they do not depend on each other. Run one after
another, five sleeps of 3 seconds took 15. `read`, `write` and `edit` take milliseconds, so there is
nothing to gain there, and keeping them in order means a command after an edit sees the edited file.
**Alternatives Considered**: Threads (every tool and the display would need locks); an input that asks
for it (the model would have to remember it, and sending calls together already says so); printing them
in the order of the calls (a quick result waits for a slow one, for no reason the user can see); a line
for the running call, redrawn when it ends (what is printed changes, and only one call can have it).
**Trade-offs**: Commands that depend on each other, or need the same lock, now collide when the model
puts them in separate calls. The tool's description tells it to join them with `&&`. The user does not
see which command is running, only that something is.
**Testing**: `bash_calls_in_a_row_run_at_the_same_time`, `bash_calls_wait_for_other_tools`,
`bash_calls_run_eight_at_a_time`, `bash_flood_beside_a_slow_command`,
`bash_calls_in_a_row_become_jobs_together`, `pty_bash_calls_are_shown_as_they_end`,
`pty_running_call_shows_only_the_spinner`, `pty_ctrl_c_stops_all_commands_together`,
`commands_in_a_row_stop_with_codeosx`
**Status**: Active

---

## 2026-12-22: A tool call is shown once, when it runs

**Decision**: While the model writes tool calls only the spinner shows. When the reply is complete
the calls run in order, each on one line that becomes the finished line, with its output below. (Since
the decision above, that line is printed only when the call has ended.)
**Rationale**: Calls listed as they were written showed up again when they ran, and the second time
is the one that matters. The user found the double lines worse than the wait.
**Alternatives Considered**: Keeping the list for long replies only (still double); running each
call as soon as it is written (it would run calls of replies that then fail).
**Trade-offs**: A reply with many or long calls shows only the spinner until it is written.
**Testing**: `calls_are_shown_once_when_they_run`, `calls_of_a_broken_reply_are_not_shown`
**Status**: Active

---

## 2026-12-22: No limit on tool calls

**Decision**: A turn goes on until a reply has no tool calls. `CODEOSX_MAX_ITERATIONS` (50 rounds) is
gone.
**Rationale**: Long work was cut off in the middle, and the only answer was to type `continue`. The
user sees every call and can press Esc.
**Alternatives Considered**: A higher limit, or a limit only for `-p`: both cut off real work sooner
or later.
**The exception**: Three replies in a row cut off at `max_tokens` in a tool call stop the turn. None
of those calls ran, each reply can cost the whole `CODEOSX_MAX_TOKENS`, and with `-p` nobody may be
watching. A reply whose calls run starts the count again, so long work is not cut off.
**Trade-offs**: A `-p` run that goes in circles costs tokens until somebody stops it. A turn can now
be summarised many times, so messages before a summary are freed during the turn too, once a tool has
run (from then on no rollback goes back past it).
**Testing**: `no_limit_on_tool_calls`, `compaction_twice_in_one_turn`,
`three_cut_off_replies_in_a_row_stop_the_turn`
**Status**: Active

---

## 2026-12-22: A `!COMMAND` is a message to the model

**Decision**: When a `!COMMAND` ends, the command and its output are sent as a message and the model
answers. After 60 seconds it becomes a background job like the model's own: the model is told at once,
and woken when the job ends. A command stopped with Esc sends nothing until the next message.
**Rationale**: The user runs a command in the chat so that the model sees it; typing a second message
to have it read was a step too many. With one rule for all jobs, who started one need not be kept.
**Alternatives Considered**: Keeping the output for the next message (as it was until now); a second
prefix for commands the model should not answer (another window does that).
**Trade-offs**: Every `!COMMAND` costs a request.
**Testing**: `pty_shell_command_starts_a_turn`, `pty_stopped_shell_command_starts_no_turn`,
`effort_status_and_shell_commands`
**Status**: Active

---

## 2026-12-22: The system prompt says how CodeOSX works

**Decision**: A last section of the system prompt, `ABOUT` in `src/strings.txt`, tells the model what
the user sees of its work, which commands and keys they have, that the conversation is not saved, and
that it can run `codeosx --help` to learn more. Sub agents do not get it.
**Rationale**: The model cannot see the program around it, so it guessed when asked how to change the
model or see a whole output. It names commands and leaves details to `/help` and `codeosx --help`, which
cannot go out of date. A sub agent has no user who types.
**Alternatives Considered**: The whole `/help` and `--help` texts (2 KB more in every request, mostly
unused); a tool or a file with the manual (nothing to install is a goal).
**Trade-offs**: About 1,100 characters more in every request, read from the prompt cache.
**Testing**: `system_prompt_describes_this_computer` (also that the commands named exist)
**Status**: Active

---

## 2026-12-22: Four models, by name, built in

**Decision**: CodeOSX offers `fable`, `opus`, `sonnet` and `haiku`. Each means the newest model of that
family, and the ids are in one list in the source (`config_models`). `-m` takes these names only;
`/model` and `CODEOSX_MODEL` take full model ids too. The default is `opus`.
**Rationale**: Nobody has to know version numbers, least of all a model that starts a sub agent with
`-m haiku`: it may not know the newest ones. `-m` refuses other words before a request is made, so a
wrong name fails at once and says what to use.
**Alternatives Considered**: Reading the list from the Models API (a request at startup or at the
first `/model`, and new models need their betas checked by hand anyway); only names everywhere (a
model newer than the binary, or an older one on purpose, could not be used at all).
**Trade-offs**: A new model needs a new CodeOSX before its name points to it. The same name can mean
another model after an update.
**Testing**: `model_option_takes_a_name`, `model_option_refuses_other_names`,
`model_command_lists_the_four`
**Status**: Active

---

## 2026-12-21: A long command becomes a background job; no timeout

**Decision**: A `bash` command runs in the foreground for at most 60 seconds (`CODEOSX_BASH_WAIT`),
then goes on as a background job, and the call returns its output so far. `background` does the same
after one second. The `timeout` input is gone. The command always writes to a pipe; when it becomes
a job, a forked copy of CodeOSX (the copier) reads the pipe and writes a 0600 file in /tmp.
**Rationale**: Killing a build after two minutes loses it, and waiting for a server never ends. One
path for all commands: what fails within a second is a plain result with its exit code. With the
copier the file stays under 64 MB without a limit on what the command itself writes (`RLIMIT_FSIZE`
would also stop a large download). Jobs stop with CodeOSX, so nothing is left running by accident.
**Alternatives Considered**: Output to a file from the start (a flood would fill the disk within the
60 seconds); separate tools to list, read and stop jobs (`tail` and `kill` do that).
**The end of a job**: Between turns it starts one, with a note that says it is not from the
user, so the model need not wait or poll. (At first only at an empty prompt, because the typed line
vanished during a turn. Since 2026-12-22 the prompt stays.) The line editor asks every 0.3 seconds, and only while
jobs run. Those stopped with `SIGTERM` start none: they were ended on purpose.
**Trade-offs**: One more process for each job. With `-p` or without the line editor the model has
to wait for a job with `sleep`, and jobs still running at the end are stopped.
**Testing**: `bash_goes_on_in_the_background_after_the_wait`,
`background_job_goes_on_and_reports_its_end`, `background_jobs_stop_with_codeosx`,
`nohup_keeps_codeosx_running`, `pty_background_job_notes`, `pty_job_end_wakes_the_model`,
`pty_job_end_that_wakes_nobody`
**Status**: Active

---

## 2026-12-21: A sub agent is `codeosx -p` in a background job

**Decision**: There is no tool for sub agents. The model runs `codeosx -p 'TASK'` with `bash` and
`background`; a guideline in the system prompt says so. Commands get `CODEOSX_MODEL` and
`CODEOSX_EFFORT` as chosen in the session, CodeOSX's directory at the end of `PATH` if it was started
by a path, and `CODEOSX_SUB_AGENT=1`.
**Rationale**: Background jobs already give everything a sub agent needs: it runs beside the
conversation, its output is in a file, its end wakes the model, and it stops with CodeOSX. A process
of its own keeps its memory and its crashes apart.
**Alternatives Considered**: An `agent` tool (another schema in every request, and an agent loop that
runs beside the first in one process); a flag to print only the last reply (the answer is at the end
of the output, and `tail` reads it); a hard limit on sub agents of sub agents (they are not told
that it is possible, which is enough, and a person may have a reason to nest them).
**Trade-offs**: The model sees no progress unless it reads the file. Sub agents share the API key's
rate limit; each retries on its own.
**Testing**: `pty_sub_agent_in_the_background`, `system_prompt_describes_this_computer`
**Status**: Active

---

## 2026-12-21: `edit` takes a list of changes

**Decision**: `edit` has `filePath` and `edits`, a list of `oldString`, `newString` and `replaceAll`.
Every `oldString` is matched against the file as it was before the call. All changes are applied in
one write, or none, and the error names every change that failed.
**Rationale**: Several changes to a file take one call, one diff and one write, and never leave the
file half changed. Matching the original means the order does not matter and a swap works.
**Alternatives Considered**: One change per call, several calls in a reply (it still works, and is
what Claude Code does); applying the changes one after the other (a change can hit the text of an
earlier one).
**Trade-offs**: Models make more mistakes with nested lists, so the shapes they send by mistake are
accepted when their meaning is clear, and refused with a reason when a change would be lost.
**Testing**: `edit_makes_several_changes_at_once`, `edit_applies_all_changes_or_none`,
`edit_takes_the_shapes_models_send`, `fuzz_files`
**Status**: Active

---

## 2026-12-21: Large constant tables go in the data segment

**Decision**: On macOS the linker puts all constant tables, the packed strings among them, in
`__DATA` (`-rename_section`).
**Rationale**: An arm64 file grows in 16 KB pages. The code segment was within 700 bytes of the next
page, which is over the size limit, while 14 KB of the data segment's page was padding. Moving the
tables freed 7,208 bytes of code segment and left the file's size as it was. A review of all
sources the same day saved another 4.4 KB of code: duplicates merged, and compiler and linker
options that prefer small code (each probed, see the Makefile).
**Alternatives Considered**: Shared function prologues (LLVM's `-homogeneous-prolog-epilog`, 2.3 KB
on arm64): off by default in LLVM, so little tested. Moving 103 more messages to the packed strings
(4.9 KB of code segment, 3 KB of data): the compiler could no longer check their formats.
**Trade-offs**: The tables are in memory that could be written to; nothing does.
**Status**: Active

---

## 2026-12-21: The system prompt describes the computer

**Decision**: The system prompt names the Mac's model identifier, processor, memory and disk space,
read once at startup, next to the OS, the working directory and the date.
**Rationale**: The same program runs on a 2001 PowerPC Mac and on a current one; the model should
know which before it starts a large build or picks a tool. Read once, the values keep the prompt
the same for the whole session, which prompt caching needs, so the free space is that of the start.
**Alternatives Considered**: The computer's name (often its owner's name, and it would go to the
API with every request); the marketing name (needs a table or `system_profiler`, which is slow).
**Trade-offs**: About 1.7 KB of the binary for the longer prompt and these lines. `sysctl` by
number and `statfs`, because Mac OS X 10.0 has them; the processor's name comes from
`NXGetLocalArchInfo` on PowerPC. What cannot be read says "unknown" (always so on Linux, except
the disk).
**Testing**: `system_prompt_describes_this_computer`
**Status**: Active

---

## 2026-12-21: Tool calls are listed as they are written, and run after the reply

**Decision**: When a `tool_use` block of the stream ends, its header is shown at once as the live
line. If another block follows, it becomes a permanent `·` line. The calls run when
the message is complete, each printing its own header and result. The spinner shows only its
phrase: no "Preparing tool call", no seconds.
**Rationale**: Five calls took as long to appear as all five took to write. Running a call only
after `message_stop` stays, because `stop_reason` comes last: a refusal, `max_tokens` or a dropped
connection means that none of the calls may run.
**Alternatives Considered**: Running each call as soon as it is written (one line per call, but it
runs calls of replies that then fail); filling in the listed lines with results (the cursor would
have to go up).
**Trade-offs**: With two or more calls in a reply, each call's header is printed twice.
**Status**: Superseded by 2026-12-22 ("A tool call is shown once, when it runs")

---

## 2026-12-21: Tool output: generous limits, `/show` for the rest

**Decision**: Under each tool call, show a diff whole up to 60 lines, a new file's first 40, a
command's output up to 20 (first 5, last 15; 50 after a failure or for `!COMMAND`), as wide as
the window. Overwriting a file shows a diff, not the new file. `/show` prints the last call in
full. Diffs are line by line (Myers' greedy algorithm, written here; it looks 800 changes ahead
at a time, so a bigger diff is correct but may not be the shortest). Tables are wrapped inside their cells to the width of prose.
**Rationale**: Tools run without asking, so the diff is how you see what the model changed, and
append-only output cannot be expanded in place. The first limits (10 rows of diff, 5 lines of
output) hid too much. The end of a command's output is usually what matters, hence 15 of 20.
**Alternatives Considered**: Everything, always (a long build log buries the conversation); a
pager or an expandable block (needs redrawing); shelling out to `diff` (a process and two
temporary files per edit, and context lines that still have to be parsed).
**Trade-offs**: More scrollback per call. The old and new text of a file are kept until its diff
is drawn, and up to 512 KB of the last call for `/show`.
**Testing**: Seven end-to-end tests (`pty_edit_shows_...` to `pty_table_in_parts_...`), the
Markdown fuzz targets, and a sanitizer build.
**Status**: Active

---

## 2026-12-12: Scope and direction for 0.1

**Decision**: Five tools (`read_file`, `write_file`, `edit_file`, `bash`, `ask_user`; since
2026-12-21 `read`, `write`, `edit`, `bash`, `ask`); keep the
logo animation (later: the logo is printed once, without animation, so output stays
append-only) and syntax highlighting; claim Mac OS X 10.0 via build-from-source, with official
binaries for modern Macs only (universal arm64 + x86_64; since 2026-12-22 Apple silicon with the
newest macOS only); stay on BearSSL TLS 1.2 (superseded
2026-12-13: system TLS, else pqpipe); drop SQLite
without rewriting git history; no session persistence.
**Rationale**: Smallest tool surface that still covers reading, writing, editing, searching (via
bash) and asking. Persistence and extra tools cost size and complexity without changing what
the agent can do.
**Trade-offs**: No resume after exit. Search relies on the BSD/GNU tools present on the machine.
**Status**: Active

## 2026-12-12: Reliability architecture

**Decision**: Append-only verbatim transcript (cJSON), transactional turns, allowlist approval
(superseded: approval was removed and tools run without asking; see the CHANGELOG and
`docs/explanation/security.md`), atomic writes with read-before-write staleness checks, one select()-based wait primitive with
idle deadlines and Ctrl-C everywhere, strict HTTP parsing, offline mock-API tests.
**Rationale**: Every P0 bug found in review (dropped thinking blocks, corrupted history on
errors, alarm() killing the process, partial TLS reads corrupting chunked bodies, glob shell
injection, truncated approval prompts) traced back to the absence of one of these.
**Status**: Active

## 2026-12-12: Measure before optimising

**Decision**: Performance work starts with measurement spikes (bytes moved, allocations,
syscalls, latency, RSS, startup) per subsystem; only measured wins are applied.
**Status**: Active

## 2026-12-12: fork() for the bash tool, not vfork()

**Decision**: Spawn the shell with plain `fork()`.
**Rationale**: `scripts/bench_spawn.c` (spawn `/usr/bin/true` and wait, median of 200) on the
CI runners: macOS arm64 `fork` 1271 µs vs `vfork` 1236 µs with a 2 MB heap, equal at 32 MB,
and `vfork` slower at 256 MB; Linux `fork` +65-80 µs at any heap size. Our heap peaks near
2 MB. `vfork` is deprecated in current macOS SDKs (it broke the `-Werror` build) and its child
shares our memory, so a mistake there corrupts the parent. 35 µs does not pay for that.
**Status**: Active

## 2026-12-12: Save the API key in the Keychain, or a 0600 file

**Decision**: Key order is `ANTHROPIC_API_KEY` (never stored), then the saved key, then ask
once and save. macOS 10.6+ builds use the Keychain (SecItem API); others use
`~/.codeosx/api_key` with mode 0600, refused if others can read it.
**Rationale**: The Keychain encrypts with the user's login secret; that is real encryption.
Without a system keystore, encrypting the file with a key stored on the same disk only
obfuscates it, so the file relies on permissions, as SSH keys and most CLIs do. 10.2-10.5 have
an older Keychain API, but supporting it would mean a third code path.
**Status**: Superseded by 2026-12-13

## 2026-12-13: Save the API key only in the 0600 file, not the Keychain

**Decision**: Every build saves the key in `~/.codeosx/api_key` (mode 0600, refused if others
can read it) or the file `CODEOSX_KEY_FILE` names. The Keychain code and the Security and
CoreFoundation frameworks are gone. (Security and CoreFoundation were linked again later the
same day for the system TLS; see "HTTPS through the system's TLS" below. The key is still not
in the Keychain.)
**Rationale**: A Keychain item's access list names the binary's code signature. Every rebuild
or unsigned build has a new one, so macOS asked for the login password at every start. The file
is protected the way SSH keys are, and behaves the same on 10.0 and on current macOS.
**Status**: Active

## 2026-12-12: Compact long sessions at 500K input tokens, counted by the API

**Decision**: Use the API's threshold compaction (`compact_20260112`, trigger `input_tokens`
500000) on every request; the client never counts tokens. (Later: the threshold is
`CODEOSX_COMPACT_AT`, default 500000, 0 to turn it off, and only models that support
compaction get it.)
**Rationale**: The rule is "compact when Anthropic says we sent more than 500K input tokens".
Threshold compaction is exactly that, decided on Anthropic's own count, in the same request,
with one request field and no extra round trip; on-demand compaction would need a second
request, a summary swap and rules about where it may happen. The response's compaction block
is kept verbatim; later requests start at it and the older messages are freed between turns.
**Status**: Active

## 2026-12-13: HTTPS through the system's TLS, else pqpipe; no bundled TLS

**Decision**: Remove BearSSL, the embedded trust anchors and `CODEOSX_CA_FILE`. HTTPS uses
the operating system's TLS when it can reach the API, and otherwise the separate pqpipe
program, which the user installs. `CODEOSX_TLS=auto|system|pqpipe` (default `auto`): auto
tries the system's TLS and, after a TLS-level failure (protocol version, handshake, trust;
not DNS, connect or timeout) on the first connection, uses pqpipe for the rest of the
session. (As built: on any connection until one through the system's TLS has succeeded.) With no pqpipe, CodeOSX prints how to install it. System TLS is Network.framework
when the compiler has blocks and the target has it (macOS 10.14+, weak-linked), else
SecureTransport on our own socket (10.2+); arm64 builds (11.0+) leave SecureTransport out.
pqpipe runs per connection with a socketpair as stdin/stdout and `-v`; its handshake report on
stderr says when the connection is up and which group it used (`/status`).
**Rationale**: Measured on macOS 26 (Apple clang 17, against api.anthropic.com and against
`openssl s_server -tls1_3 -groups X25519MLKEM768` with a private CA):
- CFStream (CFStreamCreatePairWithSocketToHost + SSL settings), CFHTTPStream and
  SecureTransport all negotiate TLS 1.2 (ECDHE-ECDSA-AES128-GCM) and fail with -9836 against
  a TLS 1.3-only server: on macOS 26 all three are still SecureTransport. TLS 1.3 cannot be
  asked for (`SSLSetProtocolVersionMax(kTLSProtocol13)` returns -9830).
- Network.framework with default parameters negotiates TLS 1.3 (0x0304, suite 0x1302) and
  completes a handshake with the server that only accepts X25519MLKEM768; the server's trace
  shows X25519MLKEM768 offered and selected. This matches Apple's statement that macOS 26
  enables X25519MLKEM768 by default for URLSession and Network.framework.
- Trust for the private CA came from `SecTrustSetAnchorCertificates` in a verify block or after
  `kSSLSessionOptionBreakOnServerAuth`, in probes and a scratch test build only; no keychain
  or trust setting was touched. The shipped code always uses the system's trust evaluation.
- Size: the whole TLS stack cost about 40 KB of content; without it arm64 is 123,416 bytes
  (153,928 before) and x86_64 107,400. Content added over a pqpipe-only build: SecureTransport
  +2.3 KB, Network.framework +4.0 KB (arm64), both together +4.0 KB of x86_64 text.
- Streaming: reads return per TLS record as data arrives with every provider (same timing as
  the BearSSL build, line by line at 0.3 s intervals, measured against a local SSE server).
- Latency of a request to the API (401 with an invalid key): BearSSL 0.10-0.13 s, Network
  0.12 s, SecureTransport 0.10 s, pqpipe 0.09-0.10 s.
**Alternatives Considered**: Keep BearSSL (TLS 1.2 only, no PQ, 40 KB, and our own
certificate code to maintain); bundle pqpipe (the user does not want it bundled); CFStream
(same engine as SecureTransport plus its own DNS and run loop, for nothing); Network.framework
only (would leave 10.9-10.13 and GCC builds without system TLS).
**Trade-offs**: Macs before 10.9 (no TLS 1.2) and non-Apple systems need pqpipe installed. A
corporate TLS-inspecting proxy now works through the system's trust settings rather than
`CODEOSX_CA_FILE` (pqpipe takes `PQPIPE_CA_FILE`). SecureTransport is deprecated; if Apple
removes it, 10.13-target builds lose their fallback (Network.framework covers 10.14+).
Network.framework does not report the key-exchange group, so `/status` shows only the TLS
version for it.
**Testing**: Real API 401 through Network.framework, SecureTransport (`make NW=0`) and pqpipe;
local fallback tests (untrusted certificate, TLS 1.0-only server, TLS 1.3-only server for
SecureTransport) with and without pqpipe; offline e2e tests with a stand-in pqpipe.
**Status**: Active

## 2026-12-13: Documentation in docs/, checked against the code

**Decision**: User and maintainer documentation lives in `docs/`, split into tutorials, how-to
guides, reference and explanation (Diátaxis), as in pqpipe. The README is a short front page.
`make test` first runs `tests/docs.sh`, which compares the docs with the binary and the source:
usage text, `/help`, slash commands, environment variables with defaults and ranges, make
targets, every user-visible message, tool names, model ids, the API version, and relative links.
`Documentation/` keeps this log and the architecture review, linked from `docs/README.md`;
it was not moved because a source comment (`src/tools/shell.c`) refers to this file by path.
**Rationale**: The README had grown to cover everything and had drifted from the code (approval
prompts that no longer existed, old sizes, a vendored cJSON that had been replaced). A check
in `make test` catches that kind of drift in the commit that causes it.
**Trade-offs**: A change to any user-visible message also needs a docs change in the same
commit. The check needs Python 3, as the tests already do.
**Status**: Active

---

_Entries below are historical. Decisions about SQLite, session persistence, the 11-tool set and
the UI widget framework are superseded by the entries above._

## 2026-01-15: Project Initialization

**Decision**: Use phased implementation approach with 5 main phases over 12-14 weeks
**Rationale**:
- Breaks down complex C rewrite into manageable milestones
- Allows for early testing of critical components (BearSSL, SQLite)
- Provides clear deliverables for each phase
**Alternatives Considered**:
- Bottom-up approach (tools first, then agent system)
- Top-down approach (agent system first, stub tools)
**Trade-offs**: Phased approach requires more upfront planning but reduces integration risk
**Testing**: Each phase has defined deliverables and success criteria
**Status**: Superseded (2026-12-12: the phased plan is done; scope is set by "Scope and direction for 0.1")

---

## 2026-01-15: Documentation System

**Decision**: Three-tier documentation approach (DECISIONS.md, PROGRESS.md, todos.json)
(superseded; the current approach is "Documentation in docs/, checked against the code",
2026-12-13)
**Rationale**:
- DECISIONS.md captures "why" decisions
- PROGRESS.md tracks "what" was completed
- todos.json manages "what's next" dynamically
**Alternatives Considered**:
- Single DEVELOPMENT.md file
- GitHub Issues/Projects
**Trade-offs**: Multiple files require discipline to maintain, but provide better organization
**Testing**: Files created and templates established
**Status**: Superseded (2026-12-12: PROGRESS.md and todos.json are gone; ROADMAP.md, CHANGELOG.md and this file remain; 2026-12-13: see "Documentation in docs/, checked against the code")

---

## Decisions Log

<!-- New decisions will be added below in reverse chronological order -->

## 2026-01-15: GNU C89 Instead of Strict C89

**Decision**: Use `-std=gnu89` instead of `-std=c89` for compilation
**Note (2026-12-13)**: Still in force: every file is built with `-std=gnu89`. The reasons below
were about BearSSL, which has since been removed; the SQLite and BearSSL tests it mentions no
longer exist. The Makefile does not pass `-pedantic`.
**Rationale**:
- BearSSL 0.6 uses `static inline` functions extensively in headers
- The `inline` keyword is not available in strict C89 (ANSI C89)
- GNU C89 includes the `inline` extension while maintaining C89 compatibility
- GCC on Mac OS X 10.0+ supports GNU C89 extensions
- This is a minimal deviation from strict C89 with practical benefits
**Alternatives Considered**:
- Use older BearSSL version (0.5 or earlier) - may have TLS compatibility issues
- Define macro to remove `inline` keywords - complex and error-prone
- Use C99 mode - breaks compatibility with very old compilers
- Use OpenSSL instead of BearSSL - too large (~2MB vs 504KB)
**Trade-offs**:
- Gain: Can use BearSSL 0.6 with modern TLS 1.2 support
- Gain: Clean compilation without modifying BearSSL source
- Sacrifice: Slightly less strict C89 compliance (but still very compatible)
- Sacrifice: May need to verify on very old GCC 2.95 (Mac OS X 10.0-10.3)
**Testing**:
- Compiled successfully with `gcc -std=gnu89 -pedantic -Wall -Wextra`
- BearSSL test passed (test_bearssl.c)
- SQLite test passed (test_sqlite.c)
- Full build successful with 34KB binary
**Status**: Active

## 2026-01-15: BearSSL 0.6 for TLS Support

**Decision**: Use BearSSL 0.6 as the TLS/SSL library
**Rationale**:
- Small footprint: 504KB compiled library vs 2MB+ for OpenSSL
- Modern TLS 1.2 support
- Clean C implementation with no external dependencies
- Well-maintained and security-focused
**Alternatives Considered**:
- OpenSSL: Too large, overkill for our needs
- mbedTLS: Larger than BearSSL, more complex
- No TLS: Not viable for Claude API (requires HTTPS)
**Trade-offs**:
- Gain: Excellent size/functionality ratio (504KB)
- Gain: Active maintenance and security updates
- Sacrifice: Requires GNU C89 for inline keyword support
- Sacrifice: May need patching for very old GCC 2.95
**Testing**:
- Successfully compiled on macOS 14+ with Clang
- Initialized SSL client context (test_bearssl.c passed)
- Library created: build/libbearssl.a (504KB)
**Status**: Superseded by 2026-12-13 (system TLS, else pqpipe)

## 2026-01-15: SQLite 3.46.1 for Session Storage

**Decision**: Use SQLite 3.46.1 amalgamation for session persistence
**Rationale**:
- Single-file amalgamation (sqlite3.c) simplifies integration
- Latest version includes performance improvements and bug fixes
- Compiles cleanly with GNU C89
- Well-tested and stable
**Alternatives Considered**:
- Older SQLite 3.6.x for better old OS compatibility - outdated, missing features
- Custom flat-file storage - reinventing the wheel, error-prone
- No persistence - poor user experience
**Trade-offs**:
- Gain: Robust, proven database engine
- Gain: SQL interface for complex queries
- Sacrifice: 1.4MB library size (but still under budget)
- Sacrifice: May have compatibility issues on very old OS versions
**Testing**:
- Successfully compiled with -std=gnu89
- In-memory database test passed (test_sqlite.c)
- Library created: build/libsqlite3.a (1.4MB)
**Status**: Superseded (2026-12-12: SQLite and session persistence were dropped; see "Scope and direction for 0.1")

---

## 2026-01-15: Binary Size Trade-off

**Decision**: Accept 1.2MB binary size with static SQLite linking
**Rationale**:
- Original 200KB budget was ambitious for a full-featured Claude CLI
- Static linking of dependencies (BearSSL 504KB + SQLite 1.4MB) is necessary for portability
- Core application code (~2,600 LOC) is reasonably small
- Modern Macs have abundant storage, vintage Macs can spare a few MB
- Trade convenience (single binary, no dependencies) for size
**Alternatives Considered**:
- Dynamic linking to system SQLite - not available on all target OS versions
- Remove session persistence - poor user experience
- Use custom flat-file storage - increases code complexity, error-prone
- Compress binary with UPX - adds complexity, may break on some OS versions
**Trade-offs**:
- Gain: Full persistence with robust SQL database
- Gain: Single self-contained binary
- Gain: Works on all target platforms (Mac OS X 10.0+)
- Sacrifice: Binary size increased from 188KB to 1.2MB
- Sacrifice: Longer download time on slow connections
**Testing**:
- Binary compiles and links successfully
- Session database initialization works
- Sessions created and messages saved successfully
**Status**: Superseded (2026-12-12: without SQLite the binary is about 160 KB; 2026-12-13:
without BearSSL, 123,544 bytes on arm64, and every single-architecture build must stay under
a limit checked by `make size`: 128 KiB, since 2026-12-22 128 KB)
**Impact**: Low - Storage is not a constraint on target systems
