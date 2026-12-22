# Install CodeOSX

CodeOSX is one program file. You build it from source with a C
compiler and `make`, and `make install` puts it in `/usr/local/bin`.
There are no libraries to install.

Pick the section for your Mac. Tested so far are a current Mac and Mac
OS X 10.7.5; the others are what the code and Makefile are
written for. See [Supported platforms](../reference/platforms.md).

## A current Mac (macOS 11 or later, Apple silicon or Intel)

You need the command line tools (`xcode-select --install` if `cc` is
missing).

```
$ git clone https://github.com/ClayGendron/codeosx
$ cd codeosx
$ make
$ ./build/codeosx -v
codeosx 0.1.0-dev
```

`make` takes a few seconds and builds for the Mac you are on. Then
install it, so that `codeosx` works in every folder:

```
$ sudo make install
```

That puts it in `/usr/local/bin`. Without `sudo`, use a folder of your
own, and add it to your `PATH`:

```
$ make install PREFIX=$HOME
$ echo 'export PATH="$HOME/bin:$PATH"' >> ~/.zprofile
```

The second line is for zsh, the shell of macOS 10.15 and later. For
bash, write to `~/.bash_profile` instead. Open a new terminal window
afterwards.

HTTPS works out of the box through Network.framework. Next:
[set up your API key](set-up-api-key.md).

### One binary for every current Mac

With Xcode installed, `make release` builds a universal binary: arm64
for macOS 11 and later, and x86_64 for macOS 10.13 and later.

```
$ make release
```

The result is `build/codeosx`, plus the two single-architecture files
`build/codeosx-arm64` and `build/codeosx-x86_64`.

### A binary downloaded from somewhere else

macOS quarantines files downloaded with a browser, and Gatekeeper then
refuses to run an unsigned program. Remove the quarantine:

```
$ xattr -d com.apple.quarantine codeosx
```

## An Intel Mac with Mac OS X 10.9 to 10.15

Install Xcode or the command line tools for your system, then build as
above with `make`. With Apple's clang on 10.14 and later, CodeOSX uses
Network.framework; otherwise it uses SecureTransport (TLS 1.2), which
reaches the API from 10.9 on.

If the Mac's root certificates are too old to trust the API's
certificate, you will see `certificate not trusted`; install pqpipe
(see [Set up HTTPS](set-up-https.md)) and CodeOSX uses it
automatically.

## A PowerPC or Intel Mac with Mac OS X 10.0 to 10.8

These Macs cannot reach GitHub or the API with their own TLS. You need
pqpipe as well as CodeOSX.

1. On another computer, download both sources:

   ```
   https://github.com/ClayGendron/codeosx/archive/refs/heads/main.tar.gz
   https://github.com/ClayGendron/pqpipe/archive/refs/heads/main.tar.gz
   ```

2. Copy the two files to the old Mac (USB stick, local network, CD).

3. Install the Developer Tools or Xcode for your system (from the
   install discs, or Apple's developer site). They provide `cc` (GCC
   2.95 to 4.2, depending on the system) and GNU make.

4. Build and install pqpipe:

   ```
   $ gunzip -c pqpipe-main.tar.gz | tar xf -
   $ cd pqpipe-main
   $ make && sudo make install
   ```

5. Build CodeOSX. With GCC 2.95 or 3.x (Mac OS X 10.0 to 10.3), add
   `OLD=1`:

   ```
   $ gunzip -c codeosx-main.tar.gz | tar xf -
   $ cd codeosx-main
   $ make OLD=1
   ```

   On Mac OS X 10.0 and 10.1, whose SDKs have no SecureTransport, also
   add `SYSTLS=0`: `make OLD=1 SYSTLS=0`. Mac OS X 10.2 to 10.8 have
   SecureTransport, but not the TLS 1.2 the API needs, so CodeOSX
   switches to pqpipe when its first connection fails, and stays with
   it. To skip that first attempt, set `CODEOSX_TLS=pqpipe`.

6. Install it: `sudo make install`. Before Mac OS X 10.5,
   `/usr/local/bin` may not be in your `PATH`; if `codeosx` is not
   found, add it as shown for `~/bin` above.

Set the clock before you start: certificates are checked against it,
and a Mac with a flat clock battery may think it is years in the past.

On Mac OS X 10.0 and 10.1 there is no `/bin/bash`; the model's
commands run with `/bin/sh`.

## Linux and other Unix systems

The Makefile also builds on Linux with GCC or clang (the project's CI
does so on every change). There is no system TLS provider there:
install pqpipe, which CodeOSX then uses for every connection.

## Upgrade CodeOSX

```
$ codeosx --upgrade
Downloading...
Building...
Installed /usr/local/bin/codeosx
This is now codeosx 0.1.0-dev.
```

It first checks that a C compiler, `make`, `tar` and `gzip` are there
and work. Then it downloads the newest source from GitHub, builds it in
a temporary folder, and puts the result in the place of the program you
started. If that folder belongs to an administrator, as
`/usr/local/bin` does, `sudo` asks for your password. If anything
fails, your installed program stays as it was. A CodeOSX that is
running goes on with the old version until you start it again.

- There are no releases yet, so the newest source is the `main` branch,
  and the version number may not change.
- The download uses the same HTTPS as CodeOSX itself, so it also works
  on an old Mac with pqpipe. Your API key is not sent.
- `CC=gcc codeosx --upgrade` builds with another compiler. `OLD=1` and
  `SYSTLS=0` are added by themselves where they are needed (above).
- A copy from before `--upgrade` existed, or one whose upgrade fails:
  run `git pull && make && sudo make install` in your clone.

## Remove CodeOSX

Delete the binary, and the saved key if there is one:

```
$ codeosx --logout
$ sudo rm /usr/local/bin/codeosx
```

CodeOSX keeps no other files of its own.
