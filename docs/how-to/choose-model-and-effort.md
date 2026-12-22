# Choose the model and the effort

## The model

There are four, by name. Each name means the newest model of that
family, which is built into CodeOSX:

| Name | Model | Good for |
|---|---|---|
| `fable` | `claude-fable-5-2` | The hardest work; the most capable and the most expensive |
| `opus` | `claude-opus-5-6` | Most work (the default) |
| `sonnet` | `claude-sonnet-5-6` | Faster and cheaper, for well-described tasks |
| `haiku` | `claude-haiku-5-5` | The fastest and cheapest, for small tasks |

For one run, with or without `-p`:

```
$ codeosx -m haiku -p "What does main.c do?"
```

For every session:

```
$ export CODEOSX_MODEL=sonnet
```

Or pick one at the start of a chat:

```
> /model

             Input   Output
  1. fable   $8.00   $40.00
  2. opus    $4.00   $20.00  (current)
  3. sonnet  $2.00   $10.00
  4. haiku   $0.10    $0.50

Dollars per million tokens. fable is the most capable, haiku the fastest.
haiku costs 5 times as much once a chat is over 100,000 tokens.

Number or name (Enter keeps opus): 3
Model: sonnet (claude-sonnet-5-6)
```

`/model 3` and `/model sonnet` do the same in one step.

`/model` and `CODEOSX_MODEL` also take the full id of any other model
(`/model claude-opus-4-8`); the first request tells whether the API
knows it. `-m` takes the four names only.

The model can only change before the first message of a chat, because
the conversation so far belongs to the model that wrote it. To change
it later, `/clear` (which starts a new chat), then `/model`.

`/cost` shows what the session has cost so far, for all the models used
in it ([how it is counted](../reference/interactive.md#cost)).

The models CodeOSX knows, and which features each gets, are listed in
[What CodeOSX sends to the API](../reference/messages-api.md#models).

## The effort

Effort sets how much the model thinks and works before it answers:
`low`, `medium`, `high` (the default), `xhigh` or `max`. Higher is
slower and uses more tokens.

```
$ export CODEOSX_EFFORT=medium
```

Or at any time in a session:

```
> /effort xhigh

Effort: xhigh
The next message re-reads the chat without the cache, so it costs more.
```

The note appears when you change the effort in the middle of a chat:
the setting is part of what the API caches, so the next request pays
for the whole conversation again. `/effort` alone shows a numbered list.

`default` (`CODEOSX_EFFORT=default` or `/effort default`) sends no
effort at all and leaves the choice to the API. Older models that take
no effort setting never get one; `/status` shows `(not sent: this model
has none)`.

## Related settings

| Setting | Default | Effect |
|---|---|---|
| `CODEOSX_MAX_TOKENS` | 64000 | The longest single reply. Raise it if you see `[response cut off: max_tokens ...]`. |
| `CODEOSX_FALLBACKS` | 1 | When the model declines a request, a supported model may hand it to another model; CodeOSX prints `[answered by MODEL (server-side fallback)]`. `0` always uses the model you chose and reports the refusal instead. |
| `CODEOSX_COMPACT_AT` | 500000 | Input tokens at which the API summarises older turns of a long session. |

All settings: [Environment variables](../reference/environment.md).
