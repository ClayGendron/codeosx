#!/bin/sh
# Usage: scripts/upgrade.sh PROGRAM
# The second half of `codeosx --upgrade` (the first is UPGRADE in
# src/strings.txt). It runs from the source that was just downloaded: builds
# it, and puts the result where PROGRAM is (a path, or a name in PATH).
me=$1
case $me in
*/*) ;;
*)  ifs=$IFS
    IFS=:
    for d in $PATH; do
        if [ -f "${d:-.}/$me" ] && [ -x "${d:-.}/$me" ]; then
            me=${d:-.}/$me
            break
        fi
    done
    IFS=$ifs ;;
esac
case $me in
/*) ;;
*)  me=`pwd`/${me#./} ;;
esac
cd "`dirname "$0"`/.." || exit 1

# What docs/how-to/install.md says to add on the oldest systems.
set --
case `uname -sr` in
"Darwin 1."*|"Darwin 5."*) set -- SYSTLS=0 ;;       # Mac OS X 10.0 and 10.1
esac
case `${CC:-cc} -dumpversion 2>/dev/null` in
2.*|3.*) set -- "$@" OLD=1 ;;                       # GCC 2.95 and 3.x
esac

echo "Building..."
if make "$@" >build.log 2>&1 && new=`build/codeosx -v`; then
    :
else
    tail -n 20 build.log
    echo "The build failed. $me is as it was."
    exit 1
fi

sudo=
dir=`dirname "$me"`
if [ ! -w "$dir" ]; then
    echo "Only an administrator can write to $dir, so sudo may ask for your password."
    sudo=sudo
fi
if $sudo sh scripts/install.sh build/codeosx "$me"; then
    echo "This is now $new."
else
    echo "$me is as it was."
    exit 1
fi
