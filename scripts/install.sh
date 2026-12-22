#!/bin/sh
# Usage: scripts/install.sh FILE PROGRAM
# Copy the program FILE to PROGRAM. For `make install` and `codeosx --upgrade`.
# The new file takes the old one's place in one step, so a CodeOSX that is
# running goes on with its own copy.
dir=`dirname "$2"`
mkdir -p "$dir" 2>/dev/null
if [ ! -w "$dir" ]; then
    echo "$dir is not writable. Try: sudo make install" >&2
    echo "or, for a folder of your own: make install PREFIX=\$HOME" >&2
    exit 1
fi
cp "$1" "$2.new" && chmod 755 "$2.new" && mv -f "$2.new" "$2" && echo "Installed $2" && exit 0
rm -f "$2.new"
exit 1
