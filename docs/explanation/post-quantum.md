# Post-quantum TLS, December 2026

What you send to a coding agent is your source code, and often more:
keys in configuration files, customer data in test fixtures, the
output of every command it runs. All of it crosses the network to the
API and back. This page explains what post-quantum key exchange
protects, where CodeOSX gets it, and what changed in December 2026.

## What it protects against

TLS key exchange today is mostly elliptic-curve Diffie-Hellman
(X25519, P-256). A large enough quantum computer could break it. Nobody
is known to have one, but traffic recorded now can be kept and
decrypted later, once one exists ("harvest now, decrypt later"). Source
code and secrets often stay valuable for years.

A hybrid key exchange such as X25519MLKEM768 combines X25519 with
ML-KEM-768, a lattice-based scheme designed to resist quantum
computers. The connection is safe as long as either part holds.

It does not protect against an attacker who can break the server's
certificate signature (ECDSA) at the time of the connection; that
needs post-quantum certificates, which public TLS does not use yet.

## Where CodeOSX gets it

| Provider | Key exchange with api.anthropic.com |
|---|---|
| Network.framework on macOS 26 and later | X25519MLKEM768 (Apple enables it by default). |
| Network.framework on macOS 10.14 to 15 | Classical. |
| SecureTransport (TLS 1.2) | Classical. |
| pqpipe | X25519MLKEM768; P-384 only if a server asks for it. |

So a current Mac gets it without doing anything, and every other Mac
gets it with `CODEOSX_TLS=pqpipe` (see
[Get post-quantum key exchange](../how-to/get-post-quantum.md)).
`/status` names the group only for pqpipe, because Network.framework
does not report it.

## December 2026

In early December 2026 the NSA published an advisory urging
organisations to move to post-quantum cryptography now, Chrome
announced that it will stop trusting public CA keys using ECDSA P-256
from March 2027, and Mozilla said Firefox will prefer X25519MLKEM768
and fall back to P-384 rather than X25519 or P-256.

pqpipe's page [The December 2026 changes](https://github.com/ClayGendron/pqpipe/blob/main/docs/explanation/december-2026.md)
sets out what each source says, with links, and how pqpipe lines up.
It is not repeated here. For CodeOSX the consequences are:

- **Key exchange.** Both providers that do post-quantum key exchange
  use X25519MLKEM768, the group the announcements recommend.
- **Certificates.** CodeOSX does not check certificates itself; the
  Mac's TLS or pqpipe does. Chrome's P-256 rule concerns browsers and
  the Chrome Root Store. api.anthropic.com's chain currently includes a
  P-256 intermediate (pqpipe's page records this as of 13 December
  2026), and both providers accept it.
- **Old Macs.** A Mac on Mac OS X 10.4 with pqpipe has the same key
  exchange as macOS 26. That is a direct result of keeping TLS out of
  CodeOSX: pqpipe can follow these changes without a CodeOSX release.
