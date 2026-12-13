# Choose the model and the effort

## The model

The default is `claude-opus-5-5`. To use another one for every session:

```
$ export CODEOSX_MODEL=claude-sonnet-5-5
```

Or pick one at the start of a chat:

```
> /model
  1. claude-opus-5-5  (current)
  2. claude-fable-5-2
  3. claude-mythos-5-2
  4. claude-sonnet-5-5
  5. claude-haiku-5-5

Model number or name (Enter keeps claude-opus-5-5): 4
Model: claude-sonnet-5-5
```

`/model 4` and `/model claude-sonnet-5-5` do the same in one step. A
name that is not in the list is accepted (`/model claude-opus-4-8`);
the first request tells whether the API knows it.

The model can only change before the first message of a chat, because
the conversation so far belongs to the model that wrote it. To change
it later, `/clear` (which starts a new chat), then `/model`.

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
