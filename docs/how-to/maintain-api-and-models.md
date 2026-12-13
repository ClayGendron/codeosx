# Update the API version and the models

CodeOSX talks to the Messages API with a fixed `anthropic-version`
header and knows a fixed list of models. Both live in the source. What
each one controls is in
[What CodeOSX sends to the API](../reference/messages-api.md).

## Change the API version

The version is `API_VERSION` in `src/api.h`:

```c
#define API_VERSION "2026-10-21"
```

Before changing it, read the API's release notes for that version and
check every field CodeOSX sends and reads (`src/agent.c` builds the
request; `src/msgstream.c` and `src/agent.c` read the reply). Then:

```
$ make && make test
```

Update the header line in
[docs/reference/messages-api.md](../reference/messages-api.md); the
docs check compares it with `src/api.h`.

## Add a model

1. **Which features it gets.** Add the model's id without `claude-` to
   `MODEL_FLAGS` in `src/agent.c`. The digit before each name is a sum
   of flags:

   | Flag | Meaning |
   |---|---|
   | 1 | Server-side fallback after a refusal (beta `server-side-fallback-2026-07-01`). Turned off by `CODEOSX_FALLBACKS=0`. |
   | 2 | Context compaction (beta `compact-2026-01-12`), at `CODEOSX_COMPACT_AT` input tokens. |
   | 4 | Takes no `effort` setting. Matched as a prefix: `43` covers every `claude-3...` model. |

   So `"3opus-5-5\0"` gets fallback and compaction. A model that is not
   listed gets neither, and gets `effort`.

2. **The `/model` list.** To offer it in `/model`, add it to `MODELS`
   in `src/repl.c`. The list shows five models; keep it short.

3. **The default.** `DEFAULT_MODEL` in `src/config.h`. The docs check
   then asks for the new default in
   [docs/reference/environment.md](../reference/environment.md).

4. **The system prompt** (`PROMPT` in `src/strings.txt`) is the same
   for every model.

Then build, test, and update
[docs/reference/messages-api.md](../reference/messages-api.md#models)
(every `MODEL_FLAGS` id must appear there) and
[docs/reference/interactive.md](../reference/interactive.md) (the
`/model` list). `make test` checks both.

## Add a beta

Betas are sent in one `anthropic-beta` header, built in
`src/agent.c` (`FALLBACK_BETA`, `COMPACT_BETA`). Add a define, add it to
the header for the models that need it, and list it in
[docs/reference/messages-api.md](../reference/messages-api.md). Keep
betas tied to model flags so models without the feature never get them:
the API rejects betas a model does not support.

## Test against the real API

The tests use a mock server. A quick real check, with no valid key, is
that the API answers with `401 authentication_error` rather than a
`400` about the request:

```
$ ANTHROPIC_API_KEY=sk-invalid-0000000000 CODEOSX_KEY_FILE=/nonexistent ./build/codeosx -p hi
Error: API error 401 authentication_error: invalid x-api-key (request-id req_...)
```

A `401` says only that the request reached the API; checking that a
field is accepted needs a real key.
