# Get post-quantum key exchange

Post-quantum key exchange (X25519MLKEM768) protects what you send to
the API, and the replies, against someone who records the traffic now
and decrypts it later with a quantum computer. Why that matters is in
[Post-quantum TLS, December 2026](../explanation/post-quantum.md).

## On macOS 26 and later

Nothing to do. Network.framework offers X25519MLKEM768 by default on
macOS 26, and api.anthropic.com picks it. `/status` shows only
`system, TLS 1.3 (Network.framework)`, because Network.framework does
not tell CodeOSX which group it used. To see the group, use pqpipe
(below).

## On any other Mac

Install pqpipe (see [Set up HTTPS](set-up-https.md#install-pqpipe)),
then make CodeOSX use it for every connection:

```
$ export CODEOSX_TLS=pqpipe
$ codeosx
```

Send a message, then check:

```
> /status
  ...
  TLS       pqpipe, TLS 1.3, X25519MLKEM768 (/usr/local/bin/pqpipe)
```

`X25519MLKEM768` is the post-quantum hybrid. If the line shows
`secp384r1` instead, the server asked for a classical key exchange.

Put the `export` line in your shell's startup file (`~/.profile`,
`~/.bash_profile` or `~/.zshrc`) to keep it.

## What this does not cover

- Certificates and signatures are still classical (ECDSA) with every
  provider. Post-quantum key exchange protects against recording now
  and decrypting later; it does not stop an attacker who can break
  ECDSA at the time of the connection.
- With the default `CODEOSX_TLS=auto`, CodeOSX uses pqpipe only when
  the Mac's TLS fails. On macOS 10.14 to 15 that TLS works, without
  post-quantum key exchange, so set `CODEOSX_TLS=pqpipe` as above.
