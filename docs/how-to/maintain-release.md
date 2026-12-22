# Make a release

No version of CodeOSX has been released yet; the tree is
`0.1.0-dev`. These are the steps the Makefile and scripts support.

## 1. Check the tree

```
$ git status                 # clean
$ make clean && make && make size && make test
```

Run the HTTPS checks by hand (see
[Test changes to HTTPS](maintain-tests-and-fuzzing.md#test-changes-to-https))
and, if you can, start the binary on the oldest Mac you have.

## 2. Set the version

The version lives in one place, `CODEOSX_VERSION` in `src/config.h`:

```
$ scripts/bump_version.sh 0.1.0
version is now 0.1.0 (src/config.h); add a CHANGELOG entry
```

In `CHANGELOG.md`, rename `[Unreleased] - 0.1.0-dev` to the version and
date, and start a new `[Unreleased]` section above it.

The docs check looks for the version in
[docs/reference/cli.md](../reference/cli.md),
[docs/reference/interactive.md](../reference/interactive.md) and
[docs/tutorials/first-session.md](../tutorials/first-session.md);
update the examples there.

## 3. Build the macOS binary

On a Mac with Xcode (the release needs both the arm64 and x86_64 SDKs):

```
$ make release
```

It builds `build/codeosx-arm64` (macOS 11 and later),
`build/codeosx-x86_64` (macOS 10.13 and later) and the universal
`build/codeosx`, and fails if either slice is 128,000 bytes or more.
It runs `make clean` first and removes the objects afterwards.

The binary is ad-hoc signed only (arm64 must be signed to run). It is
not notarised: a copy downloaded with a browser needs
`xattr -d com.apple.quarantine` (see
[Install](install.md#a-binary-downloaded-from-somewhere-else)).

## 4. Build the source tarball

Commit (and tag, if you like) first: `make dist` packs `HEAD`, not the
working tree.

```
$ git commit -am "Release 0.1.0"
$ git tag v0.1.0
$ make dist
```

The result is `build/codeosx-0.1.0.tar.gz`.

The tarball is what owners of old Macs download and copy over (see
[Install](install.md#a-powerpc-or-intel-mac-with-mac-os-x-100-to-108)).
It contains the generated `src/strpack.c`, so building it needs no
Python.

`codeosx --upgrade` does not use the tag or the tarball: it builds the
`main` branch (`SOURCE` in `src/api.c`). Whatever is pushed to
`main` is what people get, so keep its checks green.

## 5. After the release

Set the next development version (`scripts/bump_version.sh 0.2.0-dev`)
and update the version in the docs examples again.
