# HTTPS providers

CodeOSX has no TLS code. It reaches `api.anthropic.com:443` through one
of two providers (`src/net.c`). Why it works this way is in
[Why CodeOSX has no TLS of its own](../explanation/https.md).

## Providers

| Provider | Where it exists | TLS | Key exchange |
|---|---|---|---|
| Network.framework | macOS 10.14 and later, in builds made with a compiler that has blocks (clang) and an SDK that has Network.framework (10.14 or later). Weak-linked: a binary built for 10.13 still starts there and uses SecureTransport. | TLS 1.3 (1.2 if the server wants) | X25519MLKEM768 by default on macOS 26 and later (Apple's setting; CodeOSX cannot see the group). |
| SecureTransport | Mac OS X 10.2 and later. Used in GCC builds, in `make NW=0` builds, and by x86_64 builds on 10.13. Left out of builds whose deployment target is 10.14 or later (all arm64 builds). | TLS 1.2 from Mac OS X 10.9; before that no TLS 1.2, which the API needs. | Classical (ECDHE). |
| pqpipe | Wherever pqpipe is installed. It is written for Mac OS X 10.0 and later and other POSIX systems. A separate program, not part of CodeOSX. | TLS 1.3 only | X25519MLKEM768; secp384r1 only if the server asks. |

"System" below means Network.framework or SecureTransport, whichever
the build and the running system have. Builds for other systems than
macOS, and `make SYSTLS=0` builds, have no system provider.

api.anthropic.com refuses TLS 1.0 and 1.1. With TLS 1.3 it picks
X25519MLKEM768 when the client offers it. Certificates and signatures
are classical (ECDSA) with every provider.

## Choosing: `CODEOSX_TLS`

| Value | Behaviour |
|---|---|
| `auto` (default) | Use the system provider. If a connection with it fails in TLS itself (protocol version, handshake, untrusted certificate, the server hanging up during the handshake) before any system connection has worked in this session, switch to pqpipe for the rest of the session. DNS, connection and timeout errors do not switch. A build without a system provider uses pqpipe. |
| `system` | The system provider only. A build without one exits at startup: `CODEOSX_TLS=system, but this build has no system TLS (set CODEOSX_TLS=pqpipe or auto).` |
| `pqpipe` | pqpipe for every connection. If it cannot be found, CodeOSX exits at startup with install instructions. |

Certificates are always checked. The system providers use the Mac's
trust settings (keychains and the system roots). pqpipe uses its own
roots plus any it is given (`PQPIPE_CA_FILE`). A certificate that fails
is an error; there is no option to skip the check.

## Finding pqpipe

The first of these that is an executable regular file:

1. `CODEOSX_PQPIPE`, which must be an absolute path. If it is set and
   not usable, CodeOSX stops with
   `CODEOSX_PQPIPE=PATH is not an executable file (give its full path).`
   and does not search further.
2. `pqpipe` in each absolute directory of `PATH`, in order.
3. `/usr/local/bin/pqpipe`.
4. `/opt/homebrew/bin/pqpipe`.

The path found is used for the rest of the session.

## How CodeOSX runs pqpipe

For each new connection (connections are kept alive and reused for up
to 30 seconds of idle time):

```
pqpipe -v api.anthropic.com:443
```

- Run by its full path with `execv`, never through a shell. The host
  comes from `CODEOSX_API_HOST`; one that starts with `-` is refused.
- Standard input and output are one end of a `socketpair`; standard
  error is a pipe CodeOSX reads. File descriptors 3 to 255 are closed.
  pqpipe runs in its own process group, so Ctrl-C in the terminal goes
  to CodeOSX only. It inherits CodeOSX's environment, so
  `PQPIPE_CA_FILE` and other pqpipe settings apply.
- The connection is up when pqpipe writes a complete line on standard
  error that starts with `pqpipe: TLS 1.`, for example
  `pqpipe: TLS 1.3, TLS_CHACHA20_POLY1305_SHA256, group X25519MLKEM768 (0x11ec)`.
  CodeOSX keeps the version and the word after `group ` for `/status`.
  A line that only mentions TLS elsewhere does not count.
- If pqpipe exits first, its last non-empty line on standard error is
  the error. CodeOSX does not retry when pqpipe exited with status 2 or
  more, or when the line contains `certificate` or `alert`; other
  failures are retried like network errors.
- The same 30-second connect limit applies to the handshake.
- The end of pqpipe's output is a clean end only if pqpipe exits with
  status 0. Any other status is an error, shown with pqpipe's last
  line.
- To close a connection CodeOSX sends `SIGTERM` and waits for pqpipe.

pqpipe's side of this contract is in pqpipe's
[CodeOSX interface](https://github.com/ClayGendron/pqpipe/blob/main/docs/reference/codeosx-interface.md).

## What `/status` shows

The `TLS` line of `/status`:

| Shown | Meaning |
|---|---|
| `auto: system, else pqpipe (not connected yet)` | No request made yet (`CODEOSX_TLS=auto`). `system (not connected yet)` or `pqpipe (not connected yet)` with the other settings. |
| `system, TLS 1.3 (Network.framework)` | Connected through Network.framework. |
| `system, TLS 1.2 (SecureTransport)` | Connected through SecureTransport. |
| `pqpipe, TLS 1.3, X25519MLKEM768 (/usr/local/bin/pqpipe)` | Connected through pqpipe, with the group it negotiated and its path. |
| `...; system TLS: REASON` | Appended in `auto` mode after the system provider failed and CodeOSX switched to pqpipe. |
| `MODE, not connected: ERROR` | No connection has worked yet; the last one failed with `ERROR`. |

## TLS errors from the system providers

Both system providers report SecureTransport's error numbers, which
CodeOSX turns into these messages (`HOST:PORT: MESSAGE (error N)`):

| Message | Errors |
|---|---|
| `the server did not speak TLS` | -9800, or a first reply byte that is not a TLS record (a captive portal, a plain HTTP server) |
| `the system clock is wrong: set the correct date and time` | -9814, -9815 when the clock is more than a day before the date CodeOSX was built |
| `certificate expired or not yet valid (check the system clock)` | -9814, -9815 otherwise |
| `certificate does not match the host name` | -9843 |
| `certificate not trusted` | -9807 to -9813, -9825, -9829, -9831 |
| `the server did not speak TLS 1.2 or newer` | -9836, -9801, -9824 |
| `TLS handshake failed` | any other |

What to do about each is in [Troubleshoot](../how-to/troubleshoot.md).
