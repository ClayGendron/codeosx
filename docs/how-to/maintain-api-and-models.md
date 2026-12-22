# Update the API version and the models

CodeOSX talks to the Messages API with a fixed `anthropic-version`
header and knows a fixed list of models and their prices. All of these
live in the source. What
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

1. **Which features it gets, and its prices.** Add the model's id
   without `claude-` to `MODEL_FLAGS` in `src/agent.c`. The digit
   before each id is a sum of flags:

   | Flag | Meaning |
   |---|---|
   | 1 | Server-side fallback after a refusal (beta `server-side-fallback-2026-07-01`). Turned off by `CODEOSX_FALLBACKS=0`. |
   | 2 | Context compaction (beta `compact-2026-01-12`), at `CODEOSX_COMPACT_AT` input tokens. |
   | 4 | Takes no `effort` setting. Matched as a prefix: `43` covers every `claude-3...` model. |

   So `"3opus-5-6 400 20\0"` gets fallback and compaction. A model that
   is not listed gets neither, and gets `effort`. The numbers after the
   id are [its prices](#update-the-prices).

2. **Its name.** Put its id in `config_models` in `src/config.c`, in
   place of the older model of the same family. The name comes from the
   id (`opus` from `claude-opus-5-6`), and `/model`, `-m` and
   `CODEOSX_MODEL` all read this list. It holds one model of each
   family, the newest. The older one still works by its full id, so
   leave it in `MODEL_FLAGS`.

3. **The default** is a name, `DEFAULT_MODEL` in `src/config.h`, so it
   moves to the new model by itself.

4. **The system prompt** (`PROMPT` and `ABOUT` in `src/strings.txt`) is
   the same for every model. `ABOUT` names the four, in order from most
   capable to fastest.

Then build, test, and update
[docs/reference/messages-api.md](../reference/messages-api.md#models)
(every `MODEL_FLAGS` id must appear there) and
[docs/reference/interactive.md](../reference/interactive.md) (the
`/model` list). `make test` checks both, prices included.

## Update the prices

`/cost`, `/status` and `/model` use list prices built into CodeOSX.
Nothing tells the program when they change, so compare them with
<https://platform.claude.com/docs/en/about-claude/pricing#model-pricing>
at every release and whenever a model is announced (last checked on 22
December 2026).

They are the numbers after each id in `MODEL_FLAGS`, in cents per
million tokens: input, then cache reads ("Cache hits and refreshes" on
that page). A third number, if there is one, multiplies every price when
the prompt is over 100,000 tokens: `haiku-5-5 10 1 5` is $0.10 and $0.01,
and 5 times that above.

`agent_prices` works out the other two prices from the input price: 5
times as much for output, and 1.25 times for a write to the 5-minute
cache. That is right for every model listed today. Check it for a new
one, and change the function if it is not so. It would also have to
change if the request asked for the 1-hour cache (`"ttl": "1h"`), where
writes cost twice the input price.

List the models that a [fallback](https://platform.claude.com/docs/en/build-with-claude/refusals-and-fallback/reference/fallback-models)
can answer with, too. An id without prices is fine: `/cost` then says that
its price is not known. Never put in a guess.

The hint below the `/model` list (`MODEL_HINT` in `src/strings.txt`) names
haiku's higher price in words. The tests `cost_uses_each_models_prices`
and `pty_screens_of_commands` hold the prices of the four models.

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
