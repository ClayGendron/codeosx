#!/bin/sh
# Usage: scripts/bump_version.sh 0.2.0
# The version lives in one place: CODEOSX_VERSION in src/config.h.
set -e
cd "$(dirname "$0")/.."
if [ -z "$1" ]; then
    sed -n 's/^#define CODEOSX_VERSION "\(.*\)"/current version: \1/p' src/config.h
    exit 0
fi
sed "s/^#define CODEOSX_VERSION \".*\"/#define CODEOSX_VERSION \"$1\"/" src/config.h > src/config.h.tmp
mv src/config.h.tmp src/config.h
echo "version is now $1 (src/config.h); add a CHANGELOG entry"
