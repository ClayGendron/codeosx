#!/bin/sh
# Usage: scripts/bump_version.sh 0.2.0
# The version lives in one place, CODEOSX_VERSION in src/config.h. The docs
# show it in examples, which this changes too (tests/docs.sh checks them).
set -e
cd "$(dirname "$0")/.."
old=`sed -n 's/^#define CODEOSX_VERSION "\(.*\)"/\1/p' src/config.h`
if [ -z "$1" ]; then
    echo "current version: $old"
    exit 0
fi
was=`echo "$old" | sed 's/\./\\\\./g'`
for f in src/config.h docs/reference/cli.md docs/reference/interactive.md docs/reference/messages-api.md \
         docs/how-to/install.md docs/tutorials/first-session.md; do
    sed "s/$was/$1/g" "$f" > "$f.tmp"
    cat "$f.tmp" > "$f"
    rm "$f.tmp"
done
echo "version is now $1 (src/config.h and the docs' examples); add a CHANGELOG entry"
