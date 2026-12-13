# HTTPS without a bundled TLS library

CodeOSX contains no TLS code. It uses the Mac's own TLS when that can
reach the API, and otherwise runs pqpipe, a separate program. This page
explains why. The exact behaviour is in
[HTTPS providers](../reference/https.md).

## The problem

api.anthropic.com accepts TLS 1.2 and 1.3 only. Macs have had TLS 1.2
in the system only since Mac OS X 10.9 (2013). On 10.0 to 10.8 the
system's TLS cannot reach the API at all, and on any Mac the system's
root certificates may be too old to trust the API's certificate
authority.

So CodeOSX cannot rely on the system alone. Until December 2026 it
bundled BearSSL, a small TLS 1.2 library, with its own root
certificates. That worked everywhere, but:

- It cost about 40 KB, a third of the binary.
- It was TLS 1.2 only, with no post-quantum key exchange.
- CodeOSX carried certificate-checking code and root certificates,
  which a coding agent should not have to maintain.

## The choice

Use the best TLS each Mac already has, and move the rest out of the
program:

- **macOS 10.14 and later:** Network.framework, TLS 1.3, maintained by
  Apple, with the user's trust settings (so a company's root CA in the
  keychain works without extra setup). On macOS 26 it also does post-quantum key
  exchange.
- **Mac OS X 10.9 to 10.13, and GCC builds:** SecureTransport, TLS 1.2.
- **Everything else:** pqpipe, a separate program that does TLS 1.3
  with X25519MLKEM768 on any Mac from 10.0 and on other Unix systems.
  The user installs it once.

pqpipe is a separate project and a separate program rather than a
library inside CodeOSX. It has its own tests, fuzzing, trust anchors
and release cycle, and it can be used by other programs. CodeOSX's side
of the interface is small: start pqpipe with `-v HOST:PORT`, write the
request to its standard input, read the reply from its standard output,
and read its status lines from standard error. pqpipe documents that
contract in its
[CodeOSX interface](https://github.com/ClayGendron/pqpipe/blob/main/docs/reference/codeosx-interface.md).

## Why `auto` switches only on TLS failures

In the default `auto` mode, CodeOSX tries the Mac's TLS first and moves
to pqpipe only when the failure is in TLS itself: protocol version,
handshake, or trust. It does not switch on DNS failures, refused
connections or timeouts, because pqpipe would meet the same network
and fail the same way; switching would only hide the real message.

Once a system connection has worked in a session, CodeOSX never
switches: a later TLS failure then means something changed on the
network (a captive portal, a proxy), and the user should see it. Once
it has switched, it stays with pqpipe for the rest of the session, so
each request does not try the failing path first.

## What this costs

- Macs before 10.9 and non-Apple systems need pqpipe installed before
  CodeOSX can do anything. The install guide covers getting the source
  onto a Mac that cannot reach GitHub.
- A connection through pqpipe starts a process. Measured against the
  API, a request through pqpipe took the same time as through the
  system's TLS (about 0.1 s for a short error reply), and connections
  are reused for 30 seconds.
- SecureTransport is deprecated by Apple. If it is removed, builds for
  10.13 lose it; Network.framework covers 10.14 and later.
- Network.framework does not tell the program which key exchange it
  used, so `/status` cannot show it.

The decision and its measurements are recorded in the
[decision log](../../Documentation/DECISIONS.md) (2026-12-13, "HTTPS
through the system's TLS, else pqpipe; no bundled TLS").
