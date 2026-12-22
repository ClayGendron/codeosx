# What CodeOSX sends to the API

CodeOSX talks to one endpoint, `POST /v1/messages`, over HTTP/1.1
(`src/api.c`, `src/agent.c`, `src/http.c`).

## Headers

```
POST /v1/messages HTTP/1.1
Host: api.anthropic.com
Content-Length: N
Content-Type: application/json
anthropic-version: 2026-10-21
User-Agent: codeosx/0.1.0-dev
anthropic-beta: BETAS              (only when a beta is used, see below)
x-api-key: KEY
```

The version, `API_VERSION`, is defined in `src/api.h`.

## Request body

Built once per session (and again after `/model` or `/effort`), then
sent with the conversation in the middle:

| Field | Value |
|---|---|
| `model` | `CODEOSX_MODEL` or `/model` |
| `max_tokens` | `CODEOSX_MAX_TOKENS` |
| `output_config.effort` | `CODEOSX_EFFORT` or `/effort`; left out for `default` and for models that take no effort |
| `system` | The system prompt (`PROMPT` in `src/strings.txt`), with the operating system, the computer's model identifier, processor, memory and disk space, the working directory and the date filled in at startup. Then, except for a [sub agent](tools.md#sub-agents), how CodeOSX works (`ABOUT`): what you see of its work, the commands and keys you can use, that nothing is saved, where the settings are, and how to start a sub agent. `codeosx --system-prompt` prints it |
| `tools` | The five tools, each with `eager_input_streaming: true` when streaming |
| `messages` | The conversation, every message exactly as the API returned it or as CodeOSX first wrote it |
| `cache_control` | `{"type": "ephemeral"}`: prompt caching of everything up to the last message |
| `stream` | `true`, unless `CODEOSX_STREAM=0` |
| `fallbacks` | `"default"`, for models that support server-side fallback, unless `CODEOSX_FALLBACKS=0` |
| `context_management` | `{"edits": [{"type": "compact_20260112", "trigger": {"type": "input_tokens", "value": N}}]}` for models that support compaction, unless `CODEOSX_COMPACT_AT=0` |

CodeOSX sends no `temperature`, `top_p`, `top_k`, `thinking`,
`tool_choice` or assistant prefill.

Beta headers: `server-side-fallback-2026-07-01` with `fallbacks`,
`compact-2026-01-12` with `context_management`, joined by a comma when
both are sent.

## Models

CodeOSX knows these model ids (`MODEL_FLAGS` in `src/agent.c`). Any
other id is sent as given, with effort and without the betas.

| Model id | Effort | Server-side fallback | Compaction | Input | Cache reads |
|---|---|---|---|---|---|
| `claude-opus-5-6` | yes | yes | yes | $4.00 | $0.20 |
| `claude-sonnet-5-6` | yes | yes | yes | $2.00 | $0.10 |
| `claude-opus-5-5` | yes | yes | yes | $4.00 | $0.20 |
| `claude-fable-5-2` | yes | yes | yes | $8.00 | $0.20 |
| `claude-mythos-5-2` | yes | yes | yes | $8.00 | $0.20 |
| `claude-fable-5-1` | yes | yes | yes | $10.00 | $0.25 |
| `claude-mythos-5-1` | yes | yes | yes | $10.00 | $0.25 |
| `claude-opus-5` | yes | yes | yes | $5.00 | $0.50 |
| `claude-sonnet-5-5` | yes | yes | yes | $2.00 | $0.10 |
| `claude-fable-5` | yes | no | yes | $10.00 | $1.00 |
| `claude-mythos-5` | yes | no | yes | $10.00 | $1.00 |
| `claude-sonnet-5` | yes | no | yes | $2.00 | $0.20 |
| `claude-haiku-5-5` | yes | no | yes | $0.10 | $0.01 |
| `claude-opus-4-8` | yes | no | yes | $5.00 | $0.50 |
| `claude-opus-4-7` | yes | no | yes | $5.00 | $0.50 |
| `claude-opus-4-6` | yes | no | yes | $5.00 | $0.50 |
| `claude-sonnet-4-6` | yes | no | yes | $3.00 | $0.30 |
| `claude-haiku-4-5` and ids starting with it | no | no | no | $1.00 | $0.10 |
| `claude-sonnet-4-5` and ids starting with it | no | no | no | not known | not known |
| `claude-opus-4-1` and ids starting with it | no | no | no | not known | not known |
| `claude-opus-4-0` and ids starting with it | no | no | no | not known | not known |
| `claude-sonnet-4-0` and ids starting with it | no | no | no | not known | not known |
| `claude-opus-4-2` and ids starting with it | no | no | no | not known | not known |
| `claude-sonnet-4-2` and ids starting with it | no | no | no | not known | not known |
| ids starting with `claude-3` | no | no | no | not known | not known |

The last two columns are the list prices CodeOSX knows, in US dollars per
million tokens, for [`/cost`](interactive.md#cost). For all of these
models, output costs 5 times as much as input, and a write to the
5-minute prompt cache (the one `cache_control` asks for) 1.25 times as much. For
`claude-haiku-5-5`, every price is 5 times as high when a request's prompt,
cache reads and writes included, is over 100,000 tokens.

The newest of each family has a name, for `/model`, `-m` and
`CODEOSX_MODEL` (`config_models` in `src/config.c`): `fable` is
`claude-fable-5-2`, `opus` is `claude-opus-5-6`, `sonnet` is
`claude-sonnet-5-6` and `haiku` is `claude-haiku-5-5`. The request
always holds the full id.

## Responses

- Streamed replies are read as server-sent events and rebuilt into the
  same message a non-streamed reply would give (`src/msgstream.c`).
  Text is shown as it arrives. Thinking blocks and their signatures are
  kept unchanged. Unknown event types are ignored; `ping` events keep
  the idle timer alive.
- Stop reasons: `end_turn` and `stop_sequence` end the turn.
  `tool_use` runs the tools and sends the results, all in one user
  message, with what you [sent
  meanwhile](interactive.md#sending-while-the-model-works) as a text block
  after them. `pause_turn` sends the conversation back as it is.
  `max_tokens` with tool calls runs none of them and asks the model to
  retry in smaller steps, and the third such reply in a row stops the
  turn with an error; without tool calls it prints a note.
  `refusal` runs no tools, does not add the reply to the conversation
  (the turn is handled as for any failure: forgotten if no tool ran
  yet, else cut back to the last tool results), and reports
  `The model declined to continue with this request (safety category:
  CATEGORY).`
- A reply holding a `compaction` block becomes the start of every later
  request; older messages are freed.
- A reply that you [stop](interactive.md#stopping-the-model) is kept as far
  as it can be sent back: text, finished thinking before it, and finished
  tool calls, each with a result that says it was canceled. An unfinished
  tool call, thinking block or summary is dropped, and so is thinking that
  nothing follows. A user text `[The human stopped you here]` comes next.
- When you stop a compaction, `trigger` goes up by 100,000 tokens, to at
  most 900,000, until a compaction finishes or `/clear`. (Not with
  `CODEOSX_STREAM=0`: a reply that comes in one piece does not show that it
  is being written.)
- A reply without any content is not kept: the API refuses an empty message.
- A turn has no limit on tool calls: requests go on until a reply has none.
- Usage is added up for `/cost` as each reply ends, at the prices of the
  model that ran. `usage.iterations`, when the reply has it, lists every
  pass with its own counts: the compaction, and a declined attempt before
  the fallback that answered. A pass without any output is left out,
  because an attempt declined before any output is as a rule not billed.

## Retries

A request is retried, up to `CODEOSX_MAX_RETRIES` times, when nothing
of the reply has been shown yet and:

- the status is 408, 409, 429 (only with a `retry-after` header), or
  500 and above (529 included); or the server sent
  `x-should-retry: true`. `x-should-retry: false` stops retries for any
  status;
- the connection failed or broke, except for certificate and TLS
  handshake failures and a missing pqpipe;
- a streamed reply ended early or reported `overloaded_error`,
  `api_error`, `timeout_error` or `rate_limit_error`.

The wait doubles from 1 second, up to 30 seconds, with 25% jitter
either way; a longer `retry-after` is honoured up to 60 seconds.
Esc stops the wait. Once text has been shown, a failure is reported
instead, with `(response cut off after partial output; nothing was
run)`: tools never run from an incomplete reply.

A connection reused after being idle that fails before any reply byte
is retried once at once on a new connection, without counting as a
retry.
