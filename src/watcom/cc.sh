#!/bin/sh
# Compile single modules (no link) with the project flags, e.g.:
#   ./cc.sh sound.c music.c        C modules
#   ./cc.sh xlib/xpbm.asm          asm modules
# Objects go to build/. Exit status is non-zero if any file fails.
cd "$(dirname "$0")"
WATCOM=${WATCOM:-/opt/watcom}
export WATCOM PATH="$WATCOM/binl64:$WATCOM/binl:$PATH" INCLUDE="$WATCOM/h"
mkdir -p build
rc=0
for f in "$@"; do
    o="build/$(basename "${f%.*}").obj"
    case "$f" in
        *.c)   wcc -ml -zp1 -ecc -j -2 -bt=dos -zq -w4 -wcd=202 -od -d2 -i=. -i=xlib -fo="$o" "$f" || rc=1 ;;
        *.asm) wasm -ml -zq -bt=dos -2 -i=xlib -fo="$o" "$f" || rc=1 ;;
        *) echo "unknown file type: $f" >&2; rc=1 ;;
    esac
done
exit $rc
