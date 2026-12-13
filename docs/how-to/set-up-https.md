# Set up HTTPS

CodeOSX has no TLS of its own. It uses the Mac's TLS when that can
reach api.anthropic.com, and otherwise pqpipe, a separate program you
install. The details are in [HTTPS providers](../reference/https.md).

## Do you need pqpipe?

| Your Mac | The Mac's TLS | pqpipe |
|---|---|---|
| macOS 10.14 and later, CodeOSX built with clang | Network.framework, TLS 1.3 | Not needed. Install it for post-quantum key exchange before macOS 26 (see [Get post-quantum key exchange](get-post-quantum.md)). |
| Mac OS X 10.9 to 10.13, or a GCC build | SecureTransport, TLS 1.2 | Not needed, unless the Mac's root certificates are too old to trust the API's certificate. |
| Mac OS X 10.0 to 10.8 | No TLS 1.2, which the API needs | **Needed.** |
| A build with `make SYSTLS=0`, or not macOS | None | **Needed.** |

With the default `CODEOSX_TLS=auto` you need not decide in advance:
if the Mac's TLS fails in TLS itself, CodeOSX switches to pqpipe for the
session, or, with no pqpipe, tells you how to install it.

## Check what you have

Send any message, then look at `/status`:

```
> /status
  ...
  TLS       system, TLS 1.3 (Network.framework)
```

`system, ...` means the Mac's TLS works and nothing more is needed.
Until a connection works, the line says why the last one failed.

## Install pqpipe

On a Mac that can reach GitHub:

```
$ git clone https://github.com/ClayGendron/pqpipe
$ cd pqpipe
$ make && sudo make install
```

This puts `pqpipe` in `/usr/local/bin`, where CodeOSX looks. pqpipe
builds with the same compilers as CodeOSX and needs nothing else.

On a Mac too old to reach GitHub (its TLS is too old for GitHub too),
download the source on another computer:

```
https://github.com/ClayGendron/pqpipe/archive/refs/heads/main.tar.gz
```

copy it over (USB stick, local network, CD), then:

```
$ gunzip -c pqpipe-main.tar.gz | tar xf -
$ cd pqpipe-main
$ make && sudo make install
```

pqpipe's own [install guide](https://github.com/ClayGendron/pqpipe/blob/main/docs/how-to/install.md)
covers installing without `sudo` and uninstalling.

### A copy somewhere else

CodeOSX searches each absolute directory of `PATH`, then `/usr/local/bin` and
`/opt/homebrew/bin`. For a copy anywhere else, give its full path:

```
$ export CODEOSX_PQPIPE=$HOME/bin/pqpipe
```

## Choose the provider

`CODEOSX_TLS` decides:

```
$ export CODEOSX_TLS=auto      # the default: the Mac's TLS, else pqpipe
$ export CODEOSX_TLS=pqpipe    # always pqpipe
$ export CODEOSX_TLS=system    # never pqpipe
```

Check with `/status` after the first message:

```
  TLS       pqpipe, TLS 1.3, X25519MLKEM768 (/usr/local/bin/pqpipe)
```

In `auto` mode after a switch, the line ends with why the Mac's TLS
failed, for example `; system TLS: the server did not speak TLS 1.2 or
newer (error -9836)`.

## Check pqpipe by itself

If CodeOSX reports a pqpipe error, run pqpipe the way CodeOSX does:

```
$ printf 'GET /v1/models HTTP/1.1\r\nHost: api.anthropic.com\r\nConnection: close\r\n\r\n' | pqpipe -v api.anthropic.com:443 2>&1 | head -4
pqpipe: connected to api.anthropic.com:443 (160.79.104.10), name api.anthropic.com
pqpipe: TLS 1.3, TLS_CHACHA20_POLY1305_SHA256, group X25519MLKEM768 (0x11ec)
pqpipe: chain: 3 certificates sent, 2 verified up to anchor "GTS Root R4"; leaf ECDSA P-256, signature ecdsa_secp256r1_sha256
HTTP/1.1 401 Unauthorized
```

`401 Unauthorized` is right: the request had no key. Anything else is
explained in pqpipe's
[troubleshooting page](https://github.com/ClayGendron/pqpipe/blob/main/docs/how-to/troubleshoot.md).

Behind a company proxy that inspects TLS, see
[Use CodeOSX behind a TLS-inspecting proxy](use-behind-a-proxy.md).
