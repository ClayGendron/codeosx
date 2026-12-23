#!/bin/sh
# Usage: scripts/release_notes.sh [TAG]
# Prints the text of a GitHub release: how to install it, and the section of
# CHANGELOG.md about the version in src/config.h. Fails if TAG is not that
# version or the section is missing (.github/workflows/release.yml).
cd "$(dirname "$0")/.." || exit 1
version=`sed -n 's/^#define CODEOSX_VERSION "\(.*\)"/\1/p' src/config.h`
macos=`sed -n 's/^RELEASE_MACOS := \([0-9]*\).*/\1/p' Makefile`
if [ -n "$1" ] && [ "$1" != "v$version" ]; then
    echo "The tag is $1, but the version in src/config.h is $version." >&2
    exit 1
fi
# GitHub shows each line break in a release, so wrapped lines are joined.
changes=`awk -v head="## [$version] - " '
    /^## / { on = index($0, head) == 1; next }
    !on    { next }
    /^  [^ ]/ && line != "" { sub(/^ +/, ""); line = line " " $0; next }
    { if (some) print line; if ($0 != "") some = 1; line = $0 }
    END { print line }' CHANGELOG.md`
if [ -z "$changes" ]; then
    echo "CHANGELOG.md has no section '## [$version] - DATE'." >&2
    exit 1
fi
name=codeosx-$version-macos-arm64
cat <<END
For a Mac with Apple silicon and macOS $macos:

\`\`\`
curl -fLO https://github.com/ClayGendron/codeosx/releases/download/v$version/$name.tar.gz
tar xzf $name.tar.gz
sudo mkdir -p /usr/local/bin
sudo cp $name/codeosx /usr/local/bin/
\`\`\`

(A copy downloaded with a browser does not start until you run \`xattr -d com.apple.quarantine\` on it: the program is not notarised by Apple.)

For every other Mac, back to Mac OS X 10.0, [build it from source](https://github.com/ClayGendron/codeosx/blob/v$version/docs/how-to/install.md). It takes a C compiler, \`make\` and a few seconds.

## Changes
$changes
END
