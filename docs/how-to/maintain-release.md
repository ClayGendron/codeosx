# Make a release

A release is a tag. Pushing `vX.Y.Z` to GitHub starts
`.github/workflows/release.yml`, which checks that the tag is the
version of the tree, runs all of CI, and publishes the program that CI
built and tested.

It has one program, for Apple silicon and macOS 27. Every other Mac
builds CodeOSX from source, which GitHub adds to each release as
`Source code (tar.gz)`.

## 1. Check the tree

```
$ git status                 # clean
$ make clean && make && make size && make test
```

Run the HTTPS checks by hand (see
[Test changes to HTTPS](maintain-tests-and-fuzzing.md#test-changes-to-https))
and, if you can, start the binary on the oldest Mac you have.

## 2. Set the version

```
$ scripts/bump_version.sh X.Y.Z
```

It changes `CODEOSX_VERSION` in `src/config.h`, the one place where the
version lives, and the examples in the docs.

In `CHANGELOG.md`, give the changes a heading with the version and the
date: `## [X.Y.Z] - 2026-12-22`. The release shows that section, after
how to install the program. To see the text:

```
$ scripts/release_notes.sh
```

## 3. Try it

Commit, push to `main`, and wait until CI is green. Its `macos` job
runs `make release` and keeps the result, so what will be released can
be downloaded from the run (`release`, under Artifacts).

For a rehearsal of the release itself, start the `release` workflow by
hand, on GitHub or with `gh workflow run release.yml`. It does
everything but publish.

## 4. Release it

```
$ git tag vX.Y.Z
$ git push origin vX.Y.Z
```

Some ten minutes later the release is at
<https://github.com/ClayGendron/codeosx/releases>, with
`codeosx-X.Y.Z-macos-arm64.tar.gz` and its SHA-256 sum. If a check
fails, nothing is published. Delete the tag (`git push --delete origin
vX.Y.Z`, `git tag -d vX.Y.Z`), mend what failed, and tag again.

## What to know

- The program is ad-hoc signed only (arm64 must be signed to run). It
  is not notarised: a copy downloaded with a browser needs `xattr -d
  com.apple.quarantine` (see
  [Install](install.md#a-program-downloaded-with-a-browser)). `curl`
  sets no quarantine, so the release tells people to use that.
- `codeosx --upgrade` does not use releases: it builds the `main`
  branch (`SOURCE` in `src/api.c`). Whatever is pushed to `main` is
  what people get, so keep its checks green.
- For a new macOS, change `RELEASE_MACOS` in the `Makefile` and
  `runs-on` of the `macos` job in `.github/workflows/ci.yml`.
- `make dist` packs the committed `HEAD` as a source tarball
  (`build/codeosx-X.Y.Z.tar.gz`), to copy to an old Mac without a
  release. It contains the generated `src/strpack.c`, so building it
  needs no Python.
